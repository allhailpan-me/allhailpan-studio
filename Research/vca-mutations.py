#!/usr/bin/env python3
"""
Mutation testing for the VCA master: Source/VcaGroup.h against
Tests/VcaGroupTest.cpp.

Each mutation is one deliberate, individually plausible mistake: an arithmetic
in travel rather than in decibels, a unity point written down rather than read
out of the law, a bound off by one, a safe fallback that clamps instead of
dropping, a guard removed. The kind of thing somebody could write believing it.

Why it matters here. A VCA cannot announce that it is wrong. A balance that has
drifted half a decibel inside a group reads as a mix decision and not as a
fault: no click, nothing on a meter, no error. And two of these functions decide
what a saved project opens at, which is the half of this change that could reach
work somebody already has.

THE LOAD BEARING MUTATION IS NUMBER 1, the one that does the arithmetic in
fader travel instead of in decibels. It is the version somebody would most
likely write: everything moves together, every printed number looks plausible,
and the relationships a person set up drift a little every time the VCA is
touched. The test's claim is that it catches it. That claim is what this
harness exists to check.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages elsewhere in
this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. A
harness weaker than the real test run reports gaps that are not there and hides
the ones that are.

WHAT THIS HARNESS CANNOT REACH, said here rather than left to be inferred:

  * The call sites, which need JUCE and so cannot be compiled here. That is not
    a small gap and an audit proved it: `Vca::bakeIn` was fully tested and
    reached by nothing at all, so unassigning a strip jumped its level by
    whatever the master was contributing while this file reported every
    mutation of it caught. A mutation harness over a header says nothing about
    whether the header is wired to anything. The wiring is named for the
    auditor in the pull request instead.
  * `AudioEngine::insertTargets`, where the composite is actually applied, and
    the four setters. Same reason.

    python3 Research/vca-mutations.py            all of them
    python3 Research/vca-mutations.py 1 7        just those two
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

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    ('the arithmetic in travel, not decibels',
     'the fault somebody would most likely write: everything moves together '
     'and every relationship drifts',
     'VcaGroup.h',
     '''        return FaderLaw::positionToGain (ownPosition) * factor (vcaPosition);''',
     '''        return FaderLaw::positionToGain (
            std::clamp (ownPosition + (vcaPosition - unityPosition),
                        FaderLaw::minPosition, FaderLaw::maxPosition));'''),

    ('decibels added instead of gains multiplied',
     'the bottom of a travel stops being silence and becomes -180 dB',
     'VcaGroup.h',
     '''        return FaderLaw::positionToGain (ownPosition) * factor (vcaPosition);''',
     '''        return FaderLaw::positionToGain (
            FaderLaw::dbToPosition (FaderLaw::positionToDb (ownPosition)
                                    + FaderLaw::positionToDb (vcaPosition)));'''),

    ('a VCA that does nothing at all',
     'the whole feature, silently: every strip keeps its own gain',
     'VcaGroup.h',
     '''        return FaderLaw::positionToGain (ownPosition) * factor (vcaPosition);''',
     '''        return FaderLaw::positionToGain (ownPosition);'''),

    ('unity written down rather than read out of the law',
     'assigning a strip to a fresh master moves the mix by a fraction of a dB',
     'VcaGroup.h',
     '''    inline constexpr double unityPosition = FaderLaw::unityPosition;''',
     '''    inline constexpr double unityPosition = 0.7500001;'''),

    ('unity off by one unit in the last place',
     'the same thing, as small as it can be made',
     'VcaGroup.h',
     '''    inline constexpr double unityPosition = FaderLaw::unityPosition;''',
     '''    inline constexpr double unityPosition = 0.75000000000000011;'''),

    ('insert 0 allowed under a master',
     'a VCA on the master, which moves the level of the whole mix',
     'VcaGroup.h',
     '''        return insert > 0 && insert < numInserts;''',
     '''        return insert >= 0 && insert < numInserts;'''),

    ('isVca off by one at the top',
     'a fifth master nothing has a fader for',
     'VcaGroup.h',
     '''        return vca >= 0 && vca < numVcas;''',
     '''        return vca >= 0 && vca <= numVcas;'''),

    ('a bad assignment clamped instead of dropped',
     'a strip under the wrong master, which is a mix that is wrong rather '
     'than a mix that is less than it was',
     'VcaGroup.h',
     '''        if (! isVca (vca))                         return none;

        return vca;''',
     '''        return std::clamp (vca, 0, numVcas - 1);'''),

    ('zero read as the first master rather than as none',
     'the PanOne fault again: a file carrying text that is not a number '
     'opens with that strip under VCA 1',
     'VcaGroup.h',
     '''        return isVca (stored - 1) ? stored - 1 : none;''',
     '''        return isVca (stored) ? stored : none;'''),

    ('the stored numbering not shifted on the way out',
     'the same fault from the saving side, so none and the first master '
     'are both written as the number a parser failure produces',
     'VcaGroup.h',
     '''        return isVca (vca) ? vca + 1 : 0;''',
     '''        return isVca (vca) ? vca : 0;'''),

    ('the bake in loses the ceiling silently',
     'a strip that comes back quieter than it was with nothing to say so',
     'VcaGroup.h',
     '''        const double lost = std::max (0.0, wanted - FaderLaw::ceilingDb);''',
     '''        const double lost = 0.0;'''),

    ('the bake in halves what the ceiling cost',
     'the figure shown is plausible and wrong',
     'VcaGroup.h',
     '''        const double lost = std::max (0.0, wanted - FaderLaw::ceilingDb);''',
     '''        const double lost = std::max (0.0, (wanted - FaderLaw::ceilingDb) * 0.5);'''),

    ('the bake in subtracts the master instead of adding it',
     'unassigning moves the strip the wrong way by twice the master',
     'VcaGroup.h',
     '''        const double wanted = FaderLaw::positionToDb (ownPosition)
                            + FaderLaw::positionToDb (vcaPosition);''',
     '''        const double wanted = FaderLaw::positionToDb (ownPosition)
                            - FaderLaw::positionToDb (vcaPosition);'''),

    ('the bake in forgets that silence is silence',
     'a strip a master had silenced comes back audible, and one at the '
     'bottom of its own travel comes back at -90 dB rather than off',
     'VcaGroup.h',
     '''        if (FaderLaw::positionToGain (ownPosition) <= 0.0
            || factor (vcaPosition) <= 0.0)
            return { FaderLaw::minPosition, 0.0 };''',
     ''''''),

    ('the bake in forgets only the master end of silence',
     'the half of the same guard that a hand written test is least likely '
     'to reach',
     'VcaGroup.h',
     '''        if (FaderLaw::positionToGain (ownPosition) <= 0.0
            || factor (vcaPosition) <= 0.0)''',
     '''        if (FaderLaw::positionToGain (ownPosition) <= 0.0)'''),

    ('the composite clamped to the fader ceiling',
     'a VCA turned into a remote control for the fader rather than a second '
     'gain stage, so a group cannot be pushed above +10 dB at all',
     'VcaGroup.h',
     '''        return FaderLaw::positionToGain (ownPosition) * factor (vcaPosition);''',
     '''        return std::min (FaderLaw::positionToGain (ownPosition) * factor (vcaPosition),
                         FaderLaw::positionToGain (FaderLaw::maxPosition));'''),

    ('a NaN position made loud rather than quiet',
     'a control that has lost its value coming back louder than the one '
     'next to it',
     'VcaGroup.h',
     '''        return FaderLaw::positionToGain (vcaPosition);''',
     '''        return std::isnan (vcaPosition) ? 1.0 : FaderLaw::positionToGain (vcaPosition);'''),

    ('numVcas disagreeing with itself',
     'a master the table has and the rules do not',
     'VcaGroup.h',
     '''    inline constexpr int numVcas = 4;''',
     '''    inline constexpr int numVcas = 3;'''),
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
        print("%s %2d. %-46s %s" % (mark, index, name[:46], verdict))
        print("        breaks: %s" % breaks)
        print("        %s" % detail)
        if verdict != "caught":
            survived += 1

    print("=" * 78)
    print("%d mutation(s), %d caught, %d survived"
          % (len(results), len(results) - survived, survived))

    return 1 if survived else 0


if __name__ == "__main__":
    sys.exit(main())
