// ---------------------------------------------------------------------------
// Checks what a strip meter does over time: Source/MeterBallistics.h.
//
// This is a feature whose every fault is a number that is present, plausible
// and wrong. A meter that falls at the wrong rate still falls, a held peak that
// is really a second decaying bar still looks like a marker, and an over
// indicator that misses a run split across a block edge still lights on the
// runs that happen to sit inside one. Nothing errors, nothing crackles, and a
// record level set by any of them is set by a lie. So what is asserted below is
// the behaviour the header describes in prose, not the arithmetic that happens
// to implement it.
//
// THE ONE PROPERTY THAT MATTERS MOST IS THAT THE BUFFER SIZE CANNOT REACH ANY
// OF THE THREE ANSWERS. The bug this header replaces made the fall a constant
// factor per block, so the rate was a function of a control in the audio
// preferences: -686 dB/s at 64 samples and -43 dB/s at 1024, sixteen times the
// rate for the same instrument. The fall, the hold and the over are therefore
// each swept over every block size from 1 to 4096 and every sample rate the
// studio offers, and three separate checks are pointed at the same rule from
// three directions:
//
//   * THE FALL IS MEASURED AS A RATE, not as a factor. Every configuration's
//     decay is divided by its own elapsed time and has to come back as the
//     configured dB per second. A per block factor gives a different answer for
//     every buffer size, and reading it this way says so immediately rather
//     than through a tolerance.
//
//   * THE HOLD'S PLATEAU IS ASSERTED BIT FOR BIT, not within a tolerance. The
//     header's claim is that the marker is not touched at all while it is
//     armed, and a marker made to fall at the meter's rate passes any tolerance
//     check written against a decaying bar and fails exact equality on the
//     first block. The expiry is then timed in seconds from both sides: still
//     held one block before, snapped one block after, at every block size.
//
//   * THE OVER IS ASSERTED TO BE INDEPENDENT OF THE BLOCKING ALTOGETHER. A run
//     of exactly N full scale samples is placed at every offset against every
//     block boundary, and then the same signal is re-blocked a dozen arbitrary
//     ways, including blocks of one and seven samples, and the detector's
//     answer has to be identical every time. A counter held in a local instead
//     of in the state passes the aligned case perfectly, which is the fault the
//     header says it carries the count across blocks to prevent.
//
// AND THE EXPORT PATH IS CHECKED BY NAME. CLAUDE.md's standing rule is that
// playback and renderOffline are two code paths over the same graph and
// anything that differs between them makes a bounce sound unlike what was
// heard. They use different block sizes, so there is a named check asserting
// the bar, the marker and the latch all agree between two blockings of the same
// signal at the same elapsed time, which is only true if all three are counted
// in seconds and samples rather than in blocks.
//
// WHAT THE TOLERANCES ARE AND WHERE THEY COME FROM, because a measurement whose
// own limit is not known is the trap this project keeps recording. Two of them
// are not arbitrary:
//
//   * ONE BLOCK'S DECAY, rate * numSamples / sampleRate, is the honest limit on
//     comparing two blockings of the same signal. A peak arriving at the start
//     of a block is published undecayed at the end of it, so a larger block
//     reads a transient higher than a smaller one by up to that much, with
//     nothing wrong with either.
//
//   * FLOAT ACCUMULATION. The bar is a float multiplied once per block, so a
//     four second decay at 16 samples and 192 kHz is 48000 multiplications and
//     the relative error can reach a few parts in ten thousand, which is
//     0.1 dB. That is larger than one block's decay at that configuration, so
//     the tolerance is the larger of the two and the figure is written down
//     rather than hidden: a factor of two in the exponent is 3 dB at the
//     shortest time checked and is nowhere near it.
//
// NOTHING IN HERE ALLOCATES, AND THAT IS STRUCTURAL RATHER THAN INSTRUMENTED.
// The header includes only <algorithm> and <cmath>, holds its whole state in
// five scalars in a trivially copyable struct, and takes its samples as a
// pointer and a count, so there is no container, no std::function and no owned
// buffer anywhere in the path the audio thread runs. The test says so here
// rather than by instrumenting an allocator, because address sanitizer plus a
// header with no heap type in it is already the stronger statement, and an
// override of operator new in a test program says nothing about the engine
// that will call this.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "MeterBallistics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>
#include <random>

namespace MB = MeterBallistics;

static int failures = 0;

// Capped, because a property checked over thousands of configurations can fail
// thousands of times and nobody reads past the first few. The count is still
// complete and is what the exit code comes from.
static void fail (const std::string& what)
{
    ++failures;

    if (failures <= 20)
        std::printf ("  FAIL  %s\n", what.c_str());
    else if (failures == 21)
        std::printf ("  ... further failures not printed\n");
}

static void require (bool condition, const std::string& what)
{
    if (! condition)
        fail (what);
}

// std::to_string gives six decimals and nothing else, which is useless for the
// quantities here: a countdown that drifts by a nanosecond a block and a
// denormal marker both print as 0.000000, so a failure message would say the
// two sides were equal while the check that printed it had just found them
// unequal. That is the shape of mistake this whole file is about, in the
// reporting rather than in the code.
static std::string figure (double v)
{
    char buf[48];
    std::snprintf (buf, sizeof (buf), "%.17g", v);
    return buf;
}

// ---- the sweeps ------------------------------------------------------------

// Every buffer size the studio can be run at, plus a prime between each pair of
// the round ones. The primes are there because a block size that divides the
// sample rate, the hold time or the signal length hides anything that only goes
// wrong when a count does not come out even.
static const int blockSizes[] = { 1, 7, 16, 17, 31, 32, 61, 64, 127, 128, 256,
                                  257, 480, 509, 512, 1021, 1024, 2039, 2048,
                                  4093, 4096 };
static const int numBlockSizes = (int) (sizeof (blockSizes) / sizeof (blockSizes[0]));

static const double sampleRates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };
static const int numSampleRates = (int) (sizeof (sampleRates) / sizeof (sampleRates[0]));

// The four rates with a citation behind them in the header, and Ardour's two
// taste settings. 13.3 is the shipped default and is in the middle of them on
// purpose: a check that only ever ran at the default could not see a rate being
// ignored in favour of a constant.
static const double fallRates[] = { 6.316, 8.571, 11.765, 13.3, 20.0, 32.0 };
static const int numFallRates = (int) (sizeof (fallRates) / sizeof (fallRates[0]));

static double db (double amplitude)
{
    return 20.0 * std::log10 (amplitude);
}

// The float bar is multiplied once per block, so the error grows with the
// number of blocks rather than with the elapsed time. Half an ulp per multiply
// and another for the factor itself, turned into decibels.
static double floatSlopDb (int blocks)
{
    return 1.0e-6 + 8.686 * (double) blocks * 1.2e-7 * 2.0;
}

// ---------------------------------------------------------------------------
// 1 and 2. THE FALL RATE, AND THAT NOTHING ABOUT IT IS A FUNCTION OF THE BUFFER
// SIZE OR THE SAMPLE RATE.
//
// One sample at full scale and then silence, and the bar's level after a known
// elapsed time read back as a rate in dB per second. Read that way the claim
// the header makes is the number the test prints, and the bug it replaces
// cannot be expressed: a constant factor per block has no rate at all, so it
// comes back as a different rate for every buffer size.
//
// The spread across block sizes is also reported, because the two readings say
// different things. Agreement with the configured rate says the arithmetic is
// right; agreement with each other says the arithmetic cannot be reached by the
// buffer size, which is the property the fix exists to produce.
// ---------------------------------------------------------------------------
static void checkTheFallRateAndItsIndependence()
{
    const double times[] = { 0.25, 1.0, 2.0, 4.0 };
    const int numTimes = (int) (sizeof (times) / sizeof (times[0]));

    double worstRateError = 0.0;
    double worstSpreadDb = 0.0;
    double worstSpreadAllowed = 0.0;
    int configurations = 0;

    for (int r = 0; r < numSampleRates; ++r)
    {
        for (int f = 0; f < numFallRates; ++f)
        {
            for (int t = 0; t < numTimes; ++t)
            {
                const double sr = sampleRates[r];
                const double rate = fallRates[f];
                const double wanted = times[t];

                MB::Config config;
                config.fallDbPerSecond = rate;

                double lowest = 1.0e30;
                double highest = -1.0e30;
                double largestBlockSeconds = 0.0;

                for (int b = 0; b < numBlockSizes; ++b)
                {
                    const int blockSize = blockSizes[b];

                    // A block of one sample over four seconds at 192 kHz is
                    // three quarters of a million multiplications and says
                    // nothing the quarter second run does not, so the two
                    // smallest buffers are swept over the short time only.
                    if (blockSize < 16 && wanted > 0.5)
                        continue;

                    const double blockSeconds = (double) blockSize / sr;
                    const int blocks = (int) (wanted / blockSeconds);

                    MB::State state;

                    // The transient, published undecayed at the end of its own
                    // block, which is what instant attack means.
                    MB::advance (state, 1.0f, blockSeconds, config);

                    if (state.level != 1.0f)
                        fail ("the attack is not instant: a full scale sample read "
                              + std::to_string (state.level));

                    for (int i = 0; i < blocks; ++i)
                        MB::advance (state, 0.0f, blockSeconds, config);

                    if (! (state.level > 0.0f))
                    {
                        fail ("the bar reached zero before " + std::to_string (wanted)
                              + " s at " + std::to_string (blockSize) + " samples, rate "
                              + std::to_string (rate));
                        continue;
                    }

                    const double elapsed = (double) blocks * blockSeconds;
                    const double fell = -db ((double) state.level);

                    // The rate reading. This is the whole fix stated as a
                    // number: decibels divided by seconds, with the block size
                    // appearing nowhere in it.
                    const double measuredRate = fell / elapsed;
                    const double allowed = std::max (floatSlopDb (blocks), 1.0e-6) / elapsed;

                    worstRateError = std::max (worstRateError, std::fabs (measuredRate - rate));

                    if (std::fabs (measuredRate - rate) > allowed)
                        fail ("the fall measured " + std::to_string (measuredRate)
                              + " dB/s where " + std::to_string (rate) + " was asked for, at "
                              + std::to_string (blockSize) + " samples and "
                              + std::to_string ((int) sr) + " Hz over "
                              + std::to_string (elapsed) + " s");

                    lowest = std::min (lowest, -fell);
                    highest = std::max (highest, -fell);
                    largestBlockSeconds = std::max (largestBlockSeconds, blockSeconds);
                    ++configurations;
                }

                // The raw decibels have to agree across every buffer size too.
                // They cannot agree exactly, because a whole number of blocks
                // rarely lands on the time asked for, and the honest limit on
                // that is one block of the largest buffer in the sweep.
                const double spread = highest - lowest;
                const double allowed = rate * largestBlockSeconds + 0.2;

                worstSpreadDb = std::max (worstSpreadDb, spread);
                worstSpreadAllowed = std::max (worstSpreadAllowed, allowed);

                if (spread > allowed)
                    fail ("the level after " + std::to_string (wanted) + " s spans "
                          + std::to_string (spread) + " dB across the buffer sizes, where one "
                          "block of the largest allows " + std::to_string (allowed));
            }
        }
    }

    std::printf ("  %d configurations: worst rate error %.4g dB/s, worst spread across "
                 "buffer sizes %.4g dB (allowed up to %.4g)\n",
                 configurations, worstRateError, worstSpreadDb, worstSpreadAllowed);
}

// ---------------------------------------------------------------------------
// 3 and 4. INSTANT ATTACK, AND A RELEASE THAT ONLY EVER GOES DOWN.
//
// The attack is asserted as an inequality that has to hold exactly: the bar is
// the larger of this block's peak and the decayed reading, so a peak can never
// be read low in the block it arrived in. No transient can be missed by a slow
// rise, which is what makes a peak meter a peak meter.
//
// The overshoot tolerance is RELATIVE and not absolute, and that is worth
// saying because the first version of this check was absolute and failed on
// correct code. The bar is a float that reaches the ceiling at a hundred, where
// one ulp is a hundredth of a thousandth, and the test's own recomputation of
// the decayed reading rounds differently from the header's. An absolute
// tolerance of a millionth is below the float grid at that magnitude: the check
// was measuring its own arithmetic.
//
// The release is asserted as strictly decreasing, because the bar must never
// rise on silence. A sign error in the exponent breaks that on the first block.
// ---------------------------------------------------------------------------
static void checkTheAttackAndTheRelease()
{
    std::mt19937 rng (20261210u);
    int blocksChecked = 0;
    int decays = 0;

    for (int b = 0; b < numBlockSizes; ++b)
    {
        for (int r = 0; r < numSampleRates; ++r)
        {
            for (int f = 0; f < numFallRates; ++f)
            {
                const int blockSize = blockSizes[b];
                const double sr = sampleRates[r];
                const double rate = fallRates[f];
                const double blockSeconds = (double) blockSize / sr;

                MB::Config config;
                config.fallDbPerSecond = rate;

                MB::State state;

                // ---- the attack, on generated peaks including absurd ones ----
                for (int i = 0; i < 40; ++i)
                {
                    const double u = (double) rng() / 4294967296.0;

                    // A spread from denormal to far above the ceiling, because
                    // the clamp is part of what the attack has to respect.
                    float peak = (float) std::pow (10.0, -12.0 + 16.0 * u);

                    if (rng() % 11u == 0u)
                        peak = 0.0f;

                    const float before = state.level;
                    MB::advance (state, peak, blockSeconds, config);

                    const float expectedFloor = MB::sanitised (peak);
                    const float decayed = (float) (before * MB::fallPerBlock (rate, blockSeconds));
                    const float ceiling = std::max (expectedFloor, decayed);

                    // Instant for anything the meter can show at all. A peak
                    // below the silence floor is 140 dB under the bottom of
                    // the studio's scale and is deliberately read as nothing,
                    // so the floor and not the attack decides it.
                    require (state.level >= expectedFloor
                             || expectedFloor < MB::silenceFloor,
                             "the attack was not instant: a peak of " + std::to_string (peak)
                             + " read " + std::to_string (state.level));

                    // And no overshoot either: the bar is one of the two and
                    // never something larger than both.
                    require (state.level <= ceiling * (1.0f + 1.0e-5f) + 1.0e-20f,
                             "the bar overshot: " + std::to_string (state.level)
                             + " from a peak of " + std::to_string (peak)
                             + " over a previous reading of " + std::to_string (before));

                    require (std::isfinite (state.level) && state.level >= 0.0f,
                             "the bar is not a finite magnitude");

                    require (state.hold >= state.level,
                             "the marker fell below the bar it sits on");

                    ++blocksChecked;
                }

                // ---- the release: strictly down, never up ----
                MB::State decay;
                MB::advance (decay, 1.0f, blockSeconds, config);

                float previous = decay.level;

                for (int i = 0; i < 300; ++i)
                {
                    MB::advance (decay, 0.0f, blockSeconds, config);

                    if (previous == 0.0f)
                    {
                        require (decay.level == 0.0f, "the bar left zero again on silence");
                        continue;
                    }

                    require (decay.level < previous,
                             "the bar did not fall on a block of silence: "
                             + std::to_string (previous) + " then "
                             + std::to_string (decay.level) + " at "
                             + std::to_string (blockSize) + " samples, "
                             + std::to_string ((int) sr) + " Hz, " + std::to_string (rate)
                             + " dB/s");

                    previous = decay.level;
                }

                ++decays;
            }
        }
    }

    std::printf ("  %d blocks of generated peaks against %d decays: the attack is instant, "
                 "the bar never overshoots and never rises on silence\n",
                 blocksChecked, decays);
}

// ---------------------------------------------------------------------------
// 5. THE BAR REACHES EXACTLY ZERO, AND SOON.
//
// Without the floor the level crawls down through smaller and smaller
// denormalised floats: arithmetic on denormals is slow on some processors, this
// runs on the audio thread, and a session left silent would carry a small
// permanent cost with nothing on screen to show for it.
//
// The bound is what makes this a check rather than a formality. A full scale
// transient is 200 dB above the floor, so it has to be exactly zero after
// 200/rate seconds and one block, and not a block later. Float underflow alone
// would get there eventually, at 897 dB rather than 200, so a bound of twice
// the right answer would pass a header with no floor in it at all.
//
// Swept along three axes separately rather than over their product, because the
// product is five hundred full decays and every one of them is seconds of
// simulated audio: all twenty one block sizes at the shipped rate, all six
// rates, and all five sample rates. Each axis is the one that could carry a
// block count or a sample count into the answer.
// ---------------------------------------------------------------------------
static void checkTheBarReachesExactlyZero()
{
    struct Case { int blockSize; double sampleRate; double rate; };
    std::vector<Case> cases;

    for (int b = 0; b < numBlockSizes; ++b)
        cases.push_back ({ blockSizes[b], 48000.0, MB::defaultFallDbPerSecond });

    for (int f = 0; f < numFallRates; ++f)
        cases.push_back ({ 1024, 48000.0, fallRates[f] });

    for (int r = 0; r < numSampleRates; ++r)
        cases.push_back ({ 1024, sampleRates[r], MB::defaultFallDbPerSecond });

    double worstDbOfFall = 0.0;

    for (const auto& c : cases)
    {
        const double blockSeconds = (double) c.blockSize / c.sampleRate;

        MB::Config config;
        config.fallDbPerSecond = c.rate;

        MB::State state;
        MB::advance (state, 1.0f, blockSeconds, config);

        // Full scale is 200 dB above the floor, and the block after the one
        // that crosses it is the one that snaps. Four tenths of a second of
        // slack on top, which is five decibels at the shipped rate, because a
        // buffer of one sample is seven hundred thousand float multiplications
        // over fifteen seconds and the accumulated rounding is worth about
        // three quarters of a decibel. Float underflow on its own would need
        // 897 dB rather than 200, so a header with no floor in it is nowhere
        // near this bound however generous the slack.
        const double bound = -db ((double) MB::silenceFloor) / c.rate + 0.4;
        const int limit = (int) std::ceil (bound / blockSeconds) + 3;

        int blocksToZero = -1;

        for (int i = 0; i < limit; ++i)
        {
            MB::advance (state, 0.0f, blockSeconds, config);

            if (state.level == 0.0f)
            {
                blocksToZero = i + 1;
                break;
            }
        }

        if (blocksToZero < 0)
        {
            fail ("the bar never reached exactly zero within " + std::to_string (bound)
                  + " s at " + std::to_string (c.blockSize) + " samples, "
                  + std::to_string (c.rate) + " dB/s, so it is crawling through denormals");
            continue;
        }

        // And it stays there.
        for (int i = 0; i < 20; ++i)
        {
            MB::advance (state, 0.0f, blockSeconds, config);
            require (state.level == 0.0f, "the bar left zero again on silence");
        }

        worstDbOfFall = std::max (worstDbOfFall,
                                  (double) blocksToZero * blockSeconds * c.rate);
    }

    std::printf ("  %d full decays all reached exactly zero, the slowest after %.1f dB of "
                 "fall where the floor sits at %.1f dB\n",
                 (int) cases.size(), worstDbOfFall, -db ((double) MB::silenceFloor));
}

// ---------------------------------------------------------------------------
// 6. THE CEILING IS WHAT BOUNDS RECOVERY.
//
// A plugin that has gone wrong can hand a float bus +120 dBFS. Without the
// clamp the meter would then sit at the top of the scale for nine seconds at
// the default rate with the signal already back to normal, which is a reading
// that was true a long time ago and is indistinguishable from a broken meter.
//
// Asserted as a recovery time rather than as the constant, and with the other
// half too: the clamp must not be so low that it hides the over. A reading
// clamped below full scale would be a meter that could not show a signal going
// over, which is the opposite fault and the same line of code.
// ---------------------------------------------------------------------------
static void checkTheCeilingBoundsRecovery()
{
    int configurations = 0;

    for (int b = 0; b < numBlockSizes; ++b)
    {
        for (int f = 0; f < numFallRates; ++f)
        {
            const int blockSize = blockSizes[b];
            const double rate = fallRates[f];
            const double sr = 48000.0;
            const double blockSeconds = (double) blockSize / sr;

            MB::Config config;
            config.fallDbPerSecond = rate;

            MB::State state;

            // +120 dBFS.
            MB::advance (state, 1.0e6f, blockSeconds, config);

            require (std::isfinite (state.level),
                     "a wild peak left the bar non finite");

            require (state.level >= 1.0f,
                     "the clamp hid the over: +120 dBFS read "
                     + std::to_string (state.level) + ", below full scale");

            // 40 dB of recovery is the clamp's own promise. The slack is in
            // seconds rather than in blocks because the clamp lands the bar
            // exactly at full scale after exactly 40/rate seconds, and at a
            // buffer of one sample two blocks of slack is four hundredths of a
            // decibel, which float accumulation over a hundred and fifty
            // thousand multiplications can swallow. Without the clamp the
            // recovery takes 120/rate, which this is nowhere near.
            const int blocks = (int) std::ceil ((40.0 / rate + 0.15) / blockSeconds) + 2;

            for (int i = 0; i < blocks; ++i)
                MB::advance (state, 0.0f, blockSeconds, config);

            require (state.level < 1.0f,
                     "a wild peak was still above full scale after "
                     + std::to_string (40.0 / rate) + " s at " + std::to_string (rate)
                     + " dB/s, so nothing bounds the recovery");

            ++configurations;
        }
    }

    std::printf ("  %d configurations recovered from +120 dBFS to under 0 dBFS within "
                 "40/rate seconds\n", configurations);
}

// ---------------------------------------------------------------------------
// 7. EVERY INPUT, INCLUDING THE ONES A BROKEN PLUGIN PRODUCES.
//
// The one that matters is the NaN, and the header says why: std::max with a NaN
// returns whichever operand the comparison happens to favour, so one NaN in one
// block can leave the bar at an undefined height for the rest of the session.
// It is not enough to assert that the block containing the NaN is survived; the
// check is that the state afterwards still works, which is what "must not
// latch" means.
// ---------------------------------------------------------------------------
static void checkEveryInputIsSurvived()
{
    const float nasty[] = {
        std::numeric_limits<float>::quiet_NaN(),
        -std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        -1.0f, -0.0f, 0.0f,
        std::numeric_limits<float>::denorm_min(),
        -std::numeric_limits<float>::denorm_min(),
        std::numeric_limits<float>::min(),
        std::numeric_limits<float>::max(),
        -std::numeric_limits<float>::max(),
        1.0e30f, -1.0e30f, 1.0f
    };
    const int numNasty = (int) (sizeof (nasty) / sizeof (nasty[0]));

    int checked = 0;

    for (int n = 0; n < numNasty; ++n)
    {
        for (int b = 0; b < numBlockSizes; ++b)
        {
            const double blockSeconds = (double) blockSizes[b] / 48000.0;
            MB::Config config;

            // Twice over: on a fresh meter, and on one with a peak already
            // held, because the two take different branches through the hold.
            for (int armed = 0; armed < 2; ++armed)
            {
                MB::State state;

                if (armed != 0)
                    MB::advance (state, 0.75f, blockSeconds, config);

                MB::advance (state, nasty[n], blockSeconds, config);

                require (std::isfinite (state.level) && ! std::isnan (state.level)
                         && state.level >= 0.0f && state.level <= MB::peakCeiling,
                         "the bar left the magnitudes after an input of "
                         + std::to_string (nasty[n]));

                require (std::isfinite (state.hold) && ! std::isnan (state.hold)
                         && state.hold >= 0.0f && state.hold <= MB::peakCeiling,
                         "the marker left the magnitudes after an input of "
                         + std::to_string (nasty[n]));

                require (state.holdRemaining >= 0.0 && std::isfinite (state.holdRemaining),
                         "the hold countdown left the reals");

                // AND A THING THAT IS NOT A MAGNITUDE READS AS NOTHING, which
                // is the other half of what sanitised is for and is not implied
                // by the state staying finite. A guard that answered the
                // ceiling instead of zero would pin a strip's meter at the top
                // of the scale for the rest of the session on one bad block from
                // one plugin, and every finiteness check in this file would
                // still pass.
                if (armed == 0 && (std::isnan (nasty[n]) || nasty[n] < 0.0f))
                {
                    require (state.level == 0.0f,
                             "an input of " + std::to_string (nasty[n])
                             + " read " + std::to_string (state.level)
                             + " on a fresh meter, where it is not a magnitude at all "
                               "and has to read as nothing");

                    require (state.hold == 0.0f,
                             "an input of " + std::to_string (nasty[n])
                             + " armed the marker, which is not a peak");
                }

                // AND THE STATE STILL WORKS, which is what "must not latch"
                // means. Asserted in two forms, because what a poisonous input
                // leaves the bar at depends on which input it was: an infinity
                // leaves it at the ceiling and a NaN leaves it where it was.
                //
                // Where the bar is below the following peak, that peak has to
                // read exactly itself.
                if (state.level < 0.5f)
                {
                    MB::advance (state, 0.5f, blockSeconds, config);

                    require (state.level == 0.5f,
                             "a peak of 0.5 after an input of " + std::to_string (nasty[n])
                             + " read " + std::to_string (state.level)
                             + ", so something latched into the state");
                }

                // And whatever it left behind, a peak at the ceiling has to
                // read exactly the ceiling on both the bar and the marker. That
                // is the form that needs no assumption about the input at all,
                // and it is the one a NaN sitting in the state cannot pass,
                // because a comparison against a NaN is false whichever way
                // round it is written.
                MB::advance (state, MB::peakCeiling, blockSeconds, config);

                require (state.level == MB::peakCeiling,
                         "a peak at the ceiling after an input of "
                         + std::to_string (nasty[n]) + " read "
                         + std::to_string (state.level));

                require (state.hold == MB::peakCeiling,
                         "the marker did not take a peak at the ceiling after an input of "
                         + std::to_string (nasty[n]));

                // And it is ordinary arithmetic from there on.
                float previous = state.level;

                for (int k = 0; k < 8; ++k)
                {
                    MB::advance (state, 0.0f, blockSeconds, config);

                    require (std::isfinite (state.level) && state.level < previous,
                             "the bar stopped falling after an input of "
                             + std::to_string (nasty[n]));

                    previous = state.level;
                }

                ++checked;
            }
        }
    }

    std::printf ("  %d states survived %d kinds of poisonous input and still read a "
                 "following peak exactly\n", checked, numNasty);
}

// ---------------------------------------------------------------------------
// 8. fallPerBlock IS A PURE FUNCTION OF THE RATE TIMES THE TIME.
//
// That is the whole statement of what a rate in decibels per second means: the
// product is a number of decibels, and the two halves of it are interchangeable
// at the same product. Checked by scaling the pair by powers of two, which is
// exact in binary floating point, so the product is bitwise the same number and
// the two factors have to be bitwise equal. Any term that is not in the product
// breaks it: a factor built from the block size alone, or from the rate alone,
// or one with an added constant in it.
// ---------------------------------------------------------------------------
static void checkTheFallFactorIsAFunctionOfTheProduct()
{
    std::mt19937 rng (424242u);
    int pairs = 0;

    for (int i = 0; i < 4000; ++i)
    {
        const double rate = 0.5 + 60.0 * ((double) rng() / 4294967296.0);
        const double seconds = std::pow (10.0, -5.0 + 3.0 * ((double) rng() / 4294967296.0));

        const double reference = MB::fallPerBlock (rate, seconds);

        require (reference > 0.0 && reference <= 1.0,
                 "the fall factor left (0, 1] at rate " + std::to_string (rate));

        for (int shift = -6; shift <= 6; ++shift)
        {
            const double scale = std::pow (2.0, (double) shift);
            const double other = MB::fallPerBlock (rate * scale, seconds / scale);

            if (other != reference)
                fail ("the fall factor is not a function of rate times seconds: "
                      + std::to_string (rate) + " x " + std::to_string (seconds)
                      + " gave " + std::to_string (reference) + " but the same product as "
                      + std::to_string (rate * scale) + " x " + std::to_string (seconds / scale)
                      + " gave " + std::to_string (other));

            ++pairs;
        }

        // And monotone in the product, which is what says the sign is right.
        require (MB::fallPerBlock (rate, seconds * 2.0) < reference,
                 "a longer block fell less far");
    }

    // The guards. A block of no time and a rate of nothing are both "hold the
    // reading still", which is the only answer to them that is not an
    // invention. Exactly 1.0, not nearly.
    const double guards[] = { 0.0, -0.0, -1.0, -1.0e-9,
                              std::numeric_limits<double>::quiet_NaN() };

    for (double g : guards)
    {
        require (MB::fallPerBlock (13.3, g) == 1.0,
                 "a block length of " + std::to_string (g) + " did not hold the reading still");
        require (MB::fallPerBlock (g, 0.001) == 1.0,
                 "a rate of " + std::to_string (g) + " did not hold the reading still");
    }

    std::printf ("  %d pairs at equal products agreed bitwise; the guards return exactly 1\n",
                 pairs);
}

// ---------------------------------------------------------------------------
// 9, 10, 13 and 15. THE HOLD IS A PLATEAU, IT EXPIRES IN SECONDS, AND WHAT
// HAPPENS AFTERWARDS IS NOT ARDOUR'S FREEZE.
//
// Three claims, and each is asserted in the form that makes the plausible wrong
// version fail:
//
//   * The plateau is bit for bit. A marker made to fall at the meter's rate is
//     within a hair of the right answer on the first block and passes any
//     tolerance; it fails exact equality immediately. The header's claim is
//     that the value is not touched at all, so that is what is checked.
//
//   * The expiry is counted in seconds, so it is read from both sides at every
//     block size and sample rate: still exactly the peak one block before, and
//     snapped to the bar one block after. A countdown in blocks gives three
//     seconds at one buffer size and forty eight at another.
//
//   * After expiry the marker tracks the bar down rather than freezing on it.
//     This is a documented departure from Ardour and the test locks it in, so
//     that reinstating the freeze fails rather than passing as the reference
//     behaviour it is.
// ---------------------------------------------------------------------------
static void checkTheHoldIsAPlateauAndExpiresInSeconds()
{
    struct Case { int blockSize; double sampleRate; double holdSeconds; double rate; };
    std::vector<Case> cases;

    // Every block size against every sample rate at the shipped figures, which
    // is the combination the buffer size independence claim is about.
    for (int b = 0; b < numBlockSizes; ++b)
        for (int r = 0; r < numSampleRates; ++r)
            cases.push_back ({ blockSizes[b], sampleRates[r],
                               MB::defaultHoldSeconds, MB::defaultFallDbPerSecond });

    // Then every block size against a spread of hold times and fall rates, so
    // the hold time is read from the configuration rather than assumed.
    const double holds[] = { 0.37, 1.0, 3.0, 4.0 };

    for (int b = 0; b < numBlockSizes; ++b)
        for (double h : holds)
            for (int f = 0; f < numFallRates; ++f)
                cases.push_back ({ blockSizes[b], 48000.0, h, fallRates[f] });

    int plateauBlocks = 0;
    int expiries = 0;
    int trackedBlocks = 0;

    for (const auto& c : cases)
    {
        const double blockSeconds = (double) c.blockSize / c.sampleRate;

        MB::Config config;
        config.fallDbPerSecond = c.rate;
        config.holdSeconds = c.holdSeconds;

        const float peak = 0.8f;

        MB::State state;
        MB::advance (state, peak, blockSeconds, config);

        require (state.hold == peak, "the marker did not take the peak in its own block");
        require (state.level == peak, "the bar did not take the peak in its own block");

        bool expired = false;
        double expiredAt = 0.0;
        float previousTracked = 0.0f;
        int trackedBlocksThisCase = 0;

        const int limit = (int) std::ceil ((c.holdSeconds * 2.0 + 4.0 * blockSeconds) / blockSeconds) + 4;

        for (int k = 1; k <= limit; ++k)
        {
            MB::advance (state, 0.0f, blockSeconds, config);

            // Computed rather than accumulated, so the test's own arithmetic
            // cannot drift alongside the header's.
            const double elapsed = (double) k * blockSeconds;

            // A MICROSECOND EITHER SIDE RATHER THAN A BLOCK EITHER SIDE, which
            // pins the expiry far harder than the obvious reading of "one block
            // before and one block after" does. The header decrements a double
            // by blockSeconds and snaps when it reaches zero, so the snap lands
            // on the first block at or after the hold time, and the only slop
            // in that is the accumulated subtraction error: a few parts in a
            // thousand of a millionth of a second over three seconds. A
            // microsecond covers it with room to spare and is a thousandth of
            // the shortest block in the sweep, so a snap arriving a single
            // block late fails rather than passing inside the tolerance.
            const double slop = 1.0e-6;

            if (! expired)
            {
                // Still inside the plateau: the marker has to be the peak
                // itself, to the last bit.
                if (elapsed <= c.holdSeconds - slop)
                {
                    if (state.hold != peak)
                    {
                        fail ("the marker moved during the hold: " + std::to_string (state.hold)
                              + " instead of " + std::to_string (peak) + " after "
                              + std::to_string (elapsed) + " s of a "
                              + std::to_string (c.holdSeconds) + " s hold at "
                              + std::to_string (c.blockSize) + " samples");
                        break;
                    }

                    ++plateauBlocks;
                }

                // And past the hold time: it has to have snapped to the bar
                // already, on this block or an earlier one.
                if (elapsed >= c.holdSeconds + slop)
                {
                    expired = true;
                    expiredAt = elapsed;
                    previousTracked = state.hold;
                    ++expiries;

                    require (state.holdRemaining == 0.0,
                             "the countdown did not stop at zero");

                    require (state.hold == state.level,
                             "the marker did not snap to the bar at expiry: marker "
                             + std::to_string (state.hold) + ", bar "
                             + std::to_string (state.level));

                    require (state.hold < peak,
                             "the marker was still the original peak after the hold "
                             "expired, so the expiry did not happen");
                }
            }
            else
            {
                // AND NOT ARDOUR'S FREEZE. The marker has to keep coming down
                // with the bar. A frozen marker stays where it snapped for ever,
                // which is a level that was true once with nothing to say so.
                require (state.hold == state.level,
                         "after expiry the marker stopped tracking the bar: marker "
                         + std::to_string (state.hold) + ", bar "
                         + std::to_string (state.level));

                // AND THE COUNTDOWN STAYS AT ZERO. The header's arm condition
                // is a peak at or above the marker AND above zero, and its own
                // comment says what the second half is for: without it, silence
                // rearms a hold of nothing on every block once the bar has
                // reached zero, which changes no reading and leaves the state
                // no longer saying what it looks like it says. That is only
                // visible from here.
                require (state.holdRemaining == 0.0,
                         "the countdown came back to life after the hold expired, so "
                         "something is arming a hold of nothing");

                if (previousTracked > 0.0f)
                    require (state.hold < previousTracked,
                             "after expiry the marker froze instead of following the bar "
                             "down, which is the behaviour this header deliberately does "
                             "not reproduce");

                previousTracked = state.hold;
                ++trackedBlocks;

                // Two hundred blocks of tracking is the claim demonstrated.
                // Following every decay to zero here would be tens of seconds
                // of simulated audio per case and would say nothing further:
                // the freeze this is looking for would show on the first
                // block.
                if (state.level == 0.0f)
                {
                    // One more block with the bar already at zero, which is the
                    // only place the arm condition's "and above zero" half can
                    // be seen from.
                    MB::advance (state, 0.0f, blockSeconds, config);

                    require (state.holdRemaining == 0.0,
                             "a block of silence with the bar at zero put time back on the "
                             "countdown, so a hold of nothing is being armed");
                    require (state.hold == 0.0f,
                             "the marker is above a bar that has reached zero");
                    break;
                }

                if (trackedBlocksThisCase++ >= 200)
                    break;
            }
        }

        require (expired, "the hold never expired within twice its own length at "
                          + std::to_string (c.blockSize) + " samples");

        if (expired)
            require (expiredAt < c.holdSeconds + blockSeconds + 1.0e-6,
                     "the hold expired late: " + std::to_string (expiredAt)
                     + " s for a " + std::to_string (c.holdSeconds) + " s hold at "
                     + std::to_string (c.blockSize) + " samples");
    }

    std::printf ("  %d cases: %d blocks of plateau held bit for bit, %d expiries timed in "
                 "seconds, %d blocks of tracking the bar afterwards\n",
                 (int) cases.size(), plateauBlocks, expiries, trackedBlocks);
}

// ---------------------------------------------------------------------------
// 11, 12 and 14. REARMING.
//
// A new maximum rearms the whole hold, which is not the same thing as holding
// for three seconds from the first peak: it is the difference between a marker
// that shows the loudest thing in the last three seconds and one that shows the
// loudest thing in the three seconds after you started watching.
//
// All three halves of the condition are checked, because each is a line
// somebody could write differently and each fails silently:
//
//   * a larger peak rearms, so the marker survives past the first expiry
//   * an equal peak rearms too, because the condition is at-or-above and a
//     sustained signal at one level would otherwise drop its own marker
//   * a smaller peak does not rearm, so the marker is not kept alive for ever
//     by a signal quieter than it
// ---------------------------------------------------------------------------
static void checkRearming()
{
    int cases = 0;

    for (int b = 0; b < numBlockSizes; ++b)
    {
        for (int r = 0; r < numSampleRates; ++r)
        {
            for (int which = 0; which < 3; ++which)
            {
                const int blockSize = blockSizes[b];
                const double sr = sampleRates[r];
                const double blockSeconds = (double) blockSize / sr;

                MB::Config config;
                const double hold = config.holdSeconds;

                const float first = 0.5f;
                const float second = which == 0 ? 0.9f          // larger
                                   : which == 1 ? 0.5f          // equal
                                                : 0.25f;        // smaller
                const bool rearms = which != 2;

                MB::State state;
                MB::advance (state, first, blockSeconds, config);

                // Halfway through the hold, in seconds.
                const int at = std::max (1, (int) std::llround ((hold * 0.5) / blockSeconds));

                for (int k = 1; k < at; ++k)
                    MB::advance (state, 0.0f, blockSeconds, config);

                MB::advance (state, second, blockSeconds, config);

                const double secondAt = (double) at * blockSeconds;
                const double expiry = rearms ? secondAt + hold : hold;
                const float expectedMarker = rearms ? second : first;

                require (state.hold == expectedMarker,
                         "the marker is wrong immediately after the second peak");

                // Still held a block before the expiry the rearm rule implies.
                const int until = (int) std::floor ((expiry - 2.0 * blockSeconds) / blockSeconds);

                for (int k = at + 1; k <= until; ++k)
                    MB::advance (state, 0.0f, blockSeconds, config);

                if (until > at)
                    require (state.hold == expectedMarker,
                             std::string ("a ")
                             + (which == 0 ? "larger" : which == 1 ? "equal" : "smaller")
                             + " peak partway through the hold left the marker at "
                             + std::to_string (state.hold) + " where "
                             + std::to_string (expectedMarker) + " was expected just before "
                             + std::to_string (expiry) + " s, at "
                             + std::to_string (blockSize) + " samples");

                // And gone a block after it.
                const int past = (int) std::ceil ((expiry + 2.0 * blockSeconds) / blockSeconds);

                for (int k = std::max (until + 1, at + 1); k <= past; ++k)
                    MB::advance (state, 0.0f, blockSeconds, config);

                require (state.hold == state.level,
                         "the marker had not snapped to the bar after the expiry a "
                         + std::string (which == 0 ? "larger" : which == 1 ? "equal" : "smaller")
                         + " peak implies");

                require (state.hold < expectedMarker,
                         "the marker was still the held peak after its hold expired");

                ++cases;
            }
        }
    }

    std::printf ("  %d rearm cases: a larger and an equal peak both restart the hold, a "
                 "smaller one does not\n", cases);
}

// ---------------------------------------------------------------------------
// 15. A HOLD OF NOTHING HOLDS NOTHING.
//
// A zero or negative hold time has to mean "no marker", not a marker that never
// expires and not a countdown that goes negative for ever. The marker is on the
// bar from the very next block, which is where a meter with no peak hold has its
// marker.
// ---------------------------------------------------------------------------
static void checkAHoldOfNothing()
{
    const double holds[] = { 0.0, -0.0, -1.0e-9, -3.0 };
    int cases = 0;

    for (double h : holds)
    {
        for (int b = 0; b < numBlockSizes; ++b)
        {
            const double blockSeconds = (double) blockSizes[b] / 48000.0;

            MB::Config config;
            config.holdSeconds = h;

            MB::State state;
            MB::advance (state, 0.6f, blockSeconds, config);

            require (state.holdRemaining == 0.0,
                     "a hold of " + std::to_string (h) + " left time on the countdown");

            for (int k = 0; k < 20; ++k)
            {
                MB::advance (state, 0.0f, blockSeconds, config);

                require (state.hold == state.level,
                         "a hold of " + std::to_string (h) + " still held a marker above "
                         "the bar at block " + std::to_string (k));

                require (state.holdRemaining == 0.0,
                         "the countdown went negative on a hold of " + std::to_string (h));
            }

            ++cases;
        }
    }

    std::printf ("  %d cases: a hold of zero or less puts the marker on the bar from the "
                 "next block and leaves the countdown at zero\n", cases);
}

// ---------------------------------------------------------------------------
// 16, 18, 20 and 21. THE OVER RULE ITSELF.
//
// Exactly N and not N-1, at every run length from one to eight, and a run broken
// in the middle by one sample below the threshold does not count as two runs
// joined. The threshold is checked as at-or-above on the magnitude, by three
// separate assertions that each fail for a different plausible mistake: a
// sample exactly at the threshold trips (a strict comparison would miss the
// ordinary way a clipped file arrives), one float step below does not, and a
// negative sample trips exactly as its positive twin does. That last one is a
// real bug and not a theoretical one: an inverted kick drum goes over on the way
// down, and a one sided detector calls it clean.
// ---------------------------------------------------------------------------
static bool detect (const std::vector<float>& signal, int blockSize, const MB::Config& config)
{
    MB::State state;
    int i = 0;

    while (i < (int) signal.size())
    {
        const int n = std::min (blockSize, (int) signal.size() - i);
        MB::scanForOver (state, signal.data() + i, n, config);
        i += n;
    }

    return state.over;
}

static void checkTheOverRule()
{
    const float thresholds[] = { 1.0f, 0.501187f, 2.0f };
    int cases = 0;

    for (float threshold : thresholds)
    {
        for (int needed = 1; needed <= 8; ++needed)
        {
            MB::Config config;
            config.overThreshold = threshold;
            config.overRunLength = needed;

            const float quiet = threshold * 0.5f;
            const float justBelow = std::nextafter (threshold, 0.0f);

            // Exactly N trips.
            {
                std::vector<float> signal (needed + 6, quiet);
                for (int i = 0; i < needed; ++i)
                    signal[(size_t) (3 + i)] = (i % 2 == 0) ? threshold : -threshold;

                require (detect (signal, 4, config),
                         "a run of exactly " + std::to_string (needed)
                         + " at the threshold did not trip");
            }

            // N-1 does not.
            {
                std::vector<float> signal (needed + 6, quiet);
                for (int i = 0; i < needed - 1; ++i)
                    signal[(size_t) (3 + i)] = (i % 2 == 0) ? threshold : -threshold;

                require (! detect (signal, 4, config),
                         "a run of " + std::to_string (needed - 1) + " tripped a rule of "
                         + std::to_string (needed));
            }

            // N-1, one sample below, N-1: still not a run of N.
            {
                std::vector<float> signal;
                signal.push_back (quiet);
                signal.push_back (quiet);
                for (int i = 0; i < needed - 1; ++i) signal.push_back (threshold);
                signal.push_back (quiet);
                for (int i = 0; i < needed - 1; ++i) signal.push_back (-threshold);
                signal.push_back (quiet);

                require (! detect (signal, 3, config),
                         "two runs of " + std::to_string (needed - 1)
                         + " with a quiet sample between them tripped a rule of "
                         + std::to_string (needed) + ", so the break does not break the run");
            }

            // One float step below the threshold, N of them: must not trip. The
            // comparison is at-or-above and nothing wider than that.
            {
                std::vector<float> signal (needed + 6, quiet);
                for (int i = 0; i < needed; ++i)
                    signal[(size_t) (3 + i)] = (i % 2 == 0) ? justBelow : -justBelow;

                require (! detect (signal, 5, config),
                         "a run at one float step below the threshold tripped, so the "
                         "comparison is wider than at-or-above");
            }

            // The whole run negative, which must behave exactly as the whole
            // run positive does.
            {
                std::vector<float> positive (needed + 6, quiet);
                std::vector<float> negative (needed + 6, quiet);

                for (int i = 0; i < needed; ++i)
                {
                    positive[(size_t) (2 + i)] = threshold * 1.25f;
                    negative[(size_t) (2 + i)] = -threshold * 1.25f;
                }

                require (detect (positive, 6, config) == detect (negative, 6, config),
                         "an inverted run reads differently from its positive twin, so the "
                         "detector is one sided");

                require (detect (negative, 6, config),
                         "a run of " + std::to_string (needed)
                         + " below minus full scale was called clean");
            }

            // Well below the threshold never trips however long it goes on.
            {
                std::vector<float> signal (500, threshold * 0.98f);

                require (! detect (signal, 7, config),
                         "a long signal just under the threshold tripped");
            }

            ++cases;
        }
    }

    // A run length of zero or less is the default rule and not the absence of
    // one. A configuration that says nothing has to mean one sample, not every
    // sample and not no rule at all.
    //
    // ASSERTED AS AGREEMENT WITH A RULE OF ONE, over a generated signal and in
    // the whole state rather than only in the latch, and the reason is worth
    // recording because the weaker version of this check let a mutation
    // through. Removing the clamp does NOT make every sample an over: the
    // latch is only ever set inside the branch a sample over the threshold
    // takes, so a rule of zero trips on the first over sample, exactly as a
    // rule of one does. What it changes is the part run, which stops advancing
    // altogether because the cap's comparison is then against zero. Nothing
    // downstream reads that, so the only way to see it is to require that a
    // nonsense setting and the rule it is supposed to mean leave the state
    // identical, which is what "has to mean the default rule" actually says.
    {
        std::mt19937 rng (555000u);

        MB::Config one;
        one.overRunLength = 1;

        for (int silly : { 0, -1, -1000 })
        {
            MB::Config config;
            config.overRunLength = silly;

            for (int trial = 0; trial < 60; ++trial)
            {
                const int n = 1 + (int) (rng() % 500u);
                std::vector<float> signal ((size_t) n);

                for (int i = 0; i < n; ++i)
                {
                    const double u = (double) rng() / 4294967296.0;
                    signal[(size_t) i] = (float) ((u < 0.2 ? 1.2 : 0.6) * (u < 0.5 ? 1.0 : -1.0));
                }

                MB::State nonsense;
                MB::State sane;
                int i = 0;

                while (i < n)
                {
                    const int block = std::min (1 + (int) (rng() % 40u), n - i);
                    MB::scanForOver (nonsense, signal.data() + i, block, config);
                    MB::scanForOver (sane, signal.data() + i, block, one);
                    i += block;
                }

                require (nonsense.over == sane.over && nonsense.runLength == sane.runLength,
                         "a run length of " + std::to_string (silly)
                         + " does not behave as the rule of one sample it has to mean: "
                           "latch " + std::to_string (nonsense.over) + " against "
                         + std::to_string (sane.over) + ", part run "
                         + std::to_string (nonsense.runLength) + " against "
                         + std::to_string (sane.runLength));
            }
        }
    }

    std::printf ("  %d threshold and run length cases: exactly N trips, N-1 does not, the "
                 "comparison is at-or-above on the magnitude, and a run length of zero is "
                 "one sample\n", cases);
}

// ---------------------------------------------------------------------------
// 17. THE ANSWER DOES NOT DEPEND ON THE BLOCKING.
//
// The most valuable check in the file, because the fault it looks for passes
// every test written against a signal whose runs happen to sit inside one
// block. Two halves:
//
//   * A run of exactly N full scale samples placed at every offset against
//     every block boundary, exhaustively for the buffer sizes small enough to
//     sweep and around every boundary for the larger ones. A detector holding
//     its count in a local sees only the part of the run that landed in the
//     last block.
//
//   * The same signal re-blocked a dozen arbitrary ways, including blocks of
//     one and seven samples and a short last block, against the answer from one
//     call over the whole thing. The part run carried between blocks has to
//     match too, not just the latch, because the latch can be right by accident
//     on a signal with several runs in it.
// ---------------------------------------------------------------------------
static std::vector<int> offsetsToTry (int blockSize, int runLen)
{
    std::vector<int> out;

    if (blockSize <= 512)
    {
        // One whole period of the offset against the boundary, plus the run's
        // own length on either side of it. Whether a run is split depends only
        // on the offset modulo the block size, so a second period would be the
        // same cases again.
        for (int o = 0; o <= blockSize + runLen + 4; ++o)
            out.push_back (o);

        return out;
    }

    auto add = [&out] (int o) { if (o >= 0) out.push_back (o); };

    for (int o = 0; o <= 3; ++o)
        add (o);

    // Only the offsets near a boundary can split a run, so those are the ones
    // swept where sweeping everything would be minutes.
    for (int d = -runLen - 2; d <= 2; ++d)
    {
        add (blockSize + d);
        add (2 * blockSize + d);
    }

    add (blockSize / 2);
    add (blockSize / 3);
    add (blockSize - 1);

    return out;
}

static void checkRunsAcrossBlockBoundaries()
{
    int placements = 0;

    for (int b = 0; b < numBlockSizes; ++b)
    {
        const int blockSize = blockSizes[b];

        for (int needed = 1; needed <= 8; ++needed)
        {
            MB::Config config;
            config.overRunLength = needed;

            const int length = 3 * blockSize + needed + 8;

            // One buffer per run length, with only the run itself written and
            // put back each time. Allocating a fresh one per placement is
            // seventeen thousand allocations of up to twelve thousand floats,
            // which under address sanitizer costs more than the whole sweep.
            std::vector<float> signal ((size_t) length, 0.5f);

            for (int offset : offsetsToTry (blockSize, needed))
            {
                if (offset + needed + 1 > length)
                    continue;

                // Exactly N, so one sample lost at a boundary is the difference
                // between tripping and not.
                for (int i = 0; i < needed; ++i)
                    signal[(size_t) (offset + i)] = (i % 2 == 0) ? 1.0f : -1.0f;

                if (! detect (signal, blockSize, config))
                    fail ("a run of " + std::to_string (needed) + " at offset "
                          + std::to_string (offset) + " was missed at a block size of "
                          + std::to_string (blockSize) + ", so the count is not carried "
                          "across the boundary");

                // And N-1 at the same offset must not trip, which is what says
                // the check above is not passing because everything trips.
                if (needed > 1)
                {
                    signal[(size_t) (offset + needed - 1)] = 0.5f;

                    if (detect (signal, blockSize, config))
                        fail ("a run of " + std::to_string (needed - 1) + " at offset "
                              + std::to_string (offset) + " tripped a rule of "
                              + std::to_string (needed) + " at a block size of "
                              + std::to_string (blockSize));
                }

                for (int i = 0; i < needed; ++i)
                    signal[(size_t) (offset + i)] = 0.5f;

                ++placements;
            }
        }
    }

    std::printf ("  %d run placements against block boundaries\n", placements);
}

static void checkTheBlockingCannotChangeTheAnswer()
{
    std::mt19937 rng (987654321u);

    const int sizes[] = { 1, 2, 3, 5, 7, 11, 16, 17, 32, 61, 64, 128, 256, 480, 512, 1024 };
    const int numSizes = (int) (sizeof (sizes) / sizeof (sizes[0]));

    int reblockings = 0;
    int withAnOver = 0;

    for (int trial = 0; trial < 400; ++trial)
    {
        const int n = 1 + (int) (rng() % 3000u);

        MB::Config config;
        config.overThreshold = (trial % 3 == 0) ? 0.501187f : (trial % 3 == 1) ? 1.0f : 0.125f;
        config.overRunLength = 1 + (int) (rng() % 8u);

        std::vector<float> signal ((size_t) n);

        for (int i = 0; i < n; ++i)
        {
            const double u = (double) rng() / 4294967296.0;

            // A third of the samples at or above the threshold, so runs of
            // every length occur naturally, and the signs mixed so that both
            // sides of zero are in every signal.
            float m = (u < 0.35) ? config.overThreshold * (float) (1.0 + 0.5 * u)
                                 : config.overThreshold * (float) (0.2 + 0.7 * u);

            // Some samples sitting exactly on the threshold, which is the
            // ordinary way a clipped file arrives.
            if (rng() % 7u == 0u)
                m = config.overThreshold;

            signal[(size_t) i] = (rng() % 2u == 0u) ? m : -m;
        }

        MB::State reference;
        MB::scanForOver (reference, signal.data(), n, config);

        if (reference.over)
            ++withAnOver;

        for (int attempt = 0; attempt < 12; ++attempt)
        {
            MB::State state;
            int i = 0;

            while (i < n)
            {
                int block = sizes[(int) (rng() % (unsigned) numSizes)];
                block = std::min (block, n - i);
                MB::scanForOver (state, signal.data() + i, block, config);
                i += block;
            }

            if (state.over != reference.over)
                fail ("re-blocking changed the latch: one call says "
                      + std::string (reference.over ? "over" : "clean")
                      + " and an arbitrary blocking says "
                      + std::string (state.over ? "over" : "clean")
                      + " for a rule of " + std::to_string (config.overRunLength));

            if (state.runLength != reference.runLength)
                fail ("re-blocking changed the part run at the end: "
                      + std::to_string (reference.runLength) + " from one call, "
                      + std::to_string (state.runLength) + " from an arbitrary blocking");

            ++reblockings;
        }
    }

    std::printf ("  %d arbitrary re-blockings of 400 generated signals (%d of them "
                 "containing an over) all gave the same latch and the same part run\n",
                 reblockings, withAnOver);
}

// ---------------------------------------------------------------------------
// 19 and 22. IT LATCHES, AND THE COUNTER CANNOT RUN AWAY.
//
// The latch is the one thing an over indicator exists for: to still be lit when
// you come back to look at it. Asserted against a long stretch of silence and
// against everything else the state does, so only clear can take it away.
//
// The counter is capped at what the rule needs, and the header says why: signed
// overflow is undefined behaviour, and a bus pinned at full scale is an ordinary
// thing to leave running. Two assertions, because one of them is cheap and the
// other is the real thing:
//
//   * After four million consecutive samples at full scale, the count is still
//     no more than the rule needs. That is reachable in seconds of real audio
//     and is the behavioural statement of the cap.
//
//   * And the state the cap exists to prevent is presented directly: a count
//     already at INT_MAX, which is three hours of a sustained full scale signal
//     at 192 kHz and so is reachable in a long session with the cap removed.
//     With the cap, the count does not move. Without it, the increment is signed
//     overflow and the sanitized suite halts on the line that did it, which is
//     the only way to catch this inside a sane runtime.
// ---------------------------------------------------------------------------
static void checkTheLatchAndTheCounter()
{
    // ---- the latch ----
    for (int needed = 1; needed <= 4; ++needed)
    {
        MB::Config config;
        config.overRunLength = needed;

        MB::State state;

        std::vector<float> run ((size_t) needed, 1.0f);
        MB::scanForOver (state, run.data(), needed, config);

        require (state.over, "a run of exactly the rule did not latch");

        // A long stretch of nothing, in many blocks, plus the ballistics
        // running over the same state.
        std::vector<float> silence (1024, 0.0f);

        for (int i = 0; i < 400; ++i)
        {
            MB::scanForOver (state, silence.data(), 1024, config);
            MB::advance (state, 0.0f, 1024.0 / 48000.0, config);

            if (! state.over)
            {
                fail ("the over unlatched itself after " + std::to_string (i)
                      + " blocks of silence");
                break;
            }
        }

        require (state.level == 0.0f, "the bar did not reach zero over nine seconds of silence");
        require (state.over, "the over did not survive the bar reaching zero");

        // And a zero length block, and a null pointer, leave it alone and
        // report it rather than losing it.
        require (MB::scanForOver (state, run.data(), 0, config),
                 "a block of no samples lost the latch");
        require (MB::scanForOver (state, nullptr, 64, config),
                 "a null block lost the latch");
    }

    // ---- the counter, behaviourally ----
    {
        MB::Config config;
        config.overRunLength = 3;

        MB::State state;
        std::vector<float> pinned (65536, 1.0f);

        for (int i = 0; i < 64; ++i)
        {
            MB::scanForOver (state, pinned.data(), 65536, config);

            require (state.runLength <= config.overRunLength,
                     "the part run climbed past what the rule needs: "
                     + std::to_string (state.runLength) + " after "
                     + std::to_string ((i + 1) * 65536) + " samples at full scale, so "
                     "nothing stops it reaching signed overflow");
        }

        require (state.over, "four million samples at full scale were called clean");

        // The break still works after all that, which is what says the cap did
        // not freeze the counter rather than bound it.
        const float quiet = 0.1f;
        MB::scanForOver (state, &quiet, 1, config);
        require (state.runLength == 0, "a sample below the threshold did not break the run");
    }

    // ---- the counter, at the value the cap exists for ----
    {
        MB::Config config;
        config.overRunLength = 1;

        MB::State state;

        // Reachable with the cap removed after 2^31 consecutive samples over
        // the threshold, which is about three hours at 192 kHz. Presented
        // directly because waiting for it is not a test.
        state.runLength = std::numeric_limits<int>::max();

        std::vector<float> pinned (256, 1.0f);
        MB::scanForOver (state, pinned.data(), 256, config);

        require (state.runLength == std::numeric_limits<int>::max(),
                 "the part run moved from INT_MAX, which is signed overflow");
        require (state.over, "a full scale block was called clean");
    }

    std::printf ("  the latch survives nine seconds of silence per rule, and the part run "
                 "stays bounded over four million full scale samples and at INT_MAX\n");
}

// ---------------------------------------------------------------------------
// 23. CLEAR TAKES THE WHOLE STATE.
//
// Ardour's short clear is the trap worth knowing about: a left click on its
// meter clears the hold and leaves the red highlight set, so the gesture that
// looks like "clear this meter" leaves half of it behind. There is one gesture
// here and it has to clear everything, so all five fields are named
// individually. A clear that missed the latch would look exactly right until
// somebody wondered why the red would not go away.
// ---------------------------------------------------------------------------
static void checkClear()
{
    MB::Config config;
    config.overRunLength = 3;

    const double blockSeconds = 256.0 / 48000.0;

    MB::State state;

    // A state with something in every field: a bar, an armed marker with time
    // left on it, a part run, and the latch.
    MB::advance (state, 0.9f, blockSeconds, config);

    const float trip[] = { 1.0f, -1.0f, 1.0f };
    MB::scanForOver (state, trip, 3, config);

    const float breakIt = 0.2f;
    MB::scanForOver (state, &breakIt, 1, config);

    const float part[] = { 1.0f, 1.0f };
    MB::scanForOver (state, part, 2, config);

    require (state.level > 0.0f, "the fixture has no bar");
    require (state.hold > 0.0f, "the fixture has no marker");
    require (state.holdRemaining > 0.0, "the fixture has no time on the hold");
    require (state.runLength == 2, "the fixture has no part run");
    require (state.over, "the fixture has no latch");

    MB::clear (state);

    require (state.level == 0.0f, "clear left the bar");
    require (state.hold == 0.0f, "clear left the marker");
    require (state.holdRemaining == 0.0, "clear left time on the hold");
    require (state.runLength == 0, "clear left the part run");
    require (! state.over, "clear left the latch, which is Ardour's half clear");

    // Idempotent.
    MB::clear (state);
    require (state.level == 0.0f && state.hold == 0.0f && state.holdRemaining == 0.0
             && state.runLength == 0 && ! state.over,
             "a second clear changed something");

    // And nothing stale: the marker is on the bar from the very next block,
    // rather than waiting out a countdown that was cleared from under it.
    MB::advance (state, 0.0f, blockSeconds, config);
    require (state.hold == state.level && state.hold == 0.0f,
             "after a clear the marker was not on the bar");

    // A clear in the middle of a hold, which is the gesture a user actually
    // makes, leaves nothing behind either.
    MB::State midHold;
    MB::advance (midHold, 0.7f, blockSeconds, config);

    for (int i = 0; i < 10; ++i)
        MB::advance (midHold, 0.0f, blockSeconds, config);

    require (midHold.holdRemaining > 0.0, "the mid hold fixture is not mid hold");

    MB::clear (midHold);
    MB::advance (midHold, 0.3f, blockSeconds, config);
    MB::advance (midHold, 0.0f, blockSeconds, config);

    require (midHold.hold == 0.3f,
             "a peak after a mid hold clear did not arm a fresh hold");

    // The part run does not survive a clear either, so a run that was half
    // counted when the user cleared cannot complete itself afterwards.
    MB::Config three;
    three.overRunLength = 3;

    MB::State split;
    const float two[] = { 1.0f, 1.0f };
    MB::scanForOver (split, two, 2, three);
    require (! split.over, "two samples tripped a rule of three");

    MB::clear (split);
    const float one[] = { 1.0f };
    MB::scanForOver (split, one, 1, three);
    require (! split.over,
             "a part run survived a clear, so one more sample completed a run that had "
             "been cleared away");

    std::printf ("  all five fields cleared together, idempotent, and a mid hold clear "
                 "leaves no countdown and no part run behind\n");
}

// ---------------------------------------------------------------------------
// 25. EXPORT PATH PARITY, by name, because it is a standing rule rather than a
// property of this header alone.
//
// CLAUDE.md: playback and renderOffline are two code paths over the same graph,
// and anything added to one and not the other makes a bounce sound unlike what
// was heard. They do not use the same block size. So the same signal is metered
// at eight different blockings and all three answers have to agree at the same
// elapsed time:
//
//   * the marker, bitwise, because a plateau's value is the peak sample itself
//     and the peak sample does not depend on how the signal was cut up. This is
//     the assertion that fails for a hold counted in blocks: thirty blocks of
//     4096 is well inside a three second hold and nineteen hundred blocks of 64
//     is nowhere near it.
//
//   * the latch, exactly, for a run that straddles boundaries in some of the
//     blockings and not others.
//
//   * the bar, within one block of the larger buffer, which is the honest limit:
//     a peak at the start of a block is published undecayed at the end of it, so
//     a bigger buffer legitimately reads a transient higher.
// ---------------------------------------------------------------------------
static void checkExportPathParity()
{
    const double sr = 48000.0;

    // Divisible by every blocking below, so every one of them lands on the same
    // sample and the comparison is at one elapsed time rather than at eight.
    const int length = 4096 * 30;
    const int parityBlocks[] = { 1, 64, 256, 480, 512, 1024, 2048, 4096 };
    const int numParityBlocks = (int) (sizeof (parityBlocks) / sizeof (parityBlocks[0]));

    MB::Config config;

    // A single loud transient early on, then a low level tone. The bar at the
    // end is the decayed transient rather than the tone, so it is sensitive to
    // the fall rate; the marker is the transient itself, which every blocking
    // has to agree on exactly.
    std::vector<float> signal ((size_t) length);

    for (int i = 0; i < length; ++i)
        signal[(size_t) i] = 0.01f * (float) std::sin (2.0 * 3.14159265358979 * 220.0 * (double) i / sr);

    signal[1000] = 0.8f;

    // A run of exactly the rule, placed so that it straddles a boundary at some
    // of the blockings and sits inside one at others.
    config.overRunLength = 3;
    const int runAt = 4096 - 1;

    for (int i = 0; i < 3; ++i)
        signal[(size_t) (runAt + i)] = (i % 2 == 0) ? 1.0f : -1.0f;

    struct Answer { float level; float hold; bool over; };
    std::vector<Answer> answers;

    for (int b = 0; b < numParityBlocks; ++b)
    {
        const int blockSize = parityBlocks[b];
        const double blockSeconds = (double) blockSize / sr;

        MB::State state;

        for (int i = 0; i < length; i += blockSize)
        {
            float peak = 0.0f;

            for (int j = 0; j < blockSize; ++j)
                peak = std::max (peak, std::fabs (signal[(size_t) (i + j)]));

            MB::scanForOver (state, signal.data() + i, blockSize, config);
            MB::advance (state, peak, blockSeconds, config);
        }

        answers.push_back ({ state.level, state.hold, state.over });
    }

    const double elapsed = (double) length / sr;

    require (elapsed < config.holdSeconds,
             "the parity check runs past the hold, so the marker is no longer a plateau "
             "and the bitwise comparison below means nothing");

    double worstLevelDb = 0.0;

    for (int b = 0; b < numParityBlocks; ++b)
    {
        // THE MARKER, BITWISE. The loudest sample in the signal is 1.0 from the
        // straddling run, and which block it lands in cannot change it.
        if (answers[(size_t) b].hold != answers[0].hold)
            fail ("the marker differs between a block size of "
                  + std::to_string (parityBlocks[0]) + " and "
                  + std::to_string (parityBlocks[b]) + ": "
                  + std::to_string (answers[0].hold) + " against "
                  + std::to_string (answers[(size_t) b].hold)
                  + ", so a bounce would show a different peak from what was heard");

        // THE LATCH, EXACTLY.
        if (answers[(size_t) b].over != answers[0].over)
            fail ("the over differs between a block size of "
                  + std::to_string (parityBlocks[0]) + " and "
                  + std::to_string (parityBlocks[b]));

        require (answers[(size_t) b].over,
                 "the run of three straddling a boundary was missed at a block size of "
                 + std::to_string (parityBlocks[b]));

        // THE BAR, within one block of the larger of the two buffers.
        const double difference = std::fabs (db ((double) answers[(size_t) b].level)
                                             - db ((double) answers[0].level));
        const double allowed = config.fallDbPerSecond
                               * (double) std::max (parityBlocks[b], parityBlocks[0]) / sr
                               + 0.01;

        worstLevelDb = std::max (worstLevelDb, difference);

        if (difference > allowed)
            fail ("the bar differs by " + std::to_string (difference) + " dB between a "
                  "block size of " + std::to_string (parityBlocks[0]) + " and "
                  + std::to_string (parityBlocks[b]) + ", where one block of the larger "
                  "allows " + std::to_string (allowed));
    }

    // And the same signal with one sample taken out of the run must read clean
    // at every blocking, so the agreement above is agreement about something.
    signal[(size_t) (runAt + 1)] = 0.01f;

    for (int b = 0; b < numParityBlocks; ++b)
        require (! detect (signal, parityBlocks[b], config),
                 "a run of two tripped a rule of three at a block size of "
                 + std::to_string (parityBlocks[b]));

    std::printf ("  %d blockings of the same %.2f s signal agreed on the marker bitwise "
                 "(%.4f) and on the latch; the bar spanned %.4g dB\n",
                 numParityBlocks, elapsed, answers[0].hold, worstLevelDb);
}

// ---------------------------------------------------------------------------
// The randomised sweep. Thousands of generated configurations driven with
// generated signals, asserting the invariants that have to hold whatever is
// fed in and however it is cut up. This is where the awkward settings live: a
// hold shorter than a block, a rate of a thousand decibels a second, a
// threshold above the ceiling, a run length longer than the buffer.
// ---------------------------------------------------------------------------
static void checkGeneratedConfigurations()
{
    std::mt19937 rng (13300000u);

    int configurations = 0;
    long long blocks = 0;

    for (int trial = 0; trial < 3000; ++trial)
    {
        const int blockSize = blockSizes[(int) (rng() % (unsigned) numBlockSizes)];
        const double sr = sampleRates[(int) (rng() % (unsigned) numSampleRates)];
        const double blockSeconds = (double) blockSize / sr;

        MB::Config config;
        config.fallDbPerSecond = std::pow (10.0, -1.0 + 4.0 * ((double) rng() / 4294967296.0));
        config.holdSeconds = -0.5 + 5.0 * ((double) rng() / 4294967296.0);
        config.overThreshold = (float) std::pow (10.0, -3.0 + 5.0 * ((double) rng() / 4294967296.0));
        config.overRunLength = -2 + (int) (rng() % 40u);

        MB::State state;

        std::vector<float> buffer ((size_t) blockSize);

        // Bounded by samples rather than by blocks, so a sweep over buffer
        // sizes from 1 to 4096 does not spend all of its time at 4096. The
        // small buffers are where the block counts need to be large, because
        // that is where a per block quantity would show.
        const int wanted = 20 + (int) (rng() % 120u);
        const int numBlocks = std::max (4, std::min (wanted, 6000 / blockSize));

        float previousLevel = state.level;
        bool everOver = false;

        for (int k = 0; k < numBlocks; ++k)
        {
            float peak = 0.0f;
            const int shape = (int) (rng() % 5u);

            for (int j = 0; j < blockSize; ++j)
            {
                const double u = (double) rng() / 4294967296.0;

                float v = 0.0f;

                switch (shape)
                {
                    case 0:  v = 0.0f; break;                                   // silence
                    case 1:  v = (float) (2.0 * u - 1.0); break;                // noise
                    case 2:  v = (float) (20.0 * (2.0 * u - 1.0)); break;       // far too hot
                    case 3:  v = (float) (1.0e-9 * u); break;                   // nearly nothing
                    default: v = (u < 0.5 ? 1.0f : -1.0f) * config.overThreshold; break;
                }

                buffer[(size_t) j] = v;
                peak = std::max (peak, std::fabs (v));
            }

            const bool wasOver = state.over;
            MB::scanForOver (state, buffer.data(), blockSize, config);
            MB::advance (state, peak, blockSeconds, config);

            everOver = everOver || state.over;

            // ---- the invariants ----
            require (std::isfinite (state.level) && state.level >= 0.0f,
                     "the bar is not a finite magnitude");
            require (state.level <= MB::peakCeiling,
                     "the bar passed the ceiling");
            require (std::isfinite (state.hold) && state.hold >= 0.0f
                     && state.hold <= MB::peakCeiling,
                     "the marker is not a finite magnitude inside the ceiling");

            // The marker is never below the bar it sits on, which is what makes
            // it a marker rather than a second reading.
            require (state.hold >= state.level,
                     "the marker fell below the bar: marker " + std::to_string (state.hold)
                     + ", bar " + std::to_string (state.level));

            // AND THE MARKER NEVER HOLDS A LEVEL THE BAR HAS CALLED SILENCE,
            // which is the one claim in the header this file was not asking
            // for. The floor is applied to the incoming peak so that the bar
            // and the marker cannot disagree about what silence is, and an
            // audit proved the gap by reverting that line and running this
            // whole file, with the sanitizers on, to a clean exit.
            //
            // It passed because the only invariant that could have seen it is
            // the one above: with the floor gone, a sub floor denormal arms
            // the marker while the bar is floored to zero, and a denormal is
            // comfortably >= 0.0f. Shape 3 below generates exactly that input
            // on both sides of the floor and nothing was reading the result.
            //
            // A true invariant and not a restatement of the formula: on
            // correct code the marker is only ever assigned the incoming peak
            // or the bar, and both of those have been through the floor.
            require (state.hold == 0.0f || state.hold >= MB::silenceFloor,
                     "the marker holds a level the bar has already called silence: marker "
                     + figure (state.hold));

            require (state.holdRemaining >= 0.0
                     && state.holdRemaining <= std::max (0.0, config.holdSeconds) + 1.0e-12,
                     "the hold countdown left its own range");

            // Instant attack, every block, whatever the peak was, for anything
            // above the floor the meter calls silence.
            require (state.level >= MB::sanitised (peak)
                     || MB::sanitised (peak) < MB::silenceFloor,
                     "the attack was not instant on a generated block");

            // No overshoot: the bar is one of the two candidates.
            const float decayed = (float) (previousLevel
                                           * MB::fallPerBlock (config.fallDbPerSecond, blockSeconds));
            require (state.level <= std::max (MB::sanitised (peak), decayed) + 1.0e-5f,
                     "the bar overshot both the peak and the decayed reading");

            // The latch is a latch.
            require (! wasOver || state.over, "the over unlatched itself");

            // The part run never passes what the rule needs.
            require (state.runLength <= std::max (1, config.overRunLength),
                     "the part run climbed past what the rule needs");
            require (state.runLength >= 0, "the part run went negative");

            previousLevel = state.level;
            ++blocks;
        }

        // Clear always works, from any state these can reach.
        MB::clear (state);
        require (state.level == 0.0f && state.hold == 0.0f && state.holdRemaining == 0.0
                 && state.runLength == 0 && ! state.over,
                 "clear did not take the whole state from a generated configuration");

        ++configurations;
    }

    std::printf ("  %d generated configurations, %lld blocks, every invariant held\n",
                 configurations, blocks);
}

// ---------------------------------------------------------------------------
// THE SIX FIGURES, PINNED.
//
// Every other check in this file takes its expectation from the configuration
// it is handed, which is what makes them checks on the behaviour rather than on
// the numbers. The consequence is that not one of them can see a default
// change: the fall rate could become Ardour's uncited 6.6, the over rule could
// become the three consecutive samples convention the header rejects with six
// references, and the whole file would pass unchanged while every meter in the
// studio behaved differently.
//
// So each figure is named here against the source the header cites for it. This
// is not the table asserting itself: the point of pinning them is that somebody
// changing one has to come here and change the citation too, which is the only
// place the reasoning and the number sit together.
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
/** A BLOCK OF NO TIME, OR OF NEGATIVE TIME, MOVES NOTHING FORWARD.

    fallPerBlock's own comment presents a non positive block length as a
    supported input, because that is the device not being open yet or a block
    of no samples, and holding the reading still is the only answer to it that
    is not an invention. The countdown has to agree: it used to subtract the
    length raw, so a negative one lengthened the hold without bound while the
    bar it marks stood still, and an audit pointed out that the comment was
    inviting precisely the input the code did not handle.

    The property is the one the engine relies on at a closed device. Nothing
    about the state may move: not the bar, not the marker, and not the
    countdown. A hold that grows is the failure, and it grows silently, since
    a longer plateau looks exactly like a correct plateau. */
static void checkABlockOfNoTime()
{
    int cases = 0;

    for (double length : { 0.0, -0.0, -1.0e-9, -1.0 / 48000.0, -3.0, -1.0e6 })
    {
        for (int r = 0; r < numFallRates; ++r)
        {
            MB::Config config;
            config.fallDbPerSecond = fallRates[r];

            // Armed partway through a hold, which is the state with something
            // in every field for a block of no time to be able to damage.
            MB::State state;
            MB::advance (state, 0.5f, 1024.0 / 48000.0, config);
            MB::advance (state, 0.25f, 1024.0 / 48000.0, config);

            const MB::State before = state;

            require (before.holdRemaining > 0.0 && before.hold > 0.0f && before.level > 0.0f,
                     "the fixture did not arm, so this check would prove nothing");

            for (int n = 0; n < 64; ++n)
                MB::advance (state, 0.0f, length, config);

            require (state.level == before.level,
                     "a block of no time moved the bar");
            require (state.hold == before.hold,
                     "a block of no time moved the marker");
            // The difference rather than the two values, because the fault
            // this catches moves the countdown by a nanosecond a block and
            // std::to_string would print both sides as the same six decimals.
            require (state.holdRemaining == before.holdRemaining,
                     "a block of no time moved the hold countdown by "
                     + figure (state.holdRemaining - before.holdRemaining)
                     + " seconds over 64 blocks");

            // The one that was actually wrong: sixty four blocks of negative
            // time must not have bought the plateau more time than the
            // configuration gives it.
            require (state.holdRemaining <= std::max (0.0, config.holdSeconds),
                     "a block of negative time lengthened the hold past its own setting");

            ++cases;
        }
    }

    std::printf ("  %d cases: a block of zero or negative length moves the bar, the marker"
                 " and the countdown by nothing\n", cases);
}

static void checkTheFiguresAreTheResearchedOnes()
{
    // Ardour's shipped meter_falloff default, which the header attributes to
    // Ardour rather than to the EBU or the IRT because the document behind
    // Ardour's label could not be found.
    require (MB::defaultFallDbPerSecond == 13.3,
             "the fall rate is no longer Ardour's published default of 13.3 dB/s");

    // Avid, directly: "Pro Tools meters provide a 3 second Peak Hold
    // indicator."
    require (MB::defaultHoldSeconds == 3.0,
             "the hold is no longer Pro Tools' published 3 seconds");

    // Ardour's meter_peak default is exactly 0.0 dBFS, and RME and Apogee both
    // key off digital full scale.
    require (MB::defaultOverThreshold == 1.0f,
             "the over threshold is no longer exactly full scale");

    // One sample, not the three consecutive samples a converter asks for. The
    // header carries that convention with its sources and its criticism so that
    // nobody reinstates it believing it was overlooked, which is exactly what
    // this assertion is here to stop happening quietly.
    require (MB::defaultOverRunLength == 1,
             "the over rule is no longer one sample, so a converter's criterion has been "
             "applied to a bus with no converter on it");

    // Ardour's meter.cc comment: "cut off at +40dBFS for falloff".
    require (MB::peakCeiling == 100.0f,
             "the ceiling is no longer +40 dBFS");

    // Ardour's port_manager.cc, and 140 dB below the bottom of this studio's
    // meter scale.
    require (MB::silenceFloor == 1.0e-10f,
             "the silence floor is no longer -200 dBFS");

    // And Config carries those same figures, rather than a second set that
    // could drift from them. Every other check drives Config, so a Config whose
    // defaults had moved would be invisible to all of them.
    MB::Config config;

    require (config.fallDbPerSecond == MB::defaultFallDbPerSecond
             && config.holdSeconds == MB::defaultHoldSeconds
             && config.overThreshold == MB::defaultOverThreshold
             && config.overRunLength == MB::defaultOverRunLength,
             "a default Config does not carry the four documented figures");

    std::printf ("  %.1f dB/s, %.1f s of hold, full scale at %.1f, a rule of %d sample, a "
                 "ceiling of %.0f (+%.0f dBFS) and a floor of %.0f dBFS\n",
                 MB::defaultFallDbPerSecond, MB::defaultHoldSeconds,
                 (double) MB::defaultOverThreshold, MB::defaultOverRunLength,
                 (double) MB::peakCeiling, db ((double) MB::peakCeiling),
                 db ((double) MB::silenceFloor));
}

int main()
{
    std::printf ("MeterBallistics\n\n");

    std::printf (" the six figures, against the sources the header cites\n");
    checkTheFiguresAreTheResearchedOnes();

    std::printf (" the fall rate, and that the buffer size cannot reach it\n");
    checkTheFallRateAndItsIndependence();

    std::printf (" the attack, and that the bar only ever falls\n");
    checkTheAttackAndTheRelease();

    std::printf (" the bar reaches exactly zero rather than crawling\n");
    checkTheBarReachesExactlyZero();

    std::printf (" the ceiling is what bounds recovery\n");
    checkTheCeilingBoundsRecovery();

    std::printf (" every input a broken plugin can produce\n");
    checkEveryInputIsSurvived();

    std::printf (" the fall factor is a function of the rate times the time\n");
    checkTheFallFactorIsAFunctionOfTheProduct();

    std::printf (" the hold is a plateau, expires in seconds, and does not freeze\n");
    checkTheHoldIsAPlateauAndExpiresInSeconds();

    std::printf (" rearming on a new maximum\n");
    checkRearming();

    std::printf (" a hold of nothing holds nothing\n");
    checkAHoldOfNothing();

    std::printf (" the over rule: exactly N, at or above, on the magnitude\n");
    checkTheOverRule();

    std::printf (" runs across block boundaries\n");
    checkRunsAcrossBlockBoundaries();

    std::printf (" the blocking cannot change the answer\n");
    checkTheBlockingCannotChangeTheAnswer();

    std::printf (" it latches, and the counter cannot run away\n");
    checkTheLatchAndTheCounter();

    std::printf (" clear takes the whole state\n");
    checkClear();

    std::printf (" export path parity\n");
    checkExportPathParity();

    std::printf (" a block of no time, and of negative time\n");
    checkABlockOfNoTime();

    std::printf (" generated configurations\n");
    checkGeneratedConfigurations();

    std::printf ("\n");

    if (failures != 0)
    {
        std::printf ("%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("All checks passed.\n");
    return 0;
}
