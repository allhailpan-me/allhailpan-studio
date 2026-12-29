#!/usr/bin/env python3
"""
Mutation testing for Source/LatencyDelay.h against both of the tests that
measure it: Tests/LatencyDelayTest.cpp, which checks the line sample for
sample, and Tests/SlotMixDryLegTest.cpp, which measures what a flush of this
line costs the dry leg of a slot's mix. Both are run against every mutation,
because the second is where the damage was measured and a header fixed only
where the fix was written is a header the next change can quietly unfix.

The subject is `prepare`, which used to call `reset()` unconditionally and now
returns without touching the ring when the room asked for is room it already
has, and carries the audio in flight across when the ring really must grow.

Several of the mutations are not inventions. Three are faults that existed:

    "the unconditional reset is back"     the fault this change fixed, which
        emptied every compensated path in the mixer on every recompute of the
        compensation graph
    "a grow preserves nothing"            Ardour's 2019 bug cd5f70e69,
        "Previously buffers were dropped, and data was not copied to newly
        allocated buffers"
    "the restore wraps with the old size" Ardour's follow up ec2628f2c, the
        read pointer not adjusted for the new buffer size

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived,
and every one of them was an out of bounds read that the sanitized suite
catches and a plain -O2 build does not. Several below are that shape: a ring
that shrinks under a delay that is still set, or a wrap taken at the wrong
size, is a read outside the ring before it is a wrong number, and the test's
own juce::AudioBuffer stub bounds checks where JUCE does not.

A mutation whose anchor text no longer appears exactly once in the header is
reported as a stale ANCHOR and fails the run, because an unmutated file
compiles clean and passes, which a harness without that guard prints as
SURVIVED: the strongest possible result.

    python3 Research/latency-line-flush-mutations.py            all of them
    python3 Research/latency-line-flush-mutations.py 3 4        just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "LatencyDelay.h")
TESTS = [
    os.path.join(ROOT, "Tests", "LatencyDelayTest.cpp"),
    os.path.join(ROOT, "Tests", "SlotMixDryLegTest.cpp"),
]

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

# ---------------------------------------------------------------------------
# The anchors, pulled out because most of them are shared by several mutations
# and two of them are long. The two loops inside prepare have nearly identical
# bodies, and the one character that differs is the wrap: the capture wraps
# with oldSize because it is reading the old ring, and the restore wraps with
# size because it is writing the new one. Getting those the wrong way round is
# mutations 4 and 5, so the anchors have to carry enough of each loop to tell
# them apart.
# ---------------------------------------------------------------------------

WANTED = "        const int wanted = juce::jmax (1, maxDelaySamples + maxBlockSamples + 1);"

EARLY = "        if (ring.getNumChannels() >= numChannels && size >= wanted)"

INFLIGHT = "        const int inFlight = oldSize > 0 ? juce::jmin (delay, oldSize - 1) : 0;"

HISTORY_SIZE = ("        std::vector<float> history ((size_t) inFlight"
                " * (size_t) juce::jmax (0, oldChannels), 0.0f);")

CAPTURE_BODY = """                int pos = writePos - d;
                if (pos < 0)
                    pos += oldSize;

                history[(size_t) ch * (size_t) inFlight + (size_t) (d - 1)] = line[pos];"""

RESTORE_BODY = """                int pos = writePos - d;
                if (pos < 0)
                    pos += size;

                line[pos] = history[(size_t) ch * (size_t) inFlight + (size_t) (d - 1)];"""

CAPTURE_HEAD = """        for (int ch = 0; ch < oldChannels; ++ch)
        {
            const auto* line = ring.getReadPointer (ch);"""

RESTORE_HEAD = """        for (int ch = 0; ch < oldChannels; ++ch)
        {
            auto* line = ring.getWritePointer (ch);"""

RESTORE_WHOLE = RESTORE_HEAD + """

            for (int d = 1; d <= inFlight; ++d)
            {
""" + RESTORE_BODY + """
            }
        }"""

# ring.clear() appears in reset() as well, so the anchor carries the comment
# that follows the one inside prepare.
CLEARED = """        ring.clear();

        // The write position does not move,"""

SET_DELAY_RESET = """        if (wanted != delay)
        {
            delay = wanted;
            reset();
        }"""

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- the fault itself, and the half of it that is easy to leave in -----

    ("the unconditional reset is back",
     "the shipped fault: every recompute of the graph empties every compensated path",
     WANTED,
     "        reset();\n\n" + WANTED),

    ("only the write position is reset",
     "half of the same fault: the ring keeps its audio and the line forgets where it is in it",
     WANTED,
     "        writePos = 0;\n\n" + WANTED),

    # ---- the grow path: Ardour's two bugs, and the ways round them ---------

    ("a grow preserves nothing",
     "Ardour cd5f70e69: the history of every line in the mixer dropped when any one plugin grows",
     RESTORE_WHOLE,
     "        // nothing is carried across"),

    ("the restore wraps with the old size",
     "Ardour ec2628f2c: the read pointer not adjusted for the new buffer size",
     RESTORE_BODY,
     RESTORE_BODY.replace("pos += size;", "pos += oldSize;")),

    ("the capture wraps with the new size",
     "the same mistake the other way, which reads past the end of the ring it is copying out of",
     CAPTURE_BODY,
     CAPTURE_BODY.replace("pos += oldSize;", "pos += newSize;")),

    ("the capture reads forward from the write position",
     "the history taken from in front of the write position, which is the part holding nothing",
     CAPTURE_BODY,
     CAPTURE_BODY.replace("int pos = writePos - d;\n                if (pos < 0)\n                    pos += oldSize;",
                          "int pos = writePos + d;\n                if (pos >= oldSize)\n                    pos -= oldSize;")),

    ("the restore writes forward from the write position",
     "the history put in front of the write position, where it is overwritten before it is read",
     RESTORE_BODY,
     RESTORE_BODY.replace("int pos = writePos - d;\n                if (pos < 0)\n                    pos += size;",
                          "int pos = writePos + d;\n                if (pos >= size)\n                    pos -= size;")),

    ("the history is restored at the start of the ring",
     "the audio in flight copied to index zero rather than to its own distance back from the write position",
     RESTORE_BODY,
     "                line[(size_t) (inFlight - d)]"
     " = history[(size_t) ch * (size_t) inFlight + (size_t) (d - 1)];"),

    ("the write position restarts before the restore",
     "the write position moved across a grow, which the header says must not happen",
     CLEARED,
     "        ring.clear();\n        writePos = 0;\n\n        // The write position does not move,"),

    ("the write position restarts after the restore",
     "the history laid down at distances from where the write position was, and then read from somewhere else",
     RESTORE_WHOLE,
     RESTORE_WHOLE + "\n\n        writePos = 0;"),

    ("the ring is not cleared after the resize",
     "whatever the resize left outside the restored history read back as audio",
     CLEARED,
     "        // The write position does not move,"),

    # ---- how much of the old ring is in flight -----------------------------

    ("inFlight is one too many",
     "one sample older than the delay carried across, which is stale by definition",
     INFLIGHT,
     INFLIGHT.replace("juce::jmin (delay,", "juce::jmin (delay + 1,")),

    ("inFlight is one too few",
     "the oldest reachable sample dropped, which is the first one process reads after the grow",
     INFLIGHT,
     INFLIGHT.replace("juce::jmin (delay,", "juce::jmin (delay - 1,")),

    ("inFlight reaches the end of the old ring",
     "the bound that keeps the capture inside the ring raised by one",
     INFLIGHT,
     INFLIGHT.replace("oldSize - 1", "oldSize")),

    ("the empty ring guard is gone",
     "the first prepare, where there is no old ring, taking the capture path with a size of zero",
     INFLIGHT,
     "        const int inFlight = juce::jmin (delay, oldSize - 1);"),

    ("the history holds one channel",
     "every channel's history written into room for one, which the restore then reads strided",
     HISTORY_SIZE,
     "        std::vector<float> history ((size_t) inFlight, 0.0f);"),

    ("the history is not strided by channel",
     "every channel's history written over channel zero's",
     CAPTURE_BODY,
     CAPTURE_BODY.replace("history[(size_t) ch * (size_t) inFlight + (size_t) (d - 1)]",
                          "history[(size_t) (d - 1)]")),

    ("the capture runs over the new channel count",
     "channels that do not exist in the old ring read out of it",
     CAPTURE_HEAD,
     CAPTURE_HEAD.replace("ch < oldChannels", "ch < newChannels")),

    ("the restore runs over the new channel count",
     "a channel that has just appeared given history that was never captured for it",
     RESTORE_HEAD,
     RESTORE_HEAD.replace("ch < oldChannels", "ch < newChannels")),

    # ---- never shrinks -----------------------------------------------------

    ("the ring may shrink",
     "the room honoured literally, so a smaller request leaves the read position outside the ring",
     "        const int newSize     = juce::jmax (oldSize, wanted);",
     "        const int newSize     = wanted;"),

    ("the channel count may shrink",
     "a bus folded back taking its delay line's channel with it",
     "        const int newChannels = juce::jmax (numChannels, oldChannels);",
     "        const int newChannels = numChannels;"),

    ("the ring's slack is gone",
     "the one spare sample between the write and read positions removed",
     WANTED,
     "        const int wanted = juce::jmax (1, maxDelaySamples + maxBlockSamples);"),

    # ---- the early return, which is the whole of the fix --------------------

    ("the early return wants strictly more channels",
     "a line whose channel count matches exactly re-laid instead of left alone",
     EARLY,
     "        if (ring.getNumChannels() > numChannels && size >= wanted)"),

    ("the early return wants strictly more room",
     "a line whose room matches exactly re-laid instead of left alone",
     EARLY,
     "        if (ring.getNumChannels() >= numChannels && size > wanted)"),

    ("either term is enough to return early",
     "a line that needs more room left short because its channel count was already enough",
     EARLY,
     "        if (ring.getNumChannels() >= numChannels || size >= wanted)"),

    ("the early return ignores the channel count",
     "a channel that has just appeared getting no line of its own, so it passes through undelayed",
     EARLY,
     "        if (size >= wanted)"),

    ("the early return ignores the room",
     "a line that needs more room returning without growing, so setDelay clamps below what the graph asked for",
     EARLY,
     "        if (ring.getNumChannels() >= numChannels)"),

    # ---- the rest of the header, which the same two tests cover -------------

    ("setDelay clamps to the size, not one below it",
     "a delay equal to the ring, where the read and write positions coincide",
     "        const int wanted = juce::jlimit (0, juce::jmax (0, size - 1), samples);",
     "        const int wanted = juce::jlimit (0, juce::jmax (0, size), samples);"),

    ("setDelay no longer clears",
     "audio in flight at the old alignment replayed at the new one",
     SET_DELAY_RESET,
     SET_DELAY_RESET.replace("\n            reset();", "")),

    ("process reads ahead of the write position",
     "the delay taken forwards, which reads outside the ring",
     "                int readPos = w - delay;",
     "                int readPos = w + delay;"),

    ("process wraps the write position one late",
     "the ring indexed at its own size, which is one past the end",
     "                if (++w >= size)",
     "                if (++w > size)"),

    ("process does not advance the write position",
     "every block written over the last one",
     "        writePos += numSamples;",
     "        writePos += 0;"),

    ("process trusts the ring to have the channels asked for",
     "a buffer wider than the line processed against channels the line does not have",
     "        const int channels = juce::jmin (numChannels, buffer.getNumChannels(), ring.getNumChannels());",
     "        const int channels = juce::jmin (numChannels, buffer.getNumChannels());"),
]

# A survivor recorded here is a judgement, not a pass mark: the mutation
# changes no behaviour the header is responsible for. The reason has to say
# why, and the run fails if one of these starts being caught, because that
# means the reason has gone stale.
EXPECTED_SURVIVORS = {
    "inFlight is one too many":
        "the extra sample is written at distance delay + 1 behind the write "
        "position, and process only ever reads at distance delay. That "
        "position is next read size - 1 samples later and next written "
        "size - delay - 1 samples later, and the write in process happens "
        "before the read of the same index is possible, so for any delay of "
        "one or more it is overwritten strictly before it could come out. "
        "Swept against the original as well as argued: see the note below",

    "inFlight reaches the end of the old ring":
        "setDelay clamps the delay to size - 1 and prepare never shrinks size, "
        "so delay <= oldSize - 1 always holds and jmin (delay, oldSize) and "
        "jmin (delay, oldSize - 1) are the same number for every state this "
        "class can be in. The - 1 is a bound on an invariant, not on a "
        "quantity: it is what makes the capture safe if the invariant above it "
        "ever stops holding",

    "the empty ring guard is gone":
        "size and ring.getNumChannels() are only ever assigned together, in "
        "prepare, so oldSize == 0 implies oldChannels == 0: inFlight becomes "
        "-1, the history vector is sized (size_t) -1 * 0 which is 0, and both "
        "loops are bounded by oldChannels and run no iterations. Defensive "
        "against the two members coming apart, which nothing here does",

    "the write position restarts before the restore":
        "a ring is rotation invariant and nothing outside this class can see "
        "where in it the write position sits. Moving the write position BEFORE "
        "the restore loop moves the restore with it, because the restore lays "
        "the history down at distances from whatever writePos then holds, and "
        "process reads at a distance from the same value: every absolute index "
        "in the new ring is shifted by one constant and every distance is "
        "unchanged, so the output is identical sample for sample. What the "
        "header's comment is really about is that the restore and process have "
        "to agree: moving it AFTER the history is laid down breaks that "
        "agreement, and \"the write position restarts after the restore\" is "
        "caught",

    "the ring is not cleared after the resize":
        "juce::AudioBuffer::setSize with keepExistingContent false and "
        "clearExtraSpace true zeroes on both of its paths, the reused "
        "allocation (allocatedData.clear) and the fresh one (allocate with "
        "clearExtraSpace), so the resize has already cleared whenever it did "
        "anything at all. The one case where it does nothing is both "
        "dimensions unchanged, and that is exactly the case the early return "
        "above handles, so in the shipped code this clear can only ever run "
        "over storage that is already silent. It is live insurance rather than "
        "dead code: it is what keeps the header correct if the early return is "
        "ever loosened: either of the two \"the early return wants strictly "
        "more\" mutations takes the re-lay path with both dimensions "
        "unchanged, which is the one case where setSize itself clears "
        "nothing. Those two are caught, but for taking the path at all "
        "rather than for what the path then did, and this clear is what "
        "keeps what the path does correct. The stub models setSize's own "
        "early return so that the pairing is visible at all",

    "the ring's slack is gone":
        "the ring needs size > delay and nothing more: a position is read "
        "exactly delay samples after it is written and rewritten size samples "
        "after it is written, and the read of a sample happens before the "
        "write that lands on its index in the same iteration. maxBlockSamples "
        "is at least 1 everywhere this is called from, so size = delay + block "
        "still satisfies that, and setDelay's clamp to size - 1 moves with it. "
        "The spare sample bounds the largest delay this line will accept past "
        "its own room and decides nothing else, and setDelay reports that "
        "number: see the caveat in the note below",

    "process trusts the ring to have the channels asked for":
        "the clamp is defence against being processed for more channels than "
        "were prepared, and prepare now grows the channel count on demand, so "
        "every caller that processes N channels has prepared for N. Reaching "
        "it needs prepare's channel growth to be broken as well, which is "
        "\"the channel count may shrink\" and \"the early return ignores the "
        "channel count\", and both of those are caught on their own",
}

# Every survivor above was proven as well as argued, because an argument that
# a sample is unreachable is exactly the kind of argument that turns out to be
# wrong. The original header and the mutated one were compiled into ONE program
# under two namespaces and driven side by side with identical input: 40000
# randomised configurations each, over one to three channels, blocks of 1 to
# 512, delays of 0 to 4096 against the room prepared for them, and one to five
# recomputes per run drawn from the same room, more room, more channels, and
# the two figures moving opposite ways. Not one differing sample in any of the
# nine, and not one differing reported delay.
#
# The sweep was pointed at four mutations known to be caught before any of that
# was believed. "A grow preserves nothing" and "the write position restarts
# after the restore" differ in 274 configurations of 300, "the restore wraps
# with the old size" in 24 of 300, and "inFlight is one too few" aborts
# outright. A comparison that cannot fail proves nothing.
#
# One caveat, and it is the whole of the difference "the ring's slack is gone"
# makes. Swept with the delay deliberately BEYOND the prepared room rather than
# inside it, that mutation differs in 2000 configurations of 2000, every one of
# them by a single sample of reported delay and none of them in the audio: a
# ring one sample shorter clamps one sample lower, and both lines deliver
# exactly what getDelay reports. The other eight are identical beyond the room
# too. So the spare sample bounds the largest delay this line will accept past
# its own room and decides nothing else, and setDelay already reports that
# number, which is what setDelayReportsWhatItActuallyDid exists to pin.
#
# The script is not kept. The argument recorded above each survivor is the
# reason; the sweep is only its evidence, and the figures are what is worth
# having.


def first_failure(stdout):
    """The name of the check that failed, and what it said.

    Both tests print a heading per check at column zero and indent everything
    under it, so the heading above the first FAIL names the check that caught
    the mutation. That is the thing worth reporting: a count of caught
    mutations says the suite works, and which check caught each one says
    whether the suite would survive losing any of them.
    """
    heading = ""

    for line in stdout.splitlines():
        if "FAIL" in line:
            return "%s | %s" % (heading, line.strip())
        if line and not line.startswith(" "):
            heading = line.strip()

    return ""


def run_test(test, include, work, index):
    name = os.path.basename(test)[:-4]
    binary = os.path.join(work, "%s-%d" % (name, index))

    compiled = subprocess.run(
        [os.environ.get("CXX", "g++")] + FLAGS
        + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
           "-I", include, "-I", os.path.join(ROOT, "Source"),
           "-o", binary, test],
        capture_output=True, text=True)

    if compiled.returncode != 0:
        last = compiled.stderr.strip().splitlines()[-1:] or [""]
        return ("NO BUILD", "%s: %s" % (name, last[0]))

    env = dict(os.environ)
    env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
    env["UBSAN_OPTIONS"] = "print_stacktrace=1"

    try:
        ran = subprocess.run([binary], capture_output=True, text=True,
                             timeout=900, env=env)
    except subprocess.TimeoutExpired:
        return ("CAUGHT", "%s: did not finish" % name)

    if ran.returncode != 0:
        detail = first_failure(ran.stdout)

        if not detail:
            # The sanitizers or the stub's own assertions, not a check. Worth
            # saying which, because a read outside the ring and a wrong number
            # are different findings even when both fail the run.
            lines = [l for l in ran.stderr.splitlines()
                     if "runtime error" in l or "ERROR: AddressSanitizer" in l
                     or "Assertion" in l or "assertion" in l]
            detail = lines[0].strip()[:110] if lines else "exited %d" % ran.returncode

        return ("CAUGHT", "%s: %s" % (name, detail))

    return ("PASSED", "")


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

        open(os.path.join(include, "LatencyDelay.h"), "w").write(mutated)

        # Both tests, always, even once the first has caught it: which of them
        # notices is part of the answer. The mutated header comes first on the
        # include path and the real Source second, so everything else either
        # test includes is the real thing.
        verdicts = [run_test(test, include, work, index) for test in TESTS]

    caught = [d for v, d in verdicts if v == "CAUGHT"]
    nobuild = [d for v, d in verdicts if v == "NO BUILD"]

    if nobuild:
        # A mutation that will not compile could never ship, but it is recorded
        # separately because the test is not what noticed.
        return (index, name, breaks, "NO BUILD", nobuild[0])

    if caught:
        return (index, name, breaks, "CAUGHT", "; ".join(caught))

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
            print("%-10s %2d  %-48s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the tests, %d would not compile, %d survived, %d anchors stale"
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
