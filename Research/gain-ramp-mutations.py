#!/usr/bin/env python3
"""
Mutation set for the gain ramp: Source/GainRamp.h against
Tests/GainRampTest.cpp.

In the tree rather than quoted in a pull request, which is the precedent
Research/stereo-width-mutations.py and Research/vca-mutations.py set, and for
CLAUDE.md's reason: a figure that cannot be rechecked is a figure taken on
trust, and this project's recurring fault is a number that is present,
plausible and wrong.

WHY THIS HEADER. It is the law every moving gain in this mixer is applied
through: the fader, the mute, the solo, the two pan gains, the input stage, the
VCA, the monitoring gate, the send levels, and as of 2026-12-22 the stereo
width matrix's own parameter. Eleven entries in Research/HARDENING.md cite it
and none of them audited it, and it is the one piece of arithmetic in the mixer
that cannot announce that it is wrong, which the header says of itself: "a ramp
that is half a millisecond too short does not error, does not look wrong on a
meter, and sounds like the mix."

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, for the reason CLAUDE.md records: four deliberate breakages
elsewhere in this project looked like they survived and every one of them was
an out of bounds read that the sanitized suite catches and a plain -O2 build
does not.

37 AND 38 ARE A PAIR and are the reason both are here. The header calls the
multiply order in `Strip::gains` load bearing, and 37 is the spelling that
looks like breaking it and is bitwise identical, because `*` groups left to
right and `solo * fader * left` IS `(solo * fader) * left`. 38 is the
regrouping the claim is actually about, `solo * (fader * left)`, which differs
on about a third of draws by at most one unit in the last place, and the test
catches it. So the claim is enforced rather than merely written down, and the
survivor beside it is arithmetic rather than a gap.

SOME OF THESE ARE EXPECTED TO SURVIVE and are marked `no-op`. A mutation marked
no-op is a claim the header makes about something being redundant, and a
confirmed no-op is how such a claim stops being taken on trust. An unexpected
survivor is a gap in the test and is the thing this harness is for.

WHAT THIS HARNESS CANNOT REACH: the engine. `AudioEngine.cpp` needs JUCE and is
not compiled here, so which ramp the mixer hands to which gain, and whether it
advances once per sample pair rather than once per channel, is invisible to it.
GainRamp::Strip exists precisely so that those two faults are unspellable in
the engine, which is a design answer and not a tested one.

    python3 Research/gain-ramp-mutations.py            all of them
    python3 Research/gain-ramp-mutations.py 9 26       just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
HEADER = os.path.join("Source", "GainRamp.h")
TEST = os.path.join(ROOT, "Tests", "GainRampTest.cpp")

# Exactly Tests/run.sh, which is the whole point of the paragraph above.
FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

NEXT_BODY = """            value = value < target ? std::min (target, value + step)
                                   : std::max (target, value - step);

            return value;"""

AFTER_BODY = """            const double travelled = step * (double) (n + 1);

            return value < target ? std::min (target, value + travelled)
                                  : std::max (target, value - travelled);"""

STRIP_NEXT = """            const double level = solo.next (t.solo, levelStep) * fader.next (t.fader, levelStep);

            return { level * left .next (t.left,  panStep),
                     level * right.next (t.right, panStep) };"""

STRIP_SETTLED = """            return solo.settled (t.solo) && fader.settled (t.fader)
                && left.settled (t.left) && right.settled (t.right);"""

STRIP_GAINS = """            const double level = solo.value * fader.value;

            return { level * left.value, level * right.value };"""

STEP = "        return 1.0 / (std::max (1.0, sampleRate) * std::max (1.0e-6, seconds));"

# (name, old, new, expectation) where expectation is "caught" or "no-op".
MUTATIONS = [
    # -- stepPerSample, and the two guards the header says have reached code
    # -- like this before.
    ("the sample rate guard removed, so a device that has not opened divides by nothing",
     STEP,
     "        return 1.0 / (sampleRate * std::max (1.0e-6, seconds));",
     "caught"),
    ("the span guard removed, so an unread preference divides by nothing",
     STEP,
     "        return 1.0 / (std::max (1.0, sampleRate) * seconds);",
     "caught"),
    ("both guards turned into floors of zero, which is no guard at all",
     STEP,
     "        return 1.0 / (std::max (0.0, sampleRate) * std::max (0.0, seconds));",
     "caught"),
    ("the rate guard as a ceiling, so every real rate ramps as though it were 1 Hz",
     STEP,
     "        return 1.0 / (std::min (1.0, sampleRate) * std::max (1.0e-6, seconds));",
     "caught"),
    ("the reciprocal dropped, so the step is a product rather than a rate",
     STEP,
     "        return std::max (1.0, sampleRate) * std::max (1.0e-6, seconds);",
     "caught"),

    # -- The two spans. "Half a millisecond too short does not error."
    ("the level span ten per cent short",
     "    inline constexpr double levelSeconds = 0.005;",
     "    inline constexpr double levelSeconds = 0.0045;",
     "caught"),
    ("the level span given the pan's, so every fader move is three times too fast",
     "    inline constexpr double levelSeconds = 0.005;",
     "    inline constexpr double levelSeconds = 0.0015;",
     "caught"),
    ("the pan span given the level's, so the 3.01 dB dip lasts three times as long",
     "    inline constexpr double panSeconds = 0.0015;",
     "    inline constexpr double panSeconds = 0.005;",
     "caught"),

    # -- next, which is the recursion itself.
    ("next reading before it advances, which is the half sample disagreement "
     "the header says nobody would ever find",
     NEXT_BODY,
     """            const double before = value;

            value = value < target ? std::min (target, value + step)
                                   : std::max (target, value - step);

            return before;""",
     "caught"),
    ("the clamp removed from next, so a move overshoots and reverses",
     NEXT_BODY,
     """            value = value < target ? value + step
                                   : value - step;

            return value;""",
     "caught"),
    ("the clamps exchanged, so the clamp is on the wrong side of the move",
     NEXT_BODY,
     """            value = value < target ? std::max (target, value + step)
                                   : std::min (target, value - step);

            return value;""",
     "caught"),
    ("the direction test reversed, so a ramp runs away from its target",
     NEXT_BODY,
     """            value = value > target ? std::min (target, value + step)
                                   : std::max (target, value - step);

            return value;""",
     "caught"),
    ("next rising only, so a fader can be pushed up and never pulled down",
     NEXT_BODY,
     """            value = value < target ? std::min (target, value + step)
                                   : value;

            return value;""",
     "caught"),
    ("the direction test made inclusive, which cannot change an answer because "
     "a settled ramp clamps to its target either way",
     NEXT_BODY,
     """            value = value <= target ? std::min (target, value + step)
                                    : std::max (target, value - step);

            return value;""",
     "no-op"),

    # -- valueAfter, the closed form. A drift of one step here is a gain half a
    # -- sample out of agreement with every other gain in the mixer.
    ("the closed form short by one step, which is what the comment calls the "
     "fault nothing would ever report",
     AFTER_BODY,
     """            const double travelled = step * (double) n;

            return value < target ? std::min (target, value + travelled)
                                  : std::max (target, value - travelled);""",
     "caught"),
    ("the closed form long by one step",
     AFTER_BODY,
     """            const double travelled = step * (double) (n + 2);

            return value < target ? std::min (target, value + travelled)
                                  : std::max (target, value - travelled);""",
     "caught"),
    ("the closed form's clamp removed, so a read past arrival overshoots",
     AFTER_BODY,
     """            const double travelled = step * (double) (n + 1);

            return value < target ? value + travelled
                                  : value - travelled;""",
     "caught"),
    # The one that found something. The header promised the closed form agreed
    # with the iteration to 1.9e-12 of a step and credited the test with
    # asserting it; the test asserted a millionth of a step, six orders looser,
    # so this degradation passed the whole suite while the header went on
    # promising otherwise. It fails on the ceiling the audit added.
    ("a relative error of 1e-10 on the closed form's travel, which the "
     "millionth of a step accepts and the ceiling does not",
     AFTER_BODY,
     """            const double travelled = step * (double) (n + 1) * (1.0 + 1.0e-10);

            return value < target ? std::min (target, value + travelled)
                                  : std::max (target, value - travelled);""",
     "caught"),
    ("the closed form's direction test reversed",
     AFTER_BODY,
     """            const double travelled = step * (double) (n + 1);

            return value > target ? std::min (target, value + travelled)
                                  : std::max (target, value - travelled);""",
     "caught"),

    # -- advance, which is what a caller that read through valueAfter owes the
    # -- ramp at the end of the block.
    ("advance off by one, so a block advances one sample further than it read",
     "            value = valueAfter (target, step, n - 1);",
     "            value = valueAfter (target, step, n);",
     "caught"),
    ("advance off by one the other way, so a block leaves a sample behind",
     "            value = valueAfter (target, step, n - 1);",
     "            value = valueAfter (target, step, n - 2);",
     "caught"),
    ("advance doing nothing, so a ramp read through valueAfter never moves",
     "            value = valueAfter (target, step, n - 1);",
     "            (void) target; (void) step; (void) n;",
     "caught"),

    # -- gatedGain, which is the fault the header documents at length: a bounce
    # -- came out with an amplitude sawtooth on it at the block rate.
    ("the render exemption removed, which is the 11.4 dB buzzing bounce the "
     "header describes",
     """            if (rendering)
                return 1.0;""",
     "            (void) rendering;",
     "caught"),
    ("the render exemption reasoning about the target rather than the gain, "
     "which is exactly what the engine had",
     """            if (rendering)
                return 1.0;""",
     """            if (rendering && value == 1.0)
                return 1.0;""",
     "caught"),
    ("the open gate fast path widened to or, so a gate can never close",
     """            if (value == 1.0 && target == 1.0)
                return 1.0;""",
     """            if (value == 1.0 || target == 1.0)
                return 1.0;""",
     "caught"),
    ("the open gate fast path removed, which the header calls a skip rather "
     "than a rule: valueAfter already answers one there",
     """            if (value == 1.0 && target == 1.0)
                return 1.0;""",
     "",
     "no-op"),

    # -- latch and settled.
    ("latch doing nothing, so a bounce starts with a fade on the front of the file",
     "        void latch (double target) noexcept { value = target; }",
     "        void latch (double target) noexcept { (void) target; }",
     "caught"),
    ("latch overshooting by a step",
     "        void latch (double target) noexcept { value = target; }",
     "        void latch (double target) noexcept { value = target * 1.01; }",
     "caught"),
    ("settled made approximate, which the header says exactness is load bearing for",
     "        bool settled (double target) const noexcept { return value == target; }",
     "        bool settled (double target) const noexcept { return std::abs (value - target) < 1.0e-9; }",
     "caught"),
    ("settled always true, so a moving gain is mixed as a constant",
     "        bool settled (double target) const noexcept { return value == target; }",
     "        bool settled (double target) const noexcept { (void) target; return true; }",
     "caught"),
    ("settled always false, so a steady mix is never one constant multiply",
     "        bool settled (double target) const noexcept { return value == target; }",
     "        bool settled (double target) const noexcept { (void) target; return false; }",
     "caught"),

    # -- Strip, which is here rather than in the mixer so that two faults found
    # -- by mutating the engine cannot be spelled.
    ("solo default constructed at zero, so the studio opens fading up",
     "        Ramp solo { 1.0 };",
     "        Ramp solo;",
     "caught"),
    ("the pan gains exchanged, so every image is mirrored",
     STRIP_NEXT,
     """            const double level = solo.next (t.solo, levelStep) * fader.next (t.fader, levelStep);

            return { level * right.next (t.right, panStep),
                     level * left .next (t.left,  panStep) };""",
     "caught"),
    ("the pan ramps advanced at the level rate, which is the span the short "
     "one exists to bound",
     STRIP_NEXT,
     """            const double level = solo.next (t.solo, levelStep) * fader.next (t.fader, levelStep);

            return { level * left .next (t.left,  levelStep),
                     level * right.next (t.right, levelStep) };""",
     "caught"),
    ("the strip reporting settled without its right pan gain",
     STRIP_SETTLED,
     """            return solo.settled (t.solo) && fader.settled (t.fader)
                && left.settled (t.left);""",
     "caught"),
    ("the settled pair taking the fader out, so a block that stops moving "
     "jumps to full level",
     STRIP_GAINS,
     """            const double level = solo.value;

            return { level * left.value, level * right.value };""",
     "caught"),
    ("the settled pair grouped as each channel's own product of three, which "
     "is the multiply order the header calls load bearing",
     STRIP_GAINS,
     """            return { solo.value * fader.value * left.value,
                     solo.value * fader.value * right.value };""",
     "no-op"),

    ("the settled pair with the pan folded into the level first, which is the "
     "regrouping the multiply order is actually written down against",
     STRIP_GAINS,
     """            return { solo.value * (fader.value * left.value),
                     solo.value * (fader.value * right.value) };""",
     "caught"),

    # -- stepSidebandDb, the derivation the measurement is checked against.
    ("the sideband derivation out by a factor of two, which is 6 dB",
     "        const double a  = std::abs (gainChangePerBlock) / (2.0 * pi * (double) std::max (1, k));",
     "        const double a  = std::abs (gainChangePerBlock) / (pi * (double) std::max (1, k));",
     "caught"),
    ("the harmonic number not divided out, so every sideband reads as the first",
     "        const double a  = std::abs (gainChangePerBlock) / (2.0 * pi * (double) std::max (1, k));",
     "        const double a  = std::abs (gainChangePerBlock) / (2.0 * pi);",
     "caught"),
    ("the guard on the harmonic number removed",
     "        const double a  = std::abs (gainChangePerBlock) / (2.0 * pi * (double) std::max (1, k));",
     "        const double a  = std::abs (gainChangePerBlock) / (2.0 * pi * (double) k);",
     "no-op"),
]


def run_one(index, mutation):
    name, old, new, expectation = mutation
    work = tempfile.mkdtemp(prefix="grmut%d_" % index)

    try:
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(work, HEADER)
        with open(path, encoding="utf-8") as f:
            text = f.read()

        if text.count(old) != 1:
            return (index, name, expectation, "ANCHOR",
                    "the anchor appears %d times, so the header has moved under this "
                    "harness and the mutation was not applied" % text.count(old))

        with open(path, "w", encoding="utf-8") as f:
            f.write(text.replace(old, new))

        binary = os.path.join(work, "mutant")
        build = subprocess.run(
            ["g++"] + FLAGS + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
                               "-I", source, "-o", binary, TEST],
            capture_output=True, text=True)

        if build.returncode != 0:
            return (index, name, expectation, "COMPILE",
                    "did not compile:\n" + build.stderr[-700:])

        env = dict(os.environ,
                   ASAN_OPTIONS="detect_leaks=1:abort_on_error=0",
                   UBSAN_OPTIONS="print_stacktrace=1")
        ran = subprocess.run([binary], capture_output=True, text=True, env=env, timeout=900)

        if ran.returncode != 0:
            first = next((line.strip() for line in ran.stdout.splitlines()
                          if line.strip().startswith("FAIL")), "")
            return (index, name, expectation, "CAUGHT", first[:220])

        return (index, name, expectation, "SURVIVED", "")

    except subprocess.TimeoutExpired:
        return (index, name, expectation, "TIMEOUT", "")
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(1, len(MUTATIONS) + 1))
    chosen = [(i, MUTATIONS[i - 1]) for i in wanted]

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        results = sorted(pool.map(lambda c: run_one(c[0], c[1]), chosen))

    caught = survived = noop = other = 0

    for index, name, expectation, verdict, detail in results:
        print("%2d  %-9s %s" % (index, verdict, name))
        if detail:
            print("      %s" % detail)

        if verdict in ("CAUGHT", "COMPILE"):
            caught += 1
        elif verdict == "SURVIVED" and expectation == "no-op":
            noop += 1
        elif verdict == "SURVIVED":
            survived += 1
        else:
            other += 1

    print("\n%d caught, %d survived as expected no-ops, %d SURVIVED unexpectedly"
          % (caught, noop, survived)
          + (", %d could not be run" % other if other else ""))

    return 0


if __name__ == "__main__":
    sys.exit(main())
