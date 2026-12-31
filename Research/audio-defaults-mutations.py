#!/usr/bin/env python3
"""
Mutation testing for Source/AudioDefaults.h against Tests/AudioDefaultsTest.cpp.

The header had never been audited when this was written. It decides which
driver the studio moves somebody onto without asking, what buffer size it opens
with, and how a driver's own report of its latency becomes a number the search
can rank. What goes wrong in it is not a wrong sound, it is a studio that
cannot be played through: a guitarist hearing himself late, which is the exact
complaint the file's own comment says it exists to answer.

Each mutation is one deliberate, individually plausible mistake, aimed at the
places the header argues hardest, because those are the places somebody will
one day read as over-careful and simplify:

    "a reported zero is believed"       the fault an audit caught before it
        shipped. A driver whose getLatencies call fails reports zero, and zero
        is the best possible score, so a search that believes it stops on the
        one driver that would not answer and falls back to the slow one
    "plain Windows Audio is preferred"  the regression that would undo the
        whole fix while every other test in the suite stayed green
    "exclusive mode is tried early"     the rule that nothing which takes the
        sound card may be tried before something that shares it
    "the target is five milliseconds"   what this file asked for at first,
        which skips past the 128 and 192 a low latency driver offers and takes
        256, throwing away most of what the mode exists to provide

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, including -D_GLIBCXX_ASSERTIONS and float-cast-overflow.
Two of the mutations below are an arithmetic overflow rather than a wrong
answer, and a plain -O2 build reports neither.

A mutation whose anchor text no longer appears exactly once in the header is
reported as a stale ANCHOR and fails the run. It is not counted as a survivor.
An unmutated file compiles clean and passes, which a harness with a stale
anchor prints as SURVIVED: the strongest possible result, from no mutation at
all.

    python3 Research/audio-defaults-mutations.py          all of them
    python3 Research/audio-defaults-mutations.py 4 9      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "AudioDefaults.h")
TEST = os.path.join(ROOT, "Tests", "AudioDefaultsTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined,float-cast-overflow",
    "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

PREFERRED = """        return { "ASIO",
                 "Windows Audio (Low Latency Mode)",
                 "CoreAudio",
                 "JACK",
                 "ALSA" };"""

SEARCH_ORDER = """        for (auto& name : preferredDrivers())
            order.push_back ({ name, false });

        for (auto& name : driversThatTakeTheDevice())
            order.push_back ({ name, true });"""

CHOOSE_LOOP = """        for (int size : available)
        {
            largest = std::max (largest, size);

            if (size >= target && (chosen == 0 || size < chosen))
                chosen = size;
        }"""

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- the driver order, which is policy rather than arithmetic ----------

    ("plain Windows Audio is preferred",
     "the heavily buffered shared mode back on the list, which is the regression that undoes the whole fix",
     PREFERRED,
     PREFERRED.replace('"ASIO",', '"ASIO",\n                 "Windows Audio",')),

    ("ASIO is not preferred first",
     "an interface's own driver tried after Windows' shared low latency mode, which on that hardware is the slow one",
     PREFERRED,
     """        return { "Windows Audio (Low Latency Mode)",
                 "ASIO",
                 "CoreAudio",
                 "JACK",
                 "ALSA" };"""),

    ("exclusive mode shares the device",
     "the mode that holds the endpoint listed among the ones that do not, so it is tried early and nothing says so",
     PREFERRED,
     PREFERRED.replace('"ALSA" };', '"ALSA",\n                 "Windows Audio (Exclusive Mode)" };')),

    ("the taking drivers are tried first",
     "the one rule the order exists for inverted: the sound card taken before anything that would have shared it",
     SEARCH_ORDER,
     """        for (auto& name : driversThatTakeTheDevice())
            order.push_back ({ name, true });

        for (auto& name : preferredDrivers())
            order.push_back ({ name, false });"""),

    ("a taking driver is not flagged as one",
     "the studio holding the sound card with nothing telling the person why the rest of their machine went quiet",
     SEARCH_ORDER,
     SEARCH_ORDER.replace("order.push_back ({ name, true });",
                          "order.push_back ({ name, false });")),

    ("every driver is flagged as taking",
     "a warning on every driver, so the one that means something stops meaning anything",
     SEARCH_ORDER,
     SEARCH_ORDER.replace("order.push_back ({ name, false });",
                          "order.push_back ({ name, true });")),

    ("the taking drivers are dropped from the order",
     "exclusive mode never tried at all, which is the refusal the header says leaves a guitarist unable to play",
     SEARCH_ORDER,
     """        for (auto& name : preferredDrivers())
            order.push_back ({ name, false });"""),

    ("nothing takes the device",
     "the question answered no for every driver, so the studio never says it has taken the sound card",
     """        for (const auto& taking : driversThatTakeTheDevice())
            if (taking == name)
                return true;

        return false;""",
     """        return false;"""),

    # ---- the buffer size ---------------------------------------------------

    ("the target has to be beaten rather than met",
     "128 at 48 kHz rejected for being exactly the target, so the first size a low latency driver offers is skipped",
     CHOOSE_LOOP,
     CHOOSE_LOOP.replace("size >= target", "size > target")),

    ("the largest meeting the target wins",
     "the slowest acceptable buffer chosen instead of the fastest, which is the complaint rather than the fix",
     CHOOSE_LOOP,
     CHOOSE_LOOP.replace("size < chosen", "size > chosen")),

    ("the first size meeting the target wins",
     "an unsorted list taken at face value, so whichever size the driver happened to report first is used",
     CHOOSE_LOOP,
     CHOOSE_LOOP.replace("(chosen == 0 || size < chosen)", "chosen == 0")),

    ("the running maximum is a running last",
     "the fallback reading whatever the driver reported last, which can be smaller than the target or negative",
     CHOOSE_LOOP,
     CHOOSE_LOOP.replace("largest = std::max (largest, size);", "largest = size;")),

    ("the floor of sixty four is dropped",
     "a low sample rate asking for a buffer of sixteen, where the cost of a block is the block rather than the audio",
     "        const int target = std::max (64, (int) std::lround (sampleRate * targetSeconds));",
     "        const int target = (int) std::lround (sampleRate * targetSeconds);"),

    ("the floor is halved to thirty two",
     "the same thing less obviously: a floor that is present and below where the header argues it belongs",
     "        const int target = std::max (64, (int) std::lround (sampleRate * targetSeconds));",
     "        const int target = std::max (32, (int) std::lround (sampleRate * targetSeconds));"),

    ("the target is truncated rather than rounded",
     "a sample rate whose target lands just above a size the driver offers taking the next one up",
     "        const int target = std::max (64, (int) std::lround (sampleRate * targetSeconds));",
     "        const int target = std::max (64, (int) (sampleRate * targetSeconds));"),

    ("there is no fallback for a driver below the target",
     "zero returned where every size offered is too small, which the caller reads as leave it alone",
     "        return chosen != 0 ? chosen : largest;",
     "        return chosen;"),

    ("a sample rate of zero is let through",
     "a buffer chosen against a rate that cannot produce a target, on a device that has not said what it runs at",
     """        if (sampleRate <= 0.0)
            return 0;

        // Never below sixty four whatever the sample rate, since the cost of""",
     """        if (sampleRate < 0.0)
            return 0;

        // Never below sixty four whatever the sample rate, since the cost of"""),

    ("the target is five milliseconds",
     "what this file asked for at first: 128 and 192 skipped to take 256, throwing away most of the gain",
     "    inline constexpr double targetBufferSeconds = 0.0025;",
     "    inline constexpr double targetBufferSeconds = 0.005;"),

    # ---- what a driver says about its own latency --------------------------

    ("a reported zero is believed",
     "the audited fault itself: a driver that did not answer scored as instant, so the search stops on it",
     """        if (reported > 0)
            return reported;""",
     """        if (reported >= 0)
            return reported;"""),

    ("the estimate is one buffer rather than two",
     "half the floor any round trip can have, so a slow driver that reports nothing ranks as playable",
     "        return 2 * std::clamp (bufferSizeSamples, 0, maxLatencySamples);",
     "        return 1 * std::clamp (bufferSizeSamples, 0, maxLatencySamples);"),

    ("the believable bound is dropped",
     "the overflow the bound exists for, now in the one place both callers reach it through",
     "        auto believable = [] (int v) { return std::clamp (v, 0, maxLatencySamples); };",
     "        auto believable = [] (int v) { return v; };"),

    ("a negative report cancels an honest one",
     "the fault this run fixed: nonsense from one side subtracted from what the other side reported honestly",
     "        auto believable = [] (int v) { return std::clamp (v, 0, maxLatencySamples); };",
     "        auto believable = [] (int v) { return std::clamp (v, -maxLatencySamples, maxLatencySamples); };"),

    ("the readout adds the raw figures again",
     "the fault this run found: the bound applied in one of the two siblings and not the other, which is undefined behaviour at INT_MAX",
     """        return 1000.0 * reportedLatencySamples (inputLatencySamples, outputLatencySamples)
                 / sampleRate;""",
     """        return 1000.0 * (inputLatencySamples + outputLatencySamples) / sampleRate;"""),

    ("only the input figure is bounded",
     "half a guard, which is the shape the original fault had: one side through the bound and one side raw",
     "        return believable (inputLatencySamples) + believable (outputLatencySamples);",
     "        return believable (inputLatencySamples) + outputLatencySamples;"),

    ("the buffer fallback is not clamped",
     "a hand edited settings file reaching the doubling, which is the other half of the same overflow",
     "        return 2 * std::clamp (bufferSizeSamples, 0, maxLatencySamples);",
     "        return 2 * bufferSizeSamples;"),

    ("the bound is doubled",
     "a bound that still bounds, on a comment that still says a minute and a half: added by an audit of this file as a suspected no-op",
     "    inline constexpr int maxLatencySamples = 1 << 22;",
     "    inline constexpr int maxLatencySamples = 1 << 23;"),

    ("the bound is quadrupled",
     "the same thing one step further, to check that the seconds the bound is asserted in are actually load bearing",
     "    inline constexpr int maxLatencySamples = 1 << 22;",
     "    inline constexpr int maxLatencySamples = 1 << 24;"),

    ("the bound caps the sum rather than each side",
     "half the ceiling, which no real driver reaches: added by an audit of this file as a suspected no-op",
     "        return believable (inputLatencySamples) + believable (outputLatencySamples);",
     """        return std::min (believable (inputLatencySamples) + believable (outputLatencySamples),
                         maxLatencySamples);"""),

    ("the bound is a thousand times smaller",
     "a legitimate figure from a slow driver clipped, so a genuinely bad round trip reads as a fine one",
     "    inline constexpr int maxLatencySamples = 1 << 22;",
     "    inline constexpr int maxLatencySamples = 1 << 12;"),

    ("milliseconds and samples stop agreeing",
     "the one figure read in samples for record alignment and in milliseconds for the search disagreeing about whether the driver spoke",
     """        return 1000.0 * roundTripSamples (inputLatencySamples, outputLatencySamples,
                                          bufferSizeSamples) / sampleRate;""",
     """        return 1000.0 * (inputLatencySamples + outputLatencySamples) / sampleRate;"""),

    ("the round trip is in seconds",
     "a factor of a thousand, so every driver on the machine reads as instant and the first one tried wins",
     """        return 1000.0 * roundTripSamples (inputLatencySamples, outputLatencySamples,
                                          bufferSizeSamples) / sampleRate;""",
     """        return roundTripSamples (inputLatencySamples, outputLatencySamples,
                                          bufferSizeSamples) / sampleRate;"""),

    ("output latency is ignored",
     "half the round trip, on the half a player hears rather than the half he plays into",
     "        return believable (inputLatencySamples) + believable (outputLatencySamples);",
     "        return believable (inputLatencySamples);"),

    ("the readout divides by an unknown rate",
     "a device that has not said what it runs at dividing by zero in the panel the person is reading",
     """        if (sampleRate <= 0.0)
            return 0.0;

        return 1000.0 * reportedLatencySamples (inputLatencySamples, outputLatencySamples)
                 / sampleRate;""",
     """        if (sampleRate < 0.0)
            return 0.0;

        return 1000.0 * reportedLatencySamples (inputLatencySamples, outputLatencySamples)
                 / sampleRate;"""),

    # ---- the two judgements ------------------------------------------------

    ("playable believes an unmeasured zero",
     "the guard the whole ASIO fix depends on removed, which is how the search stops on a driver that said nothing",
     "        return roundTrip > 0.0 && roundTrip <= 15.0;",
     "        return roundTrip <= 15.0;"),

    ("playable reaches past the warning",
     "a round trip called playable and too slow to play at the same time, so the studio says both",
     "        return roundTrip > 0.0 && roundTrip <= 15.0;",
     "        return roundTrip > 0.0 && roundTrip <= 35.0;"),

    ("playable stops one millisecond early",
     "a machine at the best it can do reported as a failure, which the header says is what setting this at ten would do",
     "        return roundTrip > 0.0 && roundTrip <= 15.0;",
     "        return roundTrip > 0.0 && roundTrip <= 5.0;"),

    ("the warning never fires",
     "a round trip nobody can play through reported without comment, which is the state the bug report was filed from",
     "    inline bool tooSlowToPlay (double roundTrip) { return roundTrip > 30.0; }",
     "    inline bool tooSlowToPlay (double roundTrip) { return false; }"),

    ("the warning fires on everything",
     "a complaint about the latency of a studio that is running at four milliseconds",
     "    inline bool tooSlowToPlay (double roundTrip) { return roundTrip > 30.0; }",
     "    inline bool tooSlowToPlay (double roundTrip) { return roundTrip > 1.0; }"),
]

EXPECTED_SURVIVORS = {
    "the bound is doubled":
        "a genuine no-op, and worth keeping as one rather than tightening the test until it "
        "fails. 1 << 23 is 175 seconds at 48 kHz against the 87 the shipped bound gives, so "
        "both are far outside anything a device reports, neither lets a sum near INT_MAX, and "
        "every figure a real driver can produce passes through both untouched. The only thing "
        "that moves is the accuracy of the word 'minute and a half' in the comment, and a test "
        "that failed on this would be asserting which constant was written rather than what the "
        "code answers. The direction that matters is downward, where legitimate figures start "
        "being clipped, and `theBoundIsTheSizeItClaims` fails on that at 1 << 12 and on the way "
        "up at 1 << 24, so the window is pinned at both ends and this sits inside it.",

    "the bound caps the sum rather than each side":
        "a genuine no-op. Capping the total at `maxLatencySamples` instead of each side halves "
        "the ceiling from 8388608 to 4194304, and nothing can tell: both are 87 seconds or more "
        "at 48 kHz, no real driver comes within three orders of magnitude of either, and both "
        "keep every downstream sum in RecordAlign.h well inside an int. Identified by an audit "
        "of this change as a mutation that ought to survive, and checked rather than assumed.",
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

        open(os.path.join(include, "AudioDefaults.h"), "w").write(mutated)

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
                tail = [line for line in run_result.stderr.splitlines() if line.strip()][-1:] or [""]
                detail = "exited %d: %s" % (run_result.returncode, tail[0].strip()[:90])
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
