#!/usr/bin/env python3
"""
Mutation testing for the per insert time offset: Source/TrackOffset.h and the
text layer under it, against Tests/TrackOffsetTest.cpp and
Tests/ControlTextTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a sign the
wrong way round, a rounding written as a truncation, a clamp that caught one
end, a guard dropped, one direction of a window borrowing from the other. The
kind of thing somebody could write believing it.

Why it matters here. A time offset cannot announce that it is wrong. Every
fault in this header produces audio: the wrong amount of shift, the shift in
the wrong direction, or a clip edge quietly missing because the search window
did not look far enough. None of them errors, none of them clicks, and the
direction faults are the worst of the three, because a control that moves the
music the wrong way looks exactly like a control that works.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages elsewhere
in this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. A
harness weaker than the real test run reports gaps that are not there and hides
the ones that are.

WHAT THIS HARNESS CANNOT REACH, said here rather than left to be inferred.
Three things, and all three are named in the pull request for the auditor:

  * The engine's own call sites, in AudioEngine::renderAudioClips. The window
    is widened there, the per insert shift is resolved there, and the clip
    search compares against both. That loop needs JUCE and a device, so the
    nearest thing is the model of it in TrackOffsetTest, which drives the real
    functions over random mixers and asserts containment.
  * The slider in MixerComponent.h, which prints and parses through the two
    functions this harness does mutate but reaches them through JUCE.
  * The project file, in ProjectIO.cpp, which needs JUCE to parse XML at all.
    A missing reset between projects is the one of CLAUDE.md's four that
    survives testing, and nothing here can see it.

    python3 Research/track-offset-mutations.py            all of them
    python3 Research/track-offset-mutations.py 3 11       just those two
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

# Both, because the change spans two headers and the text layer is shared with
# every other figure in the mixer: a generalisation of the decibel parser that
# broke a decibel figure would be caught by the second of these and by nothing
# in the first.
TESTS = ["TrackOffsetTest.cpp", "ControlTextTest.cpp"]

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    # ---- the direction, which is the one that looks like a working control --
    ('the read is added rather than subtracted',
     'every offset moves the music the opposite way',
     'TrackOffset.h',
     '        return blockBeat - shiftInBeats;',
     '        return blockBeat + shiftInBeats;'),

    ('the shift is negated on its way to beats',
     'the same inversion one function earlier, where the window still agrees with itself',
     'TrackOffset.h',
     '        return (double) shiftSamples * beatsPerSample;',
     '        return -(double) shiftSamples * beatsPerSample;'),

    ('the offset is negated on its way to samples',
     'the control is its own inverse while compensation still works',
     'TrackOffset.h',
     '        const double samples = std::round (limited * 0.001 * sampleRate);',
     '        const double samples = -std::round (limited * 0.001 * sampleRate);'),

    # ---- the amount -------------------------------------------------------
    ('milliseconds are read as hundredths of a second',
     'every offset is ten times what was typed',
     'TrackOffset.h',
     '        const double samples = std::round (limited * 0.001 * sampleRate);',
     '        const double samples = std::round (limited * 0.01 * sampleRate);'),

    ('the trip back out of samples uses the wrong factor',
     'anything showing a sample count as time reads a tenth of it',
     'TrackOffset.h',
     '        return (double) samples * 1000.0 / sampleRate;',
     '        return (double) samples * 100.0 / sampleRate;'),

    ('the rate is divided rather than multiplied',
     'an offset means nothing at all, and means it differently at every rate',
     'TrackOffset.h',
     '        const double samples = std::round (limited * 0.001 * sampleRate);',
     '        const double samples = std::round (limited * 0.001 / sampleRate);'),

    # ---- the rounding -----------------------------------------------------
    ('the rounding is a truncation',
     'an offset early and the same offset late are different distances',
     'TrackOffset.h',
     '        const double samples = std::round (limited * 0.001 * sampleRate);',
     '        const double samples = std::trunc (limited * 0.001 * sampleRate);'),

    ('the rounding is a floor',
     'every offset is biased early by up to a sample, including an offset of none',
     'TrackOffset.h',
     '        const double samples = std::round (limited * 0.001 * sampleRate);',
     '        const double samples = std::floor (limited * 0.001 * sampleRate);'),

    # ---- the travel and the guards ----------------------------------------
    ('a figure that is not a figure is let through',
     'a hand edited project file makes a strip play nothing, with a number on its control',
     'TrackOffset.h',
     '        if (! (ms == ms))\n            return defaultMs;',
     '        if (false)\n            return defaultMs;'),

    ('the travel catches one end only',
     'an offset early is unbounded while an offset late stops where it should',
     'TrackOffset.h',
     '        return std::max (-limitMs, std::min (limitMs, ms));',
     '        return std::min (limitMs, ms);'),

    ('the travel is one sided',
     'every negative offset is flattened to none, so half the control does nothing',
     'TrackOffset.h',
     '        return std::max (-limitMs, std::min (limitMs, ms));',
     '        return std::max (0.0, std::min (limitMs, ms));'),


    # ---- the instrument half: which insert governs a channel's notes -------
    # No manufacturer documents this case, so a mutation here cannot be caught
    # by disagreeing with a reference. What catches them is the properties the
    # choice was made for, which is the whole reason TrackOffsetTest asserts
    # those rather than a second copy of the rule.
    ("a split channel's notes follow the channel's own insert",
     'the first bus naming a destination is ignored, so a split instrument never moves',
     'TrackOffset.h',
     '        if (firstBusInsert > 0)\n            return std::min (numInserts - 1, firstBusInsert);',
     '        if (false)\n            return std::min (numInserts - 1, firstBusInsert);'),

    ('a bus at its default destination is read as the master',
     'splitting a channel without routing it silently moves the channel to insert 0 time',
     'TrackOffset.h',
     '        if (firstBusInsert > 0)',
     '        if (firstBusInsert >= 0)'),

    ('an unsplit channel is governed by its first bus',
     'a routing that is not in circuit decides the timing of one that is',
     'TrackOffset.h',
     '        if (! splitsBuses || outputBuses <= 1)\n            return own;',
     '        if (false)\n            return own;'),

    ('one output bus counts as a split',
     'a channel with nothing to split is read through a bus destination it never uses',
     'TrackOffset.h',
     '        if (! splitsBuses || outputBuses <= 1)',
     '        if (! splitsBuses)'),

    ('the clamp is away from the master as well as into the rack',
     'a rack smaller than the studio ships returns an insert it does not have, which is what '
     'the mixer\'s own jlimit would do if it were handed one',
     'TrackOffset.h',
     '            return std::min (numInserts - 1, firstBusInsert);',
     '            return std::max (1, std::min (numInserts - 1, firstBusInsert));'),

    ('an empty rack resolves to an index',
     'the governing insert is read out of a rack with nothing in it',
     'TrackOffset.h',
     '        if (numInserts <= 0)\n            return 0;',
     '        if (false)\n            return 0;'),

    # ---- the instrument half: where an event lands in the block ------------
    ('an event is placed against the block rather than the shifted span',
     'the whole part sits a block away from where it should be, right only at no offset',
     'TrackOffset.h',
     '        const double into = (eventBeat - readStart) / beatsPerSample;',
     '        const double into = eventBeat / beatsPerSample;'),

    ('the placement is rounded rather than truncated',
     'every event moves by up to half a sample, including in a project with no offset',
     'TrackOffset.h',
     '        return firstSample + (int) limited;',
     '        return firstSample + (int) (limited + 0.5);'),

    ('the placement is one sample late',
     'every note in every part is a sample late, which no listener can hear and no check '
     'that compares a part against itself can see',
     'TrackOffset.h',
     '        return firstSample + (int) limited;',
     '        return firstSample + (int) limited + 1;'),

    ('the segment start is not added back',
     'a part is placed as though every segment began at the top of the block, so a loop '
     'wrap inside a block puts the second half of it on top of the first',
     'TrackOffset.h',
     '        return firstSample + (int) limited;',
     '        return (int) limited;'),

    ('the top of the segment is one past its last sample',
     'an event at the very end of a block is written one sample past the end of the buffer',
     'TrackOffset.h',
     '        const double limited = std::min (into, (double) (lastSample - firstSample));',
     '        const double limited = std::min (into, (double) (lastSample - firstSample + 1));'),

    ('the placement is not bounded above at all',
     'an event beyond the segment indexes past the end of the MIDI buffer',
     'TrackOffset.h',
     '        const double limited = std::min (into, (double) (lastSample - firstSample));',
     '        const double limited = into;'),

    ('a figure that is not a figure is cast',
     'a NaN beat from a hand edited project file is cast to an int, which is undefined, and '
     'TrackOffsetProbe.cpp carries where that goes on the audio thread',
     'TrackOffset.h',
     '        if (! (into >= 0.0))\n            return firstSample;',
     '        if (false)\n            return firstSample;'),

    ('a block in which no time passes divides by it',
     'a device that has not opened yet, or a tempo of nothing, divides by zero and casts '
     'the infinity that comes out',
     'TrackOffset.h',
     '        if (! (beatsPerSample > 0.0))\n            return firstSample;',
     '        if (false)\n            return firstSample;'),

    ('a segment whose end is before its start is trusted',
     'the clamp runs against a negative width and places the event before the segment',
     'TrackOffset.h',
     '        if (lastSample < firstSample)\n            return firstSample;',
     '        if (false)\n            return firstSample;'),

    # ---- the instrument half: the splice -----------------------------------
    ('a moved read releases nothing',
     'THE ONE NO MANUFACTURER DOCUMENTS. Nothing revisits the stretch of the part the read '
     'has just left, so a note off waiting in it never arrives and the note rings until the '
     'transport is next stopped',
     'TrackOffset.h',
     '        return previousShiftSamples != shiftSamples;',
     '        return false;'),

    ('a read is held to have moved whenever it is asked',
     'the release scan runs on every block of every project, whether or not anything moved',
     'TrackOffset.h',
     '        return previousShiftSamples != shiftSamples;',
     '        return true;'),

    ('the travel is not applied at all',
     'a figure from a file reaches the audio thread whatever it says',
     'TrackOffset.h',
     '        return std::max (-limitMs, std::min (limitMs, ms));',
     '        return ms;'),

    ('the clamp is applied to the wrong argument',
     'the travel is checked and then the unchecked figure is used',
     'TrackOffset.h',
     '        const double samples = std::round (limited * 0.001 * sampleRate);',
     '        const double samples = std::round (ms * 0.001 * sampleRate);'),

    ('an unopened device gives an offset anyway',
     'a NaN rate puts a NaN in the read position before a device is chosen',
     'TrackOffset.h',
     '        if (! (sampleRate > 0.0))\n            return 0;',
     '        if (false)\n            return 0;'),

    ('the trip back out of samples trusts the rate',
     'a figure shown before a device is open is a NaN or an infinity',
     'TrackOffset.h',
     '        if (! (sampleRate > 0.0))\n            return defaultMs;',
     '        if (false)\n            return defaultMs;'),

    # ---- the sum ----------------------------------------------------------
    ('the sum is clamped at zero',
     'every negative offset on an uncompensated insert does nothing, which is most of them',
     'TrackOffset.h',
     '        return compensationSamples + offsetSamples;',
     '        return std::max (0, compensationSamples + offsetSamples);'),

    ('the offset is subtracted from the compensation',
     'the control is inverted, and only on inserts that carry compensation',
     'TrackOffset.h',
     '        return compensationSamples + offsetSamples;',
     '        return compensationSamples - offsetSamples;'),

    ('the offset replaces the compensation',
     'setting an offset on a strip undoes its own plugin alignment',
     'TrackOffset.h',
     '        return compensationSamples + offsetSamples;',
     '        return offsetSamples;'),

    ('the compensation ignores the offset',
     'the control does nothing at all, silently',
     'TrackOffset.h',
     '        return compensationSamples + offsetSamples;',
     '        return compensationSamples;'),

    # ---- the search window, where a fault is silence ----------------------
    ('the window reaches forward by the latest insert',
     'the two directions are swapped, so both ends are wrong whenever any strip is offset',
     'TrackOffset.h',
     '        window.back    = std::max (window.back,    shiftSamples);\n'
     '        window.forward = std::max (window.forward, -shiftSamples);',
     '        window.back    = std::max (window.back,    -shiftSamples);\n'
     '        window.forward = std::max (window.forward, shiftSamples);'),

    ('the forward reach forgets the sign',
     'a strip moved early is searched for in the wrong direction and its clip edge is silence',
     'TrackOffset.h',
     '        window.forward = std::max (window.forward, -shiftSamples);',
     '        window.forward = std::max (window.forward, shiftSamples);'),

    ('the window never reaches forward',
     'exactly the behaviour before this change, which is the half the feature adds',
     'TrackOffset.h',
     '        window.forward = std::max (window.forward, -shiftSamples);',
     '        window.forward = 0;'),

    ('the window takes the last insert rather than the widest',
     'a mixer is searched by whatever insert 16 happens to be doing',
     'TrackOffset.h',
     '        window.back    = std::max (window.back,    shiftSamples);',
     '        window.back    = shiftSamples;'),

    ('the window reaches back by the smallest shift',
     'the compensation this studio has always had stops being searched for',
     'TrackOffset.h',
     '        window.back    = std::max (window.back,    shiftSamples);',
     '        window.back    = std::min (window.back,    shiftSamples);'),

    ('the window is short by a sample',
     'one sample of a clip edge goes missing, at both ends, whenever anything is shifted',
     'TrackOffset.h',
     '        window.back    = std::max (window.back,    shiftSamples);\n'
     '        window.forward = std::max (window.forward, -shiftSamples);',
     '        window.back    = std::max (window.back,    shiftSamples - 1);\n'
     '        window.forward = std::max (window.forward, -shiftSamples - 1);'),

    # ---- the text layer, shared with every other figure in the mixer ------
    ('the offset readout drops its sign',
     'late and early print identically, so the control cannot be read',
     'ControlText.h',
     '        std::snprintf (buffer, sizeof (buffer), "%+.2f", ms);',
     '        std::snprintf (buffer, sizeof (buffer), "%.2f", ms);'),

    ('the offset readout prints one decimal',
     'the control reads to a tenth of a millisecond, which is a null at 5 kHz',
     'ControlText.h',
     '        std::snprintf (buffer, sizeof (buffer), "%+.2f", ms);',
     '        std::snprintf (buffer, sizeof (buffer), "%+.1f", ms);'),

    ('the parser takes any unit',
     'a figure typed in seconds is read as milliseconds, a thousandth of what was asked for',
     'ControlText.h',
     '        if (! (tail.empty() || tail == unit))\n            return std::nullopt;',
     '        if (false)\n            return std::nullopt;'),

    ('the parser still insists on decibels',
     'the time field refuses the unit it prints',
     'ControlText.h',
     '        return parseFigure (text, "ms", -travelMs, travelMs);',
     '        return parseFigure (text, "db", -travelMs, travelMs);'),

    ('the offset parser is not symmetric',
     'an early offset cannot be typed, only dragged',
     'ControlText.h',
     '        return parseFigure (text, "ms", -travelMs, travelMs);',
     '        return parseFigure (text, "ms", 0.0, travelMs);'),

    ('the shared spelling of zero does nothing',
     'a figure a hair under zero prints a minus sign, on the trim and on the offset alike',
     'ControlText.h',
     '            if (c != \'0\')\n                return text;',
     '            if (c != \'0\')\n                return text;\n            (void) 0;'),

    ('the spelling of zero takes the sign off everything',
     'nothing visible, and the harness said otherwise until it was run: see EXPECTED_SURVIVORS',
     'ControlText.h',
     '            if (c < \'0\' || c > \'9\')\n                return text;        // not a plain printed figure: leave it alone',
     '            if (c < \'0\' || c > \'9\')\n                break;'),

    ('the spelling of zero accepts an empty string',
     'nothing visible, which is why it is here: it is the line a mutation run should refuse to credit',
     'ControlText.h',
     '        if (digits == 0)\n            return text;',
     '        if (false)\n            return text;'),
]

EXPECTED_SURVIVORS = {
    'a read is held to have moved whenever it is asked':
        'PREDICTED, THEN REPORTED CAUGHT, THEN MEASURED PROPERLY, and the middle step is the '
        'part worth keeping. Saying the read has moved makes AudioEngine::scheduleMidi call '
        'releaseStaleClipNotes on every block, and that function releases only what the part '
        'no longer holds at the read position, so on a block where nothing moved every '
        'sounding note is still held and nothing is released: the output is identical. The '
        'first run of this harness after the mutation was added reported CAUGHT, and it was '
        'not caught. TrackOffsetTest "did not finish": the extra scan is per block inside a '
        'model that was stepping through four seconds of lead and eight of tail at a sixteen '
        'sample block, so the mutation made the TEST slow enough to pass the 240 second '
        'timeout. A verdict of CAUGHT that is really a timeout is a harness lying in the '
        'direction that feels safe, which is the worse direction. The timelines in that '
        'section are a second of lead and a second and a half of tail now, for that reason '
        'as much as for the suite, and the mutation survives as predicted. '
        'And the price it buys is smaller than the first version of this paragraph claimed: '
        'the arrangement scan is behind HoldPedal::needsNoteOff, a single byte test, so the '
        'cost is sixteen by a hundred and twenty eight byte tests per block plus a scan '
        'proportional to the notes actually sounding, not to 2048 of them. An audit measured '
        'that too. It is still a cost on the audio thread under the graph lock, nothing in '
        'Tests/ can see a cost, and the check that would catch it is a profile',

    'the shared spelling of zero does nothing':
        'the replacement is the same two lines with a null statement after them, so it is '
        'a deliberate no-op kept as a control on the harness: a run that reports it caught '
        'is a run whose verdicts cannot be trusted',

    'the spelling of zero takes the sign off everything':
        'MEASURED, after the first version of this file both anchored it wrongly and '
        'predicted the wrong consequence. The anchor had four spaces before a trailing '
        'comment where the header has eight, so it was never applied to anything and the '
        'harness returned 1 on a stale anchor: an audit ran the script and found it. With '
        'the anchor fixed it survives, and it survives because `break` leaves `digits` at '
        'zero for any string holding a non-digit, so the guard below returns the text '
        'unchanged. The only strings that would differ carry an exponent and all-zero '
        'digits, such as -0.0e5, and neither printer in the header can emit one. So the '
        'predicted "every negative figure loses its sign" was false',

    'the spelling of zero accepts an empty string':
        'MEASURED, and the reason first written here was false in its second half. It said '
        'removing the guard changes nothing for an empty string and nothing at all for a '
        'non-empty one. The first half holds: no characters, so the loop never runs and '
        '`text[0]` is never reached. The second does not: a sign-only string is non-empty '
        'and loses its sign, "+" becoming "" and "+-" becoming "-". The guard is load '
        'bearing, and what makes the mutation invisible is that no printer in the header '
        'can emit a sign-only string, which is a different argument from the one that was '
        'written down. That distinction is the whole of CLAUDE.md\'s note about the tuner: '
        'a correct verdict reached through an argument that does not hold is how a fault '
        'survives the next reader',
}


def run_one(index):
    name, breaks, header, old, new = MUTATIONS[index]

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
            print("%-10s %2d  %-52s  %s" % (verdict, index, name, detail))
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
