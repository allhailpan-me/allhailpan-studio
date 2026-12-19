#!/usr/bin/env python3
"""
A second mutation set for the VCA master: Source/VcaGroup.h against
Tests/VcaGroupTest.cpp.

Research/vca-mutations.py is the author's own set, and it reports 18 of 18
caught. This file exists because that number was produced by the person who
wrote the test, aimed at the mistakes they had in mind, and a mutation score
is only as good as the imagination behind the list. The audit's job is to aim
somewhere else: at the lines the first set left alone, at the two guards inside
resolveAssignment taken one at a time rather than together, at the inverse
bakeIn calls, and at the several places where the header's comments claim a
line is load bearing.

Several of these are expected to survive, and that is the point rather than a
defect. The header argues in three places that something is redundant: that
dbToPosition saturates so bakeIn needs no clamp of its own, that the loss has
to be read off the figure and not off the position, and that unity is exactly
0 dB so a VCA at unity contributes exactly nothing. Each of those claims turns
into a mutation that should be a genuine no-op, and a no-op that is confirmed
is how a comment stops being a thing taken on trust. They are marked below.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, for the reason CLAUDE.md records: four deliberate breakages
elsewhere in this project looked like they survived and every one was an out of
bounds read that the sanitized suite catches and a plain build does not.

WHAT THIS HARNESS CANNOT REACH is what the first set says it cannot reach, and
the warning is worth repeating rather than cross referencing, because this run
found the gap to be real for a second time: the call sites need JUCE and are not
compiled here, and the fault this audit found is in one of them. A full score
here says the header's arithmetic is sound and says nothing whatever about
whether the studio applies it correctly.

    python3 Research/vca-audit-mutations.py            all of them
    python3 Research/vca-audit-mutations.py 1 7        just those two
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

TESTS = ["VcaGroupTest.cpp"]

SILENCE_GUARD = '''        if (FaderLaw::positionToGain (ownPosition) <= 0.0
            || factor (vcaPosition) <= 0.0)
            return { FaderLaw::minPosition, 0.0 };'''

WANTED = '''        const double wanted = FaderLaw::positionToDb (ownPosition)
                            + FaderLaw::positionToDb (vcaPosition);'''

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    # ---- the two guards inside resolveAssignment, one at a time -------------
    ('resolveAssignment drops only the insert guard',
     'the master under a VCA, through the one path the loader uses, while '
     'canBeAssigned itself stays correct and its own assertions still pass',
     'VcaGroup.h',
     '''        if (! canBeAssigned (insert, numInserts))  return none;
        if (! isVca (vca))                         return none;''',
     '''        if (! isVca (vca))                         return none;'''),

    ('resolveAssignment drops only the VCA guard',
     'a file naming a fifth master resolving to a fifth master, which the '
     'engine then indexes an array of four with',
     'VcaGroup.h',
     '''        if (! canBeAssigned (insert, numInserts))  return none;
        if (! isVca (vca))                         return none;''',
     '''        if (! canBeAssigned (insert, numInserts))  return none;'''),

    ('canBeAssigned off by one at the top',
     'a seventeenth strip that the mixer has no insert for: the same off by '
     'one the first set tried on isVca and not on this function',
     'VcaGroup.h',
     '''        return insert > 0 && insert < numInserts;''',
     '''        return insert > 0 && insert <= numInserts;'''),

    ('isVca loses the first master',
     'VCA 1 ceasing to exist, so a strip assigned to it loads unassigned',
     'VcaGroup.h',
     '''        return vca >= 0 && vca < numVcas;''',
     '''        return vca > 0 && vca < numVcas;'''),

    ('none is zero',
     'the whole one based numbering collapsing: none and the first master '
     'become the same number, which is the number a parser failure gives',
     'VcaGroup.h',
     '''    inline constexpr int none = -1;''',
     '''    inline constexpr int none = 0;'''),

    ('a fifth master the mixer has no fader for',
     'the first set tried numVcas too small, which is self consistent; too '
     'large is the direction that indexes past the engine array',
     'VcaGroup.h',
     '''    inline constexpr int numVcas = 4;''',
     '''    inline constexpr int numVcas = 5;'''),

    # ---- the stored numbering, from both ends ------------------------------
    ('fromStored guards on the unshifted number',
     'the last master lost on the way in and nothing else wrong: stored 4 '
     'fails isVca(4) and opens unassigned, while 1, 2 and 3 round trip',
     'VcaGroup.h',
     '''        return isVca (stored - 1) ? stored - 1 : none;''',
     '''        return isVca (stored) ? stored - 1 : none;'''),

    ('the stored numbering shifted twice on the way out',
     'every assignment in every saved project moving up one master, which '
     'is the exact failure the one based numbering exists to prevent',
     'VcaGroup.h',
     '''        return isVca (vca) ? vca + 1 : 0;''',
     '''        return isVca (vca) ? vca + 2 : 0;'''),

    # ---- bakeIn: the inverse, the ends, and the figure ---------------------
    ('bakeIn uses the forward map where the inverse belongs',
     'a position that is a decibel figure: unassigning sends every strip to '
     'the top or the bottom of its travel',
     'VcaGroup.h',
     '''        return { FaderLaw::dbToPosition (wanted), lost };''',
     '''        return { FaderLaw::positionToDb (wanted), lost };'''),

    ('bakeIn keeps the strip where it was when either end is silent',
     'a strip a master had silenced coming back at its own fader position, '
     'which is the loudest form of this mistake',
     'VcaGroup.h',
     SILENCE_GUARD,
     '''        if (FaderLaw::positionToGain (ownPosition) <= 0.0
            || factor (vcaPosition) <= 0.0)
            return { ownPosition, 0.0 };'''),

    ('bakeIn silences only when both ends are silent',
     'the guard reading and instead of or, so one silent end is not silence',
     'VcaGroup.h',
     '''        if (FaderLaw::positionToGain (ownPosition) <= 0.0
            || factor (vcaPosition) <= 0.0)''',
     '''        if (FaderLaw::positionToGain (ownPosition) <= 0.0
            && factor (vcaPosition) <= 0.0)'''),

    ('bakeIn silence guard reads below zero rather than at it',
     'position 0 is exactly zero gain, so a strictly less than comparison '
     'never fires and the branch is dead',
     'VcaGroup.h',
     '''        if (FaderLaw::positionToGain (ownPosition) <= 0.0
            || factor (vcaPosition) <= 0.0)''',
     '''        if (FaderLaw::positionToGain (ownPosition) < 0.0
            || factor (vcaPosition) < 0.0)'''),

    ('bakeIn measures the loss against the floor',
     'a loss reported on every strip and none of them lost anything',
     'VcaGroup.h',
     '''        const double lost = std::max (0.0, wanted - FaderLaw::ceilingDb);''',
     '''        const double lost = std::max (0.0, wanted - FaderLaw::floorDb);'''),

    ('bakeIn takes the smaller of the loss and zero',
     'max read as min, so the loss is zero or negative and never reported',
     'VcaGroup.h',
     '''        const double lost = std::max (0.0, wanted - FaderLaw::ceilingDb);''',
     '''        const double lost = std::min (0.0, wanted - FaderLaw::ceilingDb);'''),

    ('bakeIn reads the loss off the position, which is the comment it has',
     'the header says the position cannot tell you how far past the top it '
     'was asked to go. This is that sentence disbelieved: the loss comes back '
     'as zero on every strip that lost anything',
     'VcaGroup.h',
     '''        const double lost = std::max (0.0, wanted - FaderLaw::ceilingDb);''',
     '''        const double lost = std::max (0.0,
            FaderLaw::positionToDb (FaderLaw::dbToPosition (wanted))
                - FaderLaw::ceilingDb);'''),

    # ---- composite and factor ----------------------------------------------
    ('the master contributes its travel rather than its gain',
     'a master at unity multiplying by 0.75, so assigning a strip to an '
     'untouched master pulls it down 2.5 dB',
     'VcaGroup.h',
     '''        return FaderLaw::positionToGain (ownPosition) * factor (vcaPosition);''',
     '''        return FaderLaw::positionToGain (ownPosition) * vcaPosition;'''),

    ('unity at the top of the travel',
     'the plausible misreading that a fader at full is where it does '
     'nothing: every unassigned strip then mixes 10 dB up',
     'VcaGroup.h',
     '''    inline constexpr double unityPosition = FaderLaw::unityPosition;''',
     '''    inline constexpr double unityPosition = FaderLaw::maxPosition;'''),

    # ---- the three claims the header makes that should be no-ops -----------
    ('bakeIn clamps the figure before converting it (expected no-op)',
     'nothing, if dbToPosition saturates as the header says it does. A '
     'failure here would mean the comment is wrong',
     'VcaGroup.h',
     '''        return { FaderLaw::dbToPosition (wanted), lost };''',
     '''        return { FaderLaw::dbToPosition (
                     std::min (wanted, FaderLaw::ceilingDb)), lost };'''),

    ('bakeIn takes unity out of the sum (expected no-op)',
     'nothing, if unity is exactly 0 dB as the header says. A failure here '
     'would mean a VCA at unity does not contribute exactly nothing',
     'VcaGroup.h',
     WANTED,
     '''        const double wanted = FaderLaw::positionToDb (ownPosition)
                            + FaderLaw::positionToDb (vcaPosition)
                            - FaderLaw::positionToDb (unityPosition);'''),

    ('the composite multiplied the other way round (expected no-op)',
     'nothing: multiplication commutes. Kept so that the list contains a '
     'mutation whose survival is known in advance, which is what says a '
     'survivor here is a judgement and not a hole in the harness',
     'VcaGroup.h',
     '''        return FaderLaw::positionToGain (ownPosition) * factor (vcaPosition);''',
     '''        return factor (vcaPosition) * FaderLaw::positionToGain (ownPosition);'''),

    ('factor divided by unity''s gain (expected no-op)',
     'nothing, if unity gain is exactly 1.0. The header says the exactness '
     'is what makes an assigned strip bit identical to an unassigned one',
     'VcaGroup.h',
     '''        return FaderLaw::positionToGain (vcaPosition);''',
     '''        return FaderLaw::positionToGain (vcaPosition)
             / FaderLaw::positionToGain (unityPosition);'''),
]


def run_one(index, mutation):
    name, breaks, header, find, replace = mutation

    with tempfile.TemporaryDirectory() as work:
        src = os.path.join(work, "Source")
        tests = os.path.join(work, "Tests")
        shutil.copytree(os.path.join(ROOT, "Source"), src)
        shutil.copytree(os.path.join(ROOT, "Tests"), tests)

        path = os.path.join(src, header)
        with open(path) as f:
            text = f.read()

        if text.count(find) != 1:
            return (index, name, breaks, "NOT APPLIED",
                    "the text to replace appears %d times, not once"
                    % text.count(find))

        with open(path, "w") as f:
            f.write(text.replace(find, replace))

        caught_by = []

        for test in TESTS:
            binary = os.path.join(work, test.replace(".cpp", ""))
            compile_result = subprocess.run(
                ["g++"] + FLAGS + ["-I", os.path.join(tests, "juce-stub"),
                                   "-I", src, "-o", binary,
                                   os.path.join(tests, test)],
                capture_output=True, text=True)

            if compile_result.returncode != 0:
                caught_by.append(test + " (did not compile)")
                continue

            run_result = subprocess.run(
                [binary], capture_output=True, text=True,
                env=dict(os.environ,
                         ASAN_OPTIONS="detect_leaks=1:abort_on_error=0",
                         UBSAN_OPTIONS="print_stacktrace=1"))

            if run_result.returncode != 0:
                caught_by.append(test)

        if caught_by:
            return (index, name, breaks, "caught", ", ".join(caught_by))

        return (index, name, breaks, "SURVIVED", "no test noticed")


def main():
    wanted = [int(a) for a in sys.argv[1:]]
    chosen = [(i + 1, m) for i, m in enumerate(MUTATIONS)
              if not wanted or (i + 1) in wanted]

    print("Mutating Source/VcaGroup.h against %s" % ", ".join(TESTS))
    print("Sanitizers on, exactly as Tests/run.sh has them.")
    print("=" * 78)

    results = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
        futures = [pool.submit(run_one, i, m) for i, m in chosen]
        for future in concurrent.futures.as_completed(futures):
            results.append(future.result())

    results.sort()

    survived = 0
    for index, name, breaks, verdict, detail in results:
        mark = "  " if verdict == "caught" else ">>"
        print("%s %2d. %-52s %s" % (mark, index, name[:52], verdict))
        print("        breaks: %s" % breaks)
        print("        %s" % detail)
        if verdict != "caught":
            survived += 1

    print("=" * 78)
    print("%d mutation(s), %d caught, %d survived"
          % (len(results), len(results) - survived, survived))

    # Survivors are expected in this list and are judged in HARDENING.md rather
    # than by an exit code, so this harness reports and does not fail.
    return 0


if __name__ == "__main__":
    sys.exit(main())
