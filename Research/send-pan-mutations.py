#!/usr/bin/env python3
"""
Mutation testing for a send's own pan stage: Source/SendPan.h, and the one
function in Source/SendTap.h it asks its tap question through, against
Tests/SendPanTest.cpp and Tests/SendTapTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a branch
swapped, a constant that resolves to the wrong null value, a clause dropped, a
guard removed, a clamp against the wrong range. The kind of thing somebody
writes believing it, not a random character swap.

Why this header needs it more than most. Every mistake available here produces
a mixer: a reverb three decibels down, a send stuck in the middle of the field,
a wet path that moves when the strip moves or fails to when it should. Nothing
errors, nothing clicks, nothing reads wrong on a meter. The specific fault the
header exists to prevent, the pan law applied twice, sounds like a slightly
narrower send, and the specific fault its "unity is not centre" section exists
to prevent is silent until somebody chooses an uncompensated law and every
linked pre fader send in the session drops 3 dB.

Both tests are run against every mutation, because the two overlap on purpose:
SendPanTest asks SendTap::carriesPan and SendTap::preFaderCopyWantedBeforeRouting
as part of stating what following the strip means, so a mistake in SendTap.h can
be caught from either side. The report says which test noticed, and a mutation
only one of them sees is worth knowing about.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived
and every one of them was an out of bounds read that the sanitized suite catches
and a plain -O2 build does not. A mutation harness weaker than the real test run
reports gaps that are not there and hides the ones that are.

    python3 Research/send-pan-mutations.py            all of them
    python3 Research/send-pan-mutations.py 3 11        just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

TESTS = ["SendPanTest.cpp", "SendTapTest.cpp"]

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    # ---- whether the stage runs at all ------------------------------------
    # Added after the 2026-12-24 audit, which found both of these surviving the
    # whole suite while neither is a no-op in the engine: inverted, a linked
    # post fader send on an off centre strip reports itself transparent, the
    # mixing loop skips the pan, and the send carries no pan at all.
    ('transparency inverted', 'the pan stage is skipped exactly where it is needed',
     'SendPan.h',
     '        return g.left == 1.0 && g.right == 1.0;',
     '        return g.left != 1.0 || g.right != 1.0;'),

    ('transparency given a tolerance', 'a send a rounding step off unity is skipped',
     'SendPan.h',
     '        return g.left == 1.0 && g.right == 1.0;',
     '        return std::abs (g.left - 1.0) < 1.0e-9 && std::abs (g.right - 1.0) < 1.0e-9;'),

    ('transparency reads one leg only', 'a pan on the right leg alone is skipped',
     'SendPan.h',
     '        return g.left == 1.0 && g.right == 1.0;',
     '        return g.left == 1.0;'),

    # ---- which position the stage uses, which is the whole control --------
    ('target branches swapped', 'a linked send pans itself and an unlinked one follows the strip',
     'SendPan.h',
     '        if (c.ownPanner)\n            return PanLaw::gains (mode, law, sanitise (c.position));',
     '        if (! c.ownPanner)\n            return PanLaw::gains (mode, law, sanitise (c.position));'),

    ('follow resolves to a centre position', 'every linked pre fader send drops 3 dB under an uncompensated law',
     'SendPan.h',
     '        return SendTap::carriesPan (tap) ? stripPan : unity();',
     '        return SendTap::carriesPan (tap) ? stripPan : PanLaw::gains (mode, law, centre);'),

    ('the tap question answered backwards', 'a post fader send stops following the strip and a pre fader one starts',
     'SendPan.h',
     '        return SendTap::carriesPan (tap) ? stripPan : unity();',
     '        return SendTap::carriesPan (tap) ? unity() : stripPan;'),

    ('following ignores the tap, always the strip', 'a linked pre fader send gains a pan it never had',
     'SendPan.h',
     '        return SendTap::carriesPan (tap) ? stripPan : unity();',
     '        return stripPan;'),

    ('following ignores the tap, always unity', 'a linked post fader send loses the pan it always carried',
     'SendPan.h',
     '        return SendTap::carriesPan (tap) ? stripPan : unity();',
     '        return unity();'),

    ('the law applied twice', 'the fault the whole header exists to prevent',
     'SendPan.h',
     '        if (c.ownPanner)\n            return PanLaw::gains (mode, law, sanitise (c.position));',
     '        if (c.ownPanner)\n        {\n'
     '            const auto g = PanLaw::gains (mode, law, sanitise (c.position));\n'
     '            return { g.left * stripPan.left, g.right * stripPan.right };\n        }'),

    ('legs swapped on the way out', 'a send panned left arrives right',
     'SendPan.h',
     '        if (c.ownPanner)\n            return PanLaw::gains (mode, law, sanitise (c.position));',
     '        if (c.ownPanner)\n        {\n'
     '            const auto g = PanLaw::gains (mode, law, sanitise (c.position));\n'
     '            return { g.right, g.left };\n        }'),

    ('position negated', 'the send knob works the other way round from the strip knob',
     'SendPan.h',
     '            return PanLaw::gains (mode, law, sanitise (c.position));',
     '            return PanLaw::gains (mode, law, sanitise (-c.position));'),

    ('sanitise dropped inside target', 'a stored NaN reaches the law',
     'SendPan.h',
     '            return PanLaw::gains (mode, law, sanitise (c.position));',
     '            return PanLaw::gains (mode, law, c.position);'),

    # ---- the link flag, and what a value initialised send is -------------
    ('followsStrip inverted', 'the link means its opposite everywhere it is asked',
     'SendPan.h',
     '    inline bool followsStrip (const Control& c) noexcept  { return ! c.ownPanner; }',
     '    inline bool followsStrip (const Control& c) noexcept  { return c.ownPanner; }'),

    ('the default send has its own panner', 'every send in every saved project changes behaviour',
     'SendPan.h',
     '        bool   ownPanner = false;',
     '        bool   ownPanner = true;'),

    ('the default position is hard left', 'a send that has never been touched is not centred',
     'SendPan.h',
     '        double position  = centre;',
     '        double position  = -1.0;'),

    ('centre is not zero', 'the null value for a pan is off centre',
     'SendPan.h',
     '    inline constexpr double centre = 0.0;',
     '    inline constexpr double centre = 0.5;'),

    ('unity is not unity', 'a linked pre fader send is pulled to one side',
     'SendPan.h',
     '    inline PanLaw::Gains unity() noexcept  { return { 1.0, 1.0 }; }',
     '    inline PanLaw::Gains unity() noexcept  { return { 1.0, 0.0 }; }'),

    ('unity is silence', 'every linked pre fader send is muted',
     'SendPan.h',
     '    inline PanLaw::Gains unity() noexcept  { return { 1.0, 1.0 }; }',
     '    inline PanLaw::Gains unity() noexcept  { return { 0.0, 0.0 }; }'),

    # ---- what a stored number has to pass --------------------------------
    ('the NaN branch removed', 'a NaN survives the clamp and silences the send',
     'SendPan.h',
     '        if (std::isnan (position))\n            return centre;\n\n        return std::clamp (position, -1.0, 1.0);',
     '        return std::clamp (position, -1.0, 1.0);'),

    ('a NaN reads as hard left', 'an unreadable position is a decision rather than the null value',
     'SendPan.h',
     '        if (std::isnan (position))\n            return centre;',
     '        if (std::isnan (position))\n            return -1.0;'),

    ('clamped to nothing and one', 'the left half of every send knob is lost',
     'SendPan.h',
     '        return std::clamp (position, -1.0, 1.0);',
     '        return std::clamp (position, 0.0, 1.0);'),

    ('clamped to twice the range', 'a position a file should not hold reaches the law',
     'SendPan.h',
     '        return std::clamp (position, -1.0, 1.0);',
     '        return std::clamp (position, -2.0, 2.0);'),

    ('clamp bounds swapped', 'the clamp mirrors every position it corrects',
     'SendPan.h',
     '        return std::clamp (position, -1.0, 1.0);',
     '        return -std::clamp (position, -1.0, 1.0);'),

    ('isSound ignores a NaN', 'the loader reports a NaN as a position it did not have to correct',
     'SendPan.h',
     '        return ! std::isnan (position) && position >= -1.0 && position <= 1.0;',
     '        return position >= -1.0 && position <= 1.0;'),

    ('isSound refuses the extremes', 'a send sitting hard one side is read as needing correction',
     'SendPan.h',
     '        return ! std::isnan (position) && position >= -1.0 && position <= 1.0;',
     '        return ! std::isnan (position) && position > -1.0 && position < 1.0;'),

    ('isSound refuses the left half', 'half of every send knob is read as unsound',
     'SendPan.h',
     '        return ! std::isnan (position) && position >= -1.0 && position <= 1.0;',
     '        return ! std::isnan (position) && position >= 0.0 && position <= 1.0;'),

    ('isSound accepts anything finite', 'a position far outside the range is stored as it stands',
     'SendPan.h',
     '        return ! std::isnan (position) && position >= -1.0 && position <= 1.0;',
     '        return ! std::isnan (position);'),

    # ---- the pre pan copy guard ------------------------------------------
    ('copy guard first clause ANDed', 'the pre pan copy is declined where the send is about to read it',
     'SendPan.h',
     '        return ! SendTap::sourceIsPreFader (tap)\n            || ! SendTap::sourceIsPreFader (activeTap)',
     '        return (! SendTap::sourceIsPreFader (tap)\n            && ! SendTap::sourceIsPreFader (activeTap))'),

    ('copy guard second clause ANDed', 'a fade onto the post pan copy reads a buffer nothing filled',
     'SendPan.h',
     '            || (fade > 0.0 && ! SendTap::sourceIsPreFader (fadeFrom));',
     '            && (fade > 0.0 && ! SendTap::sourceIsPreFader (fadeFrom));'),

    ('copy guard drops the latched tap', 'the block a send arrives at the pre fader tap loses the copy it is fading from',
     'SendPan.h',
     '        return ! SendTap::sourceIsPreFader (tap)\n            || ! SendTap::sourceIsPreFader (activeTap)\n            || (fade > 0.0 && ! SendTap::sourceIsPreFader (fadeFrom));',
     '        return ! SendTap::sourceIsPreFader (tap)\n            || (fade > 0.0 && ! SendTap::sourceIsPreFader (fadeFrom));'),

    ('copy guard drops the running fade', 'a crossfade off the post pan copy loses what it is fading from',
     'SendPan.h',
     '        return ! SendTap::sourceIsPreFader (tap)\n            || ! SendTap::sourceIsPreFader (activeTap)\n            || (fade > 0.0 && ! SendTap::sourceIsPreFader (fadeFrom));',
     '        return ! SendTap::sourceIsPreFader (tap)\n            || ! SendTap::sourceIsPreFader (activeTap);'),

    ('copy guard asks the wrong question', 'the pre pan copy is taken exactly where it is not needed',
     'SendPan.h',
     '        return ! SendTap::sourceIsPreFader (tap)\n            || ! SendTap::sourceIsPreFader (activeTap)\n            || (fade > 0.0 && ! SendTap::sourceIsPreFader (fadeFrom));',
     '        return SendTap::sourceIsPreFader (tap)\n            || SendTap::sourceIsPreFader (activeTap)\n            || (fade > 0.0 && SendTap::sourceIsPreFader (fadeFrom));'),

    ('copy guard never refuses', 'every insert pays for a copy nothing reads',
     'SendPan.h',
     '            || (fade > 0.0 && ! SendTap::sourceIsPreFader (fadeFrom));',
     '            || (fade >= 0.0 && ! SendTap::sourceIsPreFader (fadeFrom));'),

    # ---- the chain -------------------------------------------------------
    ('sample drops the pan', 'the send pan control does nothing at all',
     'SendPan.h',
     '        return source * level * panGain;',
     '        return source * level;'),

    ('sample drops the level', 'the send level control does nothing at all',
     'SendPan.h',
     '        return source * level * panGain;',
     '        return source * panGain;'),

    ('sample reassociated', 'the same product in a different order, to the last bit',
     'SendPan.h',
     '        return source * level * panGain;',
     '        return source * (level * panGain);'),

    # ---- the one function in the other header this one asks --------------
    ('carriesPan inverted', 'which tap the strip pan belongs to, answered backwards',
     'SendTap.h',
     '    inline bool carriesPan   (Tap tap) noexcept  { return tap == Tap::postFader; }',
     '    inline bool carriesPan   (Tap tap) noexcept  { return tap == Tap::preFader; }'),

    ('sourceIsPreFader inverted', 'both copy guards answer for the other buffer',
     'SendTap.h',
     '    inline bool sourceIsPreFader (Tap tap) noexcept  { return tap == Tap::preFader; }',
     '    inline bool sourceIsPreFader (Tap tap) noexcept  { return tap == Tap::postFader; }'),
]

# A survivor recorded here is a judgement that the mutation changes no property
# the code exists to produce. Anything not in here that survives is a gap in the
# test and this harness exits non-zero.
EXPECTED_SURVIVORS = {
    "sanitise dropped inside target":
        "a genuine no-op, and the header says so itself: `PanLaw::gains` guards "
        "its own argument the same way, with the same two steps in the same "
        "order. It reads a NaN as zero and then clamps to -1 and 1, so "
        "`gains (mode, law, sanitise (p))` and `gains (mode, law, p)` return the "
        "same pair for every double, bit for bit, including every NaN, both "
        "infinities and everything outside the range. "
        "\n\n"
        "The call is therefore defence in depth rather than the thing that "
        "makes `target` safe, and the test cannot tell the two apart through "
        "the public interface because there is nothing to tell apart. What the "
        "test does instead is assert the property directly on `sanitise` and on "
        "`isSound`, which is where the engine reads it, and separately assert "
        "that `target` gives finite gains on both legs for a NaN, an infinity "
        "and a position far outside the range. Those checks are what would fail "
        "if `PanLaw::gains` ever stopped guarding its own argument, which is the "
        "fault this mutation stands in for. "
        "\n\n"
        "Kept in the list rather than dropped from it so that the redundancy is "
        "recorded as a decision: if the guard in `PanLaw::gains` is ever moved "
        "or narrowed, this mutation stops being a no-op and the harness says so "
        "under NO LONGER A NO-OP.",

    "isSound ignores a NaN":
        "a genuine no-op, and it is the same clause as mutation 15 in the "
        "function next door, where removing it is caught at once. The "
        "difference between the two is worth keeping: in `sanitise` the clause "
        "is load bearing, because `std::clamp` compares and every comparison "
        "against a NaN is false, so the clamp hands the NaN straight back. In "
        "`isSound` the test IS a pair of comparisons, so a NaN fails "
        "`position >= -1.0` on its own and the function already answers no. "
        "Measured rather than reasoned about: a NaN through `n >= -1.0 && n <= "
        "1.0` alone is 0. "
        "\n\n"
        "So `! std::isnan (position) &&` in `isSound` buys nothing a caller can "
        "observe and the test cannot distinguish the two versions through any "
        "input. It is still the right thing to write, because the reader of a "
        "loader has to know that a NaN is refused and not work out that three "
        "comparisons happen to arrange it, and because the day the bound is "
        "rewritten as anything other than two comparisons, such as a call to a "
        "range helper or an `abs`, it stops being free. What the test asserts "
        "instead is the behaviour: `isSound` refuses every NaN, and agrees with "
        "`sanitise` about where the boundary is over twenty thousand random "
        "positions either side of it.",
}


def run_one(index):
    name, breaks, header, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # THE WHOLE OF Source IS COPIED AND THE MUTATION APPLIED IN THE COPY,
        # rather than putting one mutated header on an include path ahead of the
        # real tree. A quoted include resolves against the directory of the file
        # doing the including before it looks at any -I path, so a mutated
        # SendTap.h on the include path with the real Source behind it would be
        # invisible to SendPan.h, which includes "SendTap.h" from beside it.
        # Research/send-tap-mutations.py records that going wrong and reporting
        # a clean result.
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, header)
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times in %s" % (text.count(old), header))

        open(path, "w").write(text.replace(old, new, 1))

        env = dict(os.environ)
        env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1"

        noticed = []

        for test in TESTS:
            binary = os.path.join(work, test.replace(".cpp", ""))

            compiled = subprocess.run(
                [os.environ.get("CXX", "g++")] + FLAGS
                + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
                   "-I", source,
                   "-o", binary, os.path.join(ROOT, "Tests", test)],
                capture_output=True, text=True)

            if compiled.returncode != 0:
                # A mutation that will not compile could never ship, but it is
                # recorded separately because the test is not what noticed.
                return (index, name, breaks, "NO BUILD",
                        (compiled.stderr.strip().splitlines() or [""])[-1])

            try:
                ran = subprocess.run([binary], capture_output=True, text=True,
                                     timeout=900, env=env)
            except subprocess.TimeoutExpired:
                noticed.append(test.replace("Test.cpp", "") + " did not finish")
                continue

            if ran.returncode != 0:
                lines = [l for l in ran.stdout.splitlines() if "FAIL" in l]
                detail = lines[0].strip() if lines else "exited %d" % ran.returncode
                noticed.append("%s: %s" % (test.replace("Test.cpp", ""), detail[:110]))

        if noticed:
            return (index, name, breaks, "CAUGHT", " | ".join(noticed))

        return (index, name, breaks, "SURVIVED", "")


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    results = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for result in pool.map(run_one, wanted):
            results.append(result)
            index, name, breaks, verdict, detail = result
            print("%-10s %2d  %-42s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the tests, %d would not compile, %d survived, "
          "%d anchors stale" % (len(results), caught, nobuild, len(survived), len(anchor)))

    unexpected = [r for r in survived if r[1] not in EXPECTED_SURVIVORS]

    for r in survived:
        if r[1] in EXPECTED_SURVIVORS:
            print("  expected survivor    %2d  %s" % (r[0], r[1]))
            print("                           because %s" % EXPECTED_SURVIVORS[r[1]])
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (r[0], r[1], r[2]))

    # The other direction: an expected survivor that is now caught means the
    # reason written beside it has stopped being true, or a test has grown to
    # cover it, and either way this file is out of date.
    ran = {MUTATIONS[r[0]][0] for r in results}
    caught_names = {r[1] for r in results if r[3] == "CAUGHT"}

    now_caught = sorted(n for n in EXPECTED_SURVIVORS if n in ran and n in caught_names)

    for name in now_caught:
        print("  NO LONGER A NO-OP    %s" % name)
        print("                       it was expected to survive because %s"
              % EXPECTED_SURVIVORS[name])

    for r in anchor:
        print("  STALE ANCHOR         %2d  %s  %s" % (r[0], r[1], r[4]))

    if not unexpected and not anchor and not now_caught:
        print()
        print("Every mutation was caught, or survived for a reason this file records.")

    return 0 if not unexpected and not anchor and not now_caught else 1


if __name__ == "__main__":
    sys.exit(main())
