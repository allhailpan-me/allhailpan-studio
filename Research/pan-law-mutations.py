#!/usr/bin/env python3
"""
Mutation testing for the pan law: Source/PanLaw.h against Tests/PanLawTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a law wired to
the neighbouring curve, a compensated law left off the list of compensated laws,
a sine where a cosine was meant, a guard that runs after the thing it guards, a
default changed by one word. The kind of thing somebody could write believing it.

Why it matters here. The pan law cannot announce that it is wrong. It does not
error, does not crackle, and looks entirely normal on a meter: the only symptom
is that a mix balanced in this studio is not balanced anywhere else, and that a
mono guitar loses level every time it is moved off centre. Two of the functions
under test also decide what an insert with no stored law comes back on, so being
wrong reaches work somebody already has.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages elsewhere in
this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. A
harness weaker than the real test run reports gaps that are not there and hides
the ones that are.

WHAT THIS HARNESS CANNOT REACH, said here rather than left to be inferred: the
engine's two call sites, AudioEngine.cpp:882 inside `insertTargets` and the
latch of the law for a whole block at 2752 and a whole render at 5092. Those
need JUCE and JUCE cannot be compiled here. Swapping `pan.left` and `pan.right`
in `insertTargets`, or reading `panLaw` inside the insert loop rather than once
above it, are faults no test in this repository would catch, and they are named
in the pull request for the auditor.

    python3 Research/pan-law-mutations.py            all of them
    python3 Research/pan-law-mutations.py 6 38       just those two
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

TESTS = ["PanLawTest.cpp"]

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    # ---- which curve a law is ------------------------------------------
    ('-3 dB wired to the compromise curve',
     'both -3 dB laws become -4.5 dB laws',
     'PanLaw.h',
     '            case Law::minus3Compensated:        return Curve::constantPower;',
     '            case Law::minus3Compensated:        return Curve::compromise;'),

    ('-4.5 dB wired to constant power',
     'both -4.5 dB laws become -3 dB laws',
     'PanLaw.h',
     '            case Law::minus4point5Compensated:  return Curve::compromise;',
     '            case Law::minus4point5Compensated:  return Curve::constantPower;'),

    ('-6 dB wired to the compromise curve',
     'both -6 dB laws stop holding total amplitude',
     'PanLaw.h',
     '            case Law::minus6Compensated:        return Curve::linear;',
     '            case Law::minus6Compensated:        return Curve::compromise;'),

    ('the 0 dB law wired to constant power',
     'balance mode is unaffected but the 0 dB pan law stops being the balance curve',
     'PanLaw.h',
     '            case Law::zero:                     return Curve::flat;',
     '            case Law::zero:                     return Curve::constantPower;'),

    ('only the compensated -3 dB law wired to the wrong curve',
     'the default law alone takes the compromise curve',
     'PanLaw.h',
     '            case Law::minus3:\n'
     '            case Law::minus3Compensated:        return Curve::constantPower;',
     '            case Law::minus3:                   return Curve::constantPower;\n'
     '            case Law::minus3Compensated:        return Curve::compromise;'),

    # ---- which laws are compensated -------------------------------------
    ('-4.5 dB compensated is not on the compensated list',
     'choosing it gives the plain -4.5 dB law, 4.5 dB down at centre',
     'PanLaw.h',
     '        return law == Law::minus3Compensated\n'
     '            || law == Law::minus4point5Compensated\n'
     '            || law == Law::minus6Compensated;',
     '        return law == Law::minus3Compensated\n'
     '            || law == Law::minus6Compensated;'),

    ('-6 dB compensated is not on the compensated list',
     'choosing it gives the plain -6 dB law, 6 dB down at centre',
     'PanLaw.h',
     '            || law == Law::minus4point5Compensated\n'
     '            || law == Law::minus6Compensated;',
     '            || law == Law::minus4point5Compensated;'),

    ('-3 dB compensated is not on the compensated list',
     'the default law is 3 dB down at centre, so switching an insert to pan clicks',
     'PanLaw.h',
     '        return law == Law::minus3Compensated\n'
     '            || law == Law::minus4point5Compensated',
     '        return law == Law::minus4point5Compensated\n'
     '            || law == Law::minus4point5Compensated',),

    ('the plain -3 dB law is treated as compensated',
     'an uncompensated law reports unity at centre, so its name lies',
     'PanLaw.h',
     '        return law == Law::minus3Compensated',
     '        return law == Law::minus3 || law == Law::minus3Compensated'),

    ('the 0 dB law is treated as compensated',
     'nothing: the flat curve is already unity at centre',
     'PanLaw.h',
     '        return law == Law::minus3Compensated\n            ||',
     '        return law == Law::zero\n            || law == Law::minus3Compensated\n            ||'),

    # ---- the curves themselves -------------------------------------------
    ('the flat curve loses its factor of two',
     'balance mode stops being what every saved project was mixed through',
     'PanLaw.h',
     'case Curve::flat:          return std::min (1.0, 2.0 * t);',
     'case Curve::flat:          return std::min (1.0, t);'),

    ('the flat curve clamps with max instead of min',
     'a centred signal comes back at twice its level',
     'PanLaw.h',
     'case Curve::flat:          return std::min (1.0, 2.0 * t);',
     'case Curve::flat:          return std::max (1.0, 2.0 * t);'),

    ('constant power reads a cosine',
     'the panner runs backwards',
     'PanLaw.h',
     'case Curve::constantPower: return std::sin (t * halfPi);',
     'case Curve::constantPower: return std::cos (t * halfPi);'),

    ('the compromise takes the root of each term instead of the product',
     'a plausible rearrangement that is 2.9 dB out at half pan',
     'PanLaw.h',
     'case Curve::compromise:    return std::sqrt (t * std::sin (t * halfPi));',
     'case Curve::compromise:    return std::sqrt (t) * std::sin (t * halfPi);'),

    ('the compromise drops the position from its sine',
     'the linear law with a constant on it',
     'PanLaw.h',
     'case Curve::compromise:    return std::sqrt (t * std::sin (t * halfPi));',
     'case Curve::compromise:    return std::sqrt (t * std::sin (halfPi));'),

    ('the compromise has no square root',
     'the product of the two laws rather than the root of it',
     'PanLaw.h',
     'case Curve::compromise:    return std::sqrt (t * std::sin (t * halfPi));',
     'case Curve::compromise:    return t * std::sin (t * halfPi);'),

    ('the linear curve runs the wrong way',
     'the panner runs backwards under the -6 dB laws',
     'PanLaw.h',
     'case Curve::linear:        return t;',
     'case Curve::linear:        return 1.0 - t;'),

    ('a quarter turn is written as a half turn',
     'the sine folds back, so the panner doubles back on itself',
     'PanLaw.h',
     'constexpr double halfPi = 1.57079632679489661923;',
     'constexpr double halfPi = 3.14159265358979323846;'),

    ('a quarter turn rounded to five figures',
     'the hard-over gain is a shade under unity',
     'PanLaw.h',
     'constexpr double halfPi = 1.57079632679489661923;',
     'constexpr double halfPi = 1.5708;'),

    # ---- the centre gain the compensation divides by ----------------------
    ('the centre gain is read at the extreme',
     'compensation divides by one, so a compensated law is not compensated',
     'PanLaw.h',
     'return sideGain (curve, 0.5);',
     'return sideGain (curve, 1.0);'),

    ('the centre gain is written down rather than read off',
     'right for the linear law and wrong for the other three',
     'PanLaw.h',
     'return sideGain (curve, 0.5);',
     'return 0.5;'),

    # ---- the position ------------------------------------------------------
    ('the NaN guard runs after the clamp',
     'nothing: clamping a NaN gives a NaN, so the guard still catches it',
     'PanLaw.h',
     '        if (std::isnan (position))\n'
     '            position = 0.0;\n'
     '\n'
     '        position = std::clamp (position, -1.0, 1.0);',
     '        position = std::clamp (position, -1.0, 1.0);\n'
     '\n'
     '        if (std::isnan (position))\n'
     '            position = 0.0;'),

    ('the NaN guard is gone',
     'a NaN position silences every insert downstream and says nothing',
     'PanLaw.h',
     '        if (std::isnan (position))\n            position = 0.0;\n\n',
     ''),

    ('the clamp has no negative half',
     'everything left of centre collapses onto centre',
     'PanLaw.h',
     'position = std::clamp (position, -1.0, 1.0);',
     'position = std::clamp (position, 0.0, 1.0);'),

    ('both sides read the same end of the position',
     'the two sides move together instead of apart',
     'PanLaw.h',
     'const double towardsLeft  = (1.0 - position) * 0.5;',
     'const double towardsLeft  = (1.0 + position) * 0.5;'),

    ('one side is derived from the other',
     'the exact mirror the header says it has, written the way it warns against',
     'PanLaw.h',
     '        const double towardsLeft  = (1.0 - position) * 0.5;\n'
     '        const double towardsRight = (1.0 + position) * 0.5;',
     '        const double towardsRight = (1.0 + position) * 0.5;\n'
     '        const double towardsLeft  = 1.0 - towardsRight;'),

    ('the mode test in front of the compensation is gone',
     'nothing: balance mode already forces the flat curve, which is unity at centre',
     'PanLaw.h',
     'const double scale = mode == Mode::pan && isCompensated (law) ? centreGain (curve) : 1.0;',
     'const double scale = isCompensated (law) ? centreGain (curve) : 1.0;'),

    ('the compensation is applied to the uncompensated laws',
     'every law reports the opposite of what its name says',
     'PanLaw.h',
     'const double scale = mode == Mode::pan && isCompensated (law) ? centreGain (curve) : 1.0;',
     'const double scale = mode == Mode::pan && ! isCompensated (law) ? centreGain (curve) : 1.0;'),

    ('the compensation multiplies instead of dividing',
     'a compensated law is twice as far from unity as the law it compensates',
     'PanLaw.h',
     '        return { sideGain (curve, towardsLeft)  / scale,\n'
     '                 sideGain (curve, towardsRight) / scale };',
     '        return { sideGain (curve, towardsLeft)  * scale,\n'
     '                 sideGain (curve, towardsRight) * scale };'),

    ('the two gains come back the wrong way round',
     'the whole mixer is mirrored, in playback and in the bounce alike',
     'PanLaw.h',
     '        return { sideGain (curve, towardsLeft)  / scale,\n'
     '                 sideGain (curve, towardsRight) / scale };',
     '        return { sideGain (curve, towardsRight) / scale,\n'
     '                 sideGain (curve, towardsLeft)  / scale };'),

    # ---- the reported figure ----------------------------------------------
    ('the centre figure is reported as a power ratio',
     'every law reads half the decibels it has',
     'PanLaw.h',
     'return 20.0 * std::log10 (g.left);',
     'return 10.0 * std::log10 (g.left);'),

    ('the centre figure is read off the right side',
     'nothing: the two sides are equal at centre',
     'PanLaw.h',
     'return 20.0 * std::log10 (g.left);',
     'return 20.0 * std::log10 (g.right);'),

    # ---- what goes in the project file -------------------------------------
    ('two laws swap their stored numbers',
     'a saved project comes back on the law next to the one it was mixed on',
     'PanLaw.h',
     '            case Law::minus4point5:             return 3;\n'
     '            case Law::minus4point5Compensated:  return 4;',
     '            case Law::minus4point5:             return 4;\n'
     '            case Law::minus4point5Compensated:  return 3;'),

    ('the stored range check is off by one',
     'a stored law of 7 reaches lawAt, which has no case for it',
     'PanLaw.h',
     'if (stored < 0 || stored >= numLaws)',
     'if (stored < 0 || stored > numLaws)'),

    ('an unknown stored mode reads as pan',
     'a file from a later version puts every insert on the pan law',
     'PanLaw.h',
     'return stored == 1 ? Mode::pan : Mode::balance;',
     'return stored != 1 ? Mode::pan : Mode::balance;'),

    ('the law count is one short',
     'the last law cannot be chosen and cannot be loaded',
     'PanLaw.h',
     'inline constexpr int numLaws = 7;',
     'inline constexpr int numLaws = 6;'),

    ('one index reaches the wrong law',
     'the default law is unreachable by index and -3 dB is reachable twice',
     'PanLaw.h',
     '            case 2:  return Law::minus3Compensated;',
     '            case 2:  return Law::minus3;'),

    # ---- the defaults ------------------------------------------------------
    ('the default law is the uncompensated -3 dB law',
     'an insert switched to pan drops 3 dB at centre, and so does a file with no stored law',
     'PanLaw.h',
     'inline constexpr Law defaultLaw = Law::minus3Compensated;',
     'inline constexpr Law defaultLaw = Law::minus3;'),

    ('the default law is the compensated -6 dB law',
     'a mono source moved off centre changes level, which is what the default exists to prevent',
     'PanLaw.h',
     'inline constexpr Law defaultLaw = Law::minus3Compensated;',
     'inline constexpr Law defaultLaw = Law::minus6Compensated;'),

    ('the default mode is pan',
     'every insert in every saved project is remixed on open',
     'PanLaw.h',
     'inline constexpr Mode defaultMode = Mode::balance;',
     'inline constexpr Mode defaultMode = Mode::pan;'),

    ('the default law is the compensated -4.5 dB law',
     'the third form of the same fault, to show the check is on the property and not on one name',
     'PanLaw.h',
     'inline constexpr Law defaultLaw = Law::minus3Compensated;',
     'inline constexpr Law defaultLaw = Law::minus4point5Compensated;'),

    # ---- the second of the two guards on a stored index ------------------
    ('lawAt falls back to the 0 dB law',
     'the inner half of the belt and braces on a stored index',
     'PanLaw.h',
     '            default: break;\n'
     '        }\n'
     '\n'
     '        return defaultLaw;',
     '            default: break;\n'
     '        }\n'
     '\n'
     '        return Law::zero;'),

    # ---- the comment that could be read two ways, made real --------------
    ('the compromise is the root of flat times constant power',
     'the reading of the Curve comment that the comment used to allow',
     'PanLaw.h',
     'case Curve::compromise:    return std::sqrt (t * std::sin (t * halfPi));',
     'case Curve::compromise:    return std::sqrt (std::min (1.0, 2.0 * t) * std::sin (t * halfPi));'),

    # ---- the names the mixer menu is built from --------------------------
    ('the two mode names are swapped',
     'the menu offers the two items under each other names',
     'PanLaw.h',
     'return mode == Mode::balance ? "Balance (stereo source)" : "Pan (mono source)";',
     'return mode == Mode::balance ? "Pan (mono source)" : "Balance (stereo source)";'),

    ('both modes have the same name',
     'the menu has two items that read the same',
     'PanLaw.h',
     'return mode == Mode::balance ? "Balance (stereo source)" : "Pan (mono source)";',
     'return "Balance (stereo source)";'),

    # ---- the seven labels the law submenu is built from ------------------
    # An auditor found all three of these surviving the strengthened test,
    # which checked only that a law's name was not empty. The menu shows the
    # label and resolves the law by index, so a mislabelled law is a reader
    # choosing one thing and getting another, 3 to 6 dB away from it.
    ('the plain -3 dB law is labelled compensated',
     'two adjacent menu items read the same and the upper one is 3.01 dB down',
     'PanLaw.h',
     '            case Law::minus3:                   return "-3 dB";',
     '            case Law::minus3:                   return "-3 dB compensated";'),

    ('the plain -6 dB law is labelled compensated',
     'the same fault at 6.02 dB',
     'PanLaw.h',
     '            case Law::minus6:                   return "-6 dB";',
     '            case Law::minus6:                   return "-6 dB compensated";'),

    ('the 0 dB law is labelled as the compensated -3 dB law',
     'the menu offers no 0 dB law and two -3 dB compensated ones',
     'PanLaw.h',
     '            case Law::zero:                     return "0 dB";',
     '            case Law::zero:                     return "-3 dB compensated";'),

    ('two laws swap their labels',
     'the -4.5 dB items read as each other',
     'PanLaw.h',
     '            case Law::minus4point5:             return "-4.5 dB";\n'
     '            case Law::minus4point5Compensated:  return "-4.5 dB compensated";',
     '            case Law::minus4point5:             return "-4.5 dB compensated";\n'
     '            case Law::minus4point5Compensated:  return "-4.5 dB";'),

    # ---- the mode centreGainDb is handed -------------------------------
    ('centreGainDb ignores the mode it is given',
     'a balance control reports the law\'s figure instead of zero',
     'PanLaw.h',
     'const auto g = gains (mode, law, 0.0);',
     'const auto g = gains (Mode::pan, law, 0.0);'),
]

# Survivors this file has measured and judged to be genuine no-ops rather than
# gaps. Each one is a change that cannot alter any output, proved by the
# reasoning beside it rather than asserted.
#
# Two were on this list on the first run and have deliberately been taken off,
# because the test was strengthened to catch them rather than because they
# turned out to change an output:
#
#   'the 0 dB law is treated as compensated' changes no gain, since the flat
#   curve is already unity at centre and the compensation divides by one. It is
#   still a false statement about which laws are compensated, and the test now
#   checks that list against one written out in the test rather than only
#   checking its effects.
#
#   'the two mode names are swapped' leaves two distinct non-empty strings, and
#   which mode each belongs to looked like a fact about the mixer's menu rather
#   than about this header. It is not: the strings carry the words "Balance" and
#   "Pan", so the association can be pinned here, and a menu offering the two
#   items under each other's names is a real fault.
EXPECTED_SURVIVORS = {
    'the NaN guard runs after the clamp':
        'std::clamp returns its input when neither comparison is true, and both '
        'comparisons against a NaN are false, so the clamp passes the NaN '
        'through to the guard unchanged.',
    'the mode test in front of the compensation is gone':
        'balance mode forces Curve::flat two lines above, and centreGain '
        '(Curve::flat) is exactly 1.0, so the scale is 1.0 either way. The '
        'header calls this belt and braces and the test pins the 1.0.',
    'the centre figure is read off the right side':
        'centreGainDb asks for the gains at position 0, where towardsLeft and '
        'towardsRight are both exactly 0.5, so the two sides are the same double.',
    'the stored range check is off by one':
        'lawFromStored is the outer of two guards on the same question. Widening '
        'it lets a stored 7 through to lawAt, whose own default branch returns '
        'the same defaultLaw the guard would have returned, so the answer is '
        'unchanged for every input. Both guards are now pinned separately, so '
        'this stays a no-op only while the inner one holds: mutation 41 removes '
        'the inner one and is caught.',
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
                                     timeout=600, env=env)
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
            print("%-10s %2d  %-58s  %s" % (verdict, index, name, detail[:90]))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the test, %d would not compile, %d survived, "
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
