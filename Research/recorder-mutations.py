#!/usr/bin/env python3
"""
Mutation testing for Source/Recorder.h against Tests/RecorderTest.cpp.

Each mutation is one deliberate, individually plausible mistake: the kind of
thing somebody could write believing it, not a random character swap. Six of
them are not inventions at all. They are the faults this header shipped with,
reproduced as one line edits so the test that found them cannot quietly stop
catching them:

    "a block that could not be read is skipped"      a capture one block short,
        sitting early against the arrangement with nothing to say so
    "no drain before the ring is resized"            a device restart part way
        through a take, throwing away what the writer thread had not taken
    "one pass more than a take folder holds"         the last take of a long
        loop recording dropped the next time the project is opened
    "the status alone decides the file"              a disk that filled up half
        way through a take, reported as a saved take
    "the size arithmetic in 32 bits"                 a two hour take overflowing
        a signed int and writing a negative size into its own header
    "an existing file that could not be removed"     the take appended to
        whatever was there, under a header describing a fraction of it

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived,
and every one was an out of bounds read that the sanitized suite catches and a
plain -O2 build does not. Several below are that shape: the wrap list is a
fixed array the audio thread indexes, and the passes decide the range of a
capture buffer that is then copied out of.

A mutation whose anchor text no longer appears exactly once in the header is
reported as a stale ANCHOR and fails the run. It is not counted as a survivor.
That guard is here because of what happened to the meter tap harness in #109:
it reported 35 of 35 while four of its mutations had silently become no-ops
after a reword, and an unmutated file compiles clean and passes, which a
harness prints as SURVIVED, the strongest possible result.

    python3 Research/recorder-mutations.py             all of them
    python3 Research/recorder-mutations.py 12 13       just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "Recorder.h")
TEST = os.path.join(ROOT, "Tests", "RecorderTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

PACK = """                const int v = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, audio.getSample (c, first + i)) * 8388607.0f);"""

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- push: the audio thread's half of the ring ----

    ("second part of a write reads the start of the block",
     "a capture scrambled at every wrap of the ring, by a block's worth",
     "        copy (scope.startIndex2, scope.blockSize2, scope.blockSize1);",
     "        copy (scope.startIndex2, scope.blockSize2, 0);"),

    ("the second part of a write is not copied",
     "the tail of every block lost once the ring wraps, and the fifo told it was written",
     "        copy (scope.startIndex2, scope.blockSize2, scope.blockSize1);",
     "        // copy (scope.startIndex2, scope.blockSize2, scope.blockSize1);"),

    ("the right channel takes the left",
     "every stereo take recorded as the same signal twice",
     "            ring.copyFrom (1, ringStart, right + srcOffset, count);",
     "            ring.copyFrom (1, ringStart, left + srcOffset, count);"),

    ("no mono substitution",
     "one instrument in one socket reading a null channel",
     """        if (right == nullptr)
            right = left;""",
     """        if (right == nullptr)
            right = nullptr;"""),

    ("written counts only the first part",
     "a wrapped block counted short, so the frame ledger and the joins both drift",
     "        const int written = scope.blockSize1 + scope.blockSize2;",
     "        const int written = scope.blockSize1;"),

    ("the ledger counts what was offered",
     "frames the ring refused counted as arrived, so a join lands past the capture",
     "        framesPushed.store (base + written);",
     "        framesPushed.store (base + numFrames);"),

    ("an overrun is not reported",
     "a take short by however much the ring could not hold, with nothing said",
     """        if (written < numFrames)
            dropped.fetch_add (numFrames - written);""",
     """        if (written < numFrames)
            dropped.fetch_add (0);"""),

    ("an overrun is reported as one frame",
     "the dropped count no longer the number of frames lost",
     "            dropped.fetch_add (numFrames - written);",
     "            dropped.fetch_add (1);"),

    ("a block that could not be read is skipped",
     "SHIPPED: a capture a block short, sitting early against the arrangement",
     """            if (numFrames > 0)
                dropped.fetch_add (numFrames);

            return;""",
     """            return;"""),

    ("the wrap offset is not clamped",
     "a join placed past the audio that was kept, after an overrun",
     "            wrapFrames[(size_t) n] = { base + std::clamp (wraps[i].frame, 0, written), wraps[i].beat };",
     "            wrapFrames[(size_t) n] = { base + wraps[i].frame, wraps[i].beat };"),

    ("the wrap is placed inside the block",
     "every join at the head of the capture rather than where the transport wrapped",
     "            wrapFrames[(size_t) n] = { base + std::clamp (wraps[i].frame, 0, written), wraps[i].beat };",
     "            wrapFrames[(size_t) n] = { std::clamp (wraps[i].frame, 0, written), wraps[i].beat };"),

    ("the wrap list is written one past its end",
     "the audio thread writing past a fixed array, which is the sanitizer case",
     """            if (n >= maxPasses)
                break;""",
     """            if (n > maxPasses)
                break;"""),

    ("the wrap count does not advance",
     "every join overwriting the last, so a loop recording comes back as one pass",
     "            wrapCount.store (n + 1);",
     "            wrapCount.store (n);"),

    ("the start beat is taken from the last block",
     "the whole take written down at the beat the recording stopped",
     """        if (startBeat.load() < 0.0)
            startBeat.store (beatAtBlockStart);""",
     """        startBeat.store (beatAtBlockStart);"""),

    ("a push before the take counts against it",
     "a take reporting losses from before it began",
     """        if (! active.load())
            return;""",
     """        if (false)
            return;"""),

    # ---- prepare: the device restarting under a running take ----

    ("no drain before the ring is resized",
     "SHIPPED: a device restart mid take, losing what the writer had not taken",
     """        drain();

        sampleRate = newSampleRate;""",
     """        sampleRate = newSampleRate;"""),

    ("the drain comes after the resize",
     "the same loss, with the drain reading a ring that has already been reset",
     """        drain();

        sampleRate = newSampleRate;
        const int capacity = (int) (newSampleRate * 4.0);   // four seconds of slack
        fifo.setTotalSize (capacity);
        ring.setSize (2, capacity);""",
     """        sampleRate = newSampleRate;
        const int capacity = (int) (newSampleRate * 4.0);   // four seconds of slack
        fifo.setTotalSize (capacity);
        ring.setSize (2, capacity);
        drain();"""),

    ("one second of slack, not four",
     "a ring too small for a polling writer thread, so an idle moment drops audio",
     "        const int capacity = (int) (newSampleRate * 4.0);   // four seconds of slack",
     "        const int capacity = (int) (newSampleRate * 1.0);   // four seconds of slack"),

    # ---- the pass cap ----

    ("one pass more than a take folder holds",
     "SHIPPED: the last take of a long loop recording dropped on the next open",
     "    static constexpr int maxPasses = (int) kMaxCompTakes - 1;",
     "    static constexpr int maxPasses = (int) kMaxCompTakes;"),

    # ---- end: the split and the slicing ----

    ("ending twice hands the take over twice",
     "two clips over one performance, and a recorder that never disarms",
     "        if (! active.exchange (false))",
     "        if (! active.load())"),

    ("the right channel of the take is the left",
     "every take a mono copy of its own left side",
     "            take.audio.copyFrom (1, 0, takeR.data() + pass.firstFrame, pass.frames());",
     "            take.audio.copyFrom (1, 0, takeL.data() + pass.firstFrame, pass.frames());"),

    ("the pass is read from its audible frame",
     "the pre-roll dropped out of the file, which puts the attack beyond recovery",
     """            take.audio.copyFrom (0, 0, takeL.data() + pass.firstFrame, pass.frames());
            take.audio.copyFrom (1, 0, takeR.data() + pass.firstFrame, pass.frames());""",
     """            take.audio.copyFrom (0, 0, takeL.data() + pass.audibleFrom(), pass.frames());
            take.audio.copyFrom (1, 0, takeR.data() + pass.audibleFrom(), pass.frames());"""),

    ("the pre-roll is not reported",
     "a take whose clip starts on the first captured frame, so it sits late by the round trip",
     "            take.preRollFrames = pass.preRollFrames;",
     "            take.preRollFrames = 0;"),

    ("the dropped count does not reach the take",
     "the only report that a take is short, lost on the way out",
     "            take.droppedFrames = droppedFrames;",
     "            take.droppedFrames = 0;"),

    ("the capture is not released",
     "every take after the first carrying the one before it",
     """        takeL.clear(); takeL.shrink_to_fit();
        takeR.clear(); takeR.shrink_to_fit();""",
     """        takeR.clear(); takeR.shrink_to_fit();"""),

    ("the beat the capture started on is not read",
     "every pass of every take written down at the top of the arrangement",
     "        const auto passes = RecordAlign::passes (total, startBeat.load(),",
     "        const auto passes = RecordAlign::passes (total, 0.0,"),

    ("the offset is not applied to the split",
     "the take aligned as it arrived, which is the round trip late",
     "                                                 captureOffset, beatsPerSample);",
     "                                                 0, beatsPerSample);"),

    # ---- begin: what a second take must not inherit ----

    ("the capture is not cleared to begin with",
     "a second take that opens with the end of the first",
     """            takeL.clear();
            takeR.clear();""",
     """            takeR.clear();"""),

    ("the capture is never cleared",
     "both of the two clears gone, which is what makes either one on its own redundant",
     """            takeL.clear();
            takeR.clear();""",
     """            ;"""),

    ("the fifo is not reset to begin with",
     "a second take reading a ring position left by the first",
     "            fifo.reset();",
     "            // fifo.reset();"),

    ("the dropped count is not reset",
     "a second take reporting the first take's losses",
     "        dropped.store (0);",
     "        dropped.store (dropped.load());"),

    ("the start beat is not reset",
     "a second take written down where the first one was",
     "        startBeat.store (-1.0);",
     "        startBeat.store (startBeat.load());"),

    ("the frame ledger is not reset",
     "a second take's joins placed past the end of it, so the loop split vanishes",
     "        framesPushed.store (0);",
     "        framesPushed.store (framesPushed.load());"),

    ("the wrap list is not reset",
     "a second take cut at the first take's joins, where nothing happened",
     "        wrapCount.store (0);",
     "        wrapCount.store (wrapCount.load());"),

    # ---- drain: the writer thread's half ----

    ("the second part of a read is not appended",
     "frames lost at every wrap of the ring, on the way into memory",
     "        append (scope.startIndex2, scope.blockSize2);",
     "        // append (scope.startIndex2, scope.blockSize2);"),

    ("the second part of a read takes the first part's length",
     "a wrapped read appending the wrong number of frames",
     "        append (scope.startIndex2, scope.blockSize2);",
     "        append (scope.startIndex2, scope.blockSize1);"),

    ("the right channel is appended from the left",
     "a stereo capture flattened on the way into memory",
     "            takeR.insert (takeR.end(), r, r + count);",
     "            takeR.insert (takeR.end(), l, l + count);"),

    ("one frame per poll",
     "a writer thread that cannot keep up with anything, so every take overruns",
     "        const auto scope = fifo.read (fifo.getNumReady());",
     "        const auto scope = fifo.read (1);"),

    # ---- writeWavFile: the header ----

    ("the size arithmetic in 32 bits",
     "SHIPPED: a two hour take overflowing a signed int working out its own size",
     "    const long long dataSize = (long long) frames * channels * bytes;",
     "    const long long dataSize = (long long) (frames * channels * bytes);"),

    ("no limit on the length",
     "SHIPPED: a negative size written into the header of a take too long to describe",
     "    return 36 + dataSize + (dataSize & 1) <= 4294967295LL;",
     "    return true;"),

    ("the limit is the signed one",
     "every take between two and four hours refused, though the format holds them",
     "    return 36 + dataSize + (dataSize & 1) <= 4294967295LL;",
     "    return 36 + dataSize + (dataSize & 1) <= 2147483647LL;"),

    ("the limit forgets the header ahead of the samples",
     "a take 36 bytes too long for its own RIFF size accepted",
     "    return 36 + dataSize + (dataSize & 1) <= 4294967295LL;",
     "    return dataSize <= 4294967295LL;"),

    ("the limit is tested in 32 bits",
     "the length check overflowing before it can refuse anything",
     "    const long long dataSize = (long long) frames * channels * 3;",
     "    const long long dataSize = (long long) (frames * channels * 3);"),

    ("the limit ignores the channel count",
     "a stereo take twice as long as the format can hold accepted",
     "    const long long dataSize = (long long) frames * channels * 3;",
     "    const long long dataSize = (long long) frames * 3;"),

    ("no pad byte after an odd chunk",
     "a data chunk that is not word aligned, which RIFF requires of every chunk",
     "    const long long pad      = dataSize & 1;          // RIFF words its chunks",
     "    const long long pad      = 0;          // RIFF words its chunks"),

    ("the pad byte is counted in the data size",
     "a data chunk claiming a byte of audio that is padding",
     "    put (out.write (\"data\", 4));  put (out.writeInt ((int) (unsigned int) dataSize));",
     "    put (out.write (\"data\", 4));  put (out.writeInt ((int) (unsigned int) (dataSize + pad)));"),

    ("the pad byte is left out of the riff size",
     "a RIFF size a byte short of the file, which a strict reader rejects",
     "    const long long riffSize = 36 + dataSize + pad;   // 36 is the chunk ahead of the samples",
     "    const long long riffSize = 36 + dataSize;   // 36 is the chunk ahead of the samples"),

    ("the riff size counts the whole file",
     "a RIFF size eight bytes too large, because the field excludes its own header",
     "    const long long riffSize = 36 + dataSize + pad;   // 36 is the chunk ahead of the samples",
     "    const long long riffSize = 44 + dataSize + pad;   // 36 is the chunk ahead of the samples"),

    ("an eighteen byte fmt chunk",
     "a fmt chunk whose size does not match what follows it",
     "    put (out.write (\"fmt \", 4));  put (out.writeInt (16));",
     "    put (out.write (\"fmt \", 4));  put (out.writeInt (18));"),

    ("the float format tag",
     "a file declaring IEEE float and holding 24 bit integers",
     "    put (out.writeShort (1));                                  // PCM",
     "    put (out.writeShort (3));                                  // PCM"),

    ("stereo assumed in the channel count",
     "a mono buffer written with a header claiming two channels",
     "    put (out.writeShort ((short) channels));",
     "    put (out.writeShort ((short) 2));"),

    ("the byte rate forgets the sample size",
     "a byte rate three times too small, which is a duration three times too long",
     "    const long long byteRate = rate * channels * bytes;",
     "    const long long byteRate = rate * channels;"),

    ("the block align is two bytes a sample",
     "a frame size that does not match the bit depth beside it",
     "    put (out.writeShort ((short) (channels * bytes)));",
     "    put (out.writeShort ((short) (channels * 2)));"),

    ("sixteen bits declared",
     "a header saying sixteen bits over samples stored as three bytes",
     "    put (out.writeShort (24));",
     "    put (out.writeShort (16));"),

    ("the fmt tag loses its space",
     "a chunk id that is not the one the format names",
     "    put (out.write (\"fmt \", 4));  put (out.writeInt (16));",
     "    put (out.write (\"fmt\\0\", 4));  put (out.writeInt (16));"),

    # ---- writeWavFile: the samples ----

    ("the sample bytes are written big endian",
     "every sample read back as a different and much louder number",
     """                *p++ = (juce::uint8) (v & 0xff);
                *p++ = (juce::uint8) ((v >> 8) & 0xff);
                *p++ = (juce::uint8) ((v >> 16) & 0xff);""",
     """                *p++ = (juce::uint8) ((v >> 16) & 0xff);
                *p++ = (juce::uint8) ((v >> 8) & 0xff);
                *p++ = (juce::uint8) (v & 0xff);"""),

    ("the top byte comes from the wrong shift",
     "the most significant byte of every sample, and so its sign, taken from nowhere",
     "                *p++ = (juce::uint8) ((v >> 16) & 0xff);",
     "                *p++ = (juce::uint8) ((v >> 24) & 0xff);"),

    ("no clamp before the scale",
     "a sample above full scale wrapping to full scale negative, which is a click",
     PACK,
     """                const int v = juce::roundToInt (audio.getSample (c, first + i) * 8388607.0f);"""),

    ("the scale is two to the twenty three",
     "full scale landing on the one code that reads as full scale negative",
     PACK,
     """                const int v = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, audio.getSample (c, first + i)) * 8388608.0f);"""),

    ("the clamp is positive only",
     "the bottom half of every waveform free to wrap",
     PACK,
     """                const int v = juce::roundToInt (juce::jlimit (-1.0e9f, 1.0f, audio.getSample (c, first + i)) * 8388607.0f);"""),

    ("the channels are not interleaved",
     "a frame holding one channel twice, so one side of the take is lost",
     "                const int v = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, audio.getSample (c, first + i)) * 8388607.0f);",
     "                const int v = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, audio.getSample (0, first + i)) * 8388607.0f);"),

    ("a whole chunk is written every time",
     "the last chunk of every take reading past the end of the buffer",
     "        const int count = std::min (chunkFrames, frames - first);",
     "        const int count = chunkFrames;"),

    ("the chunks overlap",
     "a take written with every chunk but the first starting a frame early",
     "    for (int first = 0; first < frames && ok; first += chunkFrames)",
     "    for (int first = 0; first < frames && ok; first += chunkFrames - 1)"),

    # ---- writeWavFile: the refusals ----

    ("the status alone decides the file",
     "SHIPPED: a disk that filled up half way through a take, reported as saved",
     "    return ok && out.getStatus().wasOk();",
     "    return out.getStatus().wasOk();"),

    ("the writes alone decide the file",
     "a stream that failed on its own terms, reported as saved",
     "    return ok && out.getStatus().wasOk();",
     "    return ok;"),

    ("an existing file that could not be removed",
     "SHIPPED: the take appended to whatever was there, under a header describing part of it",
     """    if (! file.deleteFile() && file.existsAsFile())
        return false;""",
     """    file.deleteFile();"""),

    ("a file that will not open is not noticed",
     "a take reported as written to a stream that was never opened",
     """    juce::FileOutputStream out (file);
    if (out.failedToOpen())
        return false;""",
     """    juce::FileOutputStream out (file);"""),
]

# A survivor that is understood and argued is a result. A survivor that is not
# is a gap, and the test is not finished. Each of these was checked rather than
# assumed, and the reason is the measurement or the reading that settled it.
EXPECTED_SURVIVORS = {
    "a push before the take counts against it":
        "begin() resets every piece of state a push touches: the two capture\n"
        "                         buffers, the fifo, the dropped count, the start beat, the frame\n"
        "                         ledger and the wrap list. So a push that arrives while nothing is\n"
        "                         recording leaves nothing behind that the next take can see, and no\n"
        "                         single threaded test can tell the guard from its absence. What the\n"
        "                         guard is really for is the audio thread not touching the ring while\n"
        "                         the message thread is resizing it in prepare(), which is a race and\n"
        "                         not a value. Kept, and left uncovered deliberately",

    "the capture is not released":
        "begin() clears both buffers as well, and that clear is the one under\n"
        "                         test: the two mutations that remove it are caught. So clearing them\n"
        "                         again at the end of end() is about handing the memory back early\n"
        "                         rather than about correctness. A take is 8 bytes a frame in these\n"
        "                         two vectors, so without it an hour long take sits in the recorder\n"
        "                         until the next one begins, which is a megabyte a second of nothing.\n"
        "                         Kept for that, and the redundancy is proven rather than argued",

    "a file that will not open is not noticed":
        "redundant since the writes started being checked, and only since then:\n"
        "                         JUCE's write returns false without even trying when the stream is\n"
        "                         not open, so every one of the writes below fails and the verdict is\n"
        "                         false either way. Kept because refusing where the reason is known\n"
        "                         is worth more than discovering it forty four writes later, and\n"
        "                         because it is the only one of these three refusals that was load\n"
        "                         bearing before tonight",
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

        mutated = source.replace(old, new, 1)

        # A mutation that changes nothing is a broken mutation, not an uncaught
        # one. See the note at the top of this file.
        if mutated == source:
            return (index, name, breaks, "ANCHOR", "the replacement is identical")

        open(os.path.join(include, "Recorder.h"), "w").write(mutated)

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
            # A mutation that hangs is caught: the recorder's writer thread is
            # in here, and a deadlock is a studio that will not stop recording.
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
            print("%-10s %2d  %-52s  %s" % (verdict, index, name, detail))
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
