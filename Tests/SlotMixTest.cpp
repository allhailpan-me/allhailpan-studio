// ---------------------------------------------------------------------------
// Checks the blend between what an effect slot's plugin gave back and what
// went into it.
//
// Two claims are being tested and they are different claims, which is the
// whole reason this file is long. The first is the law: that a blend of a
// processed signal with its own input holds the level. The second is the
// alignment: that the unprocessed copy is delayed by the plugin's own reported
// latency, so the two sides of the blend are the same moment of the
// performance.
//
// The second is the one that cannot announce itself. Summing x[n] with x[n-N]
// is a comb filter, nulling completely at (2k+1)*fs/(2N), so a compressor
// reporting 64 samples at 48 kHz would null at 375 Hz and every 750 Hz above
// it. Nothing errors, nothing crackles, and the symptom is that the mix
// control sounds thin on one plugin and fine on another. So the test runs a
// real signal through a model of the slot built out of the shipped pieces and
// asserts the output against the input it should be, sample for sample, rather
// than asking the header for its own answers.
//
// The order of the four steps below is the order AudioEngine::processInsert
// performs them in, and it is the thing to keep in step if either moves.
//
// SlotMix.h has no JUCE. LatencyDelay.h, which the dry leg runs through, wants
// a few types, so they are stubbed below, as LatencyDelayTest.cpp does.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <vector>

// --- the JUCE surface LatencyDelay.h uses ----------------------------------

namespace juce
{
    template <typename T> T jmax (T a, T b)       { return a > b ? a : b; }
    template <typename T> T jmin (T a, T b)       { return a < b ? a : b; }
    template <typename T> T jmin (T a, T b, T c)  { return jmin (jmin (a, b), c); }

    template <typename T> T jlimit (T lo, T hi, T v)
    {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    template <typename Sample>
    class AudioBuffer
    {
    public:
        void setSize (int newNumChannels, int newNumSamples, bool keepExisting,
                      bool /*clearExtraSpace*/, bool /*avoidReallocating*/)
        {
            std::vector<std::vector<Sample>> grown (
                (size_t) newNumChannels,
                std::vector<Sample> ((size_t) newNumSamples, Sample (0)));

            if (keepExisting)
                for (size_t ch = 0; ch < channels.size() && ch < grown.size(); ++ch)
                    for (size_t i = 0; i < channels[ch].size() && i < grown[ch].size(); ++i)
                        grown[ch][i] = channels[ch][i];

            channels = std::move (grown);
            numSamples = newNumSamples;
        }

        void clear()
        {
            for (auto& ch : channels)
                std::fill (ch.begin(), ch.end(), Sample (0));
        }

        int getNumChannels() const { return (int) channels.size(); }
        int getNumSamples()  const { return numSamples; }

        Sample* getWritePointer (int channel)
        {
            assert (channel >= 0 && channel < (int) channels.size());
            return channels[(size_t) channel].data();
        }

        const Sample* getReadPointer (int channel) const
        {
            assert (channel >= 0 && channel < (int) channels.size());
            return channels[(size_t) channel].data();
        }

    private:
        std::vector<std::vector<Sample>> channels;
        int numSamples = 0;
    };
}

#include "LatencyDelay.h"
#include "SlotMix.h"

// --- harness ---------------------------------------------------------------

static int failures = 0;

static void fail (const std::string& what)
{
    std::printf ("  FAIL  %s\n", what.c_str());
    ++failures;
}

static void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

static constexpr double kRate = 48000.0;
static constexpr double kPi   = 3.14159265358979323846;

/** What a hosted plugin does to a block, for the purposes of this test: it is
    handed the input and leaves its output in the same buffer, and it reports
    how many samples late that output is. */
struct StubPlugin
{
    int latency = 0;
    std::function<void (float* const*, int, int)> process;
};

/** One effect slot, assembled from exactly the pieces the engine assembles it
    from, in exactly the order the engine runs them.
*/
struct ModelSlot
{
    LatencyDelay       dryAlign;
    GainRamp::Ramp     ramp;
    juce::AudioBuffer<float> dry;

    void prepare (int channels, int latency, int maxBlock)
    {
        dry.setSize (channels, maxBlock, false, true, true);
        dryAlign.prepare (channels, latency, maxBlock);
        dryAlign.setDelay (latency);
        ramp.value = (double) SlotMix::noDry;
    }

    /** `buffer` carries the slot's input on the way in and its output on the
        way out, which is what `slot.buffer` is in the engine. */
    void process (juce::AudioBuffer<float>& buffer, int channels, int numSamples,
                  const StubPlugin& plugin, double target, double step)
    {
        const bool skip = SlotMix::canSkipDryTap (target, ramp, dryAlign.getDelay());

        std::vector<float*>       wetPtr ((size_t) channels);
        std::vector<const float*> dryPtr ((size_t) channels);

        if (! skip)
        {
            // 1. the unprocessed copy
            for (int c = 0; c < channels; ++c)
                std::copy (buffer.getReadPointer (c), buffer.getReadPointer (c) + numSamples,
                           dry.getWritePointer (c));

            // 2. delayed by the plugin's own reported latency
            dryAlign.process (dry, channels, numSamples);
        }

        // 3. the plugin
        for (int c = 0; c < channels; ++c)
            wetPtr[(size_t) c] = buffer.getWritePointer (c);

        plugin.process (wetPtr.data(), channels, numSamples);

        // 4. the blend
        if (! skip)
        {
            for (int c = 0; c < channels; ++c)
                dryPtr[(size_t) c] = dry.getReadPointer (c);

            SlotMix::blendBlock (wetPtr.data(), dryPtr.data(), channels, numSamples,
                                 ramp, target, step);
        }
    }
};

/** Runs a whole signal through a model slot in the given block sizes, with the
    control held still, and gives back what came out.

    Held still so that what is measured is the alignment and the law rather
    than the arrival, which has a test of its own. The control is put where it
    is going before the first block, the way the engine does for an offline
    render, so the ramp is not part of the measurement. */
static std::vector<float> runThrough (const std::vector<float>& input,
                                      const StubPlugin& plugin,
                                      double dryAmount, int block)
{
    ModelSlot slot;
    slot.prepare (1, plugin.latency, block);
    slot.ramp.value = SlotMix::clampDry (dryAmount);

    juce::AudioBuffer<float> buffer;
    buffer.setSize (1, block, false, true, true);

    std::vector<float> out;
    out.reserve (input.size());

    for (size_t at = 0; at < input.size(); at += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, input.size() - at);

        std::copy (input.begin() + (long) at, input.begin() + (long) at + n,
                   buffer.getWritePointer (0));

        // A step of zero holds the ramp exactly where it was put, which is what
        // makes this a measurement of the blend and not of the gesture.
        slot.process (buffer, 1, n, plugin, SlotMix::clampDry (dryAmount), 0.0);

        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + n);
    }

    return out;
}

// --- the stub plugins ------------------------------------------------------

/** Reports N samples of latency and is otherwise perfectly transparent: it
    gives back its input delayed by exactly N, which is what an ideal lookahead
    plugin doing nothing would do.

    This is the one that matters. Through it, the slot's output must be the
    input delayed by N at EVERY position of the control, because the wet and
    the dry are then the same signal and the blend of a thing with itself is
    itself. Uncompensated, the same chain is a comb filter, and at half and
    half the nulls are complete. */
static StubPlugin transparentLatent (int latency)
{
    struct Line
    {
        std::vector<std::vector<float>> ring;
        int at = 0;
    };

    auto line = std::make_shared<Line>();

    StubPlugin p;
    p.latency = latency;
    p.process = [latency, line] (float* const* data, int channels, int n)
    {
        if (latency <= 0)
            return;

        if ((int) line->ring.size() < channels)
            line->ring.resize ((size_t) channels, std::vector<float> ((size_t) latency, 0.0f));

        for (int i = 0; i < n; ++i)
        {
            const int slot = line->at;

            for (int c = 0; c < channels; ++c)
            {
                const float held = line->ring[(size_t) c][(size_t) slot];
                line->ring[(size_t) c][(size_t) slot] = data[c][i];
                data[c][i] = held;
            }

            line->at = slot + 1 < latency ? slot + 1 : 0;
        }
    };

    return p;
}

/** Reports N samples of latency and gives back silence, so that whatever
    comes out of the slot is the dry leg and nothing else. */
static StubPlugin silentLatent (int latency)
{
    StubPlugin p;
    p.latency = latency;
    p.process = [] (float* const* data, int channels, int n)
    {
        for (int c = 0; c < channels; ++c)
            std::fill (data[c], data[c] + n, 0.0f);
    };

    return p;
}

/** Reports no latency and inverts, which makes the wet an exactly correlated
    signal of the same power as the dry, with the sign that makes a mistake in
    the law loud rather than quiet. */
static StubPlugin invertingTransparent()
{
    StubPlugin p;
    p.process = [] (float* const* data, int channels, int n)
    {
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i)
                data[c][i] = -data[c][i];
    };

    return p;
}

// --- signals ---------------------------------------------------------------

static std::vector<float> noise (int n, uint32_t seed, float amplitude = 0.5f)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> gauss (0.0f, amplitude);

    std::vector<float> out ((size_t) n);
    for (auto& s : out)
        s = gauss (rng);

    return out;
}

static std::vector<float> sine (int n, double hz, double rate = kRate)
{
    std::vector<float> out ((size_t) n);
    for (int i = 0; i < n; ++i)
        out[(size_t) i] = (float) std::sin (2.0 * kPi * hz * (double) i / rate);

    return out;
}

/** Mean square over a stretch, skipping the first `from` samples so a delay's
    own fill is not counted as signal. */
static double meanSquare (const std::vector<float>& v, int from = 0)
{
    double sum = 0.0;
    int    count = 0;

    for (size_t i = (size_t) from; i < v.size(); ++i)
    {
        sum += (double) v[i] * (double) v[i];
        ++count;
    }

    return count > 0 ? sum / (double) count : 0.0;
}

static double dbOf (double ratio)
{
    return 10.0 * std::log10 (std::max (1.0e-30, ratio));
}

// --- the checks -------------------------------------------------------------

/** The two endpoints, which are what every reference documents: the whole of
    the processed signal at one end and, in REAPER's words, "the same sound as
    setting the plug-in to bypass" at the other. */
static void checkEndpoints()
{
    const auto input = noise (4096, 1);

    // Fully wet through an inverting plugin is the inversion and nothing else.
    {
        const auto out = runThrough (input, invertingTransparent(), SlotMix::noDry, 256);
        bool exact = out.size() == input.size();

        for (size_t i = 0; i < out.size() && exact; ++i)
            exact = out[i] == -input[i];

        check (exact, "fully wet is the plugin's output exactly");
    }

    // Fully dry through a plugin that outputs silence is the input, and
    // through one with no latency it is the input at the same moment.
    {
        const auto out = runThrough (input, silentLatent (0), SlotMix::allDry, 256);
        bool exact = out.size() == input.size();

        for (size_t i = 0; i < out.size() && exact; ++i)
            exact = out[i] == input[i];

        check (exact, "fully dry is the slot's input exactly");
    }
}

/** The dry leg is delayed at all.

    A plugin that reports N and outputs silence, with the control fully dry:
    what comes out must be the input N samples ago, not the input now. This
    single assertion is the whole of the alignment claim reduced to one
    comparison, and it is the one that fails if somebody later decides the
    delay line is dead weight. */
static void checkDryLegIsDelayed()
{
    for (int latency : { 1, 2, 63, 64, 65, 97, 512, 4096 })
    {
        for (int block : { 32, 64, 480, 512, 1024 })
        {
            const auto input = noise (8192 + latency, (uint32_t) (latency * 31 + block));
            const auto out   = runThrough (input, silentLatent (latency), SlotMix::allDry, block);

            bool aligned = out.size() == input.size();
            bool moved   = false;

            for (size_t i = (size_t) latency; i < out.size() && aligned; ++i)
            {
                aligned = out[i] == input[i - (size_t) latency];
                if (out[i] != input[i])
                    moved = true;
            }

            check (aligned, "the dry leg is the input delayed by the reported latency, N="
                            + std::to_string (latency) + " block=" + std::to_string (block));
            check (moved, "the dry leg is not simply the current block, N="
                          + std::to_string (latency));

            bool quietAtFirst = true;
            for (int i = 0; i < latency && i < (int) out.size(); ++i)
                quietAtFirst = quietAtFirst && out[(size_t) i] == 0.0f;

            check (quietAtFirst, "the dry leg starts from silence rather than from uninitialised "
                                 "memory, N=" + std::to_string (latency));
        }
    }
}

/** The property the whole feature rests on.

    Through a transparent plugin reporting N samples, the slot must hand back
    its input delayed by N at every position of the control, because wet and
    dry are then the same signal. If the dry leg were not delayed, this is a
    comb filter and the error is enormous: the check below also measures what
    the uncompensated chain would have done, so the test says how much the
    compensation is worth rather than only that it is there. */
static void checkFlatThroughLatentPlugin()
{
    const double positions[] { 0.0, 0.125, 0.25, 0.5, 0.75, 0.875, 1.0 };

    for (int latency : { 0, 1, 2, 63, 64, 65, 97, 512, 4096 })
    {
        for (double d : positions)
        {
            for (int block : { 32, 97, 480, 512, 2048 })
            {
                const auto input = noise (16384, (uint32_t) (latency * 7 + block * 3 + (int) (d * 97)));
                const auto out   = runThrough (input, transparentLatent (latency), d, block);

                double worst = 0.0;
                for (size_t i = (size_t) latency; i < out.size(); ++i)
                    worst = std::max (worst, std::abs ((double) out[i] - (double) input[i - (size_t) latency]));

                check (worst < 1.0e-6,
                       "a transparent latent plugin is transparent at every mix: N="
                       + std::to_string (latency) + " dry=" + std::to_string (d)
                       + " block=" + std::to_string (block)
                       + " worst=" + std::to_string (worst));
            }
        }
    }

    // What it would have cost. The same chain with the dry leg taken at the
    // current block instead of the delayed one, measured on a tone sitting on
    // the first null, which is where a comb is a complete cancellation.
    {
        const int    latency = 64;
        const double nullHz  = kRate / (2.0 * (double) latency);   // 375 Hz
        const auto   input   = sine (16384, nullHz);

        const auto compensated = runThrough (input, transparentLatent (latency), 0.5, 512);

        // The uncompensated version, written out here rather than reached by
        // breaking the header, because a test that demonstrates a fault
        // against its own reimplementation of the code demonstrates nothing:
        // this is only the size of the effect, and the assertion above is what
        // proves the shipped path.
        std::vector<float> uncompensated ((size_t) input.size());
        for (size_t i = 0; i < input.size(); ++i)
        {
            const double wet = i >= (size_t) latency ? (double) input[i - (size_t) latency] : 0.0;
            uncompensated[i] = (float) (0.5 * wet + 0.5 * (double) input[i]);
        }

        const double ref  = meanSquare (input, latency);
        const double good = meanSquare (compensated, latency);
        const double bad  = meanSquare (uncompensated, latency);

        check (std::abs (dbOf (good / ref)) < 0.01,
               "the compensated blend holds the level of a tone on the comb's first null");
        check (dbOf (bad / ref) < -20.0,
               "the uncompensated blend would have cancelled it, which is what the delay is for; "
               "measured " + std::to_string (dbOf (bad / ref)) + " dB");

        std::printf ("  a 64 sample plugin at half mix, tone at %.0f Hz: compensated %+.4f dB, "
                     "uncompensated %+.2f dB\n", nullHz, dbOf (good / ref), dbOf (bad / ref));
    }
}

/** The law, on both kinds of wet, because each law satisfies one of these and
    only one satisfies both.

    Correlated: the wet is the dry inverted, same power. A linear blend of
    x and -x at (1-d) and d comes out at |1 - 2d| times the input, and the one
    thing that must hold is that an equal power law's 3.0103 dB lift is not
    there. Measured instead on a transparent wet, where linear is exactly unity
    at every position.

    Decorrelated: the wet is independent noise of the same mean square, which
    is a reverb or a pitch shifter. There linear reads -3.0103 dB at half and
    half and -2.0412 at the quarters, and an equal power law would read 0.
    Those are the numbers that tell the two laws apart. */
static void checkTheLaw()
{
    // Correlated, and exactly unity at every position.
    {
        const auto input = noise (65536, 5);

        for (double d : { 0.0, 0.1, 0.25, 0.5, 0.75, 0.9, 1.0 })
        {
            const auto out = runThrough (input, transparentLatent (0), d, 512);
            const double db = dbOf (meanSquare (out) / meanSquare (input));

            check (std::abs (db) < 0.001,
                   "a correlated blend holds the level exactly at dry=" + std::to_string (d)
                   + ", measured " + std::to_string (db) + " dB");
        }
    }

    // Decorrelated, and the two figures that distinguish the laws.
    {
        const auto input = noise (1 << 19, 11);
        const auto wet   = noise ((int) input.size(), 12);

        // Matched in mean square so that what is being read is the law and
        // not a level difference between the two signals.
        const double scale = std::sqrt (meanSquare (input) / meanSquare (wet));

        auto independentWet = [&wet, scale] (std::shared_ptr<size_t> at)
        {
            return [&wet, scale, at] (float* const* data, int channels, int n)
            {
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < n; ++i)
                        data[c][i] = (float) (scale * (double) wet[(*at + (size_t) i) % wet.size()]);

                *at += (size_t) n;
            };
        };

        struct Expectation { double dry, db; };
        const Expectation expected[] {
            { 0.25, -2.0412 },
            { 0.50, -3.0103 },
            { 0.75, -2.0412 },
        };

        for (const auto& e : expected)
        {
            StubPlugin p;
            p.latency = 0;
            p.process = independentWet (std::make_shared<size_t> (0));

            const auto out = runThrough (input, p, e.dry, 512);
            const double db = dbOf (meanSquare (out) / meanSquare (input));

            // The tolerance is set by how well two finite noise sequences are
            // actually uncorrelated, not by the arithmetic, which is exact.
            check (std::abs (db - e.db) < 0.05,
                   "a decorrelated blend reads the linear law's figure at dry="
                   + std::to_string (e.dry) + ": expected " + std::to_string (e.db)
                   + " dB, measured " + std::to_string (db) + " dB");

            std::printf ("  decorrelated wet at dry=%.2f: %+.4f dB (linear says %+.4f, "
                         "equal power would say %+.4f)\n",
                         e.dry, db, e.db, 0.0);
        }
    }
}

/** The gesture is independent of the buffer size, which is the property
    GainRamp.h exists to protect: the same move has to give the same samples
    whether the driver hands over 32 of them or 2048, or a bounce is not what
    was heard. */
static void checkArrivalIsBlockSizeIndependent()
{
    const auto input = noise (8192, 21);
    const double step = GainRamp::stepPerSample (kRate, SlotMix::blendSeconds);

    auto run = [&] (int block)
    {
        ModelSlot slot;
        slot.prepare (1, 0, 2048);

        juce::AudioBuffer<float> buffer;
        buffer.setSize (1, 2048, false, true, true);

        std::vector<float> out;

        for (size_t at = 0; at < input.size(); at += (size_t) block)
        {
            const int n = (int) std::min ((size_t) block, input.size() - at);
            std::copy (input.begin() + (long) at, input.begin() + (long) at + n,
                       buffer.getWritePointer (0));

            slot.process (buffer, 1, n, invertingTransparent(), 1.0, step);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + n);
        }

        return out;
    };

    const auto small = run (32);
    const auto large = run (2048);

    bool same = small.size() == large.size();
    for (size_t i = 0; i < small.size() && same; ++i)
        same = small[i] == large[i];

    check (same, "the same move gives the same samples at 32 and at 2048");

    // THAT IT RAMPS AT ALL, which the comparison above cannot see: a blend
    // that ignored the ramp and jumped to its target would give identical
    // output at both block sizes too, and an audit's mutation of exactly that
    // survived the first version of this file.
    //
    // Through the blend rather than through the ramp, because the question is
    // whether the blend uses it. The wet is the input inverted and the dry is
    // the input, so a blend that has barely left the whole of the processed
    // signal is close to minus the input and one that has jumped to fully dry
    // is exactly plus it: the two are a full scale apart on the first sample.
    {
        std::vector<float> wetCh { 1.0f, 1.0f, 1.0f, 1.0f };
        std::vector<float> dryCh { -1.0f, -1.0f, -1.0f, -1.0f };

        float* const wetPtr[1] { wetCh.data() };
        const float* const dryPtr[1] { dryCh.data() };

        GainRamp::Ramp ramp;
        SlotMix::blendBlock (wetPtr, dryPtr, 1, 4, ramp, 1.0, step);

        check (wetCh[0] > 0.99f,
               "the blend leaves the default gradually rather than jumping to its target: "
               "first sample " + std::to_string (wetCh[0]));
        check (ramp.value > 0.0 && ramp.value < 1.0,
               "and the ramp is part way across after four samples");
    }

    // AND HOW LONG IT TAKES, pinned to a figure rather than to itself. The
    // first version of this check computed the number of samples from
    // blendSeconds and then asked whether the ramp had arrived after that many,
    // which is true for any value of blendSeconds at any rate: an audit's
    // mutation making the blend a hundred times longer survived it.
    check (SlotMix::blendSeconds == GainRamp::levelSeconds,
           "the blend takes the same time as a fader, which is the figure the header argues for");

    // THE CEILING ON THE DRY LINE, which is a figure the engine uses and this
    // test cannot reach, so what is pinned here is the two things the constant
    // promises rather than its effect. Both ends matter: below any real
    // plugin's lookahead it would misalign ordinary work, and near the top of
    // an int the engine's own `reported + blockSize + 1` overflows.
    //
    // A quarter of a second of lookahead at 48 kHz is 12000 samples and the
    // worst mastering processors report a few tens of thousands, so ten
    // seconds is the generous side of far above all of them.
    check (SlotMix::maxDryDelay >= 10 * 48000,
           "the dry line's ceiling is far above any real plugin's lookahead");
    check (SlotMix::maxDryDelay < std::numeric_limits<int>::max() / 4,
           "and far enough below the top of an int that sizing a line cannot overflow");

    {
        // Five milliseconds at 48 kHz is 240 samples, written out rather than
        // derived, so that a change to the figure fails here and is read.
        GainRamp::Ramp ramp;
        check (ramp.valueAfter (1.0, step, 240) == 1.0,
               "the blend has arrived after 240 samples at 48 kHz");

        GainRamp::Ramp halfWay;
        const double at120 = halfWay.valueAfter (1.0, step, 120);
        check (std::abs (at120 - 0.5) < 0.01,
               "and is half way across after 120, measured " + std::to_string (at120));
    }
}

/** Both channels of a blend get the same position, which is the fault
    GainRamp.h records as found by mutation testing the engine: "Advancing the
    ramps once per channel instead of once per sample pair halves every span and
    gives the left channel the first half of every move while the right gets the
    second, which is a pan on every gain change."

    The first version of this file could not see it. Every check that moved the
    ramp ran one channel and every check that ran two held the ramp still, so
    advancing it per channel survived the whole suite. */
static void checkBothChannelsGetTheSamePosition()
{
    const double step = GainRamp::stepPerSample (kRate, SlotMix::blendSeconds);

    for (int n : { 1, 7, 64, 120, 240, 512 })
    {
        const auto source = noise (n, (uint32_t) (n * 17 + 3));

        std::vector<float> wetL (source.begin(), source.end());
        std::vector<float> wetR (source.begin(), source.end());
        std::vector<float> dryL ((size_t) n), dryR ((size_t) n);

        for (int i = 0; i < n; ++i)
            dryL[(size_t) i] = dryR[(size_t) i] = -source[(size_t) i];

        float* const wet[2] { wetL.data(), wetR.data() };
        const float* const dry[2] { dryL.data(), dryR.data() };

        GainRamp::Ramp ramp;
        SlotMix::blendBlock (wet, dry, 2, n, ramp, 1.0, step);

        bool matched = true;
        for (int i = 0; i < n; ++i)
            matched = matched && wetL[(size_t) i] == wetR[(size_t) i];

        check (matched, "both channels travel together across a move, n=" + std::to_string (n));

        // And the pair actually moved, so the check above is not comparing two
        // signals that were never touched.
        check (wetL[(size_t) (n - 1)] != source[(size_t) (n - 1)],
               "and the move reached the last sample of the block, n=" + std::to_string (n));
    }
}

/** The rule the engine relies on to decide whether it can leave the dry leg
    out of a block.

    The half that matters is that a latent slot is never skipped, whatever the
    control says. Skipped, its delay line would be holding audio from whenever
    the control last moved, and the first block after it moves again would
    blend that in. The test for the consequence is below. */
static void checkSkipRule()
{
    GainRamp::Ramp settled;
    settled.value = (double) SlotMix::noDry;

    GainRamp::Ramp travelling;
    travelling.value = 0.3;

    check (SlotMix::canSkipDryTap (SlotMix::noDry, settled, 0),
           "a slot with no latency, sitting fully wet, needs no dry leg");
    check (! SlotMix::canSkipDryTap (SlotMix::noDry, settled, 1),
           "a latent slot is never skipped, however fully wet it is");
    check (! SlotMix::canSkipDryTap (SlotMix::noDry, travelling, 0),
           "a slot whose blend is still travelling home is not skipped");
    check (! SlotMix::canSkipDryTap (0.5, settled, 0),
           "a slot with any dry in it is not skipped");

    for (int latency = 1; latency <= 64; ++latency)
        check (! SlotMix::canSkipDryTap (SlotMix::noDry, settled, latency),
               "no latency is small enough to skip, N=" + std::to_string (latency));
}

/** The consequence of the rule above, measured rather than asserted.

    The control is held fully wet for a long stretch of one signal, then moved
    in a single block while a different signal is going through. What the dry
    leg contributes in that block has to come from the signal that is going
    through now. */
static void checkNoStaleDryHistory()
{
    const int latency = 64;
    const int block   = 128;

    ModelSlot slot;
    slot.prepare (1, latency, block);

    juce::AudioBuffer<float> buffer;
    buffer.setSize (1, block, false, true, true);

    const auto plugin = silentLatent (latency);

    // A long stretch of ones with the control fully wet, which is what fills
    // the line with something recognisably from the past.
    for (int pass = 0; pass < 8; ++pass)
    {
        std::fill (buffer.getWritePointer (0), buffer.getWritePointer (0) + block, 1.0f);
        slot.process (buffer, 1, block, plugin, (double) SlotMix::noDry, 0.0);
    }

    // Now a different signal, and the control put fully dry at once.
    std::fill (buffer.getWritePointer (0), buffer.getWritePointer (0) + block, -1.0f);
    slot.ramp.value = (double) SlotMix::allDry;
    slot.process (buffer, 1, block, plugin, (double) SlotMix::allDry, 0.0);

    // The first `latency` samples are the tail of the ones, because that is
    // what was genuinely going through the slot `latency` samples ago. After
    // that it has to be the signal that is going through now.
    bool fresh = true;
    for (int i = latency; i < block; ++i)
        fresh = fresh && buffer.getReadPointer (0)[i] == -1.0f;

    check (fresh, "the dry leg carries the signal going through now, not audio from "
                  "whenever the control last moved");

    bool past = true;
    for (int i = 0; i < latency; ++i)
        past = past && buffer.getReadPointer (0)[i] == 1.0f;

    check (past, "and the samples before that are the performance as it was, which is what "
                 "the delay is for");
}

/** A figure that is not a number must not reach the audio thread as a gain.

    An .ahp is hand editable XML and ProjectIO reads a figure out of it. A NaN
    multiplied into a buffer silences the insert from that slot down with
    nothing to say which slot did it, so it lands on the default instead, which
    is what the slot did before anybody touched it. */
static void checkNonsenseFigures()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    check (SlotMix::clampDry (nan) == (double) SlotMix::noDry, "a NaN lands on fully wet");
    check (SlotMix::clampDry (inf) == (double) SlotMix::noDry, "an infinity lands on fully wet");
    check (SlotMix::clampDry (-inf) == (double) SlotMix::noDry, "a negative infinity lands on fully wet");
    check (SlotMix::clampDry (-0.5) == (double) SlotMix::noDry, "below the bottom is the bottom");
    check (SlotMix::clampDry (1.5) == (double) SlotMix::allDry, "above the top is the top");

    // AND IT CANNOT GET THROUGH THE BLEND EITHER, asked of the blend directly.
    //
    // The first version of this went through `runThrough`, which clamps the
    // figure on the way in, so `blendBlock`'s own clamp was never handed
    // anything it had to clamp and dropping it survived the suite. The engine
    // clamps in setFxDry as well, so this is a guard behind a guard: it is
    // tested because the way a guard behind a guard disappears is somebody
    // establishing that nothing exercises it.
    for (double target : { nan, inf, -inf, -1.0, 2.0 })
    {
        std::vector<float> wetCh ((size_t) 64, 1.0f);
        std::vector<float> dryCh ((size_t) 64, -1.0f);

        float* const wet[1] { wetCh.data() };
        const float* const dry[1] { dryCh.data() };

        GainRamp::Ramp ramp;
        SlotMix::blendBlock (wet, dry, 1, 64, ramp, target,
                             GainRamp::stepPerSample (kRate, SlotMix::blendSeconds));

        bool sane = true;
        for (auto v : wetCh)
            sane = sane && std::isfinite (v) && std::abs (v) <= 1.0f + 1.0e-6f;

        check (sane, "the blend clamps its own target rather than multiplying by it");
        check (std::isfinite (ramp.value) && ramp.value >= 0.0 && ramp.value <= 1.0,
               "and the ramp cannot be driven outside the travel");
    }

    const auto input = noise (1024, 31);
    const auto out   = runThrough (input, invertingTransparent(), nan, 256);

    bool finite = true;
    for (auto s : out)
        finite = finite && std::isfinite (s);

    check (finite, "a nonsense figure cannot silence the slot");
}

/** The conversion between the figure the control shows and the figure that is
    stored, which has to be exactly reversible or the control will not sit
    where it was left. */
static void checkTheConversion()
{
    check (SlotMix::mixFromDry ((double) SlotMix::noDry) == 1.0,
           "the stored default shows as the whole of the processed signal");
    check (SlotMix::dryFromMix (1.0) == (double) SlotMix::noDry,
           "and asking for the whole of it stores the default");
    check (SlotMix::mixFromDry ((double) SlotMix::allDry) == 0.0, "and the far end is the far end");

    for (int i = 0; i <= 1000; ++i)
    {
        const double mix = (double) i / 1000.0;
        const double back = SlotMix::mixFromDry (SlotMix::dryFromMix (mix));

        if (std::abs (back - mix) > 1.0e-12)
        {
            fail ("the conversion does not round trip at mix=" + std::to_string (mix));
            break;
        }
    }
}

/** Randomised configurations, which this project has found more useful than
    hand picked cases: the alignment claim asserted over thousands of
    combinations of latency, position, block size and channel count. */
static void checkRandomised()
{
    std::mt19937 rng (20261223);
    std::uniform_int_distribution<int> latencyPick (0, 2048);
    std::uniform_int_distribution<int> blockPick (1, 1024);
    std::uniform_int_distribution<int> channelPick (1, 2);
    std::uniform_real_distribution<double> positionPick (0.0, 1.0);

    int worstCase = 0;
    double worst  = 0.0;

    for (int trial = 0; trial < 3000; ++trial)
    {
        const int    latency  = latencyPick (rng);
        const int    block    = blockPick (rng);
        const int    channels = channelPick (rng);
        const double d        = positionPick (rng);
        const int    length   = latency + block * 4 + 97;

        std::vector<std::vector<float>> input ((size_t) channels);
        for (int c = 0; c < channels; ++c)
            input[(size_t) c] = noise (length, (uint32_t) (trial * 13 + c));

        ModelSlot slot;
        slot.prepare (channels, latency, block);
        slot.ramp.value = d;

        juce::AudioBuffer<float> buffer;
        buffer.setSize (channels, block, false, true, true);

        const auto plugin = transparentLatent (latency);

        std::vector<std::vector<float>> out ((size_t) channels);

        for (int at = 0; at < length; at += block)
        {
            const int n = std::min (block, length - at);

            for (int c = 0; c < channels; ++c)
                std::copy (input[(size_t) c].begin() + at, input[(size_t) c].begin() + at + n,
                           buffer.getWritePointer (c));

            slot.process (buffer, channels, n, plugin, d, 0.0);

            for (int c = 0; c < channels; ++c)
                out[(size_t) c].insert (out[(size_t) c].end(),
                                        buffer.getReadPointer (c),
                                        buffer.getReadPointer (c) + n);
        }

        for (int c = 0; c < channels; ++c)
            for (int i = latency; i < length; ++i)
            {
                const double error = std::abs ((double) out[(size_t) c][(size_t) i]
                                               - (double) input[(size_t) c][(size_t) (i - latency)]);
                if (error > worst)
                {
                    worst = error;
                    worstCase = trial;
                }
            }
    }

    check (worst < 1.0e-6,
           "every generated configuration is transparent through a transparent latent plugin; "
           "worst error " + std::to_string (worst) + " at trial " + std::to_string (worstCase));

    std::printf ("  3000 generated configurations, worst error %.3g\n", worst);
}

int main()
{
    std::printf ("SlotMix\n");

    checkEndpoints();
    checkTheConversion();
    checkSkipRule();
    checkDryLegIsDelayed();
    checkFlatThroughLatentPlugin();
    checkTheLaw();
    checkArrivalIsBlockSizeIndependent();
    checkBothChannelsGetTheSamePosition();
    checkNoStaleDryHistory();
    checkNonsenseFigures();
    checkRandomised();

    if (failures > 0)
    {
        std::printf ("\n%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("\nAll checks passed.\n");
    return 0;
}
