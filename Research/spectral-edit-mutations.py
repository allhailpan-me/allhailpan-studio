#!/usr/bin/env python3
"""
Mutation testing for the spectral repair mask: Source/SpectralEdit.h against
Tests/SpectralEditTest.cpp.

Each mutation is one deliberate, individually plausible mistake aimed at what
this header exists to decide: how far the mask reaches, what shape its edge
has, and how much of the energy under it survives. A sign, a dropped clamp, a
linear ramp where a raised cosine was wanted, a gain read as a power rather
than an amplitude, a bound taken from the wrong side of the fade.

Why this header is worth a harness. Nothing in it can announce that it is
wrong. Every mutation below still returns a finite multiplier, still leaves the
phase alone, and still takes out the thing the box was drawn around. What
changes is how much of the rest of the recording comes back, and by how much
the repair missed the amount it was asked for, and neither of those is
something a person can hear as a fault rather than as "the repair tool".

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages elsewhere in
this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. A
harness weaker than the real test run reports gaps that are not there and hides
the ones that are.

WHAT THIS HARNESS CANNOT REACH, said here rather than left to be inferred: the
mask is only ever seen through Spectrogram, so a mutation whose whole effect is
below the resynthesis floor of about -130 dB is invisible to any test that goes
through analyse and synthesise. The checks that look at the frames directly,
rather than at the audio, exist for that reason.

    python3 Research/spectral-edit-mutations.py            all of them
    python3 Research/spectral-edit-mutations.py 3 11       just those two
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
    "-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined,float-cast-overflow",
    "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

TESTS = ["SpectralEditTest.cpp"]

HEADER = "SpectralEdit.h"

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- the shape of the edge, which is the whole argument for the file ----
    ('the ramp is a straight line rather than a raised cosine',
     'the mask joins the untouched material with a corner, which rings for the '
     'same reason a step does',
     '    return 0.5 - 0.5 * std::cos (SpectralEditDetail::pi * t);',
     '    return t;'),

    ('the ramp is a whole cycle of cosine rather than half',
     'the mask reaches full cover halfway along the fade and comes back down',
     '    return 0.5 - 0.5 * std::cos (SpectralEditDetail::pi * t);',
     '    return 0.5 - 0.5 * std::cos (2.0 * SpectralEditDetail::pi * t);'),

    ('the ramp runs the wrong way along the fade',
     'the mask is hardest at the far edge of the fade and clear at the region',
     '    const double t = 1.0 - distance / fade;',
     '    const double t = distance / fade;'),

    ('the ramp is squared',
     'a steeper approach to the region than the raised cosine it claims',
     '    return 0.5 - 0.5 * std::cos (SpectralEditDetail::pi * t);',
     '    return (0.5 - 0.5 * std::cos (SpectralEditDetail::pi * t)) '
     '* (0.5 - 0.5 * std::cos (SpectralEditDetail::pi * t));'),

    ('the distance to the region is measured with its sign',
     'everything on the far side of the region reads as inside the fade',
     '    const double distance = x < low ? low - x : x - high;',
     '    const double distance = x < low ? x - low : high - x;'),

    ('the fade is measured from the far edge of the region',
     'a region is widened by its own width instead of by its fade',
     '    const double distance = x < low ? low - x : x - high;',
     '    const double distance = x < low ? high - x : x - low;'),

    # ---- the box itself ----------------------------------------------------
    ('a region given back to front is not put back the right way round',
     'a box dragged up and to the left covers nothing at all',
     '    if (high < low)\n        std::swap (low, high);',
     '    if (false)\n        std::swap (low, high);'),

    ('the inside of the region is not fully covered',
     'the edge of the box is treated as the start of the fade',
     '    if (x >= low && x <= high)\n        return 1.0;',
     '    if (x > low && x < high)\n        return 1.0;'),

    ('no fade asked for means fully covered rather than nothing',
     'a region with no fade reaches across the whole plane',
     '    if (fade <= 0.0)\n        return 0.0;',
     '    if (fade <= 0.0)\n        return 1.0;'),

    ('a distance that is not a number is carried into the cosine',
     'a degenerate drag multiplies a NaN into somebody audio',
     '    if (! (distance < fade))\n        return 0.0;',
     '    if (distance > fade)\n        return 0.0;'),

    # ---- the amount the repair actually takes off --------------------------
    ('the gain is read as a power rather than an amplitude',
     'a repair asked for -18 dB delivers -36 dB',
     '    const double gain = ! (region.gain > 0.0) ? 0.0 : region.gain;',
     '    const double gain = ! (region.gain > 0.0) ? 0.0 : region.gain * region.gain;'),

    ('the gain is read as an amplitude where a power was meant',
     'a repair asked for -18 dB delivers -9 dB',
     '    const double gain = ! (region.gain > 0.0) ? 0.0 : region.gain;',
     '    const double gain = ! (region.gain > 0.0) ? 0.0 : std::sqrt (region.gain);'),

    ('the coverage is squared before it is applied',
     'the mask is the product of two ramps where one was wanted, so the fade is steeper '
     'than the one the edge was designed as',
     '    return 1.0 + coverage * (gain - 1.0);',
     '    return 1.0 + coverage * coverage * (gain - 1.0);'),

    ('the gain is applied straight rather than as a departure from one',
     'everything outside the region is silenced instead of left alone',
     '    return 1.0 + coverage * (gain - 1.0);',
     '    return coverage * gain;'),

    ('a gain above one is not a boost but a cut',
     'the multiplier is mirrored about one, so asking to lift a band pushes it down',
     '    return 1.0 + coverage * (gain - 1.0);',
     '    return 1.0 - coverage * (gain - 1.0);'),

    ('a gain that is not a number is passed on rather than taken as silence',
     'a NaN multiplier reaches the frame store',
     '    const double gain = ! (region.gain > 0.0) ? 0.0 : region.gain;',
     '    const double gain = region.gain < 0.0 ? 0.0 : region.gain;'),

    # ---- the two ramps meeting ---------------------------------------------
    ('the corners take the smaller of the two ramps rather than their product',
     'the mask is not smooth diagonally, which is what the comment claims it is',
     '    const double coverage = inTime * inFrequency;',
     '    const double coverage = std::min (inTime, inFrequency);'),

    ('the corners take the larger of the two ramps',
     'the mask reaches its full depth anywhere either ramp does, so the edit is a cross '
     'rather than a box',
     '    const double coverage = inTime * inFrequency;',
     '    const double coverage = std::max (inTime, inFrequency);'),

    ('the frequency ramp is dropped',
     'the edit covers every frequency for the stretch of time it was drawn over',
     '    const double coverage = inTime * inFrequency;',
     '    const double coverage = inTime;'),

    ('the time ramp is dropped',
     'the edit covers the whole clip at the frequencies it was drawn over',
     '    const double coverage = inTime * inFrequency;',
     '    const double coverage = inFrequency;'),

    ('the early out on the time ramp is removed',
     'a guard against a NaN frequency ramp reaching the product',
     '    if (inTime <= 0.0)\n        return 1.0;',
     '    if (false)\n        return 1.0;'),

    ('the time ramp is asked about the frequency',
     'the two axes are swapped at the one call that separates them',
     '''    const double inTime = spectralRegionCoverage (seconds, region.startSeconds, region.endSeconds,
                                                  std::max (0.0, region.timeFadeSeconds));''',
     '''    const double inTime = spectralRegionCoverage (hertz, region.startSeconds, region.endSeconds,
                                                  std::max (0.0, region.timeFadeSeconds));'''),

    # ---- which frames and bins are visited ---------------------------------
    ('the time fade is added rather than taken off the near edge',
     'the frames the time fade ramps over are never visited, so the edit has a hard '
     'edge in time',
     '    const double firstSecond = std::min (region.startSeconds, region.endSeconds) - timeFade;',
     '    const double firstSecond = std::min (region.startSeconds, region.endSeconds) + timeFade;'),

    ('the time fade is taken off rather than added to the far edge',
     'the frames at the end of the edit keep their fade unvisited',
     '    const double lastSecond = std::max (region.startSeconds, region.endSeconds) + timeFade;',
     '    const double lastSecond = std::max (region.startSeconds, region.endSeconds) - timeFade;'),

    ('the frequency fade is added rather than taken off the low edge',
     'the bins the low fade ramps over are never visited, so the edit has a hard edge '
     'at the bottom',
     '    const double lowHertz = std::min (region.lowHertz, region.highHertz) - frequencyFade;',
     '    const double lowHertz = std::min (region.lowHertz, region.highHertz) + frequencyFade;'),

    ('the frequency fade is taken off rather than added to the high edge',
     'the bins the high fade ramps over are never visited',
     '    const double highHertz = std::max (region.lowHertz, region.highHertz) + frequencyFade;',
     '    const double highHertz = std::max (region.lowHertz, region.highHertz) - frequencyFade;'),

    ('the near edge is rounded up rather than down',
     'the first frame of the fade is dropped',
     '    const int firstFrame = SpectralEditDetail::toIndex (std::floor (spectrogram.secondsToFrame (firstSecond)), numFrames);',
     '    const int firstFrame = SpectralEditDetail::toIndex (std::ceil (spectrogram.secondsToFrame (firstSecond)), numFrames);'),

    ('the far edge is rounded down rather than up',
     'the last bin of the fade is dropped',
     '    const int lastBin = SpectralEditDetail::toIndex (std::ceil (spectrogram.hertzToBin (highHertz)), numBins);',
     '    const int lastBin = SpectralEditDetail::toIndex (std::floor (spectrogram.hertzToBin (highHertz)), numBins);'),

    ('the last bin is left out of the loop',
     'the top of every edit is one bin short',
     '        for (int b = firstBin; b <= lastBin; ++b)',
     '        for (int b = firstBin; b < lastBin; ++b)'),

    ('the frame is multiplied by the gain at the wrong time',
     'every frame is masked as though it were the first',
     '        const double seconds = spectrogram.frameToSeconds (f);',
     '        const double seconds = spectrogram.frameToSeconds (0);'),

    ('the bin is masked by its index rather than its frequency',
     'the frequency axis of the mask is scaled by the bin spacing',
     '            bins[b] *= regionGainAt (region, seconds, spectrogram.binToHertz (b));',
     '            bins[b] *= regionGainAt (region, seconds, (double) b);'),

    ('the gain replaces the bin rather than scaling it',
     'the repair writes a real spectrum over the one it was given',
     '            bins[b] *= regionGainAt (region, seconds, spectrogram.binToHertz (b));',
     '            bins[b] = regionGainAt (region, seconds, spectrogram.binToHertz (b));'),

    # ---- the clamping on the way to an index -------------------------------
    ('the index is not clamped at the top',
     'a region above Nyquist reads and writes past the end of the frame',
     '    return position < last ? (int) position : count - 1;',
     '    return (int) position;'),

    ('the index is clamped after the conversion rather than before',
     'a position outside the range of an int is converted, which is undefined',
     '''        if (! (position > 0.0))
            return 0;

        const double last = (double) (count - 1);

        return position < last ? (int) position : count - 1;''',
     '''        const int index = (int) position;

        return index < 0 ? 0 : (index > count - 1 ? count - 1 : index);'''),

    ('a position that is not a number is let through',
     'a NaN frame index is converted to an int, which is undefined',
     '        if (! (position > 0.0))\n            return 0;',
     '        if (position < 0.0)\n            return 0;'),

    # ---- the guards at the top of the walk ---------------------------------
    ('an unprepared spectrogram is walked anyway',
     'the frame store is empty and every read is past its end',
     '    if (! spectrogram.isPrepared() || spectrogram.getNumFrames() <= 0)\n        return;',
     '    if (false)\n        return;'),

    ('a negative fade is not clamped to nothing before the bounds are taken',
     'a fade of minus one narrows the visited range inside the box it was drawn as',
     '    const double timeFade = std::max (0.0, region.timeFadeSeconds);',
     '    const double timeFade = region.timeFadeSeconds;'),

    ('only the first of several regions is applied',
     'a second repair in the same selection does nothing',
     '''    for (const auto& region : regions)
        applySpectralRegion (spectrogram, region);''',
     '''    for (const auto& region : regions)
    {
        applySpectralRegion (spectrogram, region);
        break;
    }'''),

    # ---- the guard this night's fault was in --------------------------------
    ("a box missing one edge is not refused",
     "exactly the fault this night found: the axis with an edge builds a ramp to "
     "within a ten thousandth of full depth and then drops to nothing at that edge",
     "    if (std::isnan (low) || std::isnan (high))\n        return 0.0;",
     "    if (std::isnan (low) && std::isnan (high))\n        return 0.0;"),

    ("the guard on a missing edge is removed altogether",
     "the header as it stood before this night",
     "    if (std::isnan (low) || std::isnan (high))\n        return 0.0;",
     "    if (false)\n        return 0.0;"),

    ("a box missing an edge is taken as fully covered",
     "a degenerate drag wipes the clip rather than leaving it alone",
     "    if (std::isnan (low) || std::isnan (high))\n        return 0.0;",
     "    if (std::isnan (low) || std::isnan (high))\n        return 1.0;"),

    ("the guard on a missing edge looks only at the high one",
     "a box whose LOW edge is missing turns the ramp into a comb, full depth every "
     "fade's width down the whole axis",
     "    if (std::isnan (low) || std::isnan (high))\n        return 0.0;",
     "    if (std::isnan (high))\n        return 0.0;"),

    ("the guard on a missing edge looks only at the low one",
     "the other half of the same guard",
     "    if (std::isnan (low) || std::isnan (high))\n        return 0.0;",
     "    if (std::isnan (low))\n        return 0.0;"),

    ("the guard refuses an edge that is not finite rather than not a number",
     "a selection dragged off the top of the display stops covering anything",
     "    if (std::isnan (low) || std::isnan (high))\n        return 0.0;",
     "    if (! std::isfinite (low) || ! std::isfinite (high))\n        return 0.0;"),

    # ---- the documented default --------------------------------------------
    ('the default gain takes the band out entirely',
     'the default is the one the comment above it says is rarely what is wanted',
     '    double gain = 0.125;',
     '    double gain = 0.0;'),
]

# Survivors that are a genuine no-op rather than a gap, with the reason.
# Anything surviving that is not in here is a gap in the test.
EXPECTED_SURVIVORS = {
    "the early out on the time ramp is removed":
        "its condition implies the product below it is zero, so taking it out reaches the "
        "same return by the same arithmetic. It was worth trying because an early out on a "
        "NaN would not be a no-op, and this one looks like one: it is not, because no "
        "coverage can be a NaN now that a box with an edge that is not a number is refused "
        "outright.",

    "the near edge is rounded up rather than down":
        "flooring the near edge is margin. The frame at the ceiling is the first one at or "
        "after the fade begins, so every frame with any coverage is already inside the walk "
        "and the one the floor adds is multiplied by one. Measured by "
        "Tests/SpectralEditProbe.cpp: exactly zero over 12643598 positions from regions "
        "dragged anywhere, and exactly zero over 747011 positions with the near edge aimed "
        "straight at a frame time at every fade of a microsecond or more. It is not exactly "
        "one at ANY fade: low - fade and the two conversions between seconds and frames are "
        "not exact inverses, so at a fade of a tenth of a picosecond a frame can sit one ulp "
        "inside the fade while the bound rounds it one ulp outside, worst departure 1.016e-09. "
        "An audit was right to ask for that distinction: the zero from random regions is a "
        "fact about where random regions land.",

    "the far edge is rounded down rather than up":
        "the same the other way round, and for the same reason: the bin at the floor is the "
        "last one at or below the top of the fade, so the bin the ceiling adds is outside it "
        "and is multiplied by one. Fewer positions to measure than the near edge, because the "
        "top of a fade is usually past Nyquist, where the floor and the ceiling clamp to the "
        "same bin.",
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
            print("%-10s %2d  %-62s  %s" % (verdict, index, name, detail))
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
            print("  GAP                  %2d  %s" % (r[0], r[1]))
            print("                           %s" % r[2])

    for r in anchor:
        print("  STALE ANCHOR         %2d  %s" % (r[0], r[1]))

    return 1 if unexpected or anchor else 0


if __name__ == "__main__":
    sys.exit(main())
