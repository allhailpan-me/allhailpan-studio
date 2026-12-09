#!/usr/bin/env python3
"""
Mutation testing for Source/RecordAlign.h against Tests/RecordAlignTest.cpp.

Each mutation is one deliberate, individually plausible mistake: the kind of
thing somebody could write believing it, not a random character swap. Several
of them are not inventions at all. CLAUDE.md records four faults in the code
this header replaced, all four of which shipped in releases, and three of them
are reproduced below by name:

    "wrap boundaries left where the transport wrapped"   lost the last
        milliseconds of every loop pass but the final one
    "the head is dropped rather than kept"               the first version's
        behaviour, which aligns the take and puts the attack beyond recovery
    "no engine latency in the offset"                    a lookahead limiter on
        the master put every take late again

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived,
and every one of them was an out of bounds read that the sanitized suite
catches and a plain -O2 build does not. Several below are that shape: the
passes decide the range of a capture buffer that Recorder.h then copies out of,
so a pass reaching past the end of the capture is an out of bounds read in live
code and not merely a wrong number.

A mutation whose anchor text no longer appears exactly once in the header is
reported as a stale ANCHOR and fails the run. It is not counted as a survivor.
That guard is here because of what happened to the meter tap harness in #109:
it reported 35 of 35 while four of its mutations had silently become no-ops
after a reword, and an unmutated file compiles clean and passes, which the
harness printed as SURVIVED, the strongest possible result.

    python3 Research/record-align-mutations.py            all of them
    python3 Research/record-align-mutations.py 12 13      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "RecordAlign.h")
TEST = os.path.join(ROOT, "Tests", "RecordAlignTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

# Pulled out because three mutations share it and it is long. The subtraction
# is in doubles rather than ints on purpose; see the comment above it in the
# header.
NEWLINE = ("        const double beatShift  = ((double) frameShift"
           " - (double) offsetSamples) * beatsPerSample;")

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- claimedRoundTripSamples: what the driver claimed, with the floor ----

    ("no two buffer floor",
     "a driver that answers for one direction only is believed to be instant on the other",
     """        return std::max (AudioDefaults::roundTripSamples (f.inputLatency,
                                                          f.outputLatency,
                                                          f.bufferSize),
                         2 * std::clamp (f.bufferSize, 0,
                                         AudioDefaults::maxLatencySamples));""",
     """        return AudioDefaults::roundTripSamples (f.inputLatency,
                                               f.outputLatency,
                                               f.bufferSize);"""),

    ("floor at one buffer",
     "the round trip floors at one period where two directions need two",
     "                         2 * std::clamp (f.bufferSize, 0,",
     "                         1 * std::clamp (f.bufferSize, 0,"),

    ("round trip floor is a ceiling",
     "max read as min, so the buffer caps the claim instead of flooring it",
     "        return std::max (AudioDefaults::roundTripSamples (f.inputLatency,",
     "        return std::min (AudioDefaults::roundTripSamples (f.inputLatency,"),

    ("the buffer is not clamped inside the floor",
     "a hostile buffer size doubled before it is bounded, which overflows an int",
     "                         2 * std::clamp (f.bufferSize, 0,\n                                         AudioDefaults::maxLatencySamples));",
     "                         2 * f.bufferSize);"),

    ("negative buffer size trusted",
     "a hostile buffer size reaching the floor arithmetic",
     "                         2 * std::clamp (f.bufferSize, 0,\n                                         AudioDefaults::maxLatencySamples));",
     "                         2 * std::clamp (f.bufferSize, -AudioDefaults::maxLatencySamples,\n                                         AudioDefaults::maxLatencySamples));"),

    # ---- captureOffsetSamples: the audio answer ----

    ("no engine latency in the offset",
     "the studio's own compensation left out, which is the shipped fault the header names first",
     """        const int roundTrip = claimedRoundTripSamples (f);

        const int engine = std::clamp (f.engineLatency, 0, AudioDefaults::maxLatencySamples);""",
     """        const int roundTrip = claimedRoundTripSamples (f);

        const int engine = 0;"""),

    ("engine latency not clamped",
     "a negative engine figure pulling the take later",
     """        const int roundTrip = claimedRoundTripSamples (f);

        const int engine = std::clamp (f.engineLatency, 0, AudioDefaults::maxLatencySamples);""",
     """        const int roundTrip = claimedRoundTripSamples (f);

        const int engine = f.engineLatency;"""),

    ("audio trim sign flipped",
     "a positive trim pushing takes later instead of pulling them earlier",
     "        return std::clamp (roundTrip + engine + trim,",
     "        return std::clamp (roundTrip + engine - trim,"),

    ("audio trim dropped",
     "the user's measured correction ignored entirely",
     "        return std::clamp (roundTrip + engine + trim,",
     "        return std::clamp (roundTrip + engine,"),

    ("audio sample rate not capped",
     "a hostile sample rate in the milliseconds to samples conversion",
     """            trim = (int) std::lround (std::clamp (f.trimMs, minTrimMs, maxTrimMs)
                                      * std::min (f.sampleRate, 768000.0) / 1000.0);""",
     """            trim = (int) std::lround (std::clamp (f.trimMs, minTrimMs, maxTrimMs)
                                      * f.sampleRate / 1000.0);"""),

    ("audio trim bounds not applied",
     "a settings file's trim of ten seconds reaching the offset",
     """            trim = (int) std::lround (std::clamp (f.trimMs, minTrimMs, maxTrimMs)
                                      * std::min (f.sampleRate, 768000.0) / 1000.0);""",
     """            trim = (int) std::lround (f.trimMs
                                      * std::min (f.sampleRate, 768000.0) / 1000.0);"""),

    ("audio NaN trim reaches the conversion",
     "lround of a NaN, which is undefined behaviour rather than a wrong answer",
     """        if (std::isfinite (f.trimMs) && f.sampleRate > 0.0)
            trim = (int) std::lround (std::clamp (f.trimMs, minTrimMs, maxTrimMs)""",
     """        if (f.sampleRate > 0.0)
            trim = (int) std::lround (std::clamp (f.trimMs, minTrimMs, maxTrimMs)"""),

    ("audio offset not clamped",
     "the sum of three hostile figures returned unbounded",
     """        return std::clamp (roundTrip + engine + trim,
                           -AudioDefaults::maxLatencySamples, AudioDefaults::maxLatencySamples);""",
     """        return roundTrip + engine + trim;"""),

    ("audio trim truncated not rounded",
     "truncation towards zero in place of nearest, a half sample either way",
     """            trim = (int) std::lround (std::clamp (f.trimMs, minTrimMs, maxTrimMs)
                                      * std::min (f.sampleRate, 768000.0) / 1000.0);""",
     """            trim = (int) (std::clamp (f.trimMs, minTrimMs, maxTrimMs)
                                      * std::min (f.sampleRate, 768000.0) / 1000.0);"""),

    # ---- claimedOutputSamples: the output half, for a MIDI note ----

    ("no floor on the output half",
     "a silent driver's zero output latency read as instant on the way out",
     "        return std::max (reported, oneBuffer);",
     "        return reported;"),

    ("output floor is a ceiling",
     "max read as min on the output half",
     "        return std::max (reported, oneBuffer);",
     "        return std::min (reported, oneBuffer);"),

    ("output half floors at two buffers",
     "one direction given the round trip's floor, which the header says is not half of it",
     "        const int oneBuffer = std::clamp (f.bufferSize, 0, AudioDefaults::maxLatencySamples);",
     "        const int oneBuffer = 2 * std::clamp (f.bufferSize, 0, AudioDefaults::maxLatencySamples);"),

    ("reported output clamped at zero",
     "the lower bound of the believable range raised to zero",
     """        const int reported = std::clamp (f.outputLatency,
                                         -AudioDefaults::maxLatencySamples,
                                         AudioDefaults::maxLatencySamples);""",
     """        const int reported = std::clamp (f.outputLatency,
                                         0,
                                         AudioDefaults::maxLatencySamples);"""),

    # ---- midiCaptureOffsetSamples: the MIDI answer ----

    ("midi trim not halved",
     "the whole unattributed residual put in front of a note, against the split convention",
     "            trim = (int) std::lround (0.5 * std::clamp (f.trimMs, minTrimMs, maxTrimMs)",
     "            trim = (int) std::lround (1.0 * std::clamp (f.trimMs, minTrimMs, maxTrimMs)"),

    ("midi trim quartered",
     "a quarter of the residual rather than the published half",
     "            trim = (int) std::lround (0.5 * std::clamp (f.trimMs, minTrimMs, maxTrimMs)",
     "            trim = (int) std::lround (0.25 * std::clamp (f.trimMs, minTrimMs, maxTrimMs)"),

    ("midi trim sign flipped",
     "a positive trim pushing notes later",
     "        return std::clamp (output + engine + block + midiIn + trim,",
     "        return std::clamp (output + engine + block + midiIn - trim,"),

    ("the collector's block dropped",
     "the one block MidiMessageCollector anchors to the drain instant, which the engine's comment did not have",
     "        return std::clamp (output + engine + block + midiIn + trim,",
     "        return std::clamp (output + engine + midiIn + trim,"),

    ("the collector's block doubled",
     "two blocks where the collector lags by one",
     "        return std::clamp (output + engine + block + midiIn + trim,",
     "        return std::clamp (output + engine + 2 * block + midiIn + trim,"),

    ("midi takes the whole round trip",
     "the audio input converter put in front of a note that never passes through one",
     "        const int output = claimedOutputSamples (f);",
     "        const int output = claimedRoundTripSamples (f);"),

    ("midi engine dropped",
     "the studio's own compensation left out of the MIDI answer only",
     "        return std::clamp (output + engine + block + midiIn + trim,",
     "        return std::clamp (output + block + midiIn + trim,"),

    ("negative midi input latency trusted",
     "a hostile settings figure pulling notes earlier without limit",
     "        const int midiIn = std::clamp (f.midiInputLatency, 0, AudioDefaults::maxLatencySamples);",
     "        const int midiIn = f.midiInputLatency;"),

    ("midi NaN trim reaches the conversion",
     "lround of a NaN on the MIDI path",
     """        if (std::isfinite (f.trimMs) && f.sampleRate > 0.0)
            trim = (int) std::lround (0.5 * std::clamp (f.trimMs, minTrimMs, maxTrimMs)""",
     """        if (f.sampleRate > 0.0)
            trim = (int) std::lround (0.5 * std::clamp (f.trimMs, minTrimMs, maxTrimMs)"""),

    ("midi offset not clamped",
     "five hostile figures summed and returned unbounded",
     """        return std::clamp (output + engine + block + midiIn + trim,
                           -AudioDefaults::maxLatencySamples, AudioDefaults::maxLatencySamples);""",
     """        return output + engine + block + midiIn + trim;"""),

    ("midi block not clamped",
     "a hostile buffer size reaching the MIDI sum",
     "        const int block = std::clamp (f.bufferSize, 0, AudioDefaults::maxLatencySamples);",
     "        const int block = f.bufferSize;"),

    ("trim bounds halved",
     "the fifty milliseconds either way the header argues for cut to twenty five",
     "    inline constexpr double maxTrimMs =  50.0;",
     "    inline constexpr double maxTrimMs =  25.0;"),

    # ---- placeMidiEvent ----

    ("event moved the wrong way",
     "the offset added instead of subtracted, so every note lands twice as late",
     "        const double corrected = rawBeat - offsetBeats;",
     "        const double corrected = rawBeat + offsetBeats;"),

    ("event not moved at all",
     "the correction dropped, which is an uncompensated MIDI capture",
     "        const double corrected = rawBeat - offsetBeats;",
     "        const double corrected = rawBeat;"),

    ("a non finite beat is kept",
     "a NaN transport position published as a note position",
     """        if (! std::isfinite (corrected))
            return {};""",
     """        if (! std::isfinite (0.0))
            return {};"""),

    ("the record point clamp dropped",
     "a pushed downbeat landing before the record point, where finishRecording drops it",
     "        if (std::isfinite (recordStartBeat) && corrected < recordStartBeat)",
     "        if (std::isfinite (recordStartBeat) && corrected < -1.0e300)"),

    ("an early event is dropped, as Ardour does",
     "the behaviour the header argues at length against: the pushed downbeat is gone",
     "            return { true, recordStartBeat };",
     "            return {};"),

    ("the record point clamp uses <=",
     "a note exactly on the record point taking the clamped path",
     "        if (std::isfinite (recordStartBeat) && corrected < recordStartBeat)",
     "        if (std::isfinite (recordStartBeat) && corrected <= recordStartBeat)"),

    ("the record point finite guard dropped",
     "a NaN record point reaching the comparison",
     "        if (std::isfinite (recordStartBeat) && corrected < recordStartBeat)",
     "        if (corrected < recordStartBeat)"),

    # ---- passes: where the loop recording is cut ----

    ("frame shift takes the negative offset too",
     "a negative offset read as frames to drop, which there is no way to do backwards",
     "        const int    frameShift = std::max (0, offsetSamples);",
     "        const int    frameShift = offsetSamples;"),

    ("beat shift sign flipped",
     "a negative offset moving the take earlier rather than later",
     NEWLINE,
     "        const double beatShift  = ((double) offsetSamples - (double) frameShift) * beatsPerSample;"),

    ("beat shift dropped",
     "a negative offset doing nothing at all",
     NEWLINE,
     "        const double beatShift  = 0.0 * (double) offsetSamples * beatsPerSample;"),

    ("beat shift subtracted as ints",
     "the int form of the one subtraction that can see a hostile offset, undefined at INT_MIN",
     NEWLINE,
     "        const double beatShift  = (double) (frameShift - offsetSamples) * beatsPerSample;"),

    ("pre roll may exceed the capture",
     "a capture shorter than the round trip reporting more pre-roll than it has frames",
     "        int    preRoll  = std::min (frameShift, totalFrames);",
     "        int    preRoll  = frameShift;"),

    ("the head is dropped rather than kept",
     "the first version's behaviour: aligned, but the attack is beyond recovery",
     """        int    from     = 0;
        int    preRoll  = std::min (frameShift, totalFrames);""",
     """        int    from     = std::min (frameShift, totalFrames);
        int    preRoll  = 0;"""),

    ("no pre roll on the first pass",
     "the first pass's audio placed from its own first frame, which is uncompensated",
     "        int    preRoll  = std::min (frameShift, totalFrames);",
     "        int    preRoll  = 0;"),

    ("every pass keeps pre roll",
     "the previous pass's tail counted as this pass's pre-roll, so every pass after the first is late",
     """            from     = at;
            preRoll  = 0;
            fromBeat = stamp (wraps[i].beat);""",
     """            from     = at;
            fromBeat = stamp (wraps[i].beat);"""),

    ("wrap boundaries left where the transport wrapped",
     "the shipped fault: the last milliseconds of every pass but the final one handed on and skipped",
     "            const long long moved = (long long) frame + (long long) frameShift;",
     "            const long long moved = (long long) frame;"),

    ("wrap boundaries moved the wrong way",
     "the boundaries pulled earlier by the offset instead of pushed later",
     "            const long long moved = (long long) frame + (long long) frameShift;",
     "            const long long moved = (long long) frame - (long long) frameShift;"),

    ("boundary lower bound ignores pre roll",
     "a pass shorter than its own pre-roll, so preRollFrames reaches past lastFrame",
     "            const int at = shiftFrame (wraps[i].frame, from + preRoll);",
     "            const int at = shiftFrame (wraps[i].frame, from);"),

    ("boundary not clamped to the capture",
     "a pass reaching past the end of the capture, which Recorder.h then copies out of",
     "            return (int) std::clamp (moved, (long long) notBefore, (long long) totalFrames);",
     "            return (int) moved;"),

    ("an all pre roll pass is returned",
     "a pass with nothing audible in it handed to the take folder",
     "            if (last - first > pre)",
     "            if (last - first >= pre)"),

    ("the emit guard ignores pre roll",
     "a pass kept on having any frames at all rather than any audible ones",
     "            if (last - first > pre)",
     "            if (last > first)"),

    ("a negative beat is not pinned to the start",
     "a pass placed before the start of the arrangement, where nobody can scroll to it",
     "            return std::max (0.0, rawBeat + beatShift);",
     "            return rawBeat + beatShift;"),

    ("a non finite beat propagates",
     "a NaN tempo or transport position becoming a NaN pass position",
     """            if (! std::isfinite (rawBeat))
                return 0.0;""",
     """            if (! std::isfinite (0.0))
                return 0.0;"""),

    ("a null wrap list is read",
     "a wrap count without a wrap list dereferenced",
     """        if (wraps == nullptr)
            numWraps = 0;""",
     """        if (wraps == nullptr && numWraps < 0)
            numWraps = 0;"""),

    ("a negative wrap count is not floored",
     "a hostile negative wrap count left as it arrived",
     "        numWraps = std::max (0, numWraps);",
     "        numWraps = std::max (-1000, numWraps);"),

    ("an empty capture is not refused",
     "a capture of no frames falling through to the pass loop",
     "        if (totalFrames <= 0)",
     "        if (totalFrames < 0)"),

    ("a negative tempo is trusted",
     "a negative beats per sample running the take backwards",
     "        if (! std::isfinite (beatsPerSample) || beatsPerSample < 0.0)",
     "        if (! std::isfinite (beatsPerSample))"),

    # ---- the Pass accessors, and the placement property next to them ----

    ("audibleFrom subtracts the pre roll",
     "the heard start put before the pass instead of inside it",
     "        int audibleFrom() const noexcept { return firstFrame + preRollFrames; }",
     "        int audibleFrom() const noexcept { return firstFrame - preRollFrames; }"),

    ("frames counts one too many",
     "the half open range read as inclusive, which Recorder.h copies by",
     "        int frames() const noexcept { return lastFrame - firstFrame; }",
     "        int frames() const noexcept { return lastFrame - firstFrame + 1; }"),

    ("audibleFrames ignores the pre roll",
     "the whole pass reported as audible including the part before its start",
     "        int audibleFrames() const noexcept { return lastFrame - audibleFrom(); }",
     "        int audibleFrames() const noexcept { return lastFrame - firstFrame; }"),

    ("placementOf ignores the pre roll",
     "the frame placed from the pass's first frame rather than its heard one",
     "                return pass.startBeat + (double) (frame - pass.audibleFrom()) * beatsPerSample;",
     "                return pass.startBeat + (double) (frame - pass.firstFrame) * beatsPerSample;"),

    ("placementOf reads one past the pass",
     "the half open range read as inclusive in the placement lookup",
     "            if (frame >= pass.firstFrame && frame < pass.lastFrame)",
     "            if (frame >= pass.firstFrame && frame <= pass.lastFrame)"),
]

# A survivor recorded here is a judgement, not a pass mark: the mutation
# changes no behaviour the header is responsible for. The reason has to say
# why, and the run fails if one of these starts being caught, because that
# means the reason has gone stale.
EXPECTED_SURVIVORS = {
    "negative buffer size trusted":
        "the floor is two times the buffer and the quantity it floors is never "
        "negative, so a negative floor can never win the max. AudioDefaults::"
        "roundTripSamples already clamps the buffer at zero on its own fallback "
        "path, so its answer is zero or the reported total and never below zero",

    "reported output clamped at zero":
        "the same shape one function along: the one buffer floor it is compared "
        "against is itself clamped at zero, so a negative reported output can "
        "never be the larger of the two and its lower bound decides nothing",

    "the record point clamp uses <=":
        "at equality both branches return the same number. The clamped branch "
        "returns recordStartBeat and the open one returns corrected, and the "
        "case that distinguishes them is the case where those are equal",

    "a negative wrap count is not floored":
        "the count is read by nothing except the loop bound below it, and a "
        "loop from zero to a negative number runs no iterations either way. "
        "The nullptr test above it is what makes the list safe, not this",

    "an empty capture is not refused":
        "a capture of no frames reaches the pass loop and every pass it could "
        "emit is refused by the audible test, because a pass of zero frames "
        "cannot have more frames than its pre-roll. The early return is a "
        "shortcut rather than a guard, and the answer is the same empty vector",
}

# Each of the five above was proven rather than argued: the original and the
# mutated header were compiled into one program under two namespaces and swept
# side by side, over every interesting triple of int figures, every rate and
# trim in the hostile pool, the whole non-finite beat pool for the record point
# comparison, and 400000 randomised captures for the pass splitter. Not one
# differing answer. The sixth candidate, the finite guard in stamp, failed that
# proof at a start beat of positive infinity, which is why it is a gap above
# and not an entry here.


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        include = os.path.join(work, "include")
        os.makedirs(include)

        source = open(HEADER).read()

        if source.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times" % source.count(old))

        mutated = source.replace(old, new, 1)

        # A mutation that changes nothing is a broken mutation, not an uncaught
        # one. See the note at the top of this file.
        if mutated == source:
            return (index, name, breaks, "ANCHOR", "the replacement is identical")

        open(os.path.join(include, "RecordAlign.h"), "w").write(mutated)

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
            print("%-10s %2d  %-46s  %s" % (verdict, index, name, detail))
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
