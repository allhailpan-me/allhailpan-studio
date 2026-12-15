#!/usr/bin/env python3
"""
Mutation testing for Source/ClipResampler.h against Tests/ClipResamplerTest.cpp.

Every audio clip in the studio is read through this header, on playback and in
the export, and nothing it can get wrong announces itself: a resampler that is
slightly wrong does not error and does not crackle, it puts grit on every sample
at a level nobody can place. So the question this file answers is not whether
the code looks right, it is whether the test would notice if it were not.

Each mutation is one deliberate, individually plausible mistake: the kind of
thing somebody could write believing it, not a random character swap. Several
are aimed at the three conditions the header's own comment says break silently,
and at the two places it says an earlier draft of the comment was wrong.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived,
and every one was an out of bounds read that the sanitized suite catches and a
plain -O2 build does not. It matters here more than usual: the header says the
range guard inside `read` is caught through `_GLIBCXX_ASSERTIONS` rather than
through any measurement, so a harness without that flag would report the single
most load bearing line in the file as untested.

    python3 Research/clip-resampler-mutations.py            all of them
    python3 Research/clip-resampler-mutations.py 12 13      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "ClipResampler.h")
TEST = os.path.join(ROOT, "Tests", "ClipResamplerTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- the window and its Bessel function ----

    ("bessel factorial", "I0 summed with k! instead of (k!)^2, so the window is wrong",
     "term *= quarterSquared / ((double) k * (double) k);",
     "term *= quarterSquared / (double) k;"),

    ("bessel quarter", "the series argument is z^2/2 rather than z^2/4",
     "const double quarterSquared = z * z * 0.25;",
     "const double quarterSquared = z * z * 0.5;"),

    ("bessel absolute stop", "convergence tested absolutely rather than relatively",
     "if (term < 1.0e-19 * sum)",
     "if (term < 1.0e-19)"),

    ("beta constant", "0.1102 written as 0.1120, a transposition",
     "return 0.1102 * (attenuationDb - 8.7);",
     "return 0.1120 * (attenuationDb - 8.7);"),

    ("beta offset", "the 8.7 in the high branch written as 7.8",
     "return 0.1102 * (attenuationDb - 8.7);",
     "return 0.1102 * (attenuationDb - 7.8);"),

    ("window not squared", "1 - (n/(M/2))^2 written as 1 - n/(M/2)",
     "const double inside   = 1.0 - fraction * fraction;",
     "const double inside   = 1.0 - fraction;"),

    ("window outside bessel", "I0(beta) sqrt(...) instead of I0(beta sqrt(...))",
     """            const double window   = besselI0 (beta * std::sqrt (inside < 0.0 ? 0.0 : inside))
                                  / normaliser;""",
     """            const double window   = besselI0 (beta) * std::sqrt (inside < 0.0 ? 0.0 : inside)
                                  / normaliser;"""),

    ("window half width off by one", "the window's half width taken as count rather than count - 1",
     "const double halfWidthEntries = (double) (count - 1);",
     "const double halfWidthEntries = (double) count;"),

    ("no window at all", "a bare truncated sinc, which is the rectangular window",
     "built[(std::size_t) j] = sinc * window;",
     "built[(std::size_t) j] = sinc;"),

    # ---- the Kaiser length estimate ----

    ("kaiser radians", "the 6.28 the header warns about: 14.36 swapped for 2.285",
     "return (attenuationDb - 7.95) / (14.36 * transitionCyclesPerSample);",
     "return (attenuationDb - 7.95) / (2.285 * transitionCyclesPerSample);"),

    ("kaiser numerator", "7.95 written as 8.0, which the header says is under 0.05 per cent",
     "return (attenuationDb - 7.95) / (14.36 * transitionCyclesPerSample);",
     "return (attenuationDb - 8.0) / (14.36 * transitionCyclesPerSample);"),

    # ---- the sinc and its exact zeros ----

    ("sinc zeros evaluated", "the exact zero at a whole sample evaluated instead, so phase zero is not an impulse",
     """            if (cutoffFraction == 1.0 && j % entriesPerCrossing == 0)
            {
                // Only a zero of the sinc when the cutoff is at the Nyquist,
                // which is the shipped case. A backed off cutoff puts its zeros
                // somewhere else and has to be evaluated.
                sinc = j == 0 ? 1.0 : 0.0;
            }
            else if (j == 0)""",
     """            if (false)
            {
                sinc = j == 0 ? 1.0 : 0.0;
            }
            else if (j == 0)"""),

    ("sinc centre zero", "the centre tap written as zero rather than one",
     "                sinc = j == 0 ? 1.0 : 0.0;",
     "                sinc = 0.0;"),

    ("sinc cutoff dropped", "the cutoff fraction left out of the sinc argument",
     """                const double x = 3.14159265358979323846 * cutoffFraction
                               * (double) j / (double) entriesPerCrossing;""",
     """                const double x = 3.14159265358979323846
                               * (double) j / (double) entriesPerCrossing;"""),

    # ---- per phase normalisation, the three conditions the header names ----

    ("differences before normalising", "the difference table built from the unnormalised taps",
     "        normalisePerPhase (built);\n",
     ""),

    ("normalise by the mirror phase", "entry j divided by the sum of phase L - (j mod L)",
     "            const double sum = sums[(std::size_t) (j % entriesPerCrossing)];",
     "            const double sum = sums[(std::size_t) ((entriesPerCrossing - (j % entriesPerCrossing)) % entriesPerCrossing)];"),

    ("normalise phase lattice", "the scale indexed by the crossing rather than the phase",
     "            const double sum = sums[(std::size_t) (j % entriesPerCrossing)];",
     "            const double sum = sums[(std::size_t) ((j / entriesPerCrossing) % entriesPerCrossing)];"),

    ("normalise asymmetric range", "the phase sum taken over -crossings..crossings, one tap too many",
     """            for (int i = -crossings + 1; i <= crossings; ++i)
            {
                const int entry = std::abs (i * entriesPerCrossing - phase);

                if (entry >= 0 && entry < count)
                    sum += built[(std::size_t) entry];
            }""",
     """            for (int i = -crossings; i <= crossings; ++i)
            {
                const int entry = std::abs (i * entriesPerCrossing - phase);

                if (entry >= 0 && entry < count)
                    sum += built[(std::size_t) entry];
            }"""),

    ("difference sign", "the difference table stored as taps[j] - taps[j+1]",
     "            differences[(std::size_t) j] = taps[(std::size_t) (j + 1)] - taps[(std::size_t) j];",
     "            differences[(std::size_t) j] = taps[(std::size_t) j] - taps[(std::size_t) (j + 1)];"),

    ("difference tail not cleared", "the last difference left as whatever resize gave it",
     "        differences[(std::size_t) (count - 1)] = 0.0f;",
     "        differences[(std::size_t) (count - 1)] = 1.0f;"),

    # ---- the step, which is the quantity the whole header exists to protect ----

    ("step inverted", "the inversion an audit found in the engine: device over source",
     "    return deviceRate > 0.0 ? clipRate * sourceRate / deviceRate : 0.0;",
     "    return deviceRate > 0.0 ? clipRate * deviceRate / sourceRate : 0.0;"),

    ("step without rate", "the clip's stretch left out of the step",
     "    return deviceRate > 0.0 ? clipRate * sourceRate / deviceRate : 0.0;",
     "    return deviceRate > 0.0 ? sourceRate / deviceRate : 0.0;"),

    ("warp slope divided", "the warped step divides by the source rate instead of multiplying",
     "    return sourceSecondsPerBeat * beatsPerSample * sourceRate;",
     "    return sourceSecondsPerBeat * beatsPerSample / sourceRate;"),

    # ---- Smith's min{1, Fs'/Fs}, both halves of it ----

    ("scale not inverted", "the kernel scaled by the step rather than by its reciprocal",
     "    return 1.0 / tracked;",
     "    return tracked;"),

    ("scale never applied", "the kernel never stretched, which passes everything above the output Nyquist",
     "    if (! (step > 1.0))\n        return 1.0;",
     "    if (true)\n        return 1.0;"),

    ("scale clamp removed", "maxTrackedStep ignored, so a clip played fast costs unbounded taps",
     "    const double tracked = step > Kernel::maxTrackedStep ? Kernel::maxTrackedStep : step;",
     "    const double tracked = step;"),

    ("amplitude scale dropped", "the time scaling kept and the unity gain scale factor left off",
     """    out.left  = (float) (sumLeft  * scale);
    out.right = (float) (sumRight * scale);""",
     """    out.left  = (float) sumLeft;
    out.right = (float) sumRight;"""),

    ("half taps floor", "the tap count truncated rather than rounded up",
     "    return (int) std::ceil ((double) kernel.crossings / scale);",
     "    return (int) ((double) kernel.crossings / scale);"),

    # ---- the read loop ----

    ("read half floor", "the same truncation inside read, which drops the outermost tap",
     "    const int half = (int) std::ceil ((double) kernel.crossings / scale);",
     "    const int half = (int) ((double) kernel.crossings / scale);"),

    ("read window shifted", "the loop run over -half..half-1, the mirror of the right range",
     "    for (int i = -half + 1; i <= half; ++i)",
     "    for (int i = -half; i < half; ++i)"),

    ("read window one short", "the loop stopping one tap early",
     "    for (int i = -half + 1; i <= half; ++i)",
     "    for (int i = -half + 1; i < half; ++i)"),

    ("no reflection", "the absolute distance dropped, so the left wing indexes backwards",
     "        const double distance = std::abs ((double) i - offset) * tableScale;",
     "        const double distance = ((double) i - offset) * tableScale;"),

    ("offset not subtracted", "the fractional offset ignored, which is a nearest sample read",
     "        const double distance = std::abs ((double) i - offset) * tableScale;",
     "        const double distance = std::abs ((double) i) * tableScale;"),

    ("table range guard removed", "the load bearing guard the header says fires on the most ordinary conversion",
     """        if (entry >= count - 1)
            continue;

""",
     ""),

    ("table range guard off by one", "the guard written as >= count rather than >= count - 1",
     "        if (entry >= count - 1)",
     "        if (entry >= count)"),

    ("eta sign", "the between entry fraction taken backwards",
     "        const double eta = distance - (double) entry;",
     "        const double eta = (double) entry - distance;"),

    ("no table interpolation", "the nearest table entry used rather than reading between two",
     """        const double tap = (double) kernel.taps[(std::size_t) entry]
                         + eta * (double) kernel.differences[(std::size_t) entry];""",
     """        const double tap = (double) kernel.taps[(std::size_t) entry];"""),

    ("source index reversed", "centre - i rather than centre + i, which reads the file backwards",
     "        const int sample = centre + i;",
     "        const int sample = centre - i;"),

    ("buffer guard off by one", "the end of the buffer tested with > rather than >=",
     "        if (sample < 0 || sample >= frames)",
     "        if (sample < 0 || sample > frames)"),

    ("truncate not floor", "position truncated towards zero, which the header rates at -144.5 dB",
     "    const double floored = std::floor (position);",
     "    const double floored = (double) (int) position;"),

    ("channels swapped", "the two channels crossed over in the accumulator",
     """        sumLeft  += tap * (double) sourceLeft[sample];
        sumRight += tap * (double) sourceRight[sample];""",
     """        sumLeft  += tap * (double) sourceRight[sample];
        sumRight += tap * (double) sourceLeft[sample];"""),

    ("right channel reads left", "the right channel summed from the left source",
     "        sumRight += tap * (double) sourceRight[sample];",
     "        sumRight += tap * (double) sourceLeft[sample];"),

    ("crossings shortened", "the half width cut to 24, which the header says is a cliff rather than a slope",
     "    static constexpr int defaultCrossings = 48;",
     "    static constexpr int defaultCrossings = 24;"),

    ("table density quartered", "128 entries per crossing rather than 512",
     "    static constexpr int defaultEntriesPerCrossing = 512;",
     "    static constexpr int defaultEntriesPerCrossing = 128;"),

    ("attenuation relaxed", "the kernel designed to 60 dB rather than 120",
     "    static constexpr double defaultAttenuationDb = 120.0;",
     "    static constexpr double defaultAttenuationDb = 60.0;"),
]

# Breakages that provably cannot change what the header produces. Each one was
# reasoned through and then measured, rather than assumed, and the reason is
# recorded so a later night does not go looking for a test that should exist.
EXPECTED_SURVIVORS = {
    "bessel absolute stop":
        "the absolute criterion is the STRICTER one at this beta, because I0(12.26526) is "
        "24430.4, so it sums more terms and reaches the same double. Measured: the two "
        "forms return bit identical values and the table is identical in all 24577 entries",

    "normalise by the mirror phase":
        "phase p and phase L - p use the identical set of entries and therefore have "
        "the identical sum, which is the mirror symmetry the header's own comment says "
        "the one scale per entry depends on. Dividing by either is the same division. "
        "Measured: the table is identical in all 24577 entries",

    "window half width off by one":
        "the classic Kaiser M against M-1, and a real mistake, but one that cannot be seen "
        "here. The outermost entry sits on a whole crossing, where the sinc is written as an "
        "exact zero, so the window's value at its own edge multiplies nothing. Measured: the "
        "worst tap moves by 5.80e-07, which is -124.7 dB against the centre tap and below the "
        "-121.6 dB stopband the design achieves; the stopband moves from -121.63 to -121.62 dB "
        "and the worst per phase sum from 6.11e-08 to 6.39e-08. The shipped count - 1 is the "
        "correct one: the right wing's outermost entry is at exactly the half width",

    "normalise asymmetric range":
        "a provable no-op, and the proof is the bounds guard beside it. The extra term is "
        "entry crossings*L + phase, which exceeds count - 1 for every phase above zero and is "
        "rejected, and at phase zero it is taps[24576], which sits on a whole crossing and is "
        "therefore an exact zero. Measured: the table is identical in all 24577 entries",

    "table range guard off by one":
        "safe for a different reason from the guard itself, and worth separating. Writing "
        ">= count still bounds every subscript, because taps and differences both have count "
        "entries; what newly passes is entry == count - 1 alone, whose tap is an exact zero "
        "on a whole crossing and whose difference is the one the constructor clears. So the "
        "contribution is exactly nothing. Measured: identical output on all 400000 randomised "
        "reads including whole number positions and steps. Note what this does NOT say: "
        "DELETING the guard is caught, loudly, by the sanitized suite (mutation 33)",

    "kaiser numerator":
        "kaiserTaps chooses nothing in this header, and the header says the 7.95 against "
        "8.0 difference is under 0.05 per cent of the order. The test's only assertion on "
        "it is that the radian and cycle forms agree with each other, which they still do",

    "truncate not floor":
        "the header rates this at -144.5 dB and says in the comment that it is worth a "
        "part in ten million rather than a correctness requirement. It is only reachable "
        "at a negative read position at all, and the suite's residual floor is -109 dB",
}


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        include = os.path.join(work, "include")
        os.makedirs(include)

        source = open(HEADER).read()

        if source.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times" % source.count(old))

        open(os.path.join(include, "ClipResampler.h"), "w").write(source.replace(old, new, 1))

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
            detail = first[0].strip() if first else "exited %d" % run_result.returncode
            return (index, name, breaks, "CAUGHT", detail[:150])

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
            print("%-10s %2d  %-32s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the test, %d would not compile, %d survived, %d anchors stale"
          % (len(results), caught, nobuild, len(survived), len(anchor)))

    for r in survived:
        if r[1] in EXPECTED_SURVIVORS:
            print("  expected survivor    %2d  %s" % (r[0], r[1]))
            print("                           because %s" % EXPECTED_SURVIVORS[r[1]])
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (r[0], r[1], r[2]))

    # The other direction: an expected survivor that is now caught means the
    # reason written above it has stopped being true, or the test has grown to
    # cover it, and either way this file is out of date.
    ran = {MUTATIONS[r[0]][0] for r in results}
    caught_names = {r[1] for r in results if r[3] == "CAUGHT"}

    for name in sorted(n for n in EXPECTED_SURVIVORS if n in ran and n in caught_names):
        print("  NO LONGER A NO-OP        %s" % name)
        print("                           it was expected to survive because %s"
              % EXPECTED_SURVIVORS[name])

    for r in anchor:
        print("  STALE ANCHOR         %2d  %s: %s" % (r[0], r[1], r[4]))

    unexpected = [r for r in survived if r[1] not in EXPECTED_SURVIVORS]
    return 1 if (unexpected or anchor) else 0


if __name__ == "__main__":
    sys.exit(main())
