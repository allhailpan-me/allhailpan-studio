#!/usr/bin/env python3
"""
A second mutation pass over Source/NoiseShape.h, by somebody who did not write
it and did not write Research/noise-shape-mutations.py either.

WHY A SECOND SCRIPT RATHER THAN MORE ENTRIES IN THE FIRST. The first one was
written alongside the feature and its 39 breakages were almost all caught,
because NoiseShapeTest pins the shipped coefficient table against the
designer's own output to 1e-9. Any mutation that moves a designed coefficient
is therefore caught by construction, which is a real strength and also a
blind spot: it says nothing about the parts of the file that do not feed the
table. So this pass deliberately aims at

  - the quantities that are only ever reported, never designed from
  - the interpolation search inside weightDb, as opposed to its table
  - the rate selection, the Shaper's loop, and the array bounds
  - anything whose breakage is invisible because a caller happens to
    compensate for it, which is the shape the first pass's one recorded
    no-op already has

Compiled with the sanitizers exactly as Tests/run.sh has them, which is not
optional here: CLAUDE.md records four breakages of bounds checks elsewhere in
this project that looked like survivors under a plain -O2 build and were every
one of them an out of bounds read.

    python3 Research/noise-shape-audit-mutations.py [index ...]
"""

import os, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

TESTS = ["NoiseShapeTest.cpp", "DitherTest.cpp"]

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    # ---- weightDb: the search and the two guards, not the table ----
    ('interpolation search skips the first segment',
     'a frequency between 31.5 and 63 Hz interpolates against the wrong pair',
     'NoiseShape.h',
     '        for (int i = 1; i < numWeightPoints; ++i)',
     '        for (int i = 2; i < numWeightPoints; ++i)'),

    ('interpolation brackets on the strict side',
     'a frequency exactly on a tabulated point takes the segment above it',
     'NoiseShape.h',
     '            if (hz <= weighting[i].hz)',
     '            if (hz < weighting[i].hz)'),

    ('interpolation anchored to the upper point',
     'every interpolated value is offset by one segment of the curve',
     'NoiseShape.h',
     '                return weighting[i - 1].db + t * (weighting[i].db - weighting[i - 1].db);',
     '                return weighting[i].db + t * (weighting[i].db - weighting[i - 1].db);'),

    ('interpolation fraction measured from the upper point',
     'the curve is read backwards inside every segment',
     'NoiseShape.h',
     '                const double t = (std::log (hz) - std::log (weighting[i - 1].hz))',
     '                const double t = (std::log (hz) - std::log (weighting[i].hz))'),

    ('below the table extrapolated instead of held',
     'the band from DC to 31.5 Hz runs off the bottom of the curve',
     'NoiseShape.h',
     '        if (hz <= weighting[0].hz)\n            return weighting[0].db;',
     '        if (hz <= 0.0)\n            return weighting[0].db;'),

    # ---- autocorrelation ----
    ('top lag left at zero',
     'the last row of the Toeplitz system is zero, so the highest tap is designed blind',
     'NoiseShape.h',
     '            for (int k = 0; k <= lags; ++k)\n                r[k] += p * std::cos (w * (double) k);',
     '            for (int k = 0; k < lags; ++k)\n                r[k] += p * std::cos (w * (double) k);'),

    ('autocorrelation lag off by one',
     'r[k] holds the correlation at lag k+1, so every tap is designed against the wrong lag',
     'NoiseShape.h',
     '                r[k] += p * std::cos (w * (double) k);',
     '                r[k] += p * std::cos (w * (double) (k + 1));'),

    ('autocorrelation integrates to the sample rate, not Nyquist',
     'the weighting is sampled over twice the band that exists',
     'NoiseShape.h',
     '            const double hz = w * sampleRate / (2.0 * pi);\n            const double p  = weightPower (hz);\n\n            for (int k = 0; k <= lags; ++k)',
     '            const double hz = w * sampleRate / pi;\n            const double p  = weightPower (hz);\n\n            for (int k = 0; k <= lags; ++k)'),

    ('accumulator not cleared',
     'r is accumulated on top of whatever the caller left in it',
     'NoiseShape.h',
     '        for (int k = 0; k <= lags; ++k)\n            r[k] = 0.0;',
     '        for (int k = 0; k <= lags; ++k)\n            (void) r[k];'),

    # ---- boundDb: the yardstick the design is judged against ----
    ('bound takes the log sum as a sum, not a mean',
     'the bound scales with the grid size, so the design appears to beat it',
     'NoiseShape.h',
     '        arithmetic /= (double) points;\n        logSum     /= (double) points;',
     '        arithmetic /= (double) points;'),

    ('bound measured on the band edges rather than the midpoints',
     'the bound is computed on a different grid from the design it judges',
     'NoiseShape.h',
     '            const double w  = pi * ((double) i + 0.5) / (double) points;\n            const double hz = w * sampleRate / (2.0 * pi);\n            const double p  = weightPower (hz);\n\n            arithmetic += p;',
     '            const double w  = pi * (double) i / (double) points;\n            const double hz = w * sampleRate / (2.0 * pi);\n            const double p  = weightPower (hz);\n\n            arithmetic += p;'),

    ('bound squares the weighting again',
     'the bound is computed from W^4, so it no longer bounds anything',
     'NoiseShape.h',
     '            arithmetic += p;\n            logSum     += std::log (p);',
     '            arithmetic += p * p;\n            logSum     += std::log (p);'),

    # ---- the recursion, in places the first pass did not reach ----
    ('recursion accumulates one term too many',
     'the reflection coefficient is formed from a tap the recursion has not set yet',
     'NoiseShape.h',
     '            for (int i = 1; i < m; ++i)\n                acc += a[i] * r[m - i];',
     '            for (int i = 1; i <= m; ++i)\n                acc += a[i] * r[m - i];'),

    ('recursion drops the leading lag',
     'the reflection coefficient loses the r[m] term it is built on',
     'NoiseShape.h',
     '            double acc = r[m];',
     '            double acc = 0.0;'),

    ('new tap stored with the other sign',
     'the newest tap of every order is negated while the reflected ones are not',
     'NoiseShape.h',
     '            next[m] = k;',
     '            next[m] = -k;'),

    ('coefficients copied off by one',
     'the monic term is copied into the first feedback tap and the last is lost',
     'NoiseShape.h',
     '            f.c[j] = -a[j + 1];',
     '            f.c[j] = -a[j];'),

    ('order not clamped to what the arrays hold',
     'a design above maxOrder writes past the end of every array in the function',
     'NoiseShape.h',
     '        f.order = std::clamp (wanted, 0, maxOrder);',
     '        f.order = std::max (wanted, 0);'),

    ('residual shrinks by the wrong factor',
     'the reported weighted gain no longer matches the filter',
     'NoiseShape.h',
     '            error *= (1.0 - k * k);',
     '            error *= (1.0 - k) * (1.0 - k);'),

    # ---- the reported quantities ----
    ('weighted gain drops the imaginary part',
     'the noise transfer magnitude is read as its real part alone',
     'NoiseShape.h',
     '            unshaped += p;\n            shaped   += p * (re * re + im * im);',
     '            unshaped += p;\n            shaped   += p * (re * re);'),

    ('weighted gain compares against a flat reference',
     'the gain is measured against unweighted noise rather than weighted',
     'NoiseShape.h',
     '            unshaped += p;\n            shaped   += p * (re * re + im * im);',
     '            unshaped += 1.0;\n            shaped   += p * (re * re + im * im);'),

    ('transfer function delays by j rather than j+1',
     'the noise transfer function gains a constant term, so the loop is algebraic',
     'NoiseShape.h',
     '                const double phase = -w * (double) (j + 1);\n                re -= c[j] * std::cos (phase);',
     '                const double phase = -w * (double) j;\n                re -= c[j] * std::cos (phase);'),

    ('ntf reported as amplitude decibels',
     'every reported transfer figure is twice what it should be',
     'NoiseShape.h',
     '            return 10.0 * std::log10 (re * re + im * im);',
     '            return 20.0 * std::log10 (re * re + im * im);'),

    ('peak excursion drops the monic term',
     'the headroom figure understates the excursion by one quantiser step',
     'NoiseShape.h',
     '        double peakExcursionSteps (double largestError) const noexcept\n        {\n            double sum = 1.0;',
     '        double peakExcursionSteps (double largestError) const noexcept\n        {\n            double sum = 0.0;'),

    # ---- rate selection ----
    ('equidistant tie goes to the later entry',
     'a device exactly between two designs gets a different filter than the one pinned',
     'NoiseShape.h',
     '                && (best == nullptr || distance < bestDistance))',
     '                && (best == nullptr || distance <= bestDistance))'),

    ('first match wins rather than the nearest',
     'a rate inside two windows takes the lower design whatever the distance',
     'NoiseShape.h',
     '            if (distance <= rateTolerance * table[i].rate\n                && (best == nullptr || distance < bestDistance))',
     '            if (distance <= rateTolerance * table[i].rate && best == nullptr)'),

    # ---- the error feedback loop ----
    ('infinity fed back as the limit rather than as nothing',
     'an infinite error saturates the history instead of being discarded',
     'NoiseShape.h',
     '                history[0] = std::isfinite (error)',
     '                history[0] = ! std::isnan (error)'),

    ('the clamp is one sided',
     'a large negative error passes the clamp untouched',
     'NoiseShape.h',
     '                                 ? std::clamp (error, -largestError, largestError)',
     '                                 ? std::clamp (error, 0.0, largestError)'),

    ('the oldest error never leaves',
     'the history shift stops one short of the end, so the last tap is frozen',
     'NoiseShape.h',
     '            for (int j = filter.order - 1; j > 0; --j)\n                history[j] = history[j - 1];',
     '            for (int j = filter.order - 2; j > 0; --j)\n                history[j] = history[j - 1];'),
]

EXPECTED_SURVIVORS = {
    'interpolation brackets on the strict side':
        'a piecewise linear interpolation is continuous, so which side of a '
        'knot owns it cannot matter: moved to the segment above, the fraction '
        'comes out at exactly zero and the same value is returned. Every '
        'tabulated point either hits one of the two flat guards or lands at a '
        'fraction of zero in the next segment. Measured over all 21 knots and '
        'a 0 to 200 kHz sweep at half hertz: the worst difference is 4.4e-16 '
        'dB, which is one unit in the last place of a double.',

    'bound measured on the band edges rather than the midpoints':
        'the quadrature rule for the bound, as opposed to its point count. At '
        '4096 points it moves the bound by between 8.8e-5 and 1.7e-3 dB, '
        'while order nine sits 0.21 to 0.34 dB below the bound, so nothing '
        'the design does gets within three orders of magnitude of the '
        'difference. The header warns about the bound and the design using '
        'different grid SIZES, which is a real hazard and a different '
        'mutation; the rule itself is not observable here and a check on it '
        'would be a check on the grid rather than on the filter.',

    'recursion accumulates one term too many':
        'the extra term is a[m] * r[0], and at the start of iteration m the '
        'recursion has only ever written a[1] through a[m-1], so a[m] is still '
        'the zero it was initialised to. The term is therefore exactly zero '
        'every time, deterministically, not merely small. Measured by building '
        'both recursions and comparing coefficients with memcmp at all six '
        'rates and orders 1, 2, 3, 5, 9, 16 and 32: bit for bit identical '
        'throughout. It reads outside the logical range and inside the array, '
        'so there is nothing for a sanitizer to see either.',
}


def run(index):
    name, breaks, header, old, new = MUTATIONS[index]
    work = tempfile.mkdtemp()

    try:
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, header)
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "anchor appears %d times in %s" % (text.count(old), header))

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
                return (index, name, breaks, "NO BUILD",
                        (compiled.stderr.strip().splitlines() or [""])[-1][:160])

            try:
                ran = subprocess.run([binary], capture_output=True, text=True, timeout=900)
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

    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    print("Running %d mutation(s) over NoiseShape.h\n" % len(wanted))

    with ThreadPoolExecutor(max_workers=min(8, len(wanted))) as pool:
        results = sorted(pool.map(run, wanted))

    for index, name, breaks, verdict, detail in results:
        print("%-10s %2d  %-48s  %s" % (verdict, index, name, detail))

    caught = [r for r in results if r[3] == "CAUGHT"]
    nobuild = [r for r in results if r[3] == "NO BUILD"]
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d of %d caught, %d did not build, %d survived, %d anchors missed"
          % (len(caught), len(results), len(nobuild), len(survived), len(anchor)))

    for index, name, breaks, _, _ in survived:
        if name in EXPECTED_SURVIVORS:
            print("  expected survivor    %2d  %s" % (index, name))
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (index, name, breaks))

    for index, name, breaks, _, detail in anchor:
        print("  ANCHOR MISSED        %2d  %s: %s" % (index, name, detail))

    return 0


if __name__ == "__main__":
    sys.exit(main())
