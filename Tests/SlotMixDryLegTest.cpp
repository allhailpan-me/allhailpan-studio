// ---------------------------------------------------------------------------
// Checks the dry leg of a slot's mix control: the two headers the engine
// composes to make one, and the two properties that composition has to have.
//
// SlotMixTest covers the blend itself, thoroughly, and nothing here repeats
// it. What is checked here is what that test cannot reach, because it owns one
// header and this is about two: SlotMix.h decides WHETHER the unprocessed copy
// and the blend run at all, and LatencyDelay.h is what holds the copy while it
// waits. AudioEngine::processInsert is the only place those two meet and it
// needs JUCE, so the properties of the meeting are asserted on the headers
// themselves rather than on a copy of the loop, which would prove only that
// the copy agrees with itself.
//
// Two faults are pinned here, both found by auditing #126 and both fixed in
// the same change as this file:
//
//   - The blend at the default position is a multiply by one on the wet and by
//     nothing on the dry, which ProjectIO calls identical "exactly and not
//     nearly". It is, for every finite sample, and it is not for an infinity
//     or a NaN: nothing times zero is a NaN. So an untouched control on a
//     latent slot turned one bad sample from anywhere upstream into a bad
//     sample on the output, which the plugin in that slot might otherwise have
//     absorbed. The blend is now skipped where it is the identity, which is a
//     different condition from skipping the unprocessed copy, and the
//     difference is the whole of the first two checks.
//
//   - Every recompute of the compensation graph flushes this line, and
//     AudioEngine::setSend recomputed on a send LEVEL, which cannot change the
//     graph's answer. A send fader has no step, so a drag was one recompute a
//     pixel, and a line of 4096 samples cannot refill between them. The last
//     check is what that costs, measured on the real line.
//
// LatencyDelay.h wants a few JUCE types and they are stubbed below, the way
// LatencyDelayTest.cpp does it and for the same reason. SlotMix.h and
// GainRamp.h need nothing.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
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

    /** Enough of juce::AudioBuffer for LatencyDelay.h, bounds checked, which
        the real one is not in a release build. */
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

/** std::to_string renders every fraction of a decibel in here as a flat zero
    once it is small enough to matter, so levels are printed like this. */
static std::string sci (double v)
{
    char buffer[64];
    std::snprintf (buffer, sizeof (buffer), "%.4g", v);
    return buffer;
}

/** A ramp sitting exactly where it was put. */
static GainRamp::Ramp latchedAt (double position)
{
    GainRamp::Ramp ramp;
    ramp.latch (position);
    return ramp;
}

// ---------------------------------------------------------------------------
// 1. The gate: what "the blend is the identity" is true of
//
// The engine asks this before running the blend loop at all, so it has to be
// true at exactly one place on the travel and nowhere else. A gate that was
// true one step early would drop the last step of a move back to the default,
// which is a blend that stops a hair short of the whole of the processed
// signal and reads as a plugin that is quietly thinner than it should be.
// ---------------------------------------------------------------------------
static void checkTheGate()
{
    std::printf ("the gate on the blend\n");

    check (SlotMix::blendIsIdentity ((double) SlotMix::noDry,
                                     latchedAt ((double) SlotMix::noDry)),
           "the default, settled, is the identity");

    check (! SlotMix::blendIsIdentity ((double) SlotMix::allDry,
                                       latchedAt ((double) SlotMix::allDry)),
           "the far end is not the identity");

    // The two halves have to BOTH be asked, and these are the cases that say
    // so: a control back at the default with a ramp still travelling home is
    // still blending, and a control away from the default with a ramp that
    // happens to be sitting at the default is about to start.
    check (! SlotMix::blendIsIdentity ((double) SlotMix::noDry, latchedAt (0.5)),
           "the default with the ramp still travelling is not the identity");

    check (! SlotMix::blendIsIdentity (0.5, latchedAt ((double) SlotMix::noDry)),
           "a blended control with the ramp at the default is not the identity");

    // Randomised over the whole travel, because the awkward positions are the
    // ones nobody would write down: a dry proportion a hair above nothing, and
    // a ramp a hair away from home.
    //
    // A THIRD OF THE TRIALS PUT THE RAMP EXACTLY AT THE DEFAULT, and that is
    // not decoration. Drawn from a continuous distribution the ramp is never
    // once at the position the gate is about, so every trial answered "not the
    // identity" for the ramp's sake alone and the control's half of the test
    // was never reached. A mutation found it: replacing the control's equality
    // with a tolerance of 1.0e-9 survived 20000 trials, because the only
    // combination that distinguishes the two is a control a hair above nothing
    // with the ramp at home, and that combination had probability zero.
    std::mt19937 rng (0x51070D);
    std::uniform_real_distribution<double> anywhere (0.0, 1.0);
    std::uniform_real_distribution<double> tiny (1.0e-12, 1.0e-6);

    int wrong = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        const double dry   = trial % 4 == 0 ? tiny (rng) : anywhere (rng);
        const double where = trial % 3 == 0 ? (double) SlotMix::noDry
                           : trial % 5 == 0 ? tiny (rng)
                                            : anywhere (rng);

        const bool identity = SlotMix::blendIsIdentity (dry, latchedAt (where));
        const bool should   = SlotMix::clampDry (dry) == (double) SlotMix::noDry
                           && where == (double) SlotMix::noDry;

        if (identity != should)
            ++wrong;
    }

    check (wrong == 0, "the gate is the identity position and nothing else: "
                       + std::to_string (wrong) + " disagreements of 20000");

    // A non-finite target lands on the default, which clampDry promises and
    // which matters here because this gate is what decides whether a NaN
    // reaches the blend as a gain.
    check (SlotMix::blendIsIdentity (std::numeric_limits<double>::quiet_NaN(),
                                     latchedAt ((double) SlotMix::noDry)),
           "a NaN target is the default and so is the identity");

    std::printf ("  ok\n");
}

// ---------------------------------------------------------------------------
// 2. Skipping the identity blend is exact, and running it is not safe
//
// Two claims, and both are needed. Together they are the whole argument for
// the gate: there is nothing to be gained by running the loop at the default
// and there is something to lose.
//
// The first is the one that makes the skip legitimate rather than merely
// cheaper. ProjectIO's version 18 note says an older project "mixes
// identically, exactly and not nearly", so the test is bit equality and not a
// tolerance: a tolerance would pass a blend that had quietly become a rounding
// of the wet signal.
//
// The second is the measurement pointed at something known to be bad, which is
// what makes the first one mean anything. If a non-finite dry sample came
// through the blend harmlessly there would be no reason for the gate at all.
// ---------------------------------------------------------------------------
static void checkSkippingTheIdentityBlend()
{
    std::printf ("the identity blend, skipped and run\n");

    std::mt19937 rng (0xB1E7D);
    std::uniform_real_distribution<float> audio (-1.5f, 1.5f);

    // Bit identical on finite audio, over block sizes that are not multiples
    // of anything and a dry leg deliberately unrelated to the wet, because a
    // dry leg equal to the wet would pass a blend that had the gains the wrong
    // way round.
    int notIdentical = 0;

    for (const int numSamples : { 1, 2, 7, 32, 61, 256, 480, 1024 })
    {
        std::vector<float> wetL ((size_t) numSamples), wetR ((size_t) numSamples);
        std::vector<float> dryL ((size_t) numSamples), dryR ((size_t) numSamples);

        for (int i = 0; i < numSamples; ++i)
        {
            wetL[(size_t) i] = audio (rng);
            wetR[(size_t) i] = audio (rng);
            dryL[(size_t) i] = audio (rng);
            dryR[(size_t) i] = audio (rng);
        }

        const auto before = wetL;
        const auto beforeR = wetR;

        float* wet[2] { wetL.data(), wetR.data() };
        const float* dry[2] { dryL.data(), dryR.data() };

        auto ramp = latchedAt ((double) SlotMix::noDry);
        SlotMix::blendBlock (wet, dry, 2, numSamples, ramp,
                             (double) SlotMix::noDry,
                             GainRamp::stepPerSample (48000.0, SlotMix::blendSeconds));

        for (int i = 0; i < numSamples; ++i)
            if (wetL[(size_t) i] != before[(size_t) i]
                || wetR[(size_t) i] != beforeR[(size_t) i])
                ++notIdentical;
    }

    check (notIdentical == 0,
           "the identity blend leaves finite audio bit identical, so skipping it changes "
           "nothing: " + std::to_string (notIdentical) + " samples moved");

    // And now the reason the gate exists. One non-finite sample in the
    // unprocessed copy, with the control at the default and the ramp settled
    // there, where the blend is supposed to be doing nothing at all.
    const double inf = std::numeric_limits<double>::infinity();

    for (const float bad : { (float) inf, (float) -inf, std::numeric_limits<float>::quiet_NaN() })
    {
        float wetL[4] { 0.25f, -0.5f, 0.75f, -0.125f };
        float wetR[4] { -0.25f, 0.5f, -0.75f, 0.125f };
        float dryL[4] { 0.0f, bad, 0.0f, 0.0f };
        float dryR[4] { 0.0f, 0.0f, 0.0f, bad };

        float* wet[2] { wetL, wetR };
        const float* dry[2] { dryL, dryR };

        auto ramp = latchedAt ((double) SlotMix::noDry);
        SlotMix::blendBlock (wet, dry, 2, 4, ramp, (double) SlotMix::noDry,
                             GainRamp::stepPerSample (48000.0, SlotMix::blendSeconds));

        // The point is not that this is wrong arithmetic. Nothing times an
        // infinity IS a NaN. The point is that the engine must not ask for it
        // at a position where the control reads as doing nothing, which is
        // what the gate above is for.
        check (! std::isfinite (wetL[1]) && ! std::isfinite (wetR[3]),
               "a non-finite dry sample survives the identity blend, which is why the "
               "engine may not run it there");

        check (std::isfinite (wetL[0]) && std::isfinite (wetL[2]),
               "and only the sample it was on, so the gate is the whole remedy");
    }

    std::printf ("  ok\n");
}

// ---------------------------------------------------------------------------
// 3. The blend never runs on a copy the tap did not take
//
// Two gates, one inside the other, and the engine reads them as two booleans.
// If they ever came apart the blend would read whatever the unprocessed buffer
// held from an earlier block, which is the stale fragment canSkipDryTap's own
// note is about, arriving by the other route.
//
// Asserted as the implication rather than by running the loop, because the
// implication is what the engine depends on and it holds over the whole state
// space rather than over the cases a loop would happen to visit.
// ---------------------------------------------------------------------------
static void checkTheTwoGatesCannotComeApart()
{
    std::printf ("the tap gate against the blend gate\n");

    int broken = 0;

    for (const double dry : { 0.0, 1.0e-12, 0.25, 0.5, 1.0 })
        for (const double where : { 0.0, 1.0e-12, 0.25, 0.5, 1.0 })
            for (const int delaySamples : { 0, 1, 64, 4096 })
            {
                const auto ramp = latchedAt (where);

                // The blend running has to imply the tap having run, or the
                // dry buffer it reads was not filled this block.
                if (! SlotMix::blendIsIdentity (dry, ramp)
                    && SlotMix::canSkipDryTap (dry, ramp, delaySamples))
                    ++broken;
            }

    check (broken == 0, "a blend is never run on a copy the tap skipped: "
                        + std::to_string (broken) + " combinations");

    // And the case the gates are deliberately NOT the same on, which is the
    // whole of the second fault: a latent slot at the default takes the copy
    // and does not blend it.
    const auto settled = latchedAt ((double) SlotMix::noDry);

    check (! SlotMix::canSkipDryTap ((double) SlotMix::noDry, settled, 4096),
           "a latent slot at the default still takes the copy");

    check (SlotMix::blendIsIdentity ((double) SlotMix::noDry, settled),
           "and still does not blend it");

    check (SlotMix::canSkipDryTap ((double) SlotMix::noDry, settled, 0),
           "a slot with no latency at the default does neither");

    // THE BOUNDARY, which is where the copy stops being skippable: a delay of
    // zero is the only figure at which the line is holding nothing. One sample
    // of delay is one sample of state, and a tap skipped there drops it, so the
    // first block after the control moves blends a sample from whenever the tap
    // last ran. Asserted across the figure rather than at one value above it,
    // because an off by one here is the whole of the mistake.
    int skippedWhileHolding = 0;

    for (const int delaySamples : { 1, 2, 3, 63, 64, 65, 97, 512, 4096, SlotMix::maxDryDelay })
        if (SlotMix::canSkipDryTap ((double) SlotMix::noDry, settled, delaySamples))
            ++skippedWhileHolding;

    check (skippedWhileHolding == 0,
           "no positive delay lets the copy be skipped: "
           + std::to_string (skippedWhileHolding) + " did");

    std::printf ("  ok\n");
}

// ---------------------------------------------------------------------------
// 4. The line refills at one sample per sample, and not faster
//
// This is the property the last check is built on, so it is established first
// and on the real line: after a flush, a delay of N delivers exactly N samples
// of silence and then the signal, with nothing in between. Anything else and
// the figures below would be measuring the stub.
// ---------------------------------------------------------------------------
static void checkTheLineRefillsAtOneSamplePerSample()
{
    std::printf ("what a flushed line gives back\n");

    std::mt19937 rng (0xDEFACE);
    std::uniform_int_distribution<int> blockPick (1, 777);

    int wrong = 0;

    for (const int delaySamples : { 1, 2, 63, 64, 97, 256, 4096 })
    {
        LatencyDelay line;
        line.prepare (2, delaySamples, 1024);
        line.setDelay (delaySamples);

        check (line.getDelay() == delaySamples,
               "the line takes the delay it was given at " + std::to_string (delaySamples));

        juce::AudioBuffer<float> buffer;
        buffer.setSize (2, 1024, false, true, true);

        // A signal that is distinctive per sample, so a run of stale or
        // repeated samples is visible where an impulse would say nothing.
        int fed = 0, read = 0;

        while (read < delaySamples + 512)
        {
            const int n = std::min (blockPick (rng), 1024);

            for (int c = 0; c < 2; ++c)
            {
                auto* data = buffer.getWritePointer (c);
                for (int i = 0; i < n; ++i)
                    data[i] = (float) (fed + i + 1) + (float) c * 0.5f;
            }

            line.process (buffer, 2, n);

            for (int c = 0; c < 2; ++c)
            {
                const auto* data = buffer.getReadPointer (c);

                for (int i = 0; i < n; ++i)
                {
                    const int position = read + i;
                    const float expected = position < delaySamples
                                         ? 0.0f
                                         : (float) (position - delaySamples + 1) + (float) c * 0.5f;

                    if (data[i] != expected)
                        ++wrong;
                }
            }

            fed  += n;
            read += n;
        }
    }

    check (wrong == 0, "a flushed line is silent for exactly its delay and then exact: "
                       + std::to_string (wrong) + " samples wrong");

    // AND A DELAY OF ZERO IS A WIRE, which is the case the dry leg is in on
    // every plugin that reports no latency, so it is the ordinary one rather
    // than the edge. It is reached through the early return in process, and
    // without that return a delay of zero reads the position it is about to
    // write: the sample that comes out is whatever was in the ring one whole
    // ring ago, so a blended slot on an ordinary plugin would be mixing in
    // audio from a second earlier. Nothing about that is a small error, and
    // the check for it is one line.
    {
        LatencyDelay wire;
        wire.prepare (2, 0, 256);
        wire.setDelay (0);

        check (wire.getDelay() == 0, "a line asked for no delay has none");

        juce::AudioBuffer<float> buffer;
        buffer.setSize (2, 256, false, true, true);

        int notAWire = 0;

        for (int block = 0; block < 8; ++block)
        {
            for (int c = 0; c < 2; ++c)
            {
                auto* data = buffer.getWritePointer (c);
                for (int i = 0; i < 256; ++i)
                    data[i] = (float) (block * 256 + i + 1) + (float) c * 0.5f;
            }

            wire.process (buffer, 2, 256);

            for (int c = 0; c < 2; ++c)
            {
                const auto* data = buffer.getReadPointer (c);
                for (int i = 0; i < 256; ++i)
                    if (data[i] != (float) (block * 256 + i + 1) + (float) c * 0.5f)
                        ++notAWire;
            }
        }

        check (notAWire == 0, "a delay of zero gives back exactly what it was given: "
                              + std::to_string (notAWire) + " samples changed");
    }

    std::printf ("  ok\n");
}

// ---------------------------------------------------------------------------
// 5. What repeated flushing costs the dry leg
//
// The history, because it is the reason the figures below are worth keeping.
// LatencyDelay::prepare used to reset whether or not anything had grown, and
// the engine's recompute prepares every line it owns, so every recompute
// emptied this line. One recompute is the 85 ms SlotMix.h describes. What that
// did not say is what a recompute arriving faster than the line refills does,
// and a send fader was once one recompute per pixel of a drag:
// AudioEngine::setSend recomputed on the level as well as the destination, and
// LatencyGraph::Insert carries fxLatency, sendTo and monitored and no level at
// all, so the recompute could not change its own answer.
//
// Both halves of that are fixed now, the second of them at its source: prepare
// returns without touching the ring when the room asked for is room it already
// has. So the flush below is produced by `reset`, which is what the engine
// calls at a device opening and at either end of an offline render, and which
// `setDelay` still calls when the delay itself moves. The cost of a flush is
// still a real quantity and these are still the figures for it. What a
// recompute costs is checked separately, in the function after this one, and
// the answer there is nothing.
//
// The figures are asserted against the closed form rather than printed and
// admired, because a figure in a comment is the thing that goes stale. A line
// of N flushed every R samples is silent for min(N, R) of every R, so the
// surviving power is 1 - min(N, R)/R, and a flush interval at or below the
// delay leaves the leg silent forever however long the gesture lasts.
// ---------------------------------------------------------------------------
static void checkWhatRepeatedFlushingCosts()
{
    std::printf ("what a recompute per pixel costs a 4096 sample dry leg\n");

    const int delaySamples = 4096;        // a linear phase equaliser at 48 kHz
    const int gesture      = 48000 * 2;   // two seconds of somebody dragging

    // 0 is the gesture with no recompute in it, which is the reference.
    for (const int interval : { 0, 24000, 4800, 4096, 800 })
    {
        LatencyDelay line;
        line.prepare (2, delaySamples, 256);
        line.setDelay (delaySamples);

        juce::AudioBuffer<float> buffer;
        buffer.setSize (2, 256, false, true, true);

        double sum = 0.0;
        int    silent = 0;
        int    produced = 0;
        int    sinceFlush = 0;

        for (int at = 0; at < gesture; at += 256)
        {
            if (interval > 0 && sinceFlush >= interval)
            {
                // A flush, through the real header rather than by clearing a
                // buffer here. `reset` rather than `prepare`, which is the
                // whole of what changed: prepare with the same figures is now
                // a no-op, so asking for the flush that way would measure
                // nothing and the assertions below would all be measuring the
                // reference case.
                line.reset();
                sinceFlush = 0;
            }

            for (int c = 0; c < 2; ++c)
            {
                auto* data = buffer.getWritePointer (c);
                for (int i = 0; i < 256; ++i)
                    data[i] = 1.0f;      // full scale, so the level IS the fraction
            }

            line.process (buffer, 2, 256);

            const auto* data = buffer.getReadPointer (0);
            for (int i = 0; i < 256; ++i)
            {
                sum += (double) data[i] * (double) data[i];
                if (data[i] == 0.0f)
                    ++silent;
                ++produced;
            }

            sinceFlush += 256;
        }

        // The front of the gesture is one unavoidable fill, which is the cost
        // the header already describes, so it is taken off before the rate is
        // read: what is being measured is what the repetition adds.
        const double power = sum / (double) produced;
        const double dB    = power > 0.0 ? 10.0 * std::log10 (power) : -1.0e9;

        std::printf ("    a flush every %6d samples: %6.2f per cent of the gesture silent, %8s dB\n",
                     interval, 100.0 * (double) silent / (double) produced,
                     interval == 800 || interval == 4096 ? "silence" : sci (dB).c_str());

        if (interval == 0)
        {
            // Only the one fill at the front, and nothing after it.
            check (silent == delaySamples,
                   "with no recompute the leg is silent once, for its own length: "
                   + std::to_string (silent));
        }
        else if (interval <= delaySamples)
        {
            // The line never reaches its own delay, so nothing ever comes out
            // of it. This is the case a drag used to reach, and the case
            // neither the header nor the backlog named at the time.
            check (silent == produced,
                   "a flush at or inside the delay leaves the leg silent for the whole "
                   "gesture: " + std::to_string (produced - silent) + " samples survived");
        }
        else
        {
            // min(N, R) of every R, which for R above N is N of every R.
            const double expected = 1.0 - (double) delaySamples / (double) interval;
            const double measured = power;

            check (std::abs (measured - expected) < 0.02,
                   "the surviving power is 1 - N/R: expected " + sci (expected)
                   + ", measured " + sci (measured));
        }
    }

    std::printf ("  ok\n");
}

// ---------------------------------------------------------------------------
// 6. And what a recompute costs now, which is nothing
//
// The check above says what a flush costs. This one says that a recompute of
// the compensation graph is no longer one, measured on the same line, with the
// same signal, at the same intervals, and against the same closed form read the
// other way: nothing silent beyond the one unavoidable fill at the front, at
// every interval including the ones that left the leg silent for the whole
// gesture before.
//
// It is asserted here as well as in LatencyDelayTest because this is where the
// damage was measured, and a fix recorded only where it was made is a fix that
// a later change to the other header can undo quietly. The engine prepares
// this leg with the slot's own dry delay rather than with the widest in the
// graph (AudioEngine.cpp, updateLatency), so a recompute that leaves that
// plugin's reported latency alone asks for exactly the room it asked for last
// time, which is the case being checked.
// ---------------------------------------------------------------------------
static void checkARecomputeIsNoLongerAFlush()
{
    std::printf ("what a recompute per pixel costs the same leg now\n");

    const int delaySamples = 4096;
    const int gesture      = 48000 * 2;

    for (const int interval : { 24000, 4800, 4096, 800, 256 })
    {
        LatencyDelay line;
        line.prepare (2, delaySamples, 256);
        line.setDelay (delaySamples);

        juce::AudioBuffer<float> buffer;
        buffer.setSize (2, 256, false, true, true);

        int silent = 0, produced = 0, sinceRecompute = 0, recomputes = 0;

        for (int at = 0; at < gesture; at += 256)
        {
            if (sinceRecompute >= interval)
            {
                // Exactly what updateLatency does to this leg, in the order it
                // does it, on a recompute that arrives at the same answer.
                line.prepare (2, delaySamples, 256);
                line.setDelay (delaySamples);
                sinceRecompute = 0;
                ++recomputes;
            }

            for (int c = 0; c < 2; ++c)
            {
                auto* data = buffer.getWritePointer (c);
                for (int i = 0; i < 256; ++i)
                    data[i] = 1.0f;
            }

            line.process (buffer, 2, 256);

            const auto* data = buffer.getReadPointer (0);
            for (int i = 0; i < 256; ++i)
            {
                if (data[i] == 0.0f)
                    ++silent;
                ++produced;
            }

            sinceRecompute += 256;
        }

        std::printf ("    a recompute every %6d samples (%3d of them): %4d samples silent\n",
                     interval, recomputes, silent);

        check (silent == delaySamples,
               "a recompute every " + std::to_string (interval)
               + " samples left the leg silent for " + std::to_string (silent)
               + " samples, where one fill is " + std::to_string (delaySamples));
    }

    std::printf ("  ok\n");
}

int main()
{
    std::printf ("SlotMixDryLegTest: the unprocessed leg of a slot's mix\n\n");

    checkTheGate();
    checkSkippingTheIdentityBlend();
    checkTheTwoGatesCannotComeApart();
    checkTheLineRefillsAtOneSamplePerSample();
    checkWhatRepeatedFlushingCosts();
    checkARecomputeIsNoLongerAFlush();

    if (failures > 0)
    {
        std::printf ("\n%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("\nAll checks passed.\n");
    return 0;
}
