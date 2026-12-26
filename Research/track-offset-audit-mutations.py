#!/usr/bin/env python3
"""
A SECOND mutation run over the per insert time offset, for the audit of #132
rather than for the change itself: Source/TrackOffset.h and the shared text
layer under it, against Tests/TrackOffsetTest.cpp and Tests/ControlTextTest.cpp.

Research/track-offset-mutations.py is the author's own run and is not repeated
here. This file deliberately aims somewhere else: at the lines that run never
had a breakage pointed at them. The reason for keeping the two separate rather
than extending the first is CLAUDE.md's rule that the auditor must not be the
author, and a harness is an argument as much as the code is: a run that reuses
the author's choice of what to break inherits the author's idea of what could
go wrong.

So what is aimed at here is:

  * the second clamp in `samplesFor`, the one in samples, which the author's
    run never touched and which the header itself calls a guard against a
    future rate
  * the rounding in the one direction the author's run left out, which is the
    one that is wrong only for negative figures
  * `millisecondsFor`, which has no caller anywhere in Source and is therefore
    held up by the test alone
  * each direction of the search window on its own, rather than both at once:
    the author's run broke them together, and a window short in one direction
    is the half of the fault that is harder to see
  * `Window`'s own defaults, which decide what an unshifted mixer asks for
  * `limitMs`, the published travel, which no assertion in the suite pins
  * `oneSpellingOfZero`'s two signs separately, because that function was
    generalised out of the decibel printer by this change and the positive
    half of it is the half a test is likely to have forgotten

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records four breakages elsewhere in this project
that looked like they survived and were every one of them an out of bounds read
that only the sanitized suite catches.

    python3 Research/track-offset-audit-mutations.py            all of them
    python3 Research/track-offset-audit-mutations.py 3 11       just those two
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

TESTS = ["TrackOffsetTest.cpp", "ControlTextTest.cpp"]

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    # ---- the second clamp, the one in samples ------------------------------
    ('the ceiling in samples is dropped',
     'nothing today, because the clamp in milliseconds already bounds it: see EXPECTED_SURVIVORS',
     'TrackOffset.h',
     '        return (int) std::max (-ceiling, std::min (ceiling, samples));',
     '        return (int) samples;'),

    ('the ceiling in samples is half the travel',
     'every offset past a quarter of a second is silently flattened to a quarter of a second',
     'TrackOffset.h',
     '        const double ceiling = std::round (limitMs * 0.001 * sampleRate);',
     '        const double ceiling = std::round (limitMs * 0.0005 * sampleRate);'),

    ('the ceiling in samples is applied upside down',
     'every offset becomes the opposite end of the travel',
     'TrackOffset.h',
     '        return (int) std::max (-ceiling, std::min (ceiling, samples));',
     '        return (int) std::min (-ceiling, std::max (ceiling, samples));'),

    ('the ceiling in samples catches the late end only',
     'an offset early is unbounded in samples while an offset late is bounded',
     'TrackOffset.h',
     '        return (int) std::max (-ceiling, std::min (ceiling, samples));',
     '        return (int) std::min (ceiling, samples);'),

    # ---- the rounding, in the direction the author's run left out ----------
    ('the rounding is a ceiling',
     'every offset is biased late by up to a sample, including an offset of none',
     'TrackOffset.h',
     '        const double samples = std::round (limited * 0.001 * sampleRate);',
     '        const double samples = std::ceil (limited * 0.001 * sampleRate);'),

    ('the rounding is away from zero',
     'a figure too small to act on acts anyway, in both directions',
     'TrackOffset.h',
     '        const double samples = std::round (limited * 0.001 * sampleRate);',
     '        const double samples = limited < 0.0 ? std::floor (limited * 0.001 * sampleRate)\n'
     '                                            : std::ceil (limited * 0.001 * sampleRate);'),

    # ---- the guards, inverted rather than removed -------------------------
    ('the figure guard is inverted',
     'every ordinary figure reads as no offset and a NaN is the only one that passes',
     'TrackOffset.h',
     '        if (! (ms == ms))\n            return defaultMs;',
     '        if (ms == ms)\n            return defaultMs;'),

    ('a figure that is not a figure reads as the end of the travel',
     'a hand edited project file opens a strip at half a second of shift',
     'TrackOffset.h',
     '        if (! (ms == ms))\n            return defaultMs;',
     '        if (! (ms == ms))\n            return limitMs;'),

    ('the rate guard admits a rate of zero',
     'nothing, because a rate of zero multiplies through to zero: see EXPECTED_SURVIVORS',
     'TrackOffset.h',
     '        if (! (sampleRate > 0.0))\n            return 0;',
     '        if (! (sampleRate >= 0.0))\n            return 0;'),

    # ---- millisecondsFor, which no caller in Source holds up ---------------
    ('the trip back out of samples is negated',
     'any readout of a sample count shows the opposite direction to the control',
     'TrackOffset.h',
     '        return (double) samples * 1000.0 / sampleRate;',
     '        return -(double) samples * 1000.0 / sampleRate;'),

    ('the trip back out of samples multiplies by the rate',
     'a sample count reads as an absurd figure, and a different one at every rate',
     'TrackOffset.h',
     '        return (double) samples * 1000.0 / sampleRate;',
     '        return (double) samples * sampleRate / 1000.0;'),

    ('the trip back out of samples loses the rate',
     'a sample count means the same time at every rate, which is the fault the storage avoids',
     'TrackOffset.h',
     '        return (double) samples * 1000.0 / sampleRate;',
     '        return (double) samples * 1000.0 / 48000.0;'),

    # ---- the read, dropped rather than inverted ---------------------------
    ('the read ignores the shift',
     'the control does nothing at all, and the window still widens for it',
     'TrackOffset.h',
     '        return blockBeat - shiftInBeats;',
     '        return blockBeat;'),

    ('the shift is not converted to beats',
     'the shift is read as a number of beats rather than of samples, so it is enormous',
     'TrackOffset.h',
     '        return (double) shiftSamples * beatsPerSample;',
     '        return (double) shiftSamples;'),

    ('the shift divides by the tempo rather than multiplying',
     'the amount is wrong by the square of the tempo and wrong the other way at every rate',
     'TrackOffset.h',
     '        return (double) shiftSamples * beatsPerSample;',
     '        return beatsPerSample != 0.0 ? (double) shiftSamples / beatsPerSample : 0.0;'),

    # ---- the window, one direction at a time ------------------------------
    ('the window never reaches back',
     'the compensation this studio has always searched for stops being searched for',
     'TrackOffset.h',
     '        window.back    = std::max (window.back,    shiftSamples);',
     '        window.back    = 0;'),

    ('the window is short by a sample reaching back only',
     'one sample off the back edge of a clip on the latest strip, and nothing else',
     'TrackOffset.h',
     '        window.back    = std::max (window.back,    shiftSamples);',
     '        window.back    = std::max (window.back,    shiftSamples - 1);'),

    ('the window is short by a sample reaching forward only',
     'one sample off the front edge of a clip on the earliest strip, and nothing else',
     'TrackOffset.h',
     '        window.forward = std::max (window.forward, -shiftSamples);',
     '        window.forward = std::max (window.forward, -shiftSamples - 1);'),

    ('the window reaches forward by the size of any shift',
     'nothing audible, because a window too wide only reads clips it then rejects per sample',
     'TrackOffset.h',
     '        window.forward = std::max (window.forward, -shiftSamples);',
     '        window.forward = std::max (window.forward, shiftSamples < 0 ? -shiftSamples : shiftSamples);'),

    ('an unshifted window starts a sample short',
     'one sample off every clip edge in a mixer that has no offsets at all',
     'TrackOffset.h',
     '        int back    = 0;    // extra beats to look at below the block\'s lowest',
     '        int back    = -1;   // extra beats to look at below the block\'s lowest'),

    ('an unshifted window starts a sample short the other way',
     'one sample off the front of every clip in a mixer that has no offsets at all',
     'TrackOffset.h',
     '        int forward = 0;    // extra beats to look at above the block\'s highest',
     '        int forward = -1;   // extra beats to look at above the block\'s highest'),

    # ---- the sum ----------------------------------------------------------
    ('the shift is always nothing',
     'neither the compensation nor the offset reaches the read, so every strip plays unaligned',
     'TrackOffset.h',
     '        return compensationSamples + offsetSamples;',
     '        return 0;'),

    # ---- the published travel ---------------------------------------------
    ('the travel is a twentieth of what the header publishes',
     'a Haas double at twenty five milliseconds can no longer be typed, and the header still says it can',
     'TrackOffset.h',
     '    inline constexpr double limitMs = 500.0;',
     '    inline constexpr double limitMs = 25.0;'),

    ('the travel is ten times what the header publishes',
     'a figure typed by accident can push a clip out of the part of the song anybody is listening to',
     'TrackOffset.h',
     '    inline constexpr double limitMs = 500.0;',
     '    inline constexpr double limitMs = 5000.0;'),

    # ---- the text layer, generalised out of the decibel printer -----------
    ('the printed offset is a tenth of its figure',
     'every readout shows a tenth of what the control is set to',
     'ControlText.h',
     '        std::snprintf (buffer, sizeof (buffer), "%+.2f", ms);',
     '        std::snprintf (buffer, sizeof (buffer), "%+.2f", ms * 0.1);'),

    ('the one spelling of zero keeps a leading plus',
     'a positive zero prints as +0.00 and +0.0, on the offset and on the trim alike',
     'ControlText.h',
     '        return text[0] == \'+\' || text[0] == \'-\' ? text.substr (1) : text;',
     '        return text[0] == \'-\' ? text.substr (1) : text;'),

    ('the one spelling of zero keeps a leading minus',
     'a negative zero prints as -0.00 and -0.0, which is the case the guard was written for',
     'ControlText.h',
     '        return text[0] == \'+\' || text[0] == \'-\' ? text.substr (1) : text;',
     '        return text[0] == \'+\' ? text.substr (1) : text;'),

    ('the offset parser refuses a late figure past nothing',
     'only an early offset can be typed, and the slider is the only way to the other half',
     'ControlText.h',
     '        return parseFigure (text, "ms", -travelMs, travelMs);',
     '        return parseFigure (text, "ms", -travelMs, 0.0);'),

    # ---- the two span tests, moved into the header by this audit ----------
    ('the cheap test refuses a clip starting on the block\'s last beat',
     'one sample of the front edge of a clip goes silent, and only when it starts there',
     'TrackOffset.h',
     '        return clipEnd > lowestBeat && clipStart <= highestBeat;',
     '        return clipEnd > lowestBeat && clipStart < highestBeat;'),

    ('the cheap test keeps a clip ending on the block\'s first beat',
     'nothing audible: a clip the per sample test will reject anyway is searched',
     'TrackOffset.h',
     '        return clipEnd > lowestBeat && clipStart <= highestBeat;',
     '        return clipEnd >= lowestBeat && clipStart <= highestBeat;'),

    ('the cheap test needs only one end to agree',
     'every clip in the project is read per sample, at every block, forever',
     'TrackOffset.h',
     '        return clipEnd > lowestBeat && clipStart <= highestBeat;',
     '        return clipEnd > lowestBeat || clipStart <= highestBeat;'),

    ('the cheap test is written as the refusal it replaced',
     'exactly what shipped: a NaN window lets every clip through to the read',
     'TrackOffset.h',
     '        return clipEnd > lowestBeat && clipStart <= highestBeat;',
     '        return ! (clipEnd <= lowestBeat || clipStart > highestBeat);'),

    ('the per sample test drops a beat on a clip\'s start',
     'the first sample of every clip is silent, at every offset including none',
     'TrackOffset.h',
     '        return beat >= clipStart && beat < clipEnd;',
     '        return beat > clipStart && beat < clipEnd;'),

    ('the per sample test takes a beat on a clip\'s end',
     'a comp join is read from both takes for one sample, which is a click at every join',
     'TrackOffset.h',
     '        return beat >= clipStart && beat < clipEnd;',
     '        return beat >= clipStart && beat <= clipEnd;'),

    ('the per sample test is written as the refusal it replaced',
     'exactly what shipped: a NaN read position is accepted and handed to the clip read',
     'TrackOffset.h',
     '        return beat >= clipStart && beat < clipEnd;',
     '        return ! (beat < clipStart || beat >= clipEnd);'),

    ('the offset parser clamps to a tenth of the travel',
     'a figure typed from a neighbouring strip\'s readout is not the figure that arrives',
     'ControlText.h',
     '        return parseFigure (text, "ms", -travelMs, travelMs);',
     '        return parseFigure (text, "ms", -0.1 * travelMs, 0.1 * travelMs);'),
]

EXPECTED_SURVIVORS = {
    'the ceiling in samples is dropped':
        'MEASURED. `clampMs` has already bounded the figure to the travel by the time the '
        'round happens, so `samples` cannot exceed `round(limitMs * 0.001 * rate)`, which '
        'is the ceiling itself. The header says exactly this: it is a guard against a '
        'future rate and not against anything reachable today. Recorded rather than '
        'closed, because the only test that could catch it would have to assert on a code '
        'path no caller can reach',

    'the rate guard admits a rate of zero':
        'MEASURED, and the reason is arithmetic rather than a gap. A rate of zero that '
        'gets past the guard multiplies through to a figure of zero samples and a ceiling '
        'of zero, so the answer is the zero the guard returns. A negative rate and a NaN '
        'rate are both still refused, because `!(x >= 0.0)` is true for a NaN and for '
        'anything below zero. So the mutation changes the route to the answer and not the '
        'answer',

    # 'the window reaches forward by the size of any shift' was PREDICTED here as
    # a no-op and was CAUGHT, and the wrong prediction is kept rather than
    # deleted because it is the same mistake this audit's main finding is about:
    # a verdict reached from an argument that does not hold. The argument was
    # that a window wider than it needs to be changes no sample, which is true.
    # What it missed is that section 1 of TrackOffsetTest asserts the window is
    # EXACTLY the old `widestClipDelay` loop when no offsets are set, so a
    # forward reach that fires on a positive compensation is caught by an
    # identity check rather than by the containment check it was reasoned
    # about. Tightness is pinned where it matters and not in general.

    'the ceiling in samples catches the late end only':
        'MEASURED, and the same unreachable clamp as index 0 seen from one end. `clampMs` '
        'has already bounded the figure to the travel, so `samples` is never below '
        '-ceiling either, and dropping the lower half of a clamp that cannot fire is still '
        'a clamp that cannot fire. Recorded with index 0 rather than closed separately',
}


def run_one(index):
    name, breaks, header, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # The whole of Source is copied and the mutation applied in the copy.
        # A quoted include resolves against the directory of the file doing the
        # including before it looks at any -I path, so a single mutated header
        # ahead of the real tree would be silently ignored: that has already
        # made one harness in this directory report a clean result it had not
        # measured.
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
                return (index, name, breaks, "NO BUILD",
                        (compiled.stderr.strip().splitlines() or [""])[-1])

            try:
                ran = subprocess.run([binary], capture_output=True, text=True,
                                     timeout=240, env=env)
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
            print("%-10s %2d  %-56s  %s" % (verdict, index, name, detail))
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
