#!/usr/bin/env python3
"""
Mutation testing for the noise shaped dither: Source/NoiseShape.h and the loop
it is applied through in Source/Dither.h, against Tests/NoiseShapeTest.cpp and
Tests/DitherTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a sign, an
index, a constant, a clause dropped, an integral left unnormalised. The kind of
thing somebody could write believing it, not a random character swap.

Every mutation is run against BOTH tests rather than only the one that owns the
header, because the two overlap on purpose. NoiseShapeTest judges the designer
and the filters it produces; DitherTest drives the loop through the real
quantiser and measures the spectrum that comes out. A mistake in the shaper can
therefore be caught by the arithmetic or by the measurement, and which of them
notices is worth knowing: a mutation only the spectrum sees means the structural
checks are weaker than they look, and the other way round means the measurement
is.

Why it matters more than usual here. **Nothing in this feature can announce
that it is wrong.** A shaper with the wrong sign still runs, is still monic and
has the same unweighted noise penalty to the last bit, and it pushes noise into
the band the ear hears best instead of out of it. CLAUDE.md calls that shape of
fault "a number that is present, plausible, and wrong", and notes that the true
peak meter shipped with exactly it. The whole reason the coefficients are a
table checked against its own designer is this hazard.

One correction to the version of that argument this file was written with, since
it is the kind of thing a harness is for. The claim was that a sign flip keeps
minimum phase and a zero log integral too, so that nothing structural could see
it. Measured, it does not: the flipped sets read +9.4 to +12.9 dB of log
integral where a correct one reads zero, so NoiseShapeTest's structural check
sees a sign flip as well as its gain at DC does. Which of the two notices is
exactly what this harness reports, so the mutations below are the way that
claim got checked rather than repeated.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived,
and every one of them was an out of bounds read that the sanitized suite
catches and a plain -O2 build does not. A mutation harness weaker than the real
test run reports gaps that are not there and hides the ones that are.

    python3 Research/noise-shape-mutations.py            all of them
    python3 Research/noise-shape-mutations.py 3 11       just those two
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

# Every test that reads any of this. Both are run against every mutation.
TESTS = ["NoiseShapeTest.cpp", "DitherTest.cpp"]

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [

    # ---- the sign, which is the one nothing structural catches -----------
    ('design sign not flipped',
     'the shaper boosts noise into the midrange and every structural property still holds',
     'NoiseShape.h',
     '            f.c[j] = -a[j + 1];',
     '            f.c[j] = a[j + 1];'),

    ('correction sign flipped',
     'the loop fights the filter instead of applying it',
     'NoiseShape.h',
     '                sum -= filter.c[j] * history[j];',
     '                sum += filter.c[j] * history[j];'),

    ('ntf evaluated with the other sign',
     'every measurement of every filter reads the response of a filter nobody has',
     'NoiseShape.h',
     '                re -= c[j] * std::cos (phase);',
     '                re += c[j] * std::cos (phase);'),

    ('weighted gain evaluated with the other sign',
     'the designer is judged against the wrong response, so a bad design scores well',
     'NoiseShape.h',
     '                re -= f.c[j] * std::cos (phase);',
     '                re += f.c[j] * std::cos (phase);'),

    # ---- the history: which error leaves, and when -----------------------
    ('history read one sample late',
     'the correction uses the wrong error, so the shaping is a different filter',
     'NoiseShape.h',
     '                sum -= filter.c[j] * history[j];',
     '                sum -= filter.c[j] * history[j + 1];'),

    ('history shifted the wrong way',
     'the newest error leaves the loop and the oldest is reused for ever',
     'NoiseShape.h',
     '            for (int j = filter.order - 1; j > 0; --j)\n                history[j] = history[j - 1];',
     '            for (int j = 1; j < filter.order; ++j)\n                history[j - 1] = history[j];'),

    ('history not shifted at all',
     'only the last error is ever fed back, so the filter is first order whatever the table says',
     'NoiseShape.h',
     '            for (int j = filter.order - 1; j > 0; --j)\n                history[j] = history[j - 1];',
     ''),

    ('history shift stops one short',
     'the oldest tap never updates, so the ninth coefficient multiplies a stale error',
     'NoiseShape.h',
     '            for (int j = filter.order - 1; j > 0; --j)',
     '            for (int j = filter.order - 2; j > 0; --j)'),

    # ---- the clamp that bounds the loop ----------------------------------
    ('largest error halved',
     'an ordinary dithered sample is clipped by the loop, so the shaping is nonlinear',
     'NoiseShape.h',
     '        static constexpr double largestError = 1.0 + 0.5;',
     '        static constexpr double largestError = 0.5;'),

    ('clamp removed',
     'a caller feeding back a clipped code can drive the correction to the rail',
     'NoiseShape.h',
     '''                history[0] = std::isfinite (error)
                                 ? std::clamp (error, -largestError, largestError)
                                 : 0.0;''',
     '                history[0] = error;'),

    # The guard this mutation removes was added after an audit pointed out that
    # std::clamp hands a NaN straight back, both of its comparisons being
    # false, so the one value a caller could pass that the clamp did not bound
    # was the one with no sign to bound it towards. Unreachable from the
    # quantiser, which cannot produce one; reachable from a caller, which is
    # who the clamp is for.
    ('NaN guard removed',
     'a NaN from a caller becomes sticky and every correction after it is a NaN',
     'NoiseShape.h',
     '''                history[0] = std::isfinite (error)
                                 ? std::clamp (error, -largestError, largestError)
                                 : 0.0;''',
     '                history[0] = std::clamp (error, -largestError, largestError);'),

    ('NaN read as the limit rather than as nothing',
     'a NaN gets a sign it does not have',
     'NoiseShape.h',
     '                                 : 0.0;',
     '                                 : largestError;'),

    # ---- the weighting --------------------------------------------------
    ('weighting read as amplitude not power',
     'the curve is twice as steep as the recommendation states, so the design is optimal for nothing',
     'NoiseShape.h',
     '        return std::pow (10.0, weightDb (hz) / 10.0);',
     '        return std::pow (10.0, weightDb (hz) / 20.0);'),

    ('weighting interpolated linearly in frequency',
     'the curve between the published points is not the one the recommendation says to read',
     'NoiseShape.h',
     '                const double t = (std::log (hz) - std::log (weighting[i - 1].hz))\n                               / (std::log (weighting[i].hz) - std::log (weighting[i - 1].hz));',
     '                const double t = (hz - weighting[i - 1].hz)\n                               / (weighting[i].hz - weighting[i - 1].hz);'),

    ('weighting above the table held at the bottom value',
     'the top of the band is credited as the least audible place there is by 13 dB too much',
     'NoiseShape.h',
     '        if (hz >= weighting[numWeightPoints - 1].hz)\n            return weighting[numWeightPoints - 1].db;',
     '        if (hz >= weighting[numWeightPoints - 1].hz)\n            return weighting[0].db;'),

    ('one weighting point mistyped',
     'the curve has a notch the recommendation does not, and the table is designed against it',
     'NoiseShape.h',
     '{  6300.0,  12.2 }',
     '{  6300.0,   1.2 }'),

    # ---- the integrals the design rests on -------------------------------
    ('autocorrelation on the left edge rather than the midpoint',
     'DC gets a weight no other point has, which is the rail the rule exists to avoid',
     'NoiseShape.h',
     '            const double w  = pi * ((double) i + 0.5) / (double) points;\n            const double hz = w * sampleRate / (2.0 * pi);\n            const double p  = weightPower (hz);\n\n            for (int k = 0; k <= lags; ++k)\n                r[k] += p * std::cos (w * (double) k);',
     '            const double w  = pi * ((double) i) / (double) points;\n            const double hz = w * sampleRate / (2.0 * pi);\n            const double p  = weightPower (hz);\n\n            for (int k = 0; k <= lags; ++k)\n                r[k] += p * std::cos (w * (double) k);'),

    ('autocorrelation left unnormalised',
     'every lag is four thousand times too large, which the recursion scales out of the answer',
     'NoiseShape.h',
     '        for (int k = 0; k <= lags; ++k)\n            r[k] /= (double) points;',
     ''),

    ('bound takes the geometric mean the wrong way up',
     'the bound is below every achievable gain, so the design looks like it beats the theorem',
     'NoiseShape.h',
     '        return 10.0 * std::log10 (arithmetic) - 10.0 * logSum / std::log (10.0);',
     '        return 10.0 * std::log10 (arithmetic) + 10.0 * logSum / std::log (10.0);'),

    # ---- Levinson-Durbin ------------------------------------------------
    ('reflection coefficient sign',
     'the recursion solves for the wrong prediction error and the filter is not minimum phase',
     'NoiseShape.h',
     '            const double k = -acc / error;',
     '            const double k = acc / error;'),

    ('recursion update sign',
     'the order update is not the Levinson one, so nothing guarantees the zeros stay inside',
     'NoiseShape.h',
     '                next[i] = a[i] + k * a[m - i];',
     '                next[i] = a[i] - k * a[m - i];'),

    ('recursion reflects the wrong tap',
     'a plausible off by one in the time reversal, which still produces a stable looking filter',
     'NoiseShape.h',
     '                next[i] = a[i] + k * a[m - i];',
     '                next[i] = a[i] + k * a[m - i - 1];'),

    ('residual grows instead of shrinking',
     'the reported weighted power is wrong, so the gain the design claims is not the gain it has',
     'NoiseShape.h',
     '            error *= (1.0 - k * k);',
     '            error *= (1.0 + k * k);'),

    # ---- what the filter reports about itself ----------------------------
    ('unweighted penalty drops the monic term',
     'the noise penalty the mode costs is understated, which is the trade the whole feature is',
     'NoiseShape.h',
     '            double sum = 1.0;   // the monic term',
     '            double sum = 0.0;   // the monic term'),

    ('peak excursion sums signed coefficients',
     'the worst case excursion is read off a cancellation and comes out near nothing',
     'NoiseShape.h',
     '                sum += std::abs (c[j]);',
     '                sum += c[j];'),

    # ---- the rate rule, which is what this file exists for ---------------
    ('rate tolerance ten times too wide',
     'a 64 kHz export is shaped by a 48 kHz filter, which is the exact thing this file rejects',
     'NoiseShape.h',
     '    inline constexpr double rateTolerance = 0.05;',
     '    inline constexpr double rateTolerance = 0.5;'),

    ('tolerance measured against the running rate',
     'the acceptance window becomes a property of whatever device is open rather than of the design',
     'NoiseShape.h',
     '            if (distance <= rateTolerance * table[i].rate',
     '            if (distance <= rateTolerance * sampleRate'),

    ('nearest design not preferred',
     'a rate inside two windows takes the lower one rather than the closer one',
     'NoiseShape.h',
     '            if (distance <= rateTolerance * table[i].rate\n                && (best == nullptr || distance < bestDistance))',
     '            if (distance <= rateTolerance * table[i].rate\n                && best == nullptr)'),

    ('shippedFor shapes at an undesigned rate',
     'a rate with no design is shaped by whatever happens to be in the filter, which is zeros',
     'NoiseShape.h',
     '        if (const auto* e = entryFor (sampleRate))\n        {\n            f.order = order;',
     '        f.order = order;\n\n        if (const auto* e = entryFor (sampleRate))\n        {'),

    # ---- Dither.h: the policy and the loop -------------------------------
    ('resolve ignores the rate',
     'asking for shaping at an undesigned rate gets an inert shaper and a status line that lies',
     'Dither.h',
     '        if (byDepth == Mode::shaped && ! NoiseShape::availableAt (sampleRate))\n            return Mode::triangular;',
     ''),

    ('undesigned rate falls back to no dither',
     'a 64 kHz 16 bit export is written undithered, which is the one thing dither exists to prevent',
     'Dither.h',
     '        if (byDepth == Mode::shaped && ! NoiseShape::availableAt (sampleRate))\n            return Mode::triangular;',
     '        if (byDepth == Mode::shaped && ! NoiseShape::availableAt (sampleRate))\n            return Mode::none;'),

    ('stored indices for triangular and shaped swapped',
     'every settings file that said triangular now means shaped, and the other way round',
     'Dither.h',
     '            case 1:  return Mode::triangular;\n            case 2:  return Mode::shaped;',
     '            case 1:  return Mode::shaped;\n            case 2:  return Mode::triangular;'),

    ('correction subtracted from the input',
     'the loop applies the inverse of the filter it was designed to apply',
     'Dither.h',
     '            const double wanted = x + shaper.correction();',
     '            const double wanted = x - shaper.correction();'),

    ('error measured against the undithered input',
     'the correction is counted into the error that the correction is computed from',
     'Dither.h',
     '            shaper.accept (rounded - wanted);',
     '            shaper.accept (rounded - x);'),

    ('error measured against the dithered value',
     'the dither is taken back out of the fed back error, which is the other published variant',
     'Dither.h',
     '            shaper.accept (rounded - wanted);',
     '            shaper.accept (rounded - dithered);'),

    ('clipped code fed back',
     'the rejected alternative: a passage above full scale becomes a square wave at the rail',
     'Dither.h',
     '            shaper.accept (rounded - wanted);',
     '            shaper.accept (std::clamp (rounded, (double) lowest, (double) highest) - wanted);'),

    # ---- the five the audit of 12-02 found, kept so they stay closed ------
    #
    # Every one of these SURVIVED the suite as it stood when the audit ran.
    # Four are closed by tests added that night and are here as the regression
    # record; the fifth is a genuine no-op and is kept with its proof. A
    # mutation that is removed once it is caught leaves nothing to notice the
    # test being weakened again.

    ('resolve guards on the asked mode',
     'a 24 bit export at an undesigned rate is dithered where the policy says it must not be',
     'Dither.h',
     '        if (byDepth == Mode::shaped && ! NoiseShape::availableAt (sampleRate))',
     '        if (asked == Mode::shaped && ! NoiseShape::availableAt (sampleRate))'),

    ('the shaped mode is named triangular',
     'the menu offers two identical entries and the status line calls a shaped file flat',
     'Dither.h',
     '            case Mode::shaped:     return "noise shaped dither";',
     '            case Mode::shaped:     return "triangular dither";'),

    ('the window edge is excluded',
     'the single rate at each end of the table loses its design, which no half hertz probe sees',
     'NoiseShape.h',
     '            if (distance <= rateTolerance * table[i].rate',
     '            if (distance < rateTolerance * table[i].rate'),

    ('correction runs one tap past the order',
     'a no-op at every shipped order and an out of bounds read of both arrays at maxOrder',
     'NoiseShape.h',
     '            for (int j = 0; j < filter.order; ++j)\n                sum -= filter.c[j] * history[j];',
     '            for (int j = 0; j <= filter.order; ++j)\n                sum -= filter.c[j] * history[j];'),
]

# Mutations that are genuinely no-ops rather than gaps, with what establishes
# it. Listed rather than deleted so nobody goes looking for the test that
# should have caught them.
#
#   15, autocorrelation left unnormalised. Levinson-Durbin is scale invariant:
#       scaling every lag by a constant leaves the coefficients bit for bit
#       identical and scales the residual with it. Measured rather than
#       argued, by designing at all six rates with and without the division
#       and comparing the coefficient bit patterns: all identical, residual
#       exactly 4096 times larger, which is `gridPoints` and is a power of two
#       so the division is exact. The residual's only use is the ratio
#       r[0]/residual, in which the constant cancels. `NoiseShape.h`'s comment
#       on `design` now says the residual is meaningful only as that ratio,
#       which is the real remedy: the fault this invites is somebody later
#       reading it as an absolute level.


def run_one(index):
    name, breaks, header, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # THE WHOLE OF Source IS COPIED AND THE MUTATION APPLIED IN THE COPY,
        # rather than putting one mutated header on an include path ahead of
        # the real tree. The send tap harness records why at length: a quoted
        # include resolves against the directory of the file doing the
        # including before it looks at any -I path, so Dither.h's own
        # #include "NoiseShape.h" would reach the real header and every
        # NoiseShape mutation would be run against one test while the report
        # claimed two.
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
                                     timeout=1800, env=env)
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


# A survivor that is a proof rather than a gap, with the proof.
#
# Kept here rather than in a comment beside the mutation, so that the harness
# can tell the two apart and its exit code can mean something. The other
# direction matters as much: if one of these is ever caught, the run says so,
# because a reason that has stopped being true is worse than no reason.
EXPECTED_SURVIVORS = {
    'autocorrelation left unnormalised':
        'Levinson-Durbin is scale invariant, so dropping the division by the '
        'point count leaves every coefficient bit for bit identical and scales '
        'only the residual, by exactly the point count. Measured that way at '
        'all six rates, comparing bit patterns. The residual is used only as '
        'the ratio r[0] / residual, in which the constant cancels, so there is '
        'nothing for a test to see. The remedy is the sentence on design '
        'saying the residual is meaningful only as that ratio, because the '
        'fault it invites is somebody reading it later as an absolute level.',
}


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
    print("%d of %d caught, %d did not build, %d survived, %d anchors missed"
          % (caught, len(results), nobuild, len(survived), len(anchor)))

    # A survivor is a failure unless this file already knows why it survives
    # and the reason is a proof rather than a shrug. That distinction is the
    # one Research/clip-resample-mutations.py already draws, and without it the
    # exit code says nothing: one documented no-op would make every run red and
    # whoever ran it would stop reading the number.
    unexpected = [r for r in survived if r[1] not in EXPECTED_SURVIVORS]

    for index, name, breaks, _, _ in survived:
        if name in EXPECTED_SURVIVORS:
            print("  expected survivor  %2d  %s" % (index, name))
            print("                         because %s" % EXPECTED_SURVIVORS[name])
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (index, name, breaks))

    # And the other direction, which is how a reason in here stops being true:
    # an expected survivor that is now caught means either the test grew to
    # cover it or the code changed under it, and either way the reason above it
    # is out of date.
    ran = {MUTATIONS[r[0]][0] for r in results}
    caught_names = {r[1] for r in results if r[3] == "CAUGHT"}
    stale = sorted(n for n in EXPECTED_SURVIVORS if n in ran and n in caught_names)

    for name in stale:
        print("  NO LONGER A NO-OP    %s" % name)
        print("                       it was expected to survive because %s"
              % EXPECTED_SURVIVORS[name])

    for index, name, breaks, _, detail in anchor:
        print("  ANCHOR   %d %s: %s" % (index, name, detail))

    if not unexpected and not anchor and not stale:
        print()
        print("Every mutation was caught, or survived for a reason this file records.")

    return 1 if (unexpected or anchor or stale) else 0


if __name__ == "__main__":
    sys.exit(main())
