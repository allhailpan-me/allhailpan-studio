#!/usr/bin/env python3
"""
Mutation testing for the device side of the loopback measurement:
Source/LatencyCalibration.h against Tests/LatencyCalibrationTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a sign, an
index, a bound, a reset dropped, two lines swapped. The kind of thing somebody
could write believing it, not a random character swap.

Why it matters here. Nothing in this file can announce that it is wrong. What
it publishes is a round trip in samples, which RecordAlign.h turns into the
place every recorded take is written down, so a figure that is out by a little
is every take sitting a little away from where it was played: no error, no
click, nothing on a meter. The other half of the file is the output clear, and
the failure there is stale scratch memory summed into somebody's mix at full
scale out of a speaker the probe is not even using.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived,
and every one was an out of bounds read that the sanitized suite catches and a
plain -O2 build does not. A harness weaker than the real test run reports gaps
that are not there and hides the ones that are.

    python3 Research/latency-calibration-mutations.py          all of them
    python3 Research/latency-calibration-mutations.py 3 11     just those two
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

TESTS = ["LatencyCalibrationTest.cpp"]

HEADER = "LatencyCalibration.h"

# (short name, what it breaks in the studio, text to find, text to put there)
MUTATIONS = [
    # ---- the output clear, which is the one that reaches a speaker --------
    ('only the probe channel is cleared',
     'stale scratch memory out of every other output at full scale',
     """        for (int channel = 0; channel < numOutputChannels; ++channel)
            if (auto* out = outputChannelData[channel])
                juce::FloatVectorOperations::clear (out, numSamples);""",
     """        if (outputIndex >= 0 && outputIndex < numOutputChannels)
            if (auto* only = outputChannelData[outputIndex])
                juce::FloatVectorOperations::clear (only, numSamples);"""),

    ('the clear stops one channel short',
     'the last output carries whatever was in that memory',
     "for (int channel = 0; channel < numOutputChannels; ++channel)",
     "for (int channel = 0; channel < numOutputChannels - 1; ++channel)"),

    ('the clear starts at channel one',
     'the first output carries whatever was in that memory',
     "for (int channel = 0; channel < numOutputChannels; ++channel)",
     "for (int channel = 1; channel < numOutputChannels; ++channel)"),

    ('the clear leaves the last sample',
     'one stale sample per block per channel, which is a click at the block rate',
     "                juce::FloatVectorOperations::clear (out, numSamples);",
     "                juce::FloatVectorOperations::clear (out, numSamples - 1);"),

    ('the clear runs one sample long',
     'a write past the end of the buffer the device handed over',
     "                juce::FloatVectorOperations::clear (out, numSamples);",
     "                juce::FloatVectorOperations::clear (out, numSamples + 1);"),

    # ---- the guard that is before the clear on purpose --------------------
    ('the guard moved back after the clear',
     'a block length of -4 is a memset of eighteen exabytes',
     """        if (numSamples <= 0)
            return;

        // Every channel, because this callback is handed a scratch buffer that
        // nothing cleared and whatever is left in it is summed into the mix.
        // See the note at the top of this file.
        for (int channel = 0; channel < numOutputChannels; ++channel)
            if (auto* out = outputChannelData[channel])
                juce::FloatVectorOperations::clear (out, numSamples);""",
     """        // Every channel, because this callback is handed a scratch buffer that
        // nothing cleared and whatever is left in it is summed into the mix.
        // See the note at the top of this file.
        for (int channel = 0; channel < numOutputChannels; ++channel)
            if (auto* out = outputChannelData[channel])
                juce::FloatVectorOperations::clear (out, numSamples);

        if (numSamples <= 0)
            return;"""),

    ('the guard only refuses zero',
     'a negative block length passes straight through to the clear',
     """        if (numSamples <= 0)
            return;""",
     """        if (numSamples == 0)
            return;"""),

    ('the guard lets zero through',
     'a zero length block is processed rather than refused',
     """        if (numSamples <= 0)
            return;""",
     """        if (numSamples < 0)
            return;"""),

    # ---- which socket is actually measured -------------------------------
    ('the input index is off by one',
     'a read one channel past what the device handed over',
     "        const float* in = (inputIndex >= 0 && inputIndex < numInputChannels)",
     "        const float* in = (inputIndex >= 0 && inputIndex <= numInputChannels)"),

    ('the output index is off by one',
     'the probe is written one channel past what the device handed over',
     "        float* out = (outputIndex >= 0 && outputIndex < numOutputChannels)",
     "        float* out = (outputIndex >= 0 && outputIndex <= numOutputChannels)"),

    ('a negative input index is accepted',
     'a read before the start of the channel array',
     "        const float* in = (inputIndex >= 0 && inputIndex < numInputChannels)",
     "        const float* in = (inputIndex < numInputChannels)"),

    ('a negative output index is accepted',
     'the probe is written before the start of the channel array',
     "        float* out = (outputIndex >= 0 && outputIndex < numOutputChannels)",
     "        float* out = (outputIndex < numOutputChannels)"),

    ('the two indices are swapped',
     'the measurement is of a pair of sockets nobody chose',
     """        const float* in = (inputIndex >= 0 && inputIndex < numInputChannels)
                              ? inputChannelData[inputIndex]
                              : nullptr;

        float* out = (outputIndex >= 0 && outputIndex < numOutputChannels)
                         ? outputChannelData[outputIndex]
                         : nullptr;""",
     """        const float* in = (outputIndex >= 0 && outputIndex < numInputChannels)
                              ? inputChannelData[outputIndex]
                              : nullptr;

        float* out = (inputIndex >= 0 && inputIndex < numOutputChannels)
                         ? outputChannelData[inputIndex]
                         : nullptr;"""),

    ('the input is never read',
     'nothing ever comes back, so no cable is ever found',
     "        probe.process (in, out, numSamples);",
     "        probe.process (nullptr, out, numSamples);"),

    ('the probe is not driven at all',
     'silence down the cable and no measurement, while the panel looks busy',
     "        probe.process (in, out, numSamples);",
     "        (void) in; (void) out;"),

    ('the probe is given one sample fewer',
     'a sample of each block undemodulated and unwritten',
     "        probe.process (in, out, numSamples);",
     "        probe.process (in, out, numSamples - 1);"),

    # ---- the clock and the publish cadence -------------------------------
    ('elapsed counts blocks rather than samples',
     'the panel decides no cable against a clock running hundreds of times slow',
     "        elapsed.fetch_add (numSamples, std::memory_order_relaxed);",
     "        elapsed.fetch_add (1, std::memory_order_relaxed);"),

    ('the resolve counter counts blocks',
     'the reading is published hundreds of times less often than the panel polls',
     "        sinceResolve += numSamples;",
     "        sinceResolve += 1;"),

    ('the interval is four times a second',
     'half as many readings as the panel is built around',
     "        resolveInterval = rate >= 8.0 ? (int) (rate / 8.0) : 1 << 20;",
     "        resolveInterval = rate >= 4.0 ? (int) (rate / 4.0) : 1 << 20;"),

    ('the interval bound is back to rate > 0',
     'any rate under 8 Hz resolves on every block, so the clipping guard sees one block',
     "        resolveInterval = rate >= 8.0 ? (int) (rate / 8.0) : 1 << 20;",
     "        resolveInterval = rate > 0.0 ? (int) (rate / 8.0) : 1 << 20;"),

    ('the interval falls back to zero',
     'a device reporting no rate resolves on every block',
     "        resolveInterval = rate >= 8.0 ? (int) (rate / 8.0) : 1 << 20;",
     "        resolveInterval = rate >= 8.0 ? (int) (rate / 8.0) : 0;"),

    ('the resolve counter is not cleared',
     'every block resolves once the first interval has passed',
     """            sinceResolve = 0;
            published.store (LatencyProbe::pack (probe.read()), std::memory_order_relaxed);""",
     """            published.store (LatencyProbe::pack (probe.read()), std::memory_order_relaxed);"""),

    ('nothing is ever published',
     'the panel never shows a reading at all',
     "            published.store (LatencyProbe::pack (probe.read()), std::memory_order_relaxed);",
     "            published.store (LatencyProbe::pack ({}), std::memory_order_relaxed);"),

    ('the resolve test is strictly greater',
     'the interval is one sample longer than it says',
     "        if (sinceResolve >= resolveInterval)",
     "        if (sinceResolve > resolveInterval)"),

    # ---- what a restart and a retake have to drop ------------------------
    ('the reading survives a device restart',
     'a figure measured through the previous sample rate, offered as this one',
     """        published.store (LatencyProbe::pack ({}), std::memory_order_relaxed);

        probe.reset (rate);""",
     """        probe.reset (rate);"""),

    ('the reading survives a retake',
     'the previous cable\'s number is on show while the new one settles',
     """        published.store (LatencyProbe::pack ({}), std::memory_order_relaxed);
        sinceResolve = 0;

        running = true;""",
     """        sinceResolve = 0;

        running = true;"""),

    ('the demodulator is not emptied',
     'what was learned from the previous cable is carried into the new one',
     """        probe.reset (rate);
        sinceResolve = 0;""",
     """        sinceResolve = 0;"""),

    ('the clock is not restarted',
     'elapsed time is of the previous device, so no cable is decided too early',
     "        elapsed.store (0, std::memory_order_relaxed);",
     "        elapsed.store (elapsed.load (std::memory_order_relaxed), std::memory_order_relaxed);"),

    ('the rate is never published',
     'the panel cannot tell a device is open and the probe stays silent',
     "        sampleRate.store (rate, std::memory_order_relaxed);",
     "        sampleRate.store (0.0, std::memory_order_relaxed);"),

    # ---- the lifecycle ---------------------------------------------------
    ('stop leaves it running',
     'the panel offers to stop a measurement that has already stopped',
     """        running = false;
        devices.removeAudioCallback (this);""",
     """        devices.removeAudioCallback (this);"""),

    ('stop does not remove the callback',
     'the probe plays on after the panel is closed, into a dead object at the end',
     """        running = false;
        devices.removeAudioCallback (this);""",
     """        running = false;"""),

    ('stop is inverted',
     'nothing can ever be stopped',
     """        if (! running)
            return;""",
     """        if (running)
            return;"""),

    ('the destructor does not stop',
     'the device manager keeps calling a destroyed object on the audio thread',
     "    ~LatencyCalibration() override { stop(); }",
     "    ~LatencyCalibration() override {}"),

    ('start does not stop first',
     'a second registration, so the probe reaches the socket twice over',
     """    void start (int outputChannel, int inputChannel)
    {
        stop();""",
     """    void start (int outputChannel, int inputChannel)
    {"""),

    ('start ignores a closed device',
     'a measurement that reports itself as running with nothing open',
     """        if (device == nullptr)
            return;""",
     """        if (device == nullptr)
            (void) device;"""),

    ('running is set before the device is checked',
     'the panel shows a measurement running that was never started',
     """        auto* device = devices.getCurrentAudioDevice();

        if (device == nullptr)
            return;""",
     """        running = true;

        auto* device = devices.getCurrentAudioDevice();

        if (device == nullptr)
            return;"""),

    # ---- the pairing a name is offered against ---------------------------
    ('the enabled test is inverted',
     'every channel the device does not have is offered and none that it has',
     "            if (active[i])",
     "            if (! active[i])"),

    ('the index offered is the name position',
     'the name of the twelfth input measured as the twelfth channel of four',
     "                result.add ({ callbackIndex++, names[i] });",
     "                result.add ({ i, names[i] });"),

    ('the index offered starts at one',
     'every channel measured is the one after the one named',
     "                result.add ({ callbackIndex++, names[i] });",
     "                result.add ({ ++callbackIndex, names[i] });"),

    ('the names come from the other direction',
     'output names offered for inputs and inputs for outputs',
     "        const auto names  = input ? device.getInputChannelNames()  : device.getOutputChannelNames();",
     "        const auto names  = input ? device.getOutputChannelNames() : device.getInputChannelNames();"),

    ('the enabled set comes from the other direction',
     'the inputs offered are whichever outputs happen to be enabled',
     "        const auto active = input ? device.getActiveInputChannels() : device.getActiveOutputChannels();",
     "        const auto active = input ? device.getActiveOutputChannels() : device.getActiveInputChannels();"),

    # ---- reading the answer back -----------------------------------------
    ('elapsedSeconds divides by whatever the rate is',
     'a device reporting no rate gives an infinite elapsed time',
     "        return rate > 0.0 ? (double) elapsed.load (std::memory_order_relaxed) / rate : 0.0;",
     "        return (double) elapsed.load (std::memory_order_relaxed) / rate;"),

    ('latest ignores what was published',
     'the panel is handed nothing however well the measurement is going',
     "        return LatencyProbe::unpack (published.load (std::memory_order_relaxed));",
     "        return LatencyProbe::unpack (0);"),
]


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # The whole of Source is copied and the mutation applied in the copy,
        # rather than putting one mutated header on an include path ahead of
        # the real tree: a quoted include resolves against the directory of the
        # file doing the including before it looks at any -I path, so the
        # mutation would not be seen at all. See the note in
        # Research/send-tap-mutations.py, which got that wrong once and
        # reported a clean result.
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, HEADER)
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times" % text.count(old))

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

                if not lines:
                    for stream in (ran.stdout, ran.stderr):
                        for l in stream.splitlines():
                            if "runtime error" in l or "ERROR: AddressSanitizer" in l:
                                detail = l.strip()
                                break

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

    results.sort()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    survived = [r for r in results if r[3] == "SURVIVED"]
    other = [r for r in results if r[3] in ("ANCHOR", "NO BUILD")]

    for index, name, breaks, verdict, detail in results:
        print("%-9s %2d  %s" % (verdict, index, name))

        if verdict == "SURVIVED":
            print("              breaks: %s" % breaks)
        elif detail:
            print("              %s" % detail[:150])

    print()
    print("%d of %d caught, %d survived, %d neither"
          % (caught, len(results), len(survived), len(other)))

    for index, name, breaks, verdict, detail in survived:
        print("  SURVIVOR %d: %s (%s)" % (index, name, breaks))

    return 0


if __name__ == "__main__":
    sys.exit(main())
