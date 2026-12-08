#!/usr/bin/env python3
"""
Mutation testing for Source/AutomationCurve.h against Tests/AutomationCurveTest.cpp.

Each mutation is one deliberate, individually plausible mistake: the kind of
thing somebody could write believing it, not a random character swap. The test
is required to notice every one of them. A test that passes deliberately broken
code is not a test.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived,
and every one of them was an out of bounds read that the sanitized suite catches
and a plain -O2 build does not. Two of the mutations below are exactly that
shape: they take the guard off a lookup and leave an iterator one past the end
to be dereferenced.

    python3 Research/automation-curve-mutations.py            all of them
    python3 Research/automation-curve-mutations.py 12 13      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "AutomationCurve.h")
TEST = os.path.join(ROOT, "Tests", "AutomationCurveTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- the bend to bias mapping ----
    ("bend direction", "a positive bend eases out instead of holding back",
     "    const double a = (1.0 - std::clamp (bend, -1.0, 1.0)) * 0.5;",
     "    const double a = (1.0 + std::clamp (bend, -1.0, 1.0)) * 0.5;"),

    ("asymmetric bias clamp", "the two bend directions stop being mirror images",
     "    return std::clamp (a, kMinAutoBendBias, 1.0 - kMinAutoBendBias);",
     "    return std::clamp (a, kMinAutoBendBias, 1.0);"),

    ("no bias clamp", "the bias allowed to degenerate into a discontinuity",
     "    return std::clamp (a, kMinAutoBendBias, 1.0 - kMinAutoBendBias);",
     "    return std::clamp (a, 0.0, 1.0);"),

    ("inner clamp dropped", "a damaged file's bend of 9 reaching the bias arithmetic",
     "    const double a = (1.0 - std::clamp (bend, -1.0, 1.0)) * 0.5;",
     "    const double a = (1.0 - bend) * 0.5;"),

    ("bend limit halved", "the documented thirty-second becomes a sixty-fourth",
     "inline constexpr double kMinAutoBendBias = 1.0 / 32.0;",
     "inline constexpr double kMinAutoBendBias = 1.0 / 64.0;"),

    ("NaN bend is a hold", "a NaN bend read as full travel rather than as straight",
     """    if (std::isnan (bend))
        return 0.5;""",
     """    if (std::isnan (bend))
        return kMinAutoBendBias;"""),

    # ---- the segment shape ----
    ("NaN position falls through", "a NaN position reaching the division",
     "    if (! (t > 0.0))     // also catches a NaN, which must not fall through",
     "    if (t < 0.0)         // also catches a NaN, which must not fall through"),

    ("open the top end", "a position a hair past the end no longer pinned to one",
     """    if (t >= 1.0)
        return 1.0;""",
     """    if (t > 1.0)
        return 1.0;"""),

    ("dropped term in s", "1/a - 1 instead of 1/a - 2, a plausible misreading of Schlick",
     "    const double s = 1.0 / a - 2.0;",
     "    const double s = 1.0 / a - 1.0;"),

    ("bias not inverted", "a - 2 instead of 1/a - 2",
     "    const double s = 1.0 / a - 2.0;",
     "    const double s = a - 2.0;"),

    ("warp reads t not 1 - t", "the shape warped towards the wrong end of the segment",
     "    return t / (s * (1.0 - t) + 1.0);",
     "    return t / (s * t + 1.0);"),

    ("dropped the plus one", "the denominator with nothing holding it off zero",
     "    return t / (s * (1.0 - t) + 1.0);",
     "    return t / (s * (1.0 - t));"),

    ("multiply instead of divide", "Schlick's bias with the division the other way up",
     "    return t / (s * (1.0 - t) + 1.0);",
     "    return t * (s * (1.0 - t) + 1.0);"),

    ("bias read with the sign flipped", "the shape function given the opposite bend",
     "    const double a = autoBendBias (bend);",
     "    const double a = autoBendBias (-bend);"),

    # ---- the lookup ----
    ("no guard on the beat at all", "a NaN beat reaching upper_bound and past the end",
     """    if (std::isnan (beat))
        return points.front().value;

""",
     ""),

    ("back check loosened", "a beat exactly on the last point falling through to the search",
     "    if (beat >= points.back().beat)",
     "    if (beat >  points.back().beat)"),

    ("front checked first", "a curve with every point on one beat reading the first of them",
     """    if (beat >= points.back().beat)
        return points.back().value;
    if (beat < points.front().beat)
        return points.front().value;""",
     """    if (beat < points.front().beat)
        return points.front().value;
    if (beat >= points.back().beat)
        return points.back().value;"""),

    ("front check loosened", "a beat exactly on the first point short circuited",
     "    if (beat < points.front().beat)",
     "    if (beat <= points.front().beat)"),

    ("lower_bound", "the segment lookup taking the first of a stack rather than the last",
     "    const auto hi = std::upper_bound (points.begin(), points.end(), beat,",
     "    const auto hi = std::lower_bound (points.begin(), points.end(), beat,"),

    ("comparator the other way", "the search predicate reversed",
     "                                      [] (double b, const AutoCurvePoint& p) { return b < p.beat; });",
     "                                      [] (double b, const AutoCurvePoint& p) { return b > p.beat; });"),

    ("segment start two back", "the segment before the one the beat is in",
     "    const auto lo = hi - 1;",
     "    const auto lo = hi - 2;"),

    ("span off the wrong pair", "the position within the segment scaled by the wrong width",
     "    const double t = (beat - lo->beat) / span;",
     "    const double t = (beat - lo->beat) / hi->beat;"),

    ("bend taken from the far end", "each segment shaped by the bend of the point it arrives at",
     "    return lo->value + (hi->value - lo->value) * autoCurveShape (t, lo->bend);",
     "    return lo->value + (hi->value - lo->value) * autoCurveShape (t, hi->bend);"),

    ("the bend is never applied", "every segment a straight line whatever was drawn",
     "    return lo->value + (hi->value - lo->value) * autoCurveShape (t, lo->bend);",
     "    return lo->value + (hi->value - lo->value) * t;"),

    ("the bend applied inverted", "the bend control working the opposite way round",
     "    return lo->value + (hi->value - lo->value) * autoCurveShape (t, lo->bend);",
     "    return lo->value + (hi->value - lo->value) * autoCurveShape (t, -lo->bend);"),

    ("bend warps the value", "Schlick applied to the value rather than to the position",
     "    return lo->value + (hi->value - lo->value) * autoCurveShape (t, lo->bend);",
     "    return autoCurveShape (lo->value + (hi->value - lo->value) * t, lo->bend);"),

    ("zero span insurance", "the unreachable guard answering with the other end",
     "        return hi->value;   // unreachable with a sorted list; cheap insurance against one that is not",
     "        return lo->value;   // unreachable with a sorted list; cheap insurance against one that is not"),

    ("empty curve reads zero", "a parameter with no curve drawn pulled to the bottom",
     """    if (points.empty())
        return fallback;""",
     """    if (points.empty())
        return 0.0;"""),

    # ---- normalising ----
    ("cap before the sort", "the four thousand points kept chosen by file order, not by beat",
     """    std::stable_sort (points.begin(), points.end(),
                      [] (const AutoCurvePoint& a, const AutoCurvePoint& b) { return a.beat < b.beat; });

    if (points.size() > kMaxAutoCurvePoints)
        points.resize (kMaxAutoCurvePoints);""",
     """    if (points.size() > kMaxAutoCurvePoints)
        points.resize (kMaxAutoCurvePoints);

    std::stable_sort (points.begin(), points.end(),
                      [] (const AutoCurvePoint& a, const AutoCurvePoint& b) { return a.beat < b.beat; });"""),

    ("no cap at all", "a damaged file handing the audio thread any length it likes",
     """    if (points.size() > kMaxAutoCurvePoints)
        points.resize (kMaxAutoCurvePoints);""",
     ""),

    ("an unstable sort", "two points on one beat reordered by the standard library",
     "    std::stable_sort (points.begin(), points.end(),",
     "    std::sort (points.begin(), points.end(),"),

    ("comparator not strict", "a comparator that is not a strict weak ordering",
     "                      [] (const AutoCurvePoint& a, const AutoCurvePoint& b) { return a.beat < b.beat; });",
     "                      [] (const AutoCurvePoint& a, const AutoCurvePoint& b) { return a.beat <= b.beat; });"),

    ("value clamp dropped", "an out of range value from an older file left in place",
     "        p.value = std::clamp (p.value, 0.0, 1.0);",
     "        p.value = p.value;"),

    ("bend clamp dropped", "an out of range bend left for the bias arithmetic to deal with",
     "        p.bend  = std::clamp (p.bend, -1.0, 1.0);",
     "        p.bend  = p.bend;"),

    ("beat finiteness not checked", "a NaN beat kept, and sorted with",
     """                                      return ! (std::isfinite (p.beat) && std::isfinite (p.value)
                                                && std::isfinite (p.bend));""",
     """                                      return ! (std::isfinite (p.value)
                                                && std::isfinite (p.bend));"""),

    ("value finiteness not checked", "a NaN value kept and written to a parameter",
     """                                      return ! (std::isfinite (p.beat) && std::isfinite (p.value)
                                                && std::isfinite (p.bend));""",
     """                                      return ! (std::isfinite (p.beat)
                                                && std::isfinite (p.bend));"""),

    ("last beat from the front", "the interface sizing a curve by its first point",
     "    return points.empty() ? 0.0 : points.back().beat;",
     "    return points.empty() ? 0.0 : points.front().beat;"),

    # ---- what a reading means for each target ----
    ("no clamp on the reading", "an out of range reading mapped straight onto a control",
     "    const double v = std::clamp (std::isfinite (curveValue) ? curveValue : 0.0, 0.0, 1.0);",
     "    const double v = std::isfinite (curveValue) ? curveValue : 0.0;"),

    ("NaN reading becomes the top", "a NaN reading pushed to the top of the travel",
     "    const double v = std::clamp (std::isfinite (curveValue) ? curveValue : 0.0, 0.0, 1.0);",
     "    const double v = std::clamp (std::isfinite (curveValue) ? curveValue : 1.0, 0.0, 1.0);"),

    ("pan half travel", "a pan curve reaching half way to each side",
     "        case AutoTargetKind::insertPan:    return (float) (v * 2.0 - 1.0);",
     "        case AutoTargetKind::insertPan:    return (float) (v - 0.5);"),

    ("pan centre offset", "the middle of a pan curve off centre",
     "        case AutoTargetKind::insertPan:    return (float) (v * 2.0 - 1.0);",
     "        case AutoTargetKind::insertPan:    return (float) (v * 2.0 - 0.9);"),

    ("pan sides swapped", "a pan curve drawn right playing left",
     "        case AutoTargetKind::insertPan:    return (float) (v * 2.0 - 1.0);",
     "        case AutoTargetKind::insertPan:    return (float) (1.0 - v * 2.0);"),

    ("the old fader travel returns", "a fader curve reaching 1.25 again",
     "        case AutoTargetKind::insertVolume: return (float) v;",
     "        case AutoTargetKind::insertVolume: return (float) (v * 1.25);"),

    ("pan inverse off centre", "a new pan curve starting a hair off where the control sits",
     "        case AutoTargetKind::insertPan:    return std::clamp ((controlValue + 1.0) * 0.5, 0.0, 1.0);",
     "        case AutoTargetKind::insertPan:    return std::clamp ((controlValue + 0.9) * 0.5, 0.0, 1.0);"),

    ("inverse not clamped", "a damaged control value starting a curve out of range",
     "        case AutoTargetKind::insertVolume: return std::clamp (controlValue, 0.0, 1.0);",
     "        case AutoTargetKind::insertVolume: return controlValue;"),

    ("NaN control value becomes a half", "a curve started from an unreadable control sitting mid travel",
     """    if (! std::isfinite (controlValue))
        return 0.0;""",
     """    if (! std::isfinite (controlValue))
        return 0.5;"""),

    # ---- the two faults this audit found, as mutations, so they cannot return.
    # Both are one guard answering two different questions: a NaN, which has no
    # right answer, and an infinity, which has one that the code already gives
    # for every finite number approaching it.
    ("the beat guard back to finiteness", "a beat infinitely late reading the FIRST point",
     "    if (std::isnan (beat))",
     "    if (! std::isfinite (beat))"),

    ("the bend guard back to finiteness", "a bend of infinity reading as a straight line",
     "    if (std::isnan (bend))",
     "    if (! std::isfinite (bend))"),
]

# Mutations that are expected to survive, with the reason. A survivor that is
# not in here is a gap in the test until somebody says otherwise in writing.
EXPECTED_SURVIVORS = {
    "inner clamp dropped":
        "a genuine no-op. The outer clamp to [1/32, 31/32] already absorbs "
        "every bend outside [-1, 1]: a bend of 9 gives a bias of -4 and a bend "
        "of -9 gives 5, which clamp to the same two ends that bends of 1 and "
        "-1 reach. The inner clamp is there to say so, not to do anything.",
    "zero span insurance":
        "a genuine no-op. upper_bound returns the first point whose beat is "
        "strictly greater than this one, and the beat has already been shown "
        "to be at or after the point before it, so hi->beat > lo->beat always "
        "and the guard is unreachable with the sorted list every caller passes.",
    "open the top end":
        "a genuine no-op, measured. At a position of exactly one the "
        "denominator is s * 0 + 1, so the division returns one exactly for 0 "
        "of 4001 bends sampled across the whole range, and a position past one "
        "still takes the short circuit. The `>=` is kept because it reads as "
        "the statement of exactness that it is, not because it does anything.",
    "front checked first":
        "a genuine no-op, measured. For any list normalisation produces the "
        "front beat is at or before the back beat, so the two short circuits "
        "are disjoint and their order cannot be observed: 0 disagreements over "
        "1019580 readings of 60000 random sorted curves, sampled at every "
        "point's own beat, a hair either side of it, every segment midpoint "
        "and outside both ends. The comment that claimed this order was what "
        "made a stack of points on one beat read as the last of them has been "
        "corrected: the `>=` in the back test and upper_bound do that, and "
        "mutations 15 and 18 hold both of them.",
}

# An expected survivor that was NOT one. Recorded because the reasoning was
# wrong in an instructive way and the harness caught it rather than a person.
#
#   "front check loosened", beat < front.beat becoming beat <= front.beat.
#
# Argued as a no-op on the grounds that at the first point's own beat the
# segment arithmetic gives t = 0 and the shape function is exact there, so the
# short circuit and the computation agree. True for a curve whose first beat
# carries one point, and the test caught it anyway, on random curve 4: where
# several points share the FIRST beat, the right answer is the last of that
# stack and the short circuit returns the first of it. A no-op argued from the
# ordinary case is not a no-op.


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        include = os.path.join(work, "include")
        os.makedirs(include)

        source = open(HEADER).read()

        if source.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times" % source.count(old))

        open(os.path.join(include, "AutomationCurve.h"), "w").write(source.replace(old, new, 1))

        # The mutated header first, the real Source second, so everything else
        # the test includes is the real thing.
        binary = os.path.join(work, "mutant")
        compile_result = subprocess.run(
            [os.environ.get("CXX", "g++")] + FLAGS
            + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
               "-I", include, "-I", os.path.join(ROOT, "Source"),
               "-o", binary, TEST],
            capture_output=True, text=True)

        if compile_result.returncode != 0:
            # A mutation that will not compile is caught, in the sense that it
            # could never ship, but it is recorded separately because the test
            # is not what noticed.
            last = compile_result.stderr.strip().splitlines()[-1:] or [""]
            return (index, name, breaks, "NO BUILD", last[0])

        env = dict(os.environ)
        env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1"

        try:
            run_result = subprocess.run([binary], capture_output=True, text=True,
                                        timeout=900, env=env)
        except subprocess.TimeoutExpired:
            return (index, name, breaks, "CAUGHT", "the test did not finish")

        if run_result.returncode != 0:
            first = [line for line in run_result.stdout.splitlines() if "FAIL" in line]
            if first:
                detail = first[0].strip()
            elif "runtime error" in run_result.stderr or "ERROR: AddressSanitizer" in run_result.stderr:
                # The sanitizers, not an assertion. Worth saying which, because
                # a memory fault and a wrong number are different findings.
                sanitiser = [line for line in run_result.stderr.splitlines()
                             if "runtime error" in line or "ERROR: AddressSanitizer" in line]
                detail = "sanitizer: " + sanitiser[0].strip()[:110]
            else:
                detail = "exited %d" % run_result.returncode
            return (index, name, breaks, "CAUGHT", detail)

        return (index, name, breaks, "SURVIVED", "")


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    if shutil.which(os.environ.get("CXX", "g++")) is None:
        print("no compiler")
        return 1

    results = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for result in pool.map(run_one, wanted):
            results.append(result)
            index, name, breaks, verdict, detail = result
            print("%-10s %2d  %-34s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the test, %d would not compile, %d survived, %d anchors stale"
          % (len(results), caught, nobuild, len(survived), len(anchor)))

    unexpected = [r for r in survived if r[1] not in EXPECTED_SURVIVORS]

    for r in survived:
        if r[1] in EXPECTED_SURVIVORS:
            print("  expected survivor  %2d  %s" % (r[0], r[1]))
            print("                         because %s" % EXPECTED_SURVIVORS[r[1]])
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (r[0], r[1], r[2]))

    # The other direction: an expected survivor that is now caught means the
    # reason written above it has stopped being true, or the test has grown to
    # cover it, and either way this file is out of date.
    caught_names = {r[1] for r in results if r[3] == "CAUGHT"}
    now_caught = sorted(name for name in EXPECTED_SURVIVORS if name in caught_names)

    for name in now_caught:
        print("  NO LONGER A SURVIVOR  %s: the reason recorded for it is stale" % name)

    return 1 if (unexpected or anchor or now_caught) else 0


if __name__ == "__main__":
    sys.exit(main())
