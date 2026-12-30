#!/usr/bin/env python3
"""
Mutation testing for the change that gives a mono input a one channel take:
Source/Recorder.h against Tests/RecorderTest.cpp, and Source/InputSource.h
against Tests/InputSourceTest.cpp.

Each mutation is one deliberate, individually plausible mistake, the kind
somebody could write believing it. Three of them are not inventions at all:

    "always two channels"        is exactly what this header did before the
        change, so it is the regression rather than a hypothetical
    "the pre-change length bound" is the line that had to move first, and left
        alone it produces a recording that ran perfectly and gave back nothing
    "the right channel copied on a mono take" reads an empty vector, which is
        the out of bounds read class CLAUDE.md says a plain -O2 build misses

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, float-cast-overflow included. CLAUDE.md records that four
deliberate breakages of bounds checks elsewhere here looked like they survived
and every one was an out of bounds read that only the sanitized suite catches.
Several below are that shape.

A mutation whose anchor text no longer appears exactly once, or whose
replacement changes nothing, is reported as a stale ANCHOR and fails the run
rather than being counted as a survivor. An unmutated file compiles clean and
passes, which a harness without that guard prints as SURVIVED, the strongest
possible result. See the note in Research/record-align-mutations.py.

    python3 Research/take-channels-mutations.py            all of them
    python3 Research/take-channels-mutations.py 3 7        just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Exactly Tests/run.sh, float-cast-overflow included. A harness weaker than
# the real test run reports gaps that are not there and hides the ones that
# are, which has already misled an audit on this project.
FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined,float-cast-overflow",
    "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

LATCH = "            channels.store (numChannels >= 2 ? 2 : 1);"

BOUND = """        const int total = captureChannels == 2
                            ? (int) std::min (takeL.size(), takeR.size())
                            : (int) takeL.size();"""

# (header, test, short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- Recorder.h: the latch ------------------------------------------

    ("Recorder.h", "RecorderTest.cpp",
     "always two channels",
     "the behaviour before this change: every take stereo, a mono performance written twice",
     LATCH,
     "            channels.store (2);"),

    ("Recorder.h", "RecorderTest.cpp",
     "always one channel",
     "a stereo pair flattened to its left side, which loses half of a stereo recording",
     LATCH,
     "            channels.store (1);"),

    ("Recorder.h", "RecorderTest.cpp",
     "the count inverted",
     "one channel asked for giving two and two giving one",
     "            channels.store (numChannels >= 2 ? 2 : 1);",
     "            channels.store (numChannels >= 2 ? 1 : 2);"),

    ("Recorder.h", "RecorderTest.cpp",
     "the caller is trusted",
     "a count of zero or of seven reaching the buffers the audio thread indexes",
     "            channels.store (numChannels >= 2 ? 2 : 1);",
     "            channels.store (numChannels);"),

    ("Recorder.h", "RecorderTest.cpp",
     "clamped at the wrong end",
     "two channels asked for giving one, because the comparison is off by one",
     "            channels.store (numChannels >= 2 ? 2 : 1);",
     "            channels.store (numChannels > 2 ? 2 : 1);"),

    # ---- Recorder.h: the length of a take --------------------------------

    ("Recorder.h", "RecorderTest.cpp",
     "the pre-change length bound",
     "a mono capture bounded by a channel it never fills, so every mono take comes back empty",
     BOUND,
     "        const int total = (int) std::min (takeL.size(), takeR.size());"),

    ("Recorder.h", "RecorderTest.cpp",
     "the length bound taken the other way round",
     "a stereo take as long as the longer of its two channels, which reads past the shorter",
     BOUND,
     """        const int total = captureChannels == 2
                            ? (int) std::max (takeL.size(), takeR.size())
                            : (int) takeL.size();"""),

    # ---- Recorder.h: building the take -----------------------------------

    ("Recorder.h", "RecorderTest.cpp",
     "the take is sized two whatever was captured",
     "a mono capture in a two channel buffer whose second channel nothing ever writes",
     "            take.audio.setSize (captureChannels, pass.frames());",
     "            take.audio.setSize (2, pass.frames());"),

    ("Recorder.h", "RecorderTest.cpp",
     "the right channel copied on a mono take",
     "reading an empty vector, which is an out of bounds read rather than a wrong number",
     """            if (captureChannels == 2)
                take.audio.copyFrom (1, 0, takeR.data() + pass.firstFrame, pass.frames());""",
     "            take.audio.copyFrom (1, 0, takeR.data() + pass.firstFrame, pass.frames());"),

    ("Recorder.h", "RecorderTest.cpp",
     "the right channel never copied",
     "a stereo take whose right side is whatever the allocation held",
     """            if (captureChannels == 2)
                take.audio.copyFrom (1, 0, takeR.data() + pass.firstFrame, pass.frames());""",
     ""),

    # ---- Recorder.h: the ring and the drain ------------------------------

    ("Recorder.h", "RecorderTest.cpp",
     "a one channel ring",
     "a stereo capture writing and reading a channel the ring has not got",
     "        ring.setSize (2, capacity);",
     "        ring.setSize (1, capacity);"),

    ("Recorder.h", "RecorderTest.cpp",
     "the drain reads the wrong channel for mono",
     "a mono take filled from the half of the ring nothing wrote",
     """            const auto* l = ring.getReadPointer (0, start);
            takeL.insert (takeL.end(), l, l + count);

            if (stereo)
            {
                const auto* r = ring.getReadPointer (1, start);
                takeR.insert (takeR.end(), r, r + count);
            }""",
     """            const auto* l = ring.getReadPointer (stereo ? 0 : 1, start);
            takeL.insert (takeL.end(), l, l + count);

            if (stereo)
            {
                const auto* r = ring.getReadPointer (1, start);
                takeR.insert (takeR.end(), r, r + count);
            }"""),

    ("Recorder.h", "RecorderTest.cpp",
     "the drain condition inverted",
     "a stereo capture losing its right channel and a mono one appending a channel nobody reads",
     """        const bool stereo = channels.load() == 2;

        auto append = [this, stereo] (int start, int count)""",
     """        const bool stereo = channels.load() != 2;

        auto append = [this, stereo] (int start, int count)"""),

    # ---- Recorder.h: the push --------------------------------------------

    ("Recorder.h", "RecorderTest.cpp",
     "the push condition inverted",
     "the right of a stereo pair never reaching the ring",
     """            // Not a saved copy for its own sake: the second channel of the
            // ring is not read on a mono capture, so writing it would be
            // writing a value nothing can ever observe, and a reader of this
            // function would have to work out which of the two it was.
            if (stereo)
                ring.copyFrom (1, ringStart, right + srcOffset, count);""",
     """            if (! stereo)
                ring.copyFrom (1, ringStart, right + srcOffset, count);"""),

    ("Recorder.h", "RecorderTest.cpp",
     "a null right channel is not stood in for",
     "a block with nothing for the right side reading through a null pointer",
     """        if (right == nullptr)
            right = left;

        const bool stereo = channels.load() == 2;""",
     "        const bool stereo = channels.load() == 2;"),

    ("Recorder.h", "RecorderTest.cpp",
     "the ring sized from the latch",
     "a stereo take after a mono one copying into a channel the ring has not got",
     "        ring.setSize (2, capacity);",
     "        ring.setSize (channels.load(), capacity);"),

    ("Recorder.h", "RecorderTest.cpp",
     "the latch stored after the capture is live",
     "one block of a new performance pushed under the previous take's count",
     """            fifo.reset();
        }
        dropped.store (0);
        startBeat.store (-1.0);
        framesPushed.store (0);
        wrapCount.store (0);
        active.store (true);""",
     """            fifo.reset();
        }
        dropped.store (0);
        startBeat.store (-1.0);
        framesPushed.store (0);
        wrapCount.store (0);
        active.store (true);
        channels.store (numChannels >= 2 ? 2 : 1);"""),

    # ---- InputSource.h: how many channels a take has ----------------------

    ("InputSource.h", "InputSourceTest.cpp",
     "every input is stereo",
     "one instrument written down two channels again, decided one level up",
     "        return resolved.valid && ! resolved.isCentred() ? 2 : 1;",
     "        return 2;"),

    ("InputSource.h", "InputSourceTest.cpp",
     "every input is mono",
     "a stereo pair recorded as its left channel alone",
     "        return resolved.valid && ! resolved.isCentred() ? 2 : 1;",
     "        return 1;"),

    ("InputSource.h", "InputSourceTest.cpp",
     "centred read the wrong way",
     "a mono source asking for two channels and a pair for one",
     "        return resolved.valid && ! resolved.isCentred() ? 2 : 1;",
     "        return resolved.valid && resolved.isCentred() ? 2 : 1;"),

    ("InputSource.h", "InputSourceTest.cpp",
     "the validity check dropped",
     "a device with no inputs deciding the shape of the take",
     "        return resolved.valid && ! resolved.isCentred() ? 2 : 1;",
     "        return ! resolved.isCentred() ? 2 : 1;"),
]


def run_one(index):
    header, test, name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        include = os.path.join(work, "include")
        os.makedirs(include)

        path = os.path.join(ROOT, "Source", header)
        source = open(path).read()

        if source.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times" % source.count(old))

        mutated = source.replace(old, new, 1)

        if mutated == source:
            return (index, name, breaks, "ANCHOR", "the replacement is identical")

        open(os.path.join(include, header), "w").write(mutated)

        # The mutated header first and the real Source second, so everything
        # else the test includes is the real thing.
        binary = os.path.join(work, "mutant")
        built = subprocess.run(
            [os.environ.get("CXX", "g++")] + FLAGS
            + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
               "-I", include, "-I", os.path.join(ROOT, "Source"),
               "-o", binary, os.path.join(ROOT, "Tests", test)],
            capture_output=True, text=True)

        if built.returncode != 0:
            last = built.stderr.strip().splitlines()[-1:] or [""]
            return (index, name, breaks, "NO BUILD", last[0])

        env = dict(os.environ)
        env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1"

        try:
            ran = subprocess.run([binary], capture_output=True, text=True,
                                 timeout=900, env=env)
        except subprocess.TimeoutExpired:
            return (index, name, breaks, "CAUGHT", "the test did not finish")

        if ran.returncode != 0:
            failed = [line for line in ran.stdout.splitlines() if "FAIL" in line]
            if failed:
                detail = failed[0].strip()
            elif "runtime error" in ran.stderr or "ERROR: AddressSanitizer" in ran.stderr:
                lines = [line for line in ran.stderr.splitlines()
                         if "runtime error" in line or "ERROR: AddressSanitizer" in line]
                detail = "sanitizer: " + lines[0].strip()[:110]
            else:
                detail = "exited %d" % ran.returncode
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
            print("%-10s %2d  %-44s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the test, %d would not compile, %d survived, %d anchors stale"
          % (len(results), caught, nobuild, len(survived), len(anchor)))

    for _, name, breaks, _, _ in survived:
        print("  SURVIVED: %s, which breaks %s" % (name, breaks))

    for _, name, _, _, detail in anchor:
        print("  ANCHOR:   %s, %s" % (name, detail))

    return 1 if survived or anchor else 0


if __name__ == "__main__":
    sys.exit(main())
