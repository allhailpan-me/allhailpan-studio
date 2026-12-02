// ---------------------------------------------------------------------------
// Checks the device side of the loopback measurement.
//
// LatencyProbe.h is the arithmetic and is tested to death. This file is the
// part that was left: the callback that plays the probe down one output, reads
// one input, pairs a channel somebody picked with the channel the callback is
// handed, and publishes the answer. It had no test at all, and PR #78's own
// audit said where that mattered: "both serious ones were in the JUCE side,
// which is the part nothing tests".
//
// What it decides is the round trip, which RecordAlign.h turns into the place
// every recorded take is written down. Nothing here errors when it is wrong.
// Every take just sits a few milliseconds from where it was played.
//
// So the checks are properties rather than arithmetic:
//
//   - a cable from one output to one input measures the delay in that cable,
//     to a fraction of a sample, at every rate a device can open at, with the
//     channels it was asked for and not channel 0
//   - a cable on channels it was not asked for measures nothing
//   - every output channel comes back silent, because this callback is handed
//     a scratch buffer that nothing cleared and whatever is left in it is
//     summed into the mix at full scale
//   - a block length of zero or less writes nothing at all, the guard being
//     before the clear rather than after it
//   - the channel a name is offered against is the channel that gets measured
//   - a reading from before a device restart is never shown as a reading from
//     after it
//
// The JUCE surface is stubbed below and is deliberately stricter than JUCE.
// FloatVectorOperations::clear is a zeromem with no check of its own, so a
// negative length there is a memset of eighteen exabytes: the stub notices
// that rather than reproducing it, and knows how long each buffer really is.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

//==============================================================================
namespace harness
{
    int failures = 0;

    void fail (const std::string& what)
    {
        std::printf ("  FAIL: %s\n", what.c_str());
        ++failures;
    }

    /** The buffers the callback under test is allowed to write to, with their
        real lengths, so that a clear running off the end of one is caught here
        and named rather than left to the sanitizers to describe. */
    struct Span
    {
        const float* begin;
        const float* end;
    };

    std::vector<Span> writable;

    void allowWrites (const float* begin, std::size_t length)
    {
        writable.push_back ({ begin, begin + length });
    }

    void forgetWrites() { writable.clear(); }

    void checkedClear (float* dest, int num)
    {
        if (dest == nullptr)
        {
            fail ("clear called on a null channel pointer");
            return;
        }

        if (num < 0)
        {
            fail ("clear called with a negative length, which in the real "
                  "FloatVectorOperations is a memset of (size_t) num * 4 bytes");
            return;
        }

        for (const auto& span : writable)
        {
            if (dest >= span.begin && dest < span.end)
            {
                if (dest + num > span.end)
                {
                    fail ("clear ran past the end of the buffer it was given");
                    return;
                }

                for (int i = 0; i < num; ++i)
                    dest[i] = 0.0f;

                return;
            }
        }

        fail ("clear called on a buffer that was never handed to the callback");
    }
}

//==============================================================================
// --- the JUCE surface LatencyCalibration.h uses ----------------------------

#define JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Class) \
    Class (const Class&) = delete;                          \
    Class& operator= (const Class&) = delete;

namespace juce
{
    using String = std::string;

    class StringArray
    {
    public:
        void add (const String& s) { items.push_back (s); }
        int size() const { return (int) items.size(); }

        /** Bounds checked, where the real one returns an empty string, so a
            loop that walks past the name array is a failure here. */
        const String& operator[] (int i) const { return items.at ((std::size_t) i); }

    private:
        std::vector<String> items;
    };

    /** Enough of juce::BigInteger to be an active channel set. */
    class BigInteger
    {
    public:
        void setBit (int i)
        {
            if (i >= (int) bits.size())
                bits.resize ((std::size_t) i + 1, false);

            bits[(std::size_t) i] = true;
        }

        bool operator[] (int i) const
        {
            return i >= 0 && i < (int) bits.size() && bits[(std::size_t) i];
        }

    private:
        std::vector<bool> bits;
    };

    template <typename T>
    class Array
    {
    public:
        void add (const T& v) { items.push_back (v); }
        int size() const { return (int) items.size(); }
        const T& operator[] (int i) const { return items.at ((std::size_t) i); }

    private:
        std::vector<T> items;
    };

    struct FloatVectorOperations
    {
        static void clear (float* dest, int num) { harness::checkedClear (dest, num); }
    };

    struct AudioIODeviceCallbackContext {};

    class AudioIODevice
    {
    public:
        virtual ~AudioIODevice() = default;

        virtual double      getCurrentSampleRate() = 0;
        virtual StringArray getInputChannelNames() = 0;
        virtual StringArray getOutputChannelNames() = 0;
        virtual BigInteger  getActiveInputChannels() const = 0;
        virtual BigInteger  getActiveOutputChannels() const = 0;
    };

    class AudioIODeviceCallback
    {
    public:
        virtual ~AudioIODeviceCallback() = default;

        virtual void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                                       int numInputChannels,
                                                       float* const* outputChannelData,
                                                       int numOutputChannels,
                                                       int numSamples,
                                                       const AudioIODeviceCallbackContext& context) = 0;

        virtual void audioDeviceAboutToStart (AudioIODevice* device) = 0;
        virtual void audioDeviceStopped() = 0;
    };

    /** The parts of AudioDeviceManager this class touches, behaving the way
        the real one at 9.0.3 does: a callback already in the list is not added
        twice, adding one while a device is open delivers
        audioDeviceAboutToStart to it, and removing one delivers
        audioDeviceStopped. Getting those wrong would mean the probe never
        learned its sample rate and every check below would measure a fiction.
    */
    class AudioDeviceManager
    {
    public:
        void addAudioCallback (AudioIODeviceCallback* cb)
        {
            ++addCalls;

            if (std::find (callbacks.begin(), callbacks.end(), cb) != callbacks.end())
                return;

            callbacks.push_back (cb);

            if (device != nullptr)
                cb->audioDeviceAboutToStart (device);
        }

        void removeAudioCallback (AudioIODeviceCallback* cb)
        {
            ++removeCalls;

            const auto it = std::find (callbacks.begin(), callbacks.end(), cb);

            if (it == callbacks.end())
                return;

            callbacks.erase (it);
            cb->audioDeviceStopped();
        }

        AudioIODevice* getCurrentAudioDevice() const noexcept { return device; }

        /** What the real manager delivers when a device is closed and reopened,
            which is how a sample rate or buffer size change arrives. */
        void restartDevice()
        {
            for (auto* cb : callbacks) cb->audioDeviceStopped();
            for (auto* cb : callbacks) cb->audioDeviceAboutToStart (device);
        }

        AudioIODevice* device = nullptr;
        std::vector<AudioIODeviceCallback*> callbacks;
        int addCalls = 0, removeCalls = 0;
    };
}

#include "LatencyCalibration.h"

//==============================================================================
/** A device whose channel layout and rate the checks set directly. */
class Device : public juce::AudioIODevice
{
public:
    double rate = 48000.0;

    std::vector<std::string> inputNames  { "In 1",  "In 2"  };
    std::vector<std::string> outputNames { "Out 1", "Out 2" };
    std::vector<int>         activeInputs  { 0, 1 };
    std::vector<int>         activeOutputs { 0, 1 };

    double getCurrentSampleRate() override { return rate; }

    juce::StringArray getInputChannelNames() override  { return asArray (inputNames); }
    juce::StringArray getOutputChannelNames() override { return asArray (outputNames); }

    juce::BigInteger getActiveInputChannels() const override  { return asSet (activeInputs); }
    juce::BigInteger getActiveOutputChannels() const override { return asSet (activeOutputs); }

private:
    static juce::StringArray asArray (const std::vector<std::string>& v)
    {
        juce::StringArray a;
        for (const auto& s : v) a.add (s);
        return a;
    }

    static juce::BigInteger asSet (const std::vector<int>& v)
    {
        juce::BigInteger b;
        for (auto i : v) b.setBit (i);
        return b;
    }
};

//==============================================================================
/** A device, a manager, the class under test, and a cable.

    The cable is the whole point: the input of each block is what was played
    `cableDelay` samples ago, which is what an interface with a jack lead in it
    does, so what comes out of the measurement can be compared against a delay
    the test chose.
*/
struct Rig
{
    juce::AudioDeviceManager manager;
    Device                   device;
    LatencyCalibration       calibration { manager };

    int inputChannels  = 2;
    int outputChannels = 2;
    int nullOutput     = -1;   /**< a channel the device hands over as null */

    int   cableOut   = -1;
    int   cableIn    = -1;
    int   cableDelay = 0;
    float cableGain  = 0.5f;

    std::vector<float> played;      /**< every sample written to cableOut */
    long long          position = 0;

    Rig() { manager.device = &device; }

    /** One block. The output buffers are poisoned first, because what this
        callback is handed is a scratch buffer nothing cleared, and a channel
        left alone is that poison summed into somebody's mix. */
    std::vector<std::vector<float>> block (int numSamples, float poison = 0.9f)
    {
        const int alloc = numSamples > 0 ? numSamples : 8;

        std::vector<std::vector<float>> out ((std::size_t) outputChannels,
                                             std::vector<float> ((std::size_t) alloc, poison));
        std::vector<std::vector<float>> in ((std::size_t) inputChannels,
                                            std::vector<float> ((std::size_t) alloc, 0.0f));

        if (cableIn >= 0 && cableIn < inputChannels && numSamples > 0)
            for (int j = 0; j < numSamples; ++j)
            {
                const long long from = position + j - cableDelay;

                in[(std::size_t) cableIn][(std::size_t) j] =
                    (from >= 0 && from < (long long) played.size())
                        ? cableGain * played[(std::size_t) from]
                        : 0.0f;
            }

        std::vector<const float*> inPtr ((std::size_t) inputChannels, nullptr);
        std::vector<float*>       outPtr ((std::size_t) outputChannels, nullptr);

        harness::forgetWrites();

        for (int c = 0; c < inputChannels; ++c)
            inPtr[(std::size_t) c] = in[(std::size_t) c].data();

        for (int c = 0; c < outputChannels; ++c)
        {
            if (c == nullOutput)
                continue;

            outPtr[(std::size_t) c] = out[(std::size_t) c].data();
            harness::allowWrites (out[(std::size_t) c].data(), (std::size_t) alloc);
        }

        const juce::AudioIODeviceCallbackContext context;

        for (auto* cb : manager.callbacks)
            cb->audioDeviceIOCallbackWithContext (inPtr.data(), inputChannels,
                                                  outPtr.data(), outputChannels,
                                                  numSamples, context);

        if (numSamples > 0)
        {
            if (cableOut >= 0 && cableOut < outputChannels && cableOut != nullOutput)
                for (int j = 0; j < numSamples; ++j)
                    played.push_back (out[(std::size_t) cableOut][(std::size_t) j]);
            else
                played.insert (played.end(), (std::size_t) numSamples, 0.0f);

            position += numSamples;
        }

        harness::forgetWrites();
        return out;
    }

    /** Blocks for `seconds` of audio at the device's rate. */
    void run (double seconds, int blockSize)
    {
        const long long total = (long long) (seconds * device.rate);

        for (long long done = 0; done < total; done += blockSize)
            block (blockSize);
    }
};

const char* nameOf (LatencyProbe::Status s)
{
    switch (s)
    {
        case LatencyProbe::Status::noSignal:    return "noSignal";
        case LatencyProbe::Status::ok:          return "ok";
        case LatencyProbe::Status::tooHot:      return "tooHot";
        case LatencyProbe::Status::unreliable:  return "unreliable";
        case LatencyProbe::Status::implausible: return "implausible";
    }

    return "?";
}

//==============================================================================
/** Every output channel comes back silent, and none comes back untouched.

    A second callback on an AudioDeviceManager is handed a tempBuffer that is
    sized without clearing and then summed into the real output for every
    channel and every sample, so a channel this callback leaves alone is stale
    audio at full scale out of somebody's other speaker.
*/
void checkEveryOutputChannelIsWritten()
{
    std::printf ("every output channel is written, and only the probe's carries signal\n");

    for (int channels : { 1, 2, 4, 8 })
        for (int probeOut : { 0, channels / 2, channels - 1 })
            for (int blockSize : { 1, 16, 64, 480, 512 })
            {
                Rig rig;
                rig.outputChannels = channels;
                rig.inputChannels  = channels;
                rig.calibration.start (probeOut, 0);

                const float poison = 0.9f;
                const auto out = rig.block (blockSize, poison);

                for (int c = 0; c < channels; ++c)
                    for (int j = 0; j < blockSize; ++j)
                    {
                        const float v = out[(std::size_t) c][(std::size_t) j];

                        if (v == poison)
                        {
                            harness::fail ("channel " + std::to_string (c) + " of "
                                           + std::to_string (channels) + " left unwritten at sample "
                                           + std::to_string (j) + ", so what was in that memory is "
                                           "summed into the mix");
                            return;
                        }

                        if (c != probeOut && v != 0.0f)
                        {
                            harness::fail ("channel " + std::to_string (c) + " is not silent "
                                           "though the probe plays down " + std::to_string (probeOut));
                            return;
                        }
                    }
            }

    std::printf ("  all of 1, 2, 4 and 8 channels, probe at each end and the middle, "
                 "blocks of 1 to 512\n");
}

//==============================================================================
/** A block length of zero or less writes nothing at all.

    The guard is before the clear and not after it. FloatVectorOperations is a
    zeromem of num * sizeof (float) with no check of its own, so a block of -4
    arriving while a backend shuts down was a memset of eighteen exabytes, and
    the guard that would have stopped it ran next. The stub's clear reports a
    negative length rather than reproducing it.
*/
void checkNonPositiveBlocksWriteNothing()
{
    std::printf ("a block of zero or less is refused before anything is cleared\n");

    for (int blockSize : { 0, -1, -4, -512 })
    {
        Rig rig;
        rig.calibration.start (0, 0);

        const float poison = 0.9f;
        const auto out = rig.block (blockSize, poison);

        for (int c = 0; c < rig.outputChannels; ++c)
            for (std::size_t j = 0; j < out[(std::size_t) c].size(); ++j)
                if (out[(std::size_t) c][j] != poison)
                {
                    harness::fail ("a block of " + std::to_string (blockSize) + " wrote to "
                                   "channel " + std::to_string (c));
                    return;
                }

        if (rig.calibration.elapsedSeconds() != 0.0)
        {
            harness::fail ("a block of " + std::to_string (blockSize) + " counted as elapsed time");
            return;
        }
    }

    std::printf ("  0, -1, -4 and -512 all write nothing and count no time\n");
}

//==============================================================================
/** A null channel pointer is skipped rather than cleared. */
void checkNullOutputChannel()
{
    std::printf ("a null output channel is skipped\n");

    for (int probeOut : { 0, 1 })
    {
        Rig rig;
        rig.outputChannels = 2;
        rig.nullOutput     = 1;
        rig.calibration.start (probeOut, 0);

        const float poison = 0.9f;
        const auto out = rig.block (64, poison);

        for (int j = 0; j < 64; ++j)
            if (out[0][(std::size_t) j] == poison)
            {
                harness::fail ("the channel that was not null was left unwritten");
                return;
            }
    }

    std::printf ("  the live channel is still written, with the probe on each of the two\n");
}

//==============================================================================
/** An index the device does not have measures nothing, and still clears.

    Deliberately still calls the probe, so a device with nothing patchable
    reports no signal rather than sitting there looking busy.
*/
void checkIndicesOutOfRange()
{
    std::printf ("an out of range channel index reports no signal and still clears\n");

    // Two of these are the channel count exactly, which is the one index an
    // off by one bound admits and the only one that distinguishes `<` from
    // `<=`. The first version of this check tried 5 and 9 against a device
    // with 2 channels, so both bounds could be loosened and nothing noticed.
    const struct { int out, in; const char* what; } cases[]
    {
        {  2,  0, "output index exactly the channel count" },
        {  0,  2, "input index exactly the channel count"  },
        {  5,  0, "output index past the end"              },
        {  0,  9, "input index past the end"               },
        { -1,  0, "negative output index"                  },
        {  0, -1, "negative input index"                   },
        { -1, -1, "both negative"                          }
    };

    for (const auto& c : cases)
    {
        Rig rig;
        rig.cableOut = 0;
        rig.cableIn  = 0;
        rig.cableDelay = 512;
        rig.calibration.start (c.out, c.in);
        rig.run (0.4, 256);

        const auto reading = rig.calibration.latest();

        if (reading.status != LatencyProbe::Status::noSignal)
        {
            harness::fail (std::string (c.what) + " reported "
                           + nameOf (reading.status) + " rather than no signal");
            return;
        }

        if (rig.calibration.elapsedSeconds() <= 0.0)
        {
            harness::fail (std::string (c.what) + " stopped the clock, so the panel "
                           "cannot tell no cable from not settled yet");
            return;
        }
    }

    std::printf ("  seven out of range pairings including the count itself, all no signal\n");
}

//==============================================================================
/** The property the whole file exists to produce: a cable from one output back
    into one input measures the delay in that cable.

    Deliberately never channel 0 on either side, and the channels that are not
    the cable are left silent, so a callback that read or wrote channel 0, or
    that swapped the two indices, measures nothing and this check fails rather
    than quietly passing on a measurement of the wrong socket.
*/
void checkTheRoundTripIsMeasured()
{
    std::printf ("a cable of a known delay measures that delay\n");

    const struct { double rate; int block, delay, out, in; } cases[]
    {
        {  44100.0, 256,  512, 1, 1 },
        {  48000.0, 512, 1024, 1, 2 },
        {  48000.0, 128,  600, 3, 1 },
        {  88200.0, 256, 2048, 2, 3 },
        {  96000.0, 512, 4096, 1, 1 },
        {  96000.0, 480,  960, 2, 0 },
        { 176400.0, 512, 8192, 0, 3 },
        { 192000.0, 1024, 6000, 3, 2 }
    };

    double worst = 0.0;

    for (const auto& c : cases)
    {
        Rig rig;
        rig.inputChannels  = 4;
        rig.outputChannels = 4;
        rig.device.rate    = c.rate;
        rig.cableOut       = c.out;
        rig.cableIn        = c.in;
        rig.cableDelay     = c.delay;

        rig.calibration.start (c.out, c.in);
        rig.run (0.8, c.block);

        const auto reading = rig.calibration.latest();

        if (reading.status != LatencyProbe::Status::ok)
        {
            harness::fail ("a clean cable of " + std::to_string (c.delay) + " samples at "
                           + std::to_string ((int) c.rate) + " out " + std::to_string (c.out)
                           + " into in " + std::to_string (c.in) + " reported "
                           + nameOf (reading.status));
            continue;
        }

        const double error = std::abs (reading.roundTripSamples - (double) c.delay);
        worst = std::max (worst, error);

        if (error > 0.25)
            harness::fail ("measured " + std::to_string (reading.roundTripSamples)
                           + " for a cable of " + std::to_string (c.delay) + " samples at "
                           + std::to_string ((int) c.rate));

        if (reading.inverted)
            harness::fail ("a cable that is the right way round came back flagged as reversed");
    }

    std::printf ("  eight cables, 44.1 to 192 kHz, worst error %.4f samples\n", worst);
}

//==============================================================================
/** A cable on channels it was not asked about measures nothing.

    This is the fault the channel pairing exists to prevent, seen from the
    measurement end: offering somebody the name of one socket and measuring
    another is a figure every take afterwards is aligned by.
*/
void checkOnlyTheChosenPairIsMeasured()
{
    std::printf ("a cable on other channels measures nothing\n");

    const struct { int startOut, startIn, cableOut, cableIn; const char* what; } cases[]
    {
        { 1, 1, 1, 0, "the cable returns to another input" },
        { 1, 1, 0, 1, "the cable leaves another output"    },
        { 2, 3, 3, 2, "the two are swapped"                }
    };

    for (const auto& c : cases)
    {
        Rig rig;
        rig.inputChannels  = 4;
        rig.outputChannels = 4;
        rig.cableOut       = c.cableOut;
        rig.cableIn        = c.cableIn;
        rig.cableDelay     = 1024;

        rig.calibration.start (c.startOut, c.startIn);
        rig.run (0.8, 256);

        const auto reading = rig.calibration.latest();

        if (reading.status != LatencyProbe::Status::noSignal)
        {
            harness::fail (std::string (c.what) + " and it reported "
                           + nameOf (reading.status) + " with "
                           + std::to_string (reading.roundTripSamples) + " samples");
            return;
        }
    }

    std::printf ("  three mispatchings, all no signal\n");
}

//==============================================================================
/** The channel a name is offered against is the channel the callback indexes.

    A device can have sixteen inputs with four of them enabled and the callback
    is handed the four, compacted and ascending. Offering the name of the
    twelfth and then measuring the second is a measurement of something nobody
    patched, and nothing about the number that comes back says so.
*/
void checkChannelPairing()
{
    std::printf ("the active channels are paired with the index a callback finds them at\n");

    std::mt19937 rng (20261202);

    for (int trial = 0; trial < 2000; ++trial)
    {
        Device device;
        device.inputNames.clear();
        device.outputNames.clear();

        const int count = 1 + (int) (rng() % 16);

        for (int i = 0; i < count; ++i)
        {
            device.inputNames.push_back ("In " + std::to_string (i + 1));
            device.outputNames.push_back ("Out " + std::to_string (i + 1));
        }

        // The two directions get independently chosen sets, so that taking
        // the names from one direction and the enabled set from the other is
        // a mistake this can see. With one set for both it is invisible.
        std::vector<int> activeIn, activeOut;

        for (int i = 0; i < count; ++i)
        {
            if (rng() % 2 == 0) activeIn.push_back (i);
            if (rng() % 2 == 0) activeOut.push_back (i);
        }

        // A bit set past the end of the name array, which a backend that
        // enabled a channel it has no name for would produce. It must be
        // ignored rather than indexed.
        const bool stray = (rng() % 4) == 0;

        device.activeInputs  = activeIn;
        device.activeOutputs = activeOut;

        if (stray)
        {
            device.activeInputs.push_back (count + 3);
            device.activeOutputs.push_back (count + 3);
        }

        for (bool input : { true, false })
        {
            const auto& active = input ? activeIn : activeOut;
            const auto result = LatencyCalibration::activeChannels (device, input);

            if (result.size() != (int) active.size())
            {
                harness::fail ("trial " + std::to_string (trial) + ": "
                               + std::to_string (active.size()) + " channels are enabled but "
                               + std::to_string (result.size()) + " were offered");
                return;
            }

            for (int i = 0; i < result.size(); ++i)
            {
                if (result[i].index != i)
                {
                    harness::fail ("trial " + std::to_string (trial) + ": entry "
                                   + std::to_string (i) + " is offered as callback index "
                                   + std::to_string (result[i].index)
                                   + ", so the array is not compacted ascending with no gaps");
                    return;
                }

                const std::string expected = (input ? "In " : "Out ")
                                             + std::to_string (active[(std::size_t) i] + 1);

                if (result[i].name != expected)
                {
                    harness::fail ("trial " + std::to_string (trial) + ": callback index "
                                   + std::to_string (i) + " is named " + result[i].name
                                   + " and should be " + expected
                                   + ", so the name somebody picks is not the channel measured");
                    return;
                }
            }
        }
    }

    // Nothing enabled offers nothing, rather than offering a first entry that
    // would be measured as channel 0.
    Device none;
    none.activeInputs.clear();
    none.activeOutputs.clear();

    if (LatencyCalibration::activeChannels (none, true).size() != 0
        || LatencyCalibration::activeChannels (none, false).size() != 0)
        harness::fail ("a device with nothing enabled still offered a channel");

    std::printf ("  2000 random layouts of up to 16 channels, both directions, "
                 "stray bits past the names ignored\n");
}

//==============================================================================
bool differs (const LatencyProbe::Reading& a, const LatencyProbe::Reading& b)
{
    return a.status != b.status
           || a.inverted != b.inverted
           || a.roundTripSamples != b.roundTripSamples
           || a.worstResidual != b.worstResidual
           || a.inputPeak != b.inputPeak;
}

/** The panel is fed about eight readings a second at every rate.

    Counted rather than taken from the expression, because the interval is in
    samples and the test is outside the sample loop, so what the panel actually
    sees is the interval rounded up to a whole block. The gain is ramped so
    that every resolve publishes a word that differs from the last one and the
    publishes can be counted at all.
*/
void checkPublishRate()
{
    std::printf ("the reading is published about eight times a second\n");

    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (int block : { 256, 512 })
        {
            Rig rig;
            rig.device.rate = rate;
            rig.cableOut    = 0;
            rig.cableIn     = 0;
            rig.cableDelay  = 1024;
            rig.cableGain   = 0.05f;

            rig.calibration.start (0, 0);

            const long long total = (long long) rate;
            int publishes = 0;
            auto previous = rig.calibration.latest();

            for (long long done = 0; done < total; done += block)
            {
                rig.cableGain += 0.45f * (float) block / (float) rate;
                rig.block (block);

                const auto now = rig.calibration.latest();

                if (differs (previous, now))
                {
                    ++publishes;
                    previous = now;
                }
            }

            if (publishes < 6 || publishes > 9)
            {
                harness::fail ("at " + std::to_string ((int) rate) + " in blocks of "
                               + std::to_string (block) + " the panel saw "
                               + std::to_string (publishes) + " readings in a second");
                return;
            }
        }

    std::printf ("  six rates, two block sizes, between 6 and 9 readings a second in each\n");
}

//==============================================================================
/** A reading from before a device restart is not shown as a reading from after
    it.

    A device that closes and reopens, which is what a sample rate or buffer
    size change is, empties the demodulator and restarts the clock. If the
    published word survives that, the panel is told the measurement has only
    just begun and simultaneously handed a settled number from the device as it
    was configured before, which is a figure somebody can write down and apply.
*/
void checkARestartDropsTheReading()
{
    std::printf ("a device restart does not leave a settled reading on show\n");

    Rig rig;
    rig.inputChannels  = 2;
    rig.outputChannels = 2;
    rig.cableOut       = 1;
    rig.cableIn        = 1;
    rig.cableDelay     = 1024;

    rig.calibration.start (1, 1);
    rig.run (0.8, 256);

    if (rig.calibration.latest().status != LatencyProbe::Status::ok)
    {
        harness::fail ("the measurement did not settle, so the restart cannot be checked");
        return;
    }

    rig.manager.restartDevice();

    const auto after = rig.calibration.latest();
    const double elapsed = rig.calibration.elapsedSeconds();

    if (elapsed > 0.0)
    {
        harness::fail ("the clock was not restarted, so elapsed time is of the previous device");
        return;
    }

    if (after.status == LatencyProbe::Status::ok)
        harness::fail ("after the restart the clock reads "
                       + std::to_string (elapsed) + " seconds while the reading still says "
                       + std::to_string (after.roundTripSamples)
                       + " samples, measured through the device as it was before");

    std::printf ("  the clock and the reading agree that the measurement has restarted\n");
}

//==============================================================================
/** Taking the measurement again drops everything learned, which is how it is
    retaken after the cable has moved. */
void checkStartingAgainDropsWhatWasLearned()
{
    std::printf ("taking the measurement again measures the new cable\n");

    Rig rig;
    rig.inputChannels  = 4;
    rig.outputChannels = 4;
    rig.cableOut       = 1;
    rig.cableIn        = 2;
    rig.cableDelay     = 1024;

    rig.calibration.start (1, 2);
    rig.run (0.8, 256);

    const auto first = rig.calibration.latest();

    if (first.status != LatencyProbe::Status::ok)
    {
        harness::fail ("the first measurement did not settle");
        return;
    }

    // The cable is moved to another pair of sockets, shortened, and turned
    // down a long way. The level matters as much as the delay: the probe's
    // input peak is taken and cleared by each read, so a measurement that was
    // not emptied publishes the previous cable's loudness as the new cable's,
    // and the panel decides "too hot" and "hearing something that is not the
    // tone" from exactly that figure.
    rig.cableOut = 3;
    rig.cableIn  = 0;
    rig.cableDelay = 512;
    rig.cableGain  = 0.02f;
    rig.played.clear();
    rig.position = 0;

    rig.calibration.start (3, 0);

    if (rig.calibration.latest().status == LatencyProbe::Status::ok)
    {
        harness::fail ("the previous cable's reading survived into the new measurement");
        return;
    }

    // Every reading along the way, not just the one at the end. A demodulator
    // that was not emptied still converges on the new cable eventually, so
    // checking only the final answer cannot tell a measurement that was
    // retaken from one that was carried over and then overtaken.
    const long long total = (long long) (0.8 * rig.device.rate);
    const auto before = rig.calibration.latest();
    bool seenFirstPublish = false;

    for (long long done = 0; done < total; done += 256)
    {
        rig.block (256);

        const auto now = rig.calibration.latest();

        if (now.status == LatencyProbe::Status::ok
            && std::abs (now.roundTripSamples - 1024.0) < 1.0)
        {
            harness::fail ("after the cable moved to a 512 sample loop the measurement "
                           "reported the previous cable's 1024 samples, so what the "
                           "demodulator had learned was not dropped");
            return;
        }

        if (! seenFirstPublish && differs (before, now))
        {
            seenFirstPublish = true;

            // The new cable peaks around 0.006 and the old one around 0.145.
            if (now.inputPeak > 0.05f)
            {
                harness::fail ("the first reading of the new cable reports a peak of "
                               + std::to_string (now.inputPeak)
                               + ", which is the previous cable's level and not this one's");
                return;
            }
        }
    }

    if (! seenFirstPublish)
    {
        harness::fail ("nothing was published at all after the measurement was retaken");
        return;
    }

    const auto second = rig.calibration.latest();

    if (second.status != LatencyProbe::Status::ok
        || std::abs (second.roundTripSamples - 512.0) > 0.25)
    {
        harness::fail ("after moving the cable the measurement reported "
                       + std::string (nameOf (second.status)) + " "
                       + std::to_string (second.roundTripSamples)
                       + " samples where the new cable is 512");
        return;
    }

    std::printf ("  1024 samples on one pair, then 512 on another, with nothing carried over\n");
}

//==============================================================================
/** Starting, stopping, and the states in between. */
void checkLifecycle()
{
    std::printf ("the callback is registered exactly once, and never left behind\n");

    Rig rig;

    if (rig.calibration.isRunning() || ! rig.manager.callbacks.empty())
    {
        harness::fail ("it is running before it was started");
        return;
    }

    rig.calibration.start (0, 0);

    if (! rig.calibration.isRunning() || rig.manager.callbacks.size() != 1)
    {
        harness::fail ("starting did not register exactly one callback");
        return;
    }

    // A probe registered twice is summed twice, so it reaches the socket at
    // double amplitude and the measurement is of something louder than the
    // panel says it is playing.
    rig.calibration.start (0, 0);

    if (rig.manager.callbacks.size() != 1)
    {
        harness::fail ("starting twice left " + std::to_string (rig.manager.callbacks.size())
                       + " callbacks registered");
        return;
    }

    rig.calibration.stop();

    if (rig.calibration.isRunning() || ! rig.manager.callbacks.empty())
    {
        harness::fail ("stopping left the callback registered");
        return;
    }

    const int removesSoFar = rig.manager.removeCalls;
    rig.calibration.stop();

    if (rig.manager.removeCalls != removesSoFar)
    {
        harness::fail ("stopping when not running still reached the manager");
        return;
    }

    {
        LatencyCalibration scoped (rig.manager);
        scoped.start (0, 0);

        if (rig.manager.callbacks.size() != 1)
        {
            harness::fail ("a second instance did not register");
            return;
        }
    }

    if (! rig.manager.callbacks.empty())
    {
        harness::fail ("a destroyed instance left its callback registered, which is a "
                       "call into freed memory on the audio thread");
        return;
    }

    // No device open: nothing to measure and nothing registered.
    Rig headless;
    headless.manager.device = nullptr;
    headless.calibration.start (0, 0);

    if (headless.calibration.isRunning() || ! headless.manager.callbacks.empty())
    {
        harness::fail ("it started with no device open");
        return;
    }

    // A device that reports no rate is silent rather than dividing by it.
    Rig rateless;
    rateless.device.rate = 0.0;
    rateless.calibration.start (0, 0);
    rateless.block (64);

    if (rateless.calibration.elapsedSeconds() != 0.0)
    {
        harness::fail ("a device reporting no rate produced an elapsed time of "
                       + std::to_string (rateless.calibration.elapsedSeconds()));
        return;
    }

    std::printf ("  started, started again, stopped, stopped again, destroyed, "
                 "no device, no rate\n");
}

//==============================================================================
/** A rate the interval cannot be derived from does not resolve on every block.

    The interval is in samples and the division truncates, so every rate under
    8 Hz gives zero, and `sinceResolve >= 0` is true on every block. That
    matters because `read()` takes and clears the input peak: resolving every
    block would leave the clipping guard deciding from one block of audio
    rather than from an eighth of a second, which is the fault LatencyProbe.h
    spends a paragraph on. The header claimed "never zero" above an expression
    that only refused a rate of exactly nothing.
*/
void checkAnAbsurdRateDoesNotResolveEveryBlock()
{
    std::printf ("a rate under 8 Hz falls back rather than resolving every block\n");

    for (double rate : { 0.0, 1.0, 4.0, 7.9 })
    {
        Rig rig;
        rig.device.rate = rate;
        rig.cableOut    = 0;
        rig.cableIn     = 0;
        rig.cableDelay  = 64;
        rig.cableGain   = 0.05f;

        rig.calibration.start (0, 0);

        int publishes = 0;
        auto previous = rig.calibration.latest();

        for (int b = 0; b < 200; ++b)
        {
            rig.cableGain += 0.002f;
            rig.block (64);

            const auto now = rig.calibration.latest();

            if (differs (previous, now))
            {
                ++publishes;
                previous = now;
            }
        }

        if (publishes > 1)
        {
            harness::fail ("at a rate of " + std::to_string (rate) + " the reading was "
                           "published " + std::to_string (publishes) + " times in 200 blocks, "
                           "so the resolve interval came out as zero");
            return;
        }
    }

    std::printf ("  0, 1, 4 and 7.9 Hz all take the fallback interval\n");
}

//==============================================================================
/** The clock counts samples and not blocks.

    The panel waits a second on it before it stops saying "listening for the
    signal coming back" and starts saying to check the cable, which is the only
    actionable message of the two. A clock counting blocks runs a few hundred
    times slow, so that advice never arrives, and the first version of this
    file only asked whether the clock was moving at all.
*/
void checkTheClockCountsSamples()
{
    std::printf ("the elapsed clock counts samples at the device's rate\n");

    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int block : { 64, 256, 512 })
        {
            Rig rig;
            rig.device.rate = rate;
            rig.calibration.start (0, 0);

            const int blocks = 40;

            for (int b = 0; b < blocks; ++b)
                rig.block (block);

            const double expected = (double) (blocks * block) / rate;
            const double seen = rig.calibration.elapsedSeconds();

            if (std::abs (seen - expected) > 1.0e-9)
            {
                harness::fail ("after " + std::to_string (blocks) + " blocks of "
                               + std::to_string (block) + " at " + std::to_string ((int) rate)
                               + " the clock reads " + std::to_string (seen)
                               + " seconds where " + std::to_string (expected) + " elapsed");
                return;
            }
        }

    std::printf ("  three rates, three block sizes, exact to a part in a billion\n");
}

//==============================================================================
/** The reading is published on the interval and not a block later.

    Checked at a block size that divides the interval exactly, because that is
    the only place a `>` in the place of a `>=` shows: everywhere else the
    counter steps over the boundary rather than landing on it.
*/
void checkThePublishBoundary()
{
    std::printf ("the reading is published on the eighth of a second, not after it\n");

    Rig rig;
    rig.device.rate = 48000.0;      // an interval of exactly 6000 samples
    rig.cableOut    = 0;
    rig.cableIn     = 0;
    rig.cableDelay  = 1024;

    rig.calibration.start (0, 0);

    const int block = 500;          // 12 of them are the interval exactly
    const auto initial = rig.calibration.latest();

    for (int b = 1; b <= 12; ++b)
    {
        rig.block (block);

        const bool published = differs (initial, rig.calibration.latest());

        if (published && b < 12)
        {
            harness::fail ("the reading was published after " + std::to_string (b * block)
                           + " samples, before the interval of 6000");
            return;
        }

        if (! published && b == 12)
        {
            harness::fail ("6000 samples have passed, which is the interval exactly, "
                           "and nothing has been published");
            return;
        }
    }

    std::printf ("  nothing at 5500 samples, published at 6000\n");
}

//==============================================================================
int main()
{
    std::printf ("LatencyCalibration: the device side of the loopback measurement\n\n");

    checkEveryOutputChannelIsWritten();
    checkNonPositiveBlocksWriteNothing();
    checkNullOutputChannel();
    checkIndicesOutOfRange();
    checkChannelPairing();
    checkTheRoundTripIsMeasured();
    checkOnlyTheChosenPairIsMeasured();
    checkPublishRate();
    checkAnAbsurdRateDoesNotResolveEveryBlock();
    checkTheClockCountsSamples();
    checkThePublishBoundary();
    checkARestartDropsTheReading();
    checkStartingAgainDropsWhatWasLearned();
    checkLifecycle();

    std::printf ("\n");

    if (harness::failures != 0)
    {
        std::printf ("%d check(s) failed.\n", harness::failures);
        return 1;
    }

    std::printf ("All checks passed.\n");
    return 0;
}
