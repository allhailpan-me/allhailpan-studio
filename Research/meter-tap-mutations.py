#!/usr/bin/env python3
"""
Mutation testing for the metering point: Source/MeterTap.h against
Tests/MeterTapTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a count off by
one, two table rows swapped, a comparison widened, a clause dropped, two arms of
a conditional exchanged. The kind of thing somebody could write believing it,
not a random character swap.

Why it matters here more than usual. Every one of these loads, plays and shows a
meter. There is no click, no error and nothing on a bus: the number on the strip
is simply taken from somewhere else on it, which is the exact fault the header
was written to fix. The header's own long comment records that the studio
shipped a meter reading after the fader on an armed track for releases, and that
a preamp set by it was set by a number that was present, plausible and wrong. A
mistake in the table that replaced it fails the same way, and the only thing
standing in front of it is the test.

ONE TEST, AND THAT IS WORTH SAYING. Research/send-tap-mutations.py runs every
mutation against two tests, because SoloGraphTest models what SendTap's table
does to the master and so catches some of it a second way. Nothing reads
MeterTap.h yet except its own test: the engine's side of it is three calls to
readAt and one to resolve, in a file that cannot be compiled here. So this
harness is the whole of the evidence, and a gap in MeterTapTest.cpp is a gap
with nothing behind it. TESTS below should grow the moment anything else reads
the header.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived,
and every one of them was an out of bounds read that the sanitized suite catches
and a plain -O2 build does not. A mutation harness weaker than the real test run
reports gaps that are not there and hides the ones that are.

WHICH CHECK CAUGHT WHAT, which a score of 35 out of 35 does not say. Every
check in MeterTapTest.cpp was deleted in turn and the whole set re-run, and
then each was run with every other check deleted, which is the only way to see
a check that is carrying something alone. What that found, recorded here
because the next person to read a clean score will want it:

  * The five checks at the end of the file each own their area outright:
    resolve and isOverridden (9 mutations), what an .ahp stores (3), the menu
    order and the clamp (3), and the names against what they carry (2) are
    caught by nothing else at all.
  * The eight placement checks overlap heavily and not one of them is the sole
    catcher of anything, which is the intended shape: a tap in the wrong place
    is supposed to be visible from several directions. The thinnest cover is
    the pre fader tap moved into the gap between the trim and the slots, which
    three checks see: the moment count, the names against what they carry, and
    the strip model noticing that the tap stopped hearing a plugin.
  * Two checks catch nothing against this set that anything else does not:
    every other placement of the taps, and a polarity invert. Both are kept
    deliberately and neither is a behaviour check. The first is what says the
    strip the other checks measure on can tell one reading from another at
    all, and the second is what says the first control somebody would reach
    for to probe a tap position cannot do it. CLAUDE.md on knowing a
    measurement's own limit before believing a number is the argument for
    both.

    python3 Research/meter-tap-mutations.py            all of them
    python3 Research/meter-tap-mutations.py 3 11        just those two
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

# Every test that reads any of this. See the note above on why there is one.
TESTS = ["MeterTapTest.cpp"]

STAGES_CARRIED = ('            case Point::input:    return 0;\n'
                  '            case Point::preFader: return 2;   // the input stage and the effects\n'
                  '            case Point::output:   return numStages;')

RESOLVE = ('        if (isMasterInsert)\n'
           '            return Point::output;\n'
           '\n'
           '        if (hearingLiveInput)\n'
           '            return Point::input;\n'
           '\n'
           '        return chosen;')

TO_STORED = ('            case Point::output:   return 0;\n'
             '            case Point::preFader: return 1;\n'
             '            case Point::input:    return 2;')

FROM_STORED = ('            case 1:  return Point::preFader;\n'
               '            case 2:  return Point::input;\n'
               '            default: return defaultPoint;')

DISPLAY_NAMES = ('            case Point::input:    return "input (before trim and polarity)";\n'
                 '            case Point::preFader: return "pre fader (after effects)";\n'
                 '            case Point::output:   return "output (after fader, pan and mute)";')

SHORT_NAMES = ('            case Point::input:    return "in";\n'
               '            case Point::preFader: return "pre";\n'
               '            case Point::output:   return "out";')

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- the one table everything else is derived from -------------------
    ('input carries the input stage',
     'the tap the recorders are lined up with moves behind the trim and the polarity',
     STAGES_CARRIED,
     STAGES_CARRIED.replace('case Point::input:    return 0;',
                            'case Point::input:    return 1;')),

    ('input carries less than nothing',
     'no moment reads the input position at all, so that meter never updates',
     STAGES_CARRIED,
     STAGES_CARRIED.replace('case Point::input:    return 0;',
                            'case Point::input:    return -1;')),

    ('pre fader moves into the gap',
     'the pre fader tap reads between the trim and the slots, which is the one moment this '
     'engine has no tap at, so it shows a trimmed signal and calls it post effects',
     STAGES_CARRIED,
     STAGES_CARRIED.replace('case Point::preFader: return 2;',
                            'case Point::preFader: return 1;')),

    ('pre fader is the output',
     'two positions read the same instant, so the control does nothing on one of its settings',
     STAGES_CARRIED,
     STAGES_CARRIED.replace('case Point::preFader: return 2;',
                            'case Point::preFader: return 3;')),

    ('output stops short of the gains',
     'the position every project was metered at stops carrying the fader, which is the whole '
     'reading changing under every saved project',
     STAGES_CARRIED,
     STAGES_CARRIED.replace('case Point::output:   return numStages;',
                            'case Point::output:   return numStages - 1;')),

    ('output runs off the end of the strip',
     'no moment reads the default position, so every strip in the studio meters nothing',
     STAGES_CARRIED,
     STAGES_CARRIED.replace('case Point::output:   return numStages;',
                            'case Point::output:   return numStages + 1;')),

    ('input and output swapped',
     'the strip is metered backwards: the input setting shows the fader and the output setting '
     'shows the capture',
     STAGES_CARRIED,
     ('            case Point::input:    return numStages;\n'
      '            case Point::preFader: return 2;   // the input stage and the effects\n'
      '            case Point::output:   return 0;')),

    ('input and pre fader swapped',
     'the capture tap picks up the trim and the effects and the pre fader tap picks up neither',
     STAGES_CARRIED,
     ('            case Point::input:    return 2;\n'
      '            case Point::preFader: return 0;   // the input stage and the effects\n'
      '            case Point::output:   return numStages;')),

    ('a strip of two stages',
     'the last stage falls off the strip, so the output tap is the pre fader tap',
     '    static constexpr int numStages = 3;',
     '    static constexpr int numStages = 2;'),

    ('a mixer of two positions',
     'the third position exists but no menu can reach it',
     '    static constexpr int   numPoints    = 3;',
     '    static constexpr int   numPoints    = 2;'),

    # ---- which stages a reading carries ----------------------------------
    ('carries is inclusive',
     'every reading claims one stage more than it has been through',
     '        return (int) stage < stagesCarried (point);',
     '        return (int) stage <= stagesCarried (point);'),

    ('carries compares the wrong way round',
     'a reading carries the stages it has not been through',
     '        return (int) stage < stagesCarried (point);',
     '        return stagesCarried (point) < (int) stage;'),

    # ---- the moment a reading is taken at --------------------------------
    ('readAt takes everything from here on',
     'a position is read at every moment from its own onward, so it shows the last of them and '
     'the setting does nothing',
     '        return (int) moment == stagesCarried (point);',
     '        return (int) moment >= stagesCarried (point);'),

    ('readAt takes everything up to here',
     'a position is read at every moment up to its own, so the input tap is the only one that '
     'reads where it says',
     '        return (int) moment == stagesCarried (point);',
     '        return (int) moment <= stagesCarried (point);'),

    ('readAt takes every moment but its own',
     'every position reads three of the four moments and none of them is the right one',
     '        return (int) moment == stagesCarried (point);',
     '        return (int) moment != stagesCarried (point);'),

    # ---- what is actually metered ----------------------------------------
    ('resolve drops the master clause',
     'insert 0 meters a strip it does not have: a trim and an input stage that are not there',
     RESOLVE,
     ('        if (hearingLiveInput)\n'
      '            return Point::input;\n'
      '\n'
      '        return chosen;')),

    ('resolve drops the live input clause',
     'an armed, monitored strip goes back to showing the fader, which is the fault the whole '
     'header exists to fix',
     RESOLVE,
     ('        if (isMasterInsert)\n'
      '            return Point::output;\n'
      '\n'
      '        return chosen;')),

    ('resolve is the identity',
     'neither override happens at all',
     RESOLVE,
     '        return chosen;'),

    ('resolve clauses swapped',
     'a master insert asked about a live input meters a stage it has not got',
     RESOLVE,
     ('        if (hearingLiveInput)\n'
      '            return Point::input;\n'
      '\n'
      '        if (isMasterInsert)\n'
      '            return Point::output;\n'
      '\n'
      '        return chosen;')),

    ('a live input meters the pre fader tap',
     'the override lands one stage late, so a take is metered through the trim and the effects',
     RESOLVE,
     RESOLVE.replace('            return Point::input;',
                     '            return Point::preFader;')),

    ('a live input meters the output',
     'the override does nothing at all on the default setting and makes the other two worse',
     RESOLVE,
     RESOLVE.replace('        if (hearingLiveInput)\n            return Point::input;',
                     '        if (hearingLiveInput)\n            return Point::output;')),

    ('the master clause tests every other insert',
     'the master is metered where it was chosen and every other insert is pinned to its output',
     RESOLVE,
     RESOLVE.replace('        if (isMasterInsert)', '        if (! isMasterInsert)')),

    ('isOverridden inverted',
     'the strip says the meter has moved exactly when it has not',
     '        return resolve (chosen, isMasterInsert, hearingLiveInput) != chosen;',
     '        return resolve (chosen, isMasterInsert, hearingLiveInput) == chosen;'),

    ('isOverridden asks about a different state',
     'the strip shows no override while an armed track is metering its input',
     '        return resolve (chosen, isMasterInsert, hearingLiveInput) != chosen;',
     '        return resolve (chosen, isMasterInsert, false) != chosen;'),

    # ---- what a project stores -------------------------------------------
    ('stored numbers 1 and 2 swapped',
     'every project that had chosen a position opens metered at the other one',
     TO_STORED,
     ('            case Point::output:   return 0;\n'
      '            case Point::preFader: return 2;\n'
      '            case Point::input:    return 1;')),

    ('stored numbers rotated',
     'the default stops storing as zero, so a project that says nothing and a project that says '
     'the default disagree',
     TO_STORED,
     ('            case Point::output:   return 1;\n'
      '            case Point::preFader: return 2;\n'
      '            case Point::input:    return 0;')),

    ('stored 1 and 2 read the other way',
     'the write and the read disagree, so a saved choice comes back as the other position',
     FROM_STORED,
     ('            case 1:  return Point::input;\n'
      '            case 2:  return Point::preFader;\n'
      '            default: return defaultPoint;')),

    # A number this version cannot make sense of resolving to the first
    # position on the strip rather than to the default. Written as
    # Point::input because that is what pointAt (0) answers, so the two
    # mutations the brief asked for are one mutation: pointAt is declared
    # below pointFromStored and could not be called from it anyway.
    ('an unrecognised number reads as the input tap',
     'a file from a version with a fourth position opens metering somewhere nobody asked for, '
     'which is worse than losing the choice because nothing about it looks broken',
     FROM_STORED,
     FROM_STORED.replace('            default: return defaultPoint;',
                         '            default: return Point::input;')),

    ('the default moves to the pre fader tap',
     'every project saved before the choice existed changes its reading',
     '    static constexpr Point defaultPoint = Point::output;',
     '    static constexpr Point defaultPoint = Point::preFader;'),

    ('the default moves to the input tap',
     'a fresh insert, a cleared mixer and a value initialised atomic all meter the capture',
     '    static constexpr Point defaultPoint = Point::output;',
     '    static constexpr Point defaultPoint = Point::input;'),

    # ---- the order a menu offers them in ---------------------------------
    ('pointAt without the clamp',
     'an index outside the menu falls back to the default rather than to the end of the list, '
     'and nothing stops a loop bound reading past it',
     '        const int wanted = std::clamp (indexInChainOrder, 0, numPoints - 1);',
     '        const int wanted = indexInChainOrder;'),

    ('pointAt counts itself as earlier',
     'every position is ranked one too high, so the first menu entry is unreachable and the '
     'menu offers the default twice',
     '                if (stagesCarried (pointFromStored (j)) < stagesCarried (candidate))',
     '                if (stagesCarried (pointFromStored (j)) <= stagesCarried (candidate))'),

    ('pointAt takes the first position at or past the index',
     'the menu offers the chain-last position first and repeats it',
     '            if (earlier == wanted)',
     '            if (earlier >= wanted)'),

    # ---- what the strip says ---------------------------------------------
    ('the two downstream names swapped',
     'the control reads "after fader, pan and mute" over a tap that is ahead of all three, '
     'which is worse than either mistake on its own because nothing downstream can tell',
     DISPLAY_NAMES,
     ('            case Point::input:    return "input (before trim and polarity)";\n'
      '            case Point::preFader: return "output (after fader, pan and mute)";\n'
      '            case Point::output:   return "pre fader (after effects)";')),

    ('the short names swapped',
     'the three characters on the mixer row say one tap and the menu says another',
     SHORT_NAMES,
     ('            case Point::input:    return "in";\n'
      '            case Point::preFader: return "out";\n'
      '            case Point::output:   return "pre";')),
]

# A survivor recorded here is a judgement that the mutation changes no property
# the code exists to produce. Anything not in here that survives is a gap in the
# test and the harness exits non-zero.
EXPECTED_SURVIVORS = {
}


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # THE WHOLE OF Source IS COPIED AND THE MUTATION APPLIED IN THE COPY,
        # rather than putting one mutated header on an include path ahead of the
        # real tree. Research/send-tap-mutations.py records why: a quoted
        # include resolves against the directory of the file doing the including
        # before it looks at any -I path, so a mutated header beside the real
        # tree is invisible to anything that reaches it through another header,
        # and the report comes back clean. MeterTapTest.cpp also includes
        # FaderLaw.h and PanLaw.h out of the same tree.
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, "MeterTap.h")
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times in MeterTap.h" % text.count(old))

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
            print("%-10s %2d  %-48s  %s" % (verdict, index, name, detail))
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
