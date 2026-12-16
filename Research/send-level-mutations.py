#!/usr/bin/env python3
"""
Mutation testing for a send's level: Source/SendLevel.h against
Tests/SendLevelTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a constant
written down instead of read out of the law, two clamp bounds swapped, a guard
dropped, one conversion called where its neighbour was meant. The kind of thing
somebody could write believing it.

Why it matters here. A send level cannot announce that it is wrong. A reverb
that sits 6 dB further away than it was reads as a mix decision, not as a
fault: no click, nothing on a meter, no error. And two of the functions under
test decide what a saved project opens at, which is the half of this change
that could touch work somebody already has.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages elsewhere
in this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. A
harness weaker than the real test run reports gaps that are not there and hides
the ones that are.

WHAT THIS HARNESS CANNOT REACH, said here rather than left to be inferred: the
two conversion call sites in Source/MixerComponent.h, where a stored gain
becomes a slider position and a position becomes a gain again. Those need JUCE
and JUCE cannot be compiled here, so the nearest thing is the arithmetic under
them, which SendLevelTest asserts as an explicit show-and-push-back round trip.
Swapping those two calls in the mixer is a fault no test in this repository
would catch, and it is named in the pull request for the auditor.

    python3 Research/send-level-mutations.py            all of them
    python3 Research/send-level-mutations.py 3 11       just those two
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

# Both, because the fault an audit found here was two passing test programs
# contradicting each other about the same question: whether a send can exceed
# unity. Every mutation is run against both so neither can drift again, and the
# report says which one noticed.
TESTS = ["SendLevelTest.cpp", "SendTapTest.cpp"]

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    # ---- what a new send opens at ----------------------------------------
    ('a new send opens at unity',
     'picking a destination dumps a full level copy into it',
     'SendLevel.h',
     '    inline constexpr double defaultGain = 0.0;',
     '    inline constexpr double defaultGain = 1.0;'),

    # ---- the ceiling ------------------------------------------------------
    ('the ceiling is back at unity',
     'the fault this change exists to fix returns',
     'SendLevel.h',
     '        return FaderLaw::positionToGain (FaderLaw::maxPosition);',
     '        return 1.0;'),

    ('the ceiling is written down rather than read out of the law',
     'moving the law leaves the engine clamping at the old ceiling',
     'SendLevel.h',
     '        return FaderLaw::positionToGain (FaderLaw::maxPosition);',
     '        return 3.16;'),

    ('the ceiling is taken from unity on the travel',
     'the send stops at 0 dB while the readout still offers +10',
     'SendLevel.h',
     '        return FaderLaw::positionToGain (FaderLaw::maxPosition);',
     '        return FaderLaw::positionToGain (FaderLaw::unityPosition);'),

    # ---- where unity sits -------------------------------------------------
    ('unity at the old law\'s three quarters of 1.25',
     'a double click leaves the send 4 dB high',
     'SendLevel.h',
     '        return FaderLaw::gainToPosition (1.0);',
     '        return FaderLaw::legacyUnityPosition;'),

    ('unity at the middle of the travel',
     'a double click leaves the send 10 dB down',
     'SendLevel.h',
     '        return FaderLaw::gainToPosition (1.0);',
     '        return 0.5;'),

    # ---- the clamp the engine calls ---------------------------------------
    ('clamp bounds swapped',
     'every send arrives at the ceiling',
     'SendLevel.h',
     '        return std::min (std::max (gain, 0.0), maxGain());',
     '        return std::max (std::min (gain, 0.0), maxGain());'),

    ('clamp has no ceiling',
     'a file holding a figure this build cannot reach gets to the audio thread',
     'SendLevel.h',
     '        return std::min (std::max (gain, 0.0), maxGain());',
     '        return std::max (gain, 0.0);'),

    ('clamp has no floor',
     'a negative level inverts the copy going to the bus',
     'SendLevel.h',
     '        return std::min (std::max (gain, 0.0), maxGain());',
     '        return std::min (gain, maxGain());'),

    ('a level that is not a number goes loud',
     'a control that has lost its value comes back at the ceiling',
     'SendLevel.h',
     '        if (std::isnan (gain))\n            return 0.0;',
     '        if (std::isnan (gain))\n            return maxGain();'),

    ('the not a number guard is dropped',
     'a NaN level reaches the engine and the bus',
     'SendLevel.h',
     '        if (std::isnan (gain))\n            return 0.0;',
     '        if (false)\n            return 0.0;'),

    # ---- the two conversions ----------------------------------------------
    ('a position is read as a decibel figure',
     'the engine is handed a reading instead of a multiplier',
     'SendLevel.h',
     '    inline double positionToGain (double position) noexcept\n    {\n        return FaderLaw::positionToGain (position);',
     '    inline double positionToGain (double position) noexcept\n    {\n        return FaderLaw::positionToDb (position);'),

    ('a stored gain is read as a decibel figure',
     'every saved project draws its sends in the wrong place',
     'SendLevel.h',
     '    inline double gainToPosition (double gain) noexcept\n    {\n        return FaderLaw::gainToPosition (gain);',
     '    inline double gainToPosition (double gain) noexcept\n    {\n        return FaderLaw::dbToPosition (gain);'),

    # ---- the readout ------------------------------------------------------
    ('silence prints as a figure',
     'a send that is off reads as being at the bottom of its scale',
     'SendLevel.h',
     '        if (! (positionToGain (position) > 0.0))\n            return "-inf";',
     '        if (! (positionToGain (position) >= 0.0))\n            return "-inf";'),

    ('the readout prints two decimals',
     'the mixer prints a level two ways',
     'SendLevel.h',
     '        std::snprintf (buffer, sizeof (buffer), "%.1f", FaderLaw::positionToDb (position));',
     '        std::snprintf (buffer, sizeof (buffer), "%.2f", FaderLaw::positionToDb (position));'),

    ('the negative zero guard is dropped',
     'a level a hundredth under unity prints a string that does not come back',
     'SendLevel.h',
     '        if (std::string (buffer) == "-0.0")\n            return "0.0";',
     '        if (false)\n            return "0.0";'),

    ('the readout shows the position rather than the level',
     'the figure is a fraction of the travel wearing a decibel sign',
     'SendLevel.h',
     '        std::snprintf (buffer, sizeof (buffer), "%.1f", FaderLaw::positionToDb (position));',
     '        std::snprintf (buffer, sizeof (buffer), "%.1f", position);'),

    # ---- what the parser takes --------------------------------------------
    ('the parser clamps to the wrong ends',
     'every typed figure comes back as the floor or the ceiling',
     'SendLevel.h',
     '        return std::min (std::max (parsed, FaderLaw::floorDb), FaderLaw::ceilingDb);',
     '        return std::max (std::min (parsed, FaderLaw::floorDb), FaderLaw::ceilingDb);'),

    ('the parser does not clamp the top',
     'a typed 20 is carried as 20 dB into whatever reads it next',
     'SendLevel.h',
     '        return std::min (std::max (parsed, FaderLaw::floorDb), FaderLaw::ceilingDb);',
     '        return std::max (parsed, FaderLaw::floorDb);'),

    ('the parser does not clamp the bottom',
     'a typed -500 is carried as -500 dB',
     'SendLevel.h',
     '        return std::min (std::max (parsed, FaderLaw::floorDb), FaderLaw::ceilingDb);',
     '        return std::min (parsed, FaderLaw::ceilingDb);'),

    ('trailing text is accepted',
     'a typo sets a send to the figure in front of it',
     'SendLevel.h',
     '        if (! (tail.empty() || tail == "db"))\n            return std::nullopt;',
     '        if (false)\n            return std::nullopt;'),

    ('the unit is only accepted in lower case',
     'a figure typed with the unit as anybody writes it is refused',
     'SendLevel.h',
     '        for (char& c : tail)\n            if (c >= \'A\' && c <= \'Z\')\n                c = (char) (c - \'A\' + \'a\');',
     '        for (char& c : tail)\n            if (false)\n                c = (char) (c - \'A\' + \'a\');'),

    ('a comma is not a decimal point',
     'a figure typed correctly for half of Europe is refused',
     'SendLevel.h',
     "            if (c == ',')\n                c = '.';",
     "            if (false)\n                c = '.';"),

    ('the end of the text is not trimmed',
     'a figure with a space after the unit is refused',
     'SendLevel.h',
     "        while (last > 0 && (text[last - 1] == ' ' || text[last - 1] == '\\t'))\n            --last;",
     "        while (false)\n            --last;"),

    ('the space in front of the unit is not allowed',
     'the ordinary way to write a figure with its unit is refused',
     'SendLevel.h',
     "        while (unitStart < tail.size() && (tail[unitStart] == ' ' || tail[unitStart] == '\\t'))\n            ++unitStart;",
     "        while (false)\n            ++unitStart;"),

    ('hexadecimal is accepted',
     'a stray x makes strtod read a figure nobody typed',
     'SendLevel.h',
     "        if (s.find ('x') != std::string::npos || s.find ('X') != std::string::npos)\n            return std::nullopt;",
     "        if (false)\n            return std::nullopt;"),

    ('a value that is not a number is taken as one',
     'typing nan sets a send to something nothing downstream can clamp',
     'SendLevel.h',
     '        if (std::isnan (parsed))\n            return std::nullopt;',
     '        if (false)\n            return std::nullopt;'),

    ('text with no figure in it is taken as zero',
     'typing the unit on its own sets the send to unity',
     'SendLevel.h',
     '        if (endOfNumber == begin)\n            return std::nullopt;',
     '        if (false)\n            return std::nullopt;'),

    # ---- the bound the rest of the mixer holds the level to ---------------
    # In SendTap.h rather than SendLevel.h, and that is the point: this is the
    # fault that shipped in the first draft of this change and that no test in
    # the repository would have caught, because the two files' tests each
    # asserted their own half.
    ('the level bound is back at unity',
     'the top quarter of the travel is a mute, on playback and in a bounce',
     'SendTap.h',
     '        if (! (sendLevel >= 0.0 && sendLevel <= SendLevel::storedCeiling))',
     '        if (! (sendLevel >= 0.0 && sendLevel <= 1.0))'),

    ('the level bound is the ceiling as a double',
     'a send at the very top of its travel is silenced, because a float stores it just above',
     'SendTap.h',
     '        if (! (sendLevel >= 0.0 && sendLevel <= SendLevel::storedCeiling))',
     '        if (! (sendLevel >= 0.0 && sendLevel <= SendLevel::maxGain()))'),

    ('the stored ceiling drifts from the law',
     'the bound and the law disagree by a hair, which is silence at the top of the travel',
     'SendLevel.h',
     '    inline constexpr double storedCeiling = 3.1622776985168457;',
     '    inline constexpr double storedCeiling = 3.1622776601683795;'),

    ('the level bound is dropped',
     'a file holding an unreadable level reaches the bus instead of being refused',
     'SendTap.h',
     '        if (! (sendLevel >= 0.0 && sendLevel <= SendLevel::storedCeiling))\n            return 0.0;',
     '        if (! (sendLevel >= 0.0))\n            return 0.0;'),

    # ---- the typed figure reaching the travel -----------------------------
    ('a typed figure is read as a gain',
     'typing -6 sets a send to the position -6 means as a multiplier',
     'SendLevel.h',
     '        return FaderLaw::dbToPosition (*db);',
     '        return FaderLaw::gainToPosition (*db);'),
]

EXPECTED_SURVIVORS = {
}


def run_one(index):
    name, breaks, header, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # The whole of Source is copied and the mutation applied in the copy,
        # rather than putting one mutated header ahead of the real tree on the
        # include path. A quoted include resolves against the directory of the
        # file doing the including before it looks at any -I path, which is the
        # same mechanism CLAUDE.md names for includes under Source, and it has
        # already made one harness in this directory report a clean result it
        # had not measured.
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
                                     timeout=240, env=env)
            except subprocess.TimeoutExpired:
                noticed.append(test.replace("Test.cpp", "") + " did not finish")
                continue

            if ran.returncode != 0:
                lines = [l for l in ran.stdout.splitlines() if "FAIL" in l]
                detail = lines[0].strip() if lines else "exited %d" % ran.returncode
                noticed.append("%s: %s" % (test.replace("Test.cpp", ""), detail))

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
            print("%-10s %2d  %-52s  %s" % (verdict, index, name, detail))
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
