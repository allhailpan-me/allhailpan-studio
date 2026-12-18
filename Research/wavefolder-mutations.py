#!/usr/bin/env python3
"""
Mutation testing for the wavefolder: Source/Fx/WaveFolder.h against
Tests/WaveFolderTest.cpp and Tests/VoiceTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a sign, a
dropped factor, a constant, two history lines swapped, a guard removed, a
fallback written as the first order one. The kind of thing somebody could write
believing it, which is what this header has already shipped twice: a second
antiderivative built the same way as the first and wrong by a whole term, and a
clean range figure referenced to two different rates on its two entry points.

Why this header is worth a harness. Almost nothing in it can announce that it
is wrong. The folder still folds with a broken antiderivative, and the only
symptom is twenty decibels more aliasing, which sounds like a folder rather
than like a fault. The clean range figure announces nothing at all: every
sample is right and only the advice is wrong.

Both test programs are run against every mutation and the report says which one
noticed, because the two see different halves. WaveFolderTest has the
characteristic, the antiderivatives, the alias floor and the agreement between
the entry points. VoiceTest is the only thing that exercises
processOneAtCurrentRate in the chain it was written for, and the only thing
that checks the reported latency.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages elsewhere in
this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. A
harness weaker than the real test run reports gaps that are not there and hides
the ones that are.

WHAT THIS HARNESS CANNOT REACH, said here rather than left to be inferred: the
published table behind foldsCleanlyBelow is a sweep of notes against a Fourier
transform at eight drives, which takes minutes rather than seconds and so lives
in Tests/WaveFolderProbe.cpp and not in the suite. What the suite holds instead
is the alias floor at nine tenths of the claimed range, on both entry points,
plus the property that two paths which fold identically claim identically. A
mutation that moves the fit constant and the measurement together would satisfy
both and has to be caught by the probe.

    python3 Research/wavefolder-mutations.py            all of them
    python3 Research/wavefolder-mutations.py 3 11       just those two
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

TESTS = ["WaveFolderTest.cpp", "VoiceTest.cpp"]

HEADER = "Fx/WaveFolder.h"

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- the clean range, which is the fault this night found --------------
    ('the figure is referenced to the rate handed in',
     'the voice, which oversamples itself, is told four times the range it has',
     '        foldRate = oversampler.getOversampledRate();',
     '        foldRate = baseRate;'),

    ('the fit is referenced to 48 kHz rather than the fold rate',
     'every folder claims four times its range, on both entry points',
     '        return (foldRate / 192000.0) * 10500.0 / (1.6 + drive);',
     '        return (foldRate / 48000.0) * 10500.0 / (1.6 + drive);'),

    ('prepareAtRate takes the caller\'s base rate off again',
     'a voice is told a quarter of its range and warns about clean notes',
     '        foldRate = oversampledRate > 0.0 ? oversampledRate : 44100.0;',
     '        foldRate = (oversampledRate > 0.0 ? oversampledRate : 44100.0) * 0.25;'),

    ('the fit constant is rounded up',
     'the figure stops being pessimistic and calls the edge itself clean',
     '        return (foldRate / 192000.0) * 10500.0 / (1.6 + drive);',
     '        return (foldRate / 192000.0) * 14000.0 / (1.6 + drive);'),

    ('the drive has no "plus a bit"',
     'an unfolded signal is claimed clean to infinity',
     '        return (foldRate / 192000.0) * 10500.0 / (1.6 + drive);',
     '        return (foldRate / 192000.0) * 10500.0 / (0.0 + drive);'),

    ('the figure stops depending on the drive',
     'the claim is the same at a fold of sixty four as at one',
     '        return (foldRate / 192000.0) * 10500.0 / (1.6 + drive);',
     '        return (foldRate / 192000.0) * 10500.0 / 2.6;'),

    ('the figure stops depending on the rate',
     'a 96 kHz session is given the 48 kHz range',
     '        return (foldRate / 192000.0) * 10500.0 / (1.6 + drive);',
     '        return 10500.0 / (1.6 + drive);'),

    # ---- the characteristic ------------------------------------------------
    ('the fold turns over at half the input it should',
     'the folder folds at an input of a half, so the drive control is twice what it says',
     '        return std::sin (pi * x * 0.5);',
     '        return std::sin (pi * x);'),

    ('the fold is a cosine',
     'the characteristic no longer passes through the origin, so silence has a level',
     '        return std::sin (pi * x * 0.5);',
     '        return std::cos (pi * x * 0.5);'),

    # ---- the first antiderivative ------------------------------------------
    ('the first antiderivative has its sign flipped',
     'the antialiasing integrates the fold backwards',
     '        return (2.0 / pi) * (1.0 - std::cos (pi * x * 0.5));',
     '        return (2.0 / pi) * (std::cos (pi * x * 0.5) - 1.0);'),

    ('the first antiderivative is not zero at zero',
     'a constant rides on every difference, which cancels until the fallback does not',
     '        return (2.0 / pi) * (1.0 - std::cos (pi * x * 0.5));',
     '        return (2.0 / pi) * (0.0 - std::cos (pi * x * 0.5));'),

    ('the first antiderivative drops its scale',
     'the integral is pi over two times too small, so the output is too quiet by that',
     '        return (2.0 / pi) * (1.0 - std::cos (pi * x * 0.5));',
     '        return (1.0 - std::cos (pi * x * 0.5));'),

    ('the first antiderivative is differentiated instead',
     'the integral is a cosine, so the fold is evaluated as its own derivative',
     '        return (2.0 / pi) * (1.0 - std::cos (pi * x * 0.5));',
     '        return (2.0 / pi) * (1.0 - std::sin (pi * x * 0.5));'),

    # ---- the second antiderivative, which has been wrong here before --------
    ('the second antiderivative loses the term that is not periodic',
     'exactly the fault this header shipped: it still folds, and aliases 20 dB worse',
     '        return (std::sin (a * x) - a * x * std::cos (a * x)) / (a * a);',
     '        return (std::sin (a * x)) / (a * a);'),

    ('the second antiderivative adds where it subtracts',
     'a sign in the by-parts result',
     '        return (std::sin (a * x) - a * x * std::cos (a * x)) / (a * a);',
     '        return (std::sin (a * x) + a * x * std::cos (a * x)) / (a * a);'),

    ('the second antiderivative is divided by a rather than a squared',
     'the by-parts denominator written from the first antiderivative',
     '        return (std::sin (a * x) - a * x * std::cos (a * x)) / (a * a);',
     '        return (std::sin (a * x) - a * x * std::cos (a * x)) / a;'),

    ('the second antiderivative drops a factor of a',
     'the x cos term is missing the a that the chain rule puts there',
     '        return (std::sin (a * x) - a * x * std::cos (a * x)) / (a * a);',
     '        return (std::sin (a * x) - x * std::cos (a * x)) / (a * a);'),

    # ---- the second order form ---------------------------------------------
    ('the first term weights by the wrong end of its step',
     'x[n-1] where x[n] belongs, which is the triangle leaning the wrong way',
     '            sum += (x * (f0 - history.f0a) - (f1 - history.f1a))',
     '            sum += (history.x1 * (f0 - history.f0a) - (f1 - history.f1a))'),

    ('the second term weights by the wrong end of its step',
     'the same mistake in the half of the window that looks backwards',
     '            sum += (history.x2 * (history.f0b - history.f0a) - (history.f1b - history.f1a))',
     '            sum += (history.x1 * (history.f0b - history.f0a) - (history.f1b - history.f1a))'),

    ('a difference quotient is not squared',
     'the second order form divided by the step rather than by its square',
     '                 / (toPrevious * toPrevious);',
     '                 / toPrevious;'),

    ('the two halves of the window are summed with the wrong weight',
     'the triangle no longer integrates to one, so everything is half as loud',
     '            sum += (x * (f0 - history.f0a) - (f1 - history.f1a))',
     '            sum += 2.0 * (x * (f0 - history.f0a) - (f1 - history.f1a))'),

    # ---- the fallbacks, which only fire on a nearly steady signal -----------
    ('the fallback is the first order midpoint',
     'the fallback loses the order the rest of the function has, on steady signals only',
     '            sum += 0.5 * foldOnce ((x + 2.0 * history.x1) / 3.0);',
     '            sum += 0.5 * foldOnce ((x + history.x1) / 2.0);'),

    ('the fallback forgets it is half the window',
     'a nearly steady input comes back at twice its fold',
     '            sum += 0.5 * foldOnce ((x + 2.0 * history.x1) / 3.0);',
     '            sum += foldOnce ((x + 2.0 * history.x1) / 3.0);'),

    ('the backward fallback leans on the wrong sample',
     'the two fallbacks written as copies of each other',
     '            sum += 0.5 * foldOnce ((history.x2 + 2.0 * history.x1) / 3.0);',
     '            sum += 0.5 * foldOnce ((x + 2.0 * history.x1) / 3.0);'),

    ('the ill conditioned guard is dropped',
     'two nearly equal numbers over a nearly zero one reach the output',
     '        if (std::fabs (toPrevious) < illConditioned)',
     '        if (false)'),

    ('the ill conditioned threshold is far too wide',
     'the fallback fires on ordinary audio, so the antialiasing is mostly off',
     '    static constexpr double illConditioned = 1.0e-5;',
     '    static constexpr double illConditioned = 1.0e-1;'),

    # ---- the history --------------------------------------------------------
    ('the history is shifted before it is read',
     'two lines swapped, so x[n-2] is really x[n-1]',
     '        history.x2 = history.x1;\n        history.f0b = history.f0a;\n        history.f1b = history.f1a;\n\n        history.x1 = x;',
     '        history.x1 = x;\n        history.x2 = history.x1;\n        history.f0b = history.f0a;\n        history.f1b = history.f1a;\n'),

    ('the older pair of integrals is never updated',
     'the backward half of the window integrates from the start of time',
     '        history.f0b = history.f0a;\n        history.f1b = history.f1a;',
     '        history.f0b = history.f0b;\n        history.f1b = history.f1b;'),

    ('reset leaves the history behind',
     'the first sample after a reset is folded against whatever was last played',
     '    void reset() noexcept\n    {\n        oversampler.reset();\n        history = {};',
     '    void reset() noexcept\n    {\n        oversampler.reset();'),

    ('prepareAtRate leaves the history behind',
     'a voice taking a new note folds its first sample against the last one',
     '        foldRate = oversampledRate > 0.0 ? oversampledRate : 44100.0;\n        history = {};',
     '        foldRate = oversampledRate > 0.0 ? oversampledRate : 44100.0;'),

    # ---- drive and symmetry -------------------------------------------------
    ('the offset is added before the drive rather than after',
     'the symmetry control is multiplied by the drive, so it sweeps as the drive moves',
     '        const double x = input * drive + symmetry;',
     '        const double x = (input + symmetry) * drive;'),

    ('the drive clamp has no ceiling',
     'a modulated drive past the useful range reaches the fold',
     '        drive = amount < 0.0 ? 0.0 : (amount > 64.0 ? 64.0 : amount);',
     '        drive = amount < 0.0 ? 0.0 : amount;'),

    ('the drive clamp has no floor',
     'a negative drive inverts the signal into the fold',
     '        drive = amount < 0.0 ? 0.0 : (amount > 64.0 ? 64.0 : amount);',
     '        drive = amount > 64.0 ? 64.0 : amount;'),

    ('the symmetry clamp is dropped',
     'an offset past the fold puts the resting output anywhere',
     '        symmetry = offset < -1.0 ? -1.0 : (offset > 1.0 ? 1.0 : offset);',
     '        symmetry = offset;'),

    # ---- the reported latency ------------------------------------------------
    ('the antialiasing delay is reported at the base rate',
     'the instrument is lined up a sample late, which is a timing fault in the mixer',
     '        return oversampler.latencySamples() + 1.0 / (double) oversamplingFactor;',
     '        return oversampler.latencySamples() + 1.0;'),

    ('the antialiasing delay is not reported at all',
     'the folder claims only its filters, so the instrument sits early',
     '        return oversampler.latencySamples() + 1.0 / (double) oversamplingFactor;',
     '        return oversampler.latencySamples();'),

    # ---- the block path ------------------------------------------------------
    ('only the first sample of each oversampled group is folded',
     'three quarters of the oversampled signal passes through unfolded',
     '        const int total = count * oversampler.ratio();',
     '        const int total = count;'),

    ('an oversized block is folded past the end of the buffer',
     'the guard that refuses a block bigger than prepare was told about',
     '        if (high == nullptr)\n            return;                 // prepared for a smaller block than this',
     '        if (false)\n            return;                 // prepared for a smaller block than this'),
]

EXPECTED_SURVIVORS = {
}


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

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

        path = os.path.join(source, HEADER)
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times in %s" % (text.count(old), HEADER))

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
            print("%-10s %2d  %-58s  %s" % (verdict, index, name, detail))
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
