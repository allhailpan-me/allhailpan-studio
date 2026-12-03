// ---------------------------------------------------------------------------
// Checks what a mixer strip's input stage does to the signal.
//
// Everything in here is a gain, so nothing it gets wrong can announce itself.
// A polarity that arrived as a multiply by minus 0.999999 still sounds
// inverted and still fixes a microphone facing the wrong way; what it stops
// doing is cancelling, which is the one job the control exists for and the one
// thing nobody checks by ear on a single strip. A trim that is not exactly
// unity in its detent makes a bounce differ from the file it was printed from
// by a number nobody can see. A flip applied as a step rather than through the
// ramp is a click that a listener blames on the plugin they loaded that
// morning.
//
// So the properties below are claims about the samples, not restatements of
// the header's arithmetic:
//
//   * POLARITY IS EXACTLY MINUS ONE, asserted as bit identity against the
//     negated input, including the sign of zero, and asserted the way it
//     matters: two copies of one signal, one of them inverted, summed, must
//     come to exactly zero. That measurement is pointed at a sign of
//     -0.999999 first and has to notice it, because a cancellation check that
//     cannot fail is not evidence of cancellation.
//
//   * AND IT CHANGES NO LEVEL READING. |-x| = |x|, so a peak and an RMS taken
//     over a channel have to be bit identical with the invert in and out. A
//     polarity button that moved a meter would be doing something else as
//     well.
//
//   * UNITY IS EXACT AND SKIPPABLE, in both directions. `canSkip` saying yes
//     has to mean the block really is a no op, which is checked by applying it
//     anyway and comparing the bytes, over thousands of generated gestures.
//     The case that matters is a polarity flipped on and straight back off:
//     the targets are unity again while the ramps are still travelling, and a
//     stage skipped there jumps to full level in the middle of its own fade.
//
//   * THE TRIM LAW, read back in the opposite direction to the header's `pow`
//     so the two disagree if either is wrong, plus the two exactness claims
//     that are real guarantees rather than accidents of a libm: 0 dB is
//     exactly 1.0, and a trim out of range or not a number still comes back
//     playable.
//
//   * NO DISCONTINUITY ON THE FLIP, bounded by the product rule against the
//     ramp's own step rather than against a floor this test chose, and shown
//     to reject the same flip taken as a step. The dip is then measured in
//     milliseconds and held to the figure the header publishes.
//
//   * THE FLIP IS THE SAME SAMPLES AT EVERY BUFFER SIZE, bit for bit, and the
//     same duration in milliseconds at every sample rate. Those two are the
//     fault GainRamp.h exists to prevent: playback and export are two paths
//     over one graph here, so a smoothing time that depended on the buffer
//     size would make a bounce differ from what was heard.
//
//   * THE RAMPS ARE PER CHANNEL AND CARRY STATE ACROSS BLOCKS. A flip on one
//     channel leaves the other bit identical to untouched, and a flip
//     continues across a block boundary rather than restarting, which is
//     asserted as a duration that does not depend on where in the block the
//     control moved.
//
//   * THE LATCH IS INSTANT, because an offline render has nothing to fade
//     from, and a bounce with a fade on the front of it is the kind of fault
//     that sounds like nothing.
//
//   * THE STORED FORM LANDS ON THE RIGHT CHANNEL. "10" and "01" are checked
//     apart from each other, because confusing them silently moves an
//     inversion from one microphone to the other, and anything unreadable has
//     to read as no inversion rather than as a guess.
//
//   * AND THE STAGE DELAYS NOTHING, which is what makes it safe to add without
//     touching the compensation graph: an impulse comes out where it went in,
//     and perturbing one input sample moves one output sample.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "StripInput.h"
#include "GainRamp.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <vector>

static int failures = 0;

// Capped, because a property checked over thousands of samples can fail
// thousands of times and nobody reads past the first few. The count is still
// complete and is what the exit code comes from.
static void fail (const std::string& what)
{
    ++failures;

    if (failures <= 25)
        std::printf ("  FAIL  %s\n", what.c_str());
    else if (failures == 26)
        std::printf ("  ... further failures not printed\n");
}

static void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

// std::to_string gives six decimal places, which prints 1 + 5e-15 as
// "1.000000" and so hides the only thing a failure here needs to say: whether
// the excess is rounding or structural.
static std::string allDigits (double v)
{
    char buffer[64];
    std::snprintf (buffer, sizeof (buffer), "%.17g", v);
    return buffer;
}

// Bit identity rather than equality, so that a sign of minus zero and a
// difference of one ulp both count as a difference. A polarity invert is the
// one gain in the mixer where that distinction is the whole point.
static std::uint32_t bitsOf (float v) noexcept
{
    std::uint32_t b = 0;
    std::memcpy (&b, &v, sizeof (b));
    return b;
}

static bool sameBits (float a, float b) noexcept { return bitsOf (a) == bitsOf (b); }

static double ulpsApart (double a, double b) noexcept
{
    const double scale = std::max (std::abs (a), std::abs (b));

    if (scale == 0.0)
        return a == b ? 0.0 : std::numeric_limits<double>::infinity();

    int exponent = 0;
    std::frexp (scale, &exponent);

    return std::abs (a - b) / std::ldexp (1.0, exponent - 53);
}

static const double pi = 3.14159265358979323846;

using StripInput::numChannels;
using StripInput::Stage;
using StripInput::Polarity;

// ---------------------------------------------------------------------------
// What the engine does with this header, written out once so that every check
// below measures the real thing rather than something near it.
//
// Two details of it are the engine's job rather than the header's, and both
// are here where they can be seen. The control is read once a block, which is
// how an atomic reaches the audio thread, and the ramps advance a sample at a
// time inside the block. And the ramps start at unity, because a strip at rest
// is not a gain at all: GainRamp::Ramp default constructs at zero, which is
// why GainRamp::Strip seeds its solo ramp at one, and a stage whose ramps
// started there would open the studio fading up.

struct Engine
{
    GainRamp::Ramp ramps[numChannels] { { 1.0 }, { 1.0 } };
    double step = 0.0;

    explicit Engine (double sampleRate) : step (StripInput::stepPerSample (sampleRate)) {}

    void latch (const Stage& stage) noexcept
    {
        for (int c = 0; c < numChannels; ++c)
            ramps[c].latch (stage.target (c));
    }
};

struct Gesture
{
    struct Point { int atSample; Stage stage; };

    std::vector<Point> points;

    /** The stage in force at a sample. A strip nobody has touched before the
        first point, which is what the engine starts from. */
    Stage stageAt (int sample) const
    {
        Stage s;

        for (const auto& p : points)
            if (sample >= p.atSample)
                s = p.stage;

        return s;
    }
};

struct Trace
{
    std::vector<float>  out[numChannels];
    std::vector<double> gainAtBlockEnd[numChannels];   // exact, read off the ramp
    int claimedSkips = 0;
    int lyingSkips   = 0;                              // claimed, and not a no op
};

/** Runs a gesture over a signal exactly as the mixer would.

    `canSkip` is asked at the top of every block the way the engine asks it,
    and then the block is applied anyway: if the answer was sound, applying it
    leaves every byte of the buffer and both ramps where they were, so the two
    behaviours are the same and the soundness of the answer is measured rather
    than assumed. */
static Trace process (const Gesture& g, const std::vector<float>* in,
                      int blockSize, double sampleRate, bool latchFirst)
{
    Trace t;
    const int total = (int) in[0].size();
    Engine e (sampleRate);

    for (int c = 0; c < numChannels; ++c)
        t.out[c] = in[c];

    if (latchFirst)
        e.latch (g.stageAt (0));

    std::vector<float> before;

    for (int at = 0; at < total; at += blockSize)
    {
        const int   n      = std::min (blockSize, total - at);
        const Stage stage  = g.stageAt (at);                 // the atomic, once a block
        const bool  claimed = StripInput::canSkip (stage, e.ramps);

        if (claimed)
            ++t.claimedSkips;

        bool changed = false;

        for (int c = 0; c < numChannels; ++c)
        {
            float* p = t.out[c].data() + at;
            before.assign (p, p + n);

            StripInput::applyBlock (p, n, e.ramps[c], stage.target (c), e.step);

            for (int i = 0; i < n; ++i)
                if (! sameBits (p[i], before[(std::size_t) i]))
                    changed = true;

            t.gainAtBlockEnd[c].push_back (e.ramps[c].value);
        }

        if (claimed && changed)
            ++t.lyingSkips;
    }

    return t;
}

/** The gain every sample got, read off a direct current of exactly one through
    the real applyBlock. Float, so it carries about seven significant figures,
    which is three orders tighter than the step itself and so good enough for
    every bound below; the exact arrival checks read the ramp instead. */
static std::vector<double> gainsFrom (const Trace& t, int channel)
{
    std::vector<double> g;
    g.reserve (t.out[channel].size());

    for (float v : t.out[channel])
        g.push_back ((double) v);

    return g;
}

static std::vector<float> dc (int n, float v) { return std::vector<float> ((std::size_t) n, v); }

static std::vector<float> sine (int n, double freq, double rate, double amp)
{
    std::vector<float> s ((std::size_t) n);

    for (int i = 0; i < n; ++i)
        s[(std::size_t) i] = (float) (amp * std::sin (2.0 * pi * freq * (double) i / rate));

    return s;
}

/** A signal that stresses a multiply rather than one that looks pretty: every
    exponent from the denormals to the top of the float range, both signs, both
    zeros, and the awkward decimals in between. A gain that is exactly plus or
    minus one has to pass all of it untouched. */
static std::vector<float> everyMagnitude (std::mt19937& rng)
{
    std::vector<float> s { 0.0f, -0.0f, 1.0f, -1.0f, 0.1f, -0.1f,
                           std::numeric_limits<float>::min(),
                           -std::numeric_limits<float>::min(),
                           std::numeric_limits<float>::denorm_min(),
                           -std::numeric_limits<float>::denorm_min(),
                           std::numeric_limits<float>::max(),
                           -std::numeric_limits<float>::max() };

    std::uniform_real_distribution<float> mantissa (1.0f, 2.0f);
    std::uniform_int_distribution<int> exponent (-125, 125);
    std::uniform_int_distribution<int> flip (0, 1);

    for (int i = 0; i < 4000; ++i)
        s.push_back (std::ldexp (mantissa (rng), exponent (rng)) * (flip (rng) != 0 ? 1.0f : -1.0f));

    return s;
}

static Stage stageOf (double trimDb, bool invertLeft, bool invertRight)
{
    Stage s;
    s.trimDb = trimDb;
    s.polarity.setInverted (0, invertLeft);
    s.polarity.setInverted (1, invertRight);
    return s;
}

// ---------------------------------------------------------------------------
// 1. Polarity is exactly minus one.
//
// A sign that arrived through a decibel conversion, or through anything else
// with a rounding step in it, is off by an ulp. It sounds identical on one
// strip and it stops cancelling, which is the whole job: the control exists so
// that a microphone and a direct box on one guitar stop thinning each other
// out, and a cancellation that leaves a part in a million behind has not
// fixed the wiring, it has moved the problem 120 dB down.

static void checkPolarityIsExactlyMinusOne()
{
    std::mt19937 rng (0x5731Du);
    const auto signal = everyMagnitude (rng);

    for (int mask = 0; mask < 4; ++mask)
    {
        Stage stage = stageOf (0.0, (mask & 1) != 0, (mask & 2) != 0);

        std::vector<float> in[numChannels];
        for (int c = 0; c < numChannels; ++c)
            in[c] = signal;

        Gesture g;
        g.points.push_back ({ 0, stage });

        const auto t = process (g, in, 64, 48000.0, true);

        int wrong = 0;

        for (int c = 0; c < numChannels; ++c)
            for (std::size_t i = 0; i < signal.size(); ++i)
            {
                const float x        = signal[i];
                const float expected = stage.polarity.inverted (c) ? -x : x;

                if (! sameBits (t.out[c][i], expected))
                    ++wrong;
            }

        check (wrong == 0, "polarity mask " + std::to_string (mask) + " is not a bit exact sign: "
                               + std::to_string (wrong) + " sample(s) differ");
    }

    // And the sign is a sign at every trim, not only at unity: the magnitude
    // of an inverted channel's gain has to be bit identical to the gain of the
    // same trim upright. Folding the two into one number is only safe if the
    // fold is exactly that.
    std::uniform_real_distribution<double> db (-StripInput::trimRangeDb, StripInput::trimRangeDb);
    int notASign = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        const double d = db (rng);

        for (int c = 0; c < numChannels; ++c)
        {
            const double upright  = stageOf (d, false, false).target (c);
            const double inverted = stageOf (d, c == 0, c == 1).target (c);

            if (! (inverted == -upright && std::abs (inverted) == upright))
                ++notASign;
        }
    }

    check (notASign == 0, "an inverted target is not the exact negation of the upright one in "
                              + std::to_string (notASign) + " case(s)");

    std::printf ("  a sign of exactly minus one over %zu magnitudes, denormals to FLT_MAX\n",
                 signal.size());
}

// ---------------------------------------------------------------------------
// 2. Polarity changes no level reading, and changes a sum completely.
//
// Both halves are the same fact about |-x| = |x| and both are worth asserting,
// because the first is what tells somebody the button did nothing and the
// second is what it did.

static void checkPolarityIsInaudibleAlone()
{
    std::mt19937 rng (0x1ACEu);
    const auto signal = everyMagnitude (rng);

    std::vector<float> in[numChannels];
    for (int c = 0; c < numChannels; ++c)
        in[c] = signal;

    Gesture upright, flipped;
    upright.points.push_back ({ 0, stageOf (0.0, false, false) });
    flipped.points.push_back ({ 0, stageOf (0.0, true,  true)  });

    const auto a = process (upright, in, 128, 48000.0, true);
    const auto b = process (flipped, in, 128, 48000.0, true);

    for (int c = 0; c < numChannels; ++c)
    {
        double peakA = 0.0, peakB = 0.0, sumA = 0.0, sumB = 0.0;

        for (std::size_t i = 0; i < signal.size(); ++i)
        {
            const double x = (double) a.out[c][i];
            const double y = (double) b.out[c][i];

            // Denormals squared underflow, so the sum of squares is taken over
            // a scaled copy: what is being compared is two readings of the
            // same quantity, and any scale does that.
            peakA = std::max (peakA, std::abs (x));
            peakB = std::max (peakB, std::abs (y));
            sumA += (x * 1.0e-30) * (x * 1.0e-30);
            sumB += (y * 1.0e-30) * (y * 1.0e-30);
        }

        check (peakA == peakB, "the invert moved the peak on channel " + std::to_string (c)
                                   + ": " + allDigits (peakA) + " against " + allDigits (peakB));
        check (sumA == sumB, "the invert moved the mean square on channel " + std::to_string (c)
                                 + ": " + allDigits (sumA) + " against " + allDigits (sumB));
    }

    // The sum is the thing it does change. Two copies of one signal, one of
    // them inverted, folded together: this is the mono fold the control exists
    // for, and it has to come to exactly nothing.
    std::vector<float> pair[numChannels];
    pair[0] = signal;
    pair[1] = signal;

    Gesture oneSide;
    oneSide.points.push_back ({ 0, stageOf (0.0, false, true) });

    const auto folded = process (oneSide, pair, 64, 48000.0, true);

    double worst = 0.0;
    for (std::size_t i = 0; i < signal.size(); ++i)
        worst = std::max (worst, std::abs ((double) folded.out[0][i] + (double) folded.out[1][i]));

    check (worst == 0.0, "two identical channels, one inverted, left "
                             + allDigits (worst) + " behind instead of nothing");

    // Pointed at something known to be wrong, because a cancellation check
    // that cannot fail says nothing about the cancellation. A sign of
    // -0.999999 is inaudible as a polarity invert and leaves a part in a
    // million of the signal in the fold.
    for (double badSign : { -0.999999, -1.0000001, -0.5 })
    {
        double residual = 0.0, level = 0.0;

        for (float x : signal)
        {
            residual = std::max (residual, std::abs ((double) x + badSign * (double) x));
            level    = std::max (level, std::abs ((double) x));
        }

        check (residual > 0.0, "the fold measurement cannot see a sign of " + allDigits (badSign));

        if (badSign == -0.999999)
            std::printf ("  the fold is exact; a sign of -0.999999 reads %.2f dB of residual\n",
                         20.0 * std::log10 (residual / level));
    }
}

// ---------------------------------------------------------------------------
// 3. Unity is exact, and skipping it is sound.
//
// The exactness is what lets the engine leave a buffer alone, and the
// soundness is the half with the consequence: a stage whose targets are unity
// while its ramps are still travelling back to unity is still doing something,
// and a block skipped there is a jump to full level in the middle of a fade.

static void checkUnityAndSkipping()
{
    check (StripInput::trimGain (0.0) == 1.0, "trimGain is not exactly one at 0 dB: "
                                                  + allDigits (StripInput::trimGain (0.0)));
    check (StripInput::trimGain (-0.0) == 1.0, "trimGain is not exactly one at minus zero dB");
    check (Stage{}.isUnity(), "a strip nobody has touched does not report itself at unity");

    for (int c = 0; c < numChannels; ++c)
        check (Stage{}.target (c) == 1.0, "an untouched strip's target on channel "
                                              + std::to_string (c) + " is not exactly one");

    // Anything at all moved and it is not unity any more, on either channel
    // separately, and for a trim far below anything audible.
    check (! stageOf (0.0, true, false).isUnity(), "a left invert still reports unity");
    check (! stageOf (0.0, false, true).isUnity(), "a right invert still reports unity");
    check (! stageOf (1.0e-9, false, false).isUnity(), "a trim of a billionth of a dB reports unity");

    // canSkip needs both halves. Targets unity and ramps home is the only yes.
    {
        Engine e (48000.0);
        check (StripInput::canSkip (Stage{}, e.ramps), "a strip at rest cannot be skipped");

        e.ramps[1].value = 0.999999999;
        check (! StripInput::canSkip (Stage{}, e.ramps),
               "a stage whose right ramp is a billionth short of unity claims to be skippable");

        e.ramps[1].value = 1.0;
        check (! StripInput::canSkip (stageOf (0.0, true, false), e.ramps),
               "a stage with a target of minus one claims to be skippable");
        check (! StripInput::canSkip (stageOf (0.5, false, false), e.ramps),
               "a stage with a trim on it claims to be skippable");
    }

    // The case the function exists for, walked a sample at a time: a polarity
    // on and straight back off, on each channel in turn. From the moment the
    // control returns to unity the targets are unity again, and the answer has
    // to stay no until the ramp has actually arrived.
    for (int channel = 0; channel < numChannels; ++channel)
    {
        const double rate = 48000.0;
        Engine e (rate);

        const Stage rest    = Stage{};
        const Stage flipped = stageOf (0.0, channel == 0, channel == 1);

        e.latch (rest);

        int  travellingYes = 0, arrivedAt = -1;
        bool everArrived   = false;

        for (int i = 0; i < 4000; ++i)
        {
            // On for a tenth of the travel, which leaves the ramp a long way
            // from both ends, then off again.
            const Stage& stage = (i >= 100 && i < 148) ? flipped : rest;

            float sample = 1.0f;
            const bool claimed = StripInput::canSkip (stage, e.ramps);

            StripInput::applyBlock (&sample, 1, e.ramps[channel], stage.target (channel), e.step);

            const bool home = (e.ramps[channel].value == 1.0 && stage.target (channel) == 1.0);

            if (claimed && ! home)
                ++travellingYes;

            if (i >= 148 && home && ! everArrived)
            {
                everArrived = true;
                arrivedAt   = i;
            }
        }

        check (travellingYes == 0, "canSkip said yes " + std::to_string (travellingYes)
                                       + " time(s) while channel " + std::to_string (channel)
                                       + "'s ramp was still travelling");
        check (everArrived, "channel " + std::to_string (channel)
                                + "'s ramp never came home after the flip was taken off");
        check (arrivedAt > 148, "channel " + std::to_string (channel)
                                    + " claimed to be home on the first sample after the flip,"
                                      " so there was no travel to protect");
    }

    std::printf ("  unity is exact, and a flip taken back off keeps the stage unskippable"
                 " until it has arrived\n");
}

// ---------------------------------------------------------------------------
// 4. The trim law.

static void checkTrimLaw()
{
    // The figures the header publishes, which are what a reader of the panel
    // expects the numbers to mean. Exactness is required only at unity, where
    // it is a guarantee the header makes and the engine depends on; the other
    // three are held to a few ulps, because the last bit of a pow is a
    // property of whichever libm the platform shipped and not of this law.
    struct Point { double db, gain; const char* what; };

    const Point points[] = {
        {  0.0,                1.0,  "unity"        },
        {  6.0205999132796239, 2.0,  "twice"        },
        { -6.0205999132796239, 0.5,  "half"         },
        {  20.0,              10.0,  "ten, the top" },
        { -20.0,               0.1,  "a tenth, the bottom" }
    };

    for (const auto& p : points)
    {
        const double got  = StripInput::trimGain (p.db);
        const double ulps = ulpsApart (got, p.gain);

        if (p.db == 0.0)
            check (got == 1.0, "0 dB is not exactly unity: " + allDigits (got));

        check (ulps <= 4.0, std::string (p.what) + " at " + allDigits (p.db) + " dB came to "
                                + allDigits (got) + ", " + allDigits (ulps) + " ulps from "
                                + allDigits (p.gain));
    }

    std::printf ("  +/-6.0206 dB reads %.17g and %.17g; the ends read %.17g and %.17g\n",
                 StripInput::trimGain (6.0205999132796239),
                 StripInput::trimGain (-6.0205999132796239),
                 StripInput::trimGain (20.0), StripInput::trimGain (-20.0));

    // Read back the other way round, so a wrong divisor or a wrong base
    // disagrees with itself. This is the check that says the number on the
    // panel is the number of decibels it claims to be.
    std::mt19937 rng (0xB1A5u);
    std::uniform_real_distribution<double> inRange (-StripInput::trimRangeDb, StripInput::trimRangeDb);
    double worstDb = 0.0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        const double db  = inRange (rng);
        const double got = StripInput::trimGain (db);

        worstDb = std::max (worstDb, std::abs (20.0 * std::log10 (got) - db));

        check (got >= 0.1 * (1.0 - 1.0e-12) && got <= 10.0 * (1.0 + 1.0e-12),
               "a trim of " + allDigits (db) + " dB left the published range at " + allDigits (got));
    }

    check (worstDb < 1.0e-12, "the trim does not read back as its own decibels: worst "
                                  + allDigits (worstDb) + " dB out");
    std::printf ("  reading the gain back as decibels agrees to %.2e dB over 20000 values\n", worstDb);

    // Monotone, which is what makes the control usable at all: a sorted sweep
    // has to come out sorted, strictly.
    std::vector<double> sweep;
    for (int trial = 0; trial < 20000; ++trial)
        sweep.push_back (inRange (rng));

    std::sort (sweep.begin(), sweep.end());
    int notMonotone = 0;

    for (std::size_t i = 1; i < sweep.size(); ++i)
        if (StripInput::trimGain (sweep[i]) < StripInput::trimGain (sweep[i - 1]))
            ++notMonotone;

    check (notMonotone == 0, "the trim law is not monotone in " + std::to_string (notMonotone)
                                 + " place(s)");

    // Held to its range, because this is also the loading path. A file
    // carrying 400 dB has to come back as a strip somebody can still hear.
    std::uniform_real_distribution<double> wild (StripInput::trimRangeDb, 1.0e6);

    for (int trial = 0; trial < 5000; ++trial)
    {
        const double over = wild (rng);

        check (StripInput::trimGain (over) == StripInput::trimGain (StripInput::trimRangeDb),
               "a trim of " + allDigits (over) + " dB is not held at the top of the range");
        check (StripInput::trimGain (-over) == StripInput::trimGain (-StripInput::trimRangeDb),
               "a trim of " + allDigits (-over) + " dB is not held at the bottom of the range");
    }

    const double inf = std::numeric_limits<double>::infinity();
    check (StripInput::trimGain (inf) == 10.0, "an infinite trim is not held at the top");
    check (StripInput::trimGain (-inf) == StripInput::trimGain (-20.0),
           "a minus infinite trim is not held at the bottom");

    // Not a number comes back as no trim at all rather than as a NaN that
    // silences everything downstream of the insert with nothing to say where
    // it came from.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    check (StripInput::clampTrimDb (nan) == 0.0, "a NaN trim does not clamp to 0 dB");
    check (StripInput::trimGain (nan) == 1.0, "a NaN trim is not exactly unity");
    check (stageOf (nan, false, false).isUnity(), "a NaN trim does not leave the stage at unity");
    check (stageOf (nan, true, false).target (0) == -1.0,
           "a NaN trim on an inverted channel is not exactly minus one");

    // And the two published figures, pinned, because every other check here
    // takes its expectation from them and so cannot see them move.
    check (StripInput::trimRangeDb == 20.0, "the trim range is not the published 20 dB");
    check (StripInput::rampSeconds == 0.005, "the ramp span is not the published five milliseconds");
    check (StripInput::rampSeconds == GainRamp::levelSeconds,
           "the ramp span has drifted from the fader's, so the mixer has two feels");
    check (StripInput::numChannels == 2, "the strip is no longer stereo");
}

// ---------------------------------------------------------------------------
// 5. No discontinuity on the flip, and a dip of the published length.
//
// Bounded by the product rule rather than by a number this test picked: the
// output is a gain times a signal, so the most one sample can differ from the
// last is the gain's own step times the signal plus the signal's own movement
// times the gain. On a direct current that is the step alone. A flip taken as
// a step is twice the sample value instead, which is two thousand times the
// bound at 48 kHz, and the measurement is shown to reject it.

static void checkNoDiscontinuity()
{
    const double rates[] = { 44100.0, 48000.0, 96000.0, 192000.0 };

    for (double rate : rates)
    {
        const double step  = StripInput::stepPerSample (rate);
        const int    total = (int) (rate * 0.1);
        const int    flipAt = 1024;

        struct Signal { const char* what; double freq; };
        const Signal signals[] = { { "a direct current", 0.0 }, { "a 20 Hz sine", 20.0 },
                                   { "a 50 Hz sine", 50.0 } };

        for (const auto& s : signals)
        {
            const double amp = 0.8;
            const auto wave  = s.freq == 0.0 ? dc (total, (float) amp)
                                             : sine (total, s.freq, rate, amp);

            std::vector<float> in[numChannels];
            in[0] = wave;
            in[1] = wave;

            Gesture g;
            g.points.push_back ({ 0,      stageOf (0.0, false, false) });
            g.points.push_back ({ flipAt, stageOf (0.0, true,  false) });

            const auto t = process (g, in, 64, rate, true);

            // The signal's own largest step, measured rather than derived, so
            // the bound does not assume the generator.
            double signalStep = 0.0;
            for (std::size_t i = 1; i < wave.size(); ++i)
                signalStep = std::max (signalStep, std::abs ((double) wave[i] - (double) wave[i - 1]));

            // The two terms of the product rule, plus a few ulps of the
            // signal's own amplitude: the output samples are rounded floats, so
            // a difference between two of them can exceed the true difference
            // by a couple of ulps and nothing is wrong. At 192 kHz, where the
            // step is at its smallest, that correction is three orders below
            // the step and six below a hard flip.
            const double rounding = 4.0 * std::ldexp (amp, -24);
            const double bound    = amp * step + signalStep + rounding;

            double rampedWorst = 0.0, steppedWorst = 0.0;

            for (std::size_t i = 1; i < wave.size(); ++i)
            {
                rampedWorst = std::max (rampedWorst,
                                        std::abs ((double) t.out[0][i] - (double) t.out[0][i - 1]));

                // The same flip with no ramp at all, which is what every
                // reference but Ardour does and what this header exists not to
                // do.
                const double hardNow  = ((int) i >= flipAt ? -1.0 : 1.0) * (double) wave[i];
                const double hardLast = ((int) (i - 1) >= flipAt ? -1.0 : 1.0) * (double) wave[i - 1];
                steppedWorst = std::max (steppedWorst, std::abs (hardNow - hardLast));
            }

            check (rampedWorst <= bound, std::string ("the flip on ") + s.what + " at "
                                             + allDigits (rate) + " Hz stepped by "
                                             + allDigits (rampedWorst) + ", past a bound of "
                                             + allDigits (bound));

            check (steppedWorst > bound, std::string ("the discontinuity measurement cannot see a"
                                                      " hard flip on ") + s.what + " at "
                                             + allDigits (rate) + " Hz");

            if (s.freq == 0.0)
            {
                // How long the dip lasts, which is the artifact the ramp trades
                // the click for. Within a tenth of zero the signal is more than
                // 20 dB down, and the header publishes about a millisecond
                // there: a travel of 0.2 of a unit at the span above.
                int inTheDip = 0;
                for (std::size_t i = 0; i < wave.size(); ++i)
                    if (std::abs ((double) t.out[0][i]) < 0.1 * amp)
                        ++inTheDip;

                const double expected = 0.2 * StripInput::rampSeconds * rate;

                check (std::abs ((double) inTheDip - expected) <= 2.0,
                       "the dip through zero at " + allDigits (rate) + " Hz lasted "
                           + std::to_string (inTheDip) + " samples, not the published "
                           + allDigits (expected));

                std::printf ("  %8.0f Hz: worst step %.3e against a bound of %.3e,"
                             " a hard flip would be %.3e; the dip is %.3f ms\n",
                             rate, rampedWorst, bound, steppedWorst,
                             1000.0 * (double) inTheDip / rate);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 6. The same flip is the same samples at every buffer size.
//
// This is the fault GainRamp.h exists to prevent and the one that makes a
// bounce differ from what was heard. Bit for bit, because anything looser
// would accept a smoothing time that is a function of the buffer size.

static void checkBlockSizeIndependence()
{
    const double rate  = 48000.0;
    const int    total = 16384;

    // The control moves on multiples of the largest buffer, so that every run
    // reads the same atomic at the same moment and the only thing varying is
    // how the samples are handed over.
    Gesture g;
    g.points.push_back ({     0, stageOf ( 0.0, false, false) });
    g.points.push_back ({  2048, stageOf ( 0.0, true,  false) });
    g.points.push_back ({  6144, stageOf ( 4.5, true,  false) });
    g.points.push_back ({ 10240, stageOf (-7.25, false, true) });
    g.points.push_back ({ 14336, stageOf ( 0.0, false, false) });

    std::mt19937 rng (0xC0FFEEu);
    std::uniform_real_distribution<float> n (-0.3f, 0.3f);

    std::vector<float> in[numChannels];
    in[0] = sine (total, 97.0, rate, 0.6);
    in[1] = sine (total, 311.0, rate, 0.45);

    for (int c = 0; c < numChannels; ++c)
        for (auto& v : in[c])
            v += n (rng);

    const int sizes[] = { 32, 64, 512, 2048 };
    const auto reference = process (g, in, sizes[3], rate, true);

    // The comparison only means something if the stage did something, so that
    // is asserted rather than assumed.
    int moved = 0;
    for (int c = 0; c < numChannels; ++c)
        for (int i = 0; i < total; ++i)
            if (! sameBits (reference.out[c][(std::size_t) i], in[c][(std::size_t) i]))
                ++moved;

    check (moved > total, "the buffer size comparison is being run over a stage that did nothing");

    for (int size : sizes)
    {
        const auto t = process (g, in, size, rate, true);
        int differing = 0;

        for (int c = 0; c < numChannels; ++c)
            for (int i = 0; i < total; ++i)
                if (! sameBits (t.out[c][(std::size_t) i], reference.out[c][(std::size_t) i]))
                    ++differing;

        check (differing == 0, "a buffer of " + std::to_string (size) + " gave "
                                   + std::to_string (differing) + " different sample(s) from 2048");
    }

    std::printf ("  the same gesture at 32, 64, 512 and 2048 samples a block is the same"
                 " %d samples, of which %d were moved by the stage\n", total * numChannels, moved);
}

// ---------------------------------------------------------------------------
// 7. The flip takes the same time at every sample rate.
//
// A flip is a travel of two gain units, so the published span gives ten
// milliseconds whatever the rate. A step derived per sample without the rate
// in it, or a span written as a sample count, reads identically at 48 kHz and
// is four times too fast at 192.

static void checkFlipDurationIsATime()
{
    const double rates[] = { 44100.0, 48000.0, 96000.0, 192000.0 };

    for (double rate : rates)
    {
        const int flipAt = 512;
        const int total  = flipAt + (int) (rate * 0.05);

        std::vector<float> in[numChannels];
        in[0] = dc (total, 1.0f);
        in[1] = dc (total, 1.0f);

        Gesture g;
        g.points.push_back ({ 0,      stageOf (0.0, false, false) });
        g.points.push_back ({ flipAt, stageOf (0.0, true,  false) });

        const auto t     = process (g, in, 64, rate, true);
        const auto gains = gainsFrom (t, 0);

        int arrived = -1;
        for (int i = flipAt; i < total; ++i)
            if (gains[(std::size_t) i] == -1.0)
            {
                arrived = i;
                break;
            }

        check (arrived > 0, "the flip never arrived at " + allDigits (rate) + " Hz");

        if (arrived > 0)
        {
            const double seconds = (double) (arrived - flipAt + 1) / rate;
            const double expected = 2.0 * StripInput::rampSeconds;

            check (std::abs (seconds - expected) <= 1.5 / rate,
                   "a full flip took " + allDigits (1000.0 * seconds) + " ms at "
                       + allDigits (rate) + " Hz, not the published "
                       + allDigits (1000.0 * expected));

            std::printf ("  %8.0f Hz: a full flip of two gain units takes %.4f ms"
                         " (%d samples)\n", rate, 1000.0 * seconds, arrived - flipAt + 1);
        }
    }
}

// ---------------------------------------------------------------------------
// 7b. And how long it takes across the trim's own range, which is a different
//     claim from the one above.
//
// The check above measures a flip at the detent and says so: "a travel of two
// gain units". The header published that answer as the whole of it, and it is
// not, because two things multiply.
//
// The polarity is folded into the trim's gain as its sign, so a flip travels
// twice the trim's gain rather than twice unity. And the ramp is a slew
// limiter, so the time it takes is that distance over a fixed step rather than
// a time constant. Across the trim's own range the product is a factor of ten
// in each direction, and nothing in the repository measured it anywhere but
// the detent.
//
// Two things do not scale, and both are asserted here, because they are the
// half of the published claim that survives and the reason the duration is
// recorded rather than corrected: the worst move from one sample to the next,
// which is what decides whether a flip clicks rather than dips, and the time
// the gain spends within a tenth of full scale.
//
// Measured a sample at a time so the duration is read at sample resolution.
// That the samples do not depend on the block size is check 6.

struct FlipMeasurement
{
    int    samples                 = 0;
    double worstJump               = 0.0;
    int    withinATenthOfFullScale = 0;
    int    withinATenthOfItsLevel  = 0;
};

static FlipMeasurement measureFlip (double trimDb, double sampleRate)
{
    const double step   = StripInput::stepPerSample (sampleRate);
    const double target = stageOf (trimDb, true, false).target (0);
    const double level  = StripInput::trimGain (trimDb);

    StripInput::Ramps r;
    r.latch (stageOf (trimDb, false, false));

    FlipMeasurement m;
    double previous = r[0].value;

    // A second is more than any flip in range can need, and it stops a broken
    // step from spinning here rather than failing.
    const int ceiling = (int) sampleRate;

    while (! r[0].settled (target) && m.samples < ceiling)
    {
        float sample = 1.0f;        // a direct current, so the sample is the gain
        StripInput::applyBlock (&sample, 1, r[0], target, step);

        const double gain = (double) sample;

        m.worstJump = std::max (m.worstJump, std::abs (gain - previous));

        if (std::abs (gain) <= 0.1)
            ++m.withinATenthOfFullScale;

        if (std::abs (gain) <= 0.1 * level)
            ++m.withinATenthOfItsLevel;

        previous = gain;
        ++m.samples;
    }

    return m;
}

static void checkFlipDurationAcrossTheTrimRange()
{
    const double rates[] = { 44100.0, 48000.0, 96000.0, 192000.0 };
    const double trims[] = { -20.0, -12.0, -6.0, 0.0, 6.0, 12.0, 20.0 };

    for (double rate : rates)
    {
        const double step = StripInput::stepPerSample (rate);

        for (double db : trims)
        {
            const auto m = measureFlip (db, rate);

            check (m.samples > 0 && m.samples < (int) rate,
                   "a flip at " + allDigits (db) + " dB never arrived at "
                       + allDigits (rate) + " Hz");

            if (m.samples <= 0 || m.samples >= (int) rate)
                continue;

            // The law, stated as the distance over the step rather than as a
            // number: twice the trim's gain, because the sign is folded into
            // it, at the one step the stage has.
            const double seconds  = (double) m.samples / rate;
            const double expected = 2.0 * StripInput::trimGain (db) * StripInput::rampSeconds;

            check (std::abs (seconds - expected) <= 2.0 / rate,
                   "a flip at " + allDigits (db) + " dB took "
                       + allDigits (1000.0 * seconds) + " ms at " + allDigits (rate)
                       + " Hz, not the " + allDigits (1000.0 * expected)
                       + " its travel over its step comes to");

            // No click at any trim. The worst move from one sample to the next
            // is the step times the sample, and the sample here is full scale,
            // so the bound is the step itself at every trim: a flip at +20 dB
            // is ten times as long but moves no faster.
            //
            // Plus the same rounding correction check 5 carries, and it has to
            // be scaled by the gain and not by the signal. The sample is read
            // back as a float of magnitude up to the trim's gain, so at +20 dB
            // an ulp is ten times what it is at the detent, which is five
            // orders below the step there and one order below it here.
            const double level    = StripInput::trimGain (db);
            const double rounding = 4.0 * std::ldexp (level, -24);

            check (m.worstJump <= step * 1.0 + rounding,
                   "a flip at " + allDigits (db) + " dB moved "
                       + allDigits (m.worstJump) + " in one sample at "
                       + allDigits (rate) + " Hz, past a bound of "
                       + allDigits (step + rounding));

            // And the time spent near silence is the trim independent figure:
            // a travel of two tenths of a unit through zero wherever it starts
            // from, which is a fifth of the published span at every trim in
            // range. At the bottom of the range the whole flip is inside it,
            // which is the same number arrived at from the other side.
            const double nearSilence = (double) m.withinATenthOfFullScale / rate;
            const double expectedNear = 0.2 * StripInput::rampSeconds;

            check (std::abs (nearSilence - expectedNear) <= 2.0 / rate,
                   "a flip at " + allDigits (db) + " dB spent "
                       + allDigits (1000.0 * nearSilence)
                       + " ms within a tenth of full scale at " + allDigits (rate)
                       + " Hz, not the " + allDigits (1000.0 * expectedNear)
                       + " two tenths of a unit of travel comes to");
        }
    }

    // The three figures the header now publishes, at one rate, so a reader can
    // find them in the output rather than deriving them.
    std::printf ("  at 48 kHz: a flip takes %.4f ms at -20 dB, %.4f ms at the"
                 " detent, %.4f ms at +20 dB\n",
                 1000.0 * measureFlip (-20.0, 48000.0).samples / 48000.0,
                 1000.0 * measureFlip (  0.0, 48000.0).samples / 48000.0,
                 1000.0 * measureFlip ( 20.0, 48000.0).samples / 48000.0);

    // The ratios, which is what makes this a claim no trim independent stage
    // could satisfy. A sign ramped between plus and minus one on its own, which
    // is what Ardour's PolarityProcessor does, or any one pole, which is what
    // Ardour's Amp does, would pass every check above at the detent and fail
    // these two. They are here so that a later night which decides the dip at
    // the top of the range is too long has to come and change this number
    // rather than quietly making the header's old claim true again.
    const double bottom = (double) measureFlip (-20.0, 48000.0).samples;
    const double detent = (double) measureFlip (  0.0, 48000.0).samples;
    const double top    = (double) measureFlip ( 20.0, 48000.0).samples;

    check (std::abs (top / detent - 10.0) <= 0.1,
           "a flip at +20 dB is " + allDigits (top / detent)
               + " times the detent's, not the ten its gain comes to");

    check (std::abs (detent / bottom - 10.0) <= 0.4,
           "a flip at the detent is " + allDigits (detent / bottom)
               + " times the one at -20 dB, not the ten its gain comes to");

    std::printf ("  the ratios are %.3f and %.3f against a gain ratio of ten\n",
                 top / detent, detent / bottom);
}

// ---------------------------------------------------------------------------
// 8. The ramps are per channel, and they carry their state across blocks.

static void checkPerChannelAndAcrossBlocks()
{
    const double rate = 48000.0;

    // A flip on one channel leaves the other alone, bit for bit. A polarity
    // held as one boolean per strip, or applied from a mask rather than from a
    // bit, flips both and changes nothing about how the two sit against each
    // other, which is the case the control exists for.
    {
        std::mt19937 rng (0x9E3Du);
        const auto wave = everyMagnitude (rng);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            std::vector<float> in[numChannels];
            in[0] = wave;
            in[1] = wave;

            Gesture g;
            g.points.push_back ({ 0,   stageOf (0.0, false, false) });
            g.points.push_back ({ 128, stageOf (0.0, channel == 0, channel == 1) });

            for (int size : { 1, 7, 64, 512 })
            {
                const auto t     = process (g, in, size, rate, true);
                const int  other = 1 - channel;
                int touched = 0;

                for (std::size_t i = 0; i < wave.size(); ++i)
                    if (! sameBits (t.out[other][i], wave[i]))
                        ++touched;

                check (touched == 0, "flipping channel " + std::to_string (channel)
                                         + " moved " + std::to_string (touched)
                                         + " sample(s) of channel " + std::to_string (other)
                                         + " at a buffer of " + std::to_string (size));

                // And the channel that was flipped really did arrive, so the
                // check above is not passing on a stage that did nothing.
                check (! sameBits (t.out[channel][wave.size() - 1], wave[wave.size() - 1])
                           || wave[wave.size() - 1] == 0.0f,
                       "channel " + std::to_string (channel) + " was not inverted at all");
            }
        }
    }

    // State across blocks, asserted as a duration that does not depend on
    // where in the block the control moved. A ramp restarted at the top of
    // every block never arrives; one advanced once a block arrives sixty-four
    // times late.
    {
        const int blockSize = 64;
        const int expected  = (int) (2.0 * StripInput::rampSeconds * rate);
        std::vector<int> durations;

        for (int offset = 0; offset < blockSize; ++offset)
        {
            const int flipAt = 640 + offset;
            const int total  = flipAt + 4096;

            std::vector<float> in[numChannels];
            in[0] = dc (total, 1.0f);
            in[1] = dc (total, 1.0f);

            Gesture g;
            g.points.push_back ({ 0,      stageOf (0.0, false, false) });
            g.points.push_back ({ flipAt, stageOf (0.0, true,  false) });

            const auto t     = process (g, in, blockSize, rate, true);
            const auto gains = gainsFrom (t, 0);

            // The control is read at the top of a block, so a change asked for
            // part way through one is first seen by the next block to start.
            // Measured from there, which is where the engine sees it, so that
            // what is being compared across offsets is the travel itself and
            // not how long the control sat waiting to be read.
            const int blockStart = ((flipAt + blockSize - 1) / blockSize) * blockSize;
            int arrived = -1;

            for (int i = blockStart; i < total; ++i)
                if (gains[(std::size_t) i] == -1.0)
                {
                    arrived = i;
                    break;
                }

            check (arrived > 0, "a flip requested " + std::to_string (offset)
                                    + " samples into a block never arrived");

            if (arrived > 0)
                durations.push_back (arrived - blockStart + 1);
        }

        if (durations.empty())
        {
            // Guarded rather than left to the sanitizer, which is the
            // difference between a test that says what is wrong and a test
            // that aborts: an abort loses the buffered output as well, so the
            // messages above never reach the log.
            fail ("no flip arrived at any offset, so its length could not be measured");
        }
        else
        {
            const auto range = std::minmax_element (durations.begin(), durations.end());

            check (*range.first == *range.second,
                   "the flip's length depends on where in the block it was asked for: "
                       + std::to_string (*range.first) + " to " + std::to_string (*range.second)
                       + " samples");
            check (*range.first == expected, "a flip spanning a block boundary took "
                                                 + std::to_string (*range.first)
                                                 + " samples rather than "
                                                 + std::to_string (expected));

            std::printf ("  a flip asked for at every one of %d offsets into a block takes"
                         " %d samples\n", blockSize, *range.first);
        }
    }
}

// ---------------------------------------------------------------------------
// 9. The latch is instant, which is what an offline render needs.

static void checkLatch()
{
    std::mt19937 rng (0x7A1Cu);
    const auto wave = everyMagnitude (rng);

    // Below unity on purpose, because the signal below carries FLT_MAX and a
    // trim above unity would convert a double out of the float range, which is
    // undefined rather than merely loud. And a trim whose gain no float can
    // hold, on purpose too: the comparison below is against the product taken
    // in double, so it pins where the multiply happens. Rounding the gain to a
    // float first and multiplying in float is self consistent, survives every
    // other check in this file, and is a different number in the last bit of
    // every sample on any trim that is not a power of two.
    const Stage stage = stageOf (-4.5, true, false);

    std::vector<float> in[numChannels];
    in[0] = wave;
    in[1] = wave;

    Gesture g;
    g.points.push_back ({ 0, stage });

    const auto latched = process (g, in, 64, 48000.0, true);

    for (int c = 0; c < numChannels; ++c)
    {
        const double target = stage.target (c);
        int wrong = 0;

        for (std::size_t i = 0; i < wave.size(); ++i)
            if (! sameBits (latched.out[c][i], (float) ((double) wave[i] * target)))
                ++wrong;

        check (wrong == 0, "the first block after a latch was not at full target on channel "
                               + std::to_string (c) + ": " + std::to_string (wrong)
                               + " sample(s) out");

        // Specifically the first sample, which is the one a bounce starts with.
        check (sameBits (latched.out[c][0], (float) ((double) wave[0] * target)),
               "the first sample after a latch is not at full target on channel "
                   + std::to_string (c));

        // And without the latch it is not, so the check above can fail. A ramp
        // starting from a strip at rest is a fade on the front of the file.
        // Read off a direct current rather than off the signal above, whose
        // first samples are the two zeros, which no gain can tell apart.
        std::vector<float> flatIn[numChannels];
        flatIn[0] = dc (64, 0.5f);
        flatIn[1] = dc (64, 0.5f);

        const auto noLatch = process (g, flatIn, 64, 48000.0, false);

        check (! sameBits (noLatch.out[c][0], (float) (0.5 * target)),
               "a stage that was not latched arrived instantly anyway on channel "
                   + std::to_string (c) + ", so the latch check proves nothing");
    }

    // No fade on the front of it at all: the gain is one constant across the
    // whole first block rather than a ramp that arrived early.
    {
        std::vector<float> flat[numChannels];
        flat[0] = dc (256, 1.0f);
        flat[1] = dc (256, 1.0f);

        const auto t     = process (g, flat, 256, 48000.0, true);
        const auto gains = gainsFrom (t, 0);
        const auto range = std::minmax_element (gains.begin(), gains.end());

        check (*range.first == *range.second, "the first block after a latch has a fade on it: "
                                                  + allDigits (*range.first) + " to "
                                                  + allDigits (*range.second));
    }

    // A latch at rest is still skippable, and a latch onto a real stage is not.
    {
        Engine e (48000.0);
        e.latch (Stage{});
        check (StripInput::canSkip (Stage{}, e.ramps), "a latch at rest left the stage unskippable");

        Engine f (48000.0);
        f.latch (stage);
        check (! StripInput::canSkip (stage, f.ramps), "a latched trim claims to be skippable");
    }

    std::printf ("  a latched stage is at full target on its first sample, and has no fade"
                 " across its first block\n");
}

// ---------------------------------------------------------------------------
// 10. The stored form, which is what an .ahp carries.
//
// "10" and "01" are checked apart from each other because confusing them is
// silent: the project loads, the strip plays, and an inversion has moved from
// one microphone to the other.

static void checkStoredForm()
{
    const char* expected[] = { "00", "10", "01", "11" };

    for (unsigned mask = 0; mask < 4u; ++mask)
    {
        Polarity p;
        p.setInverted (0, (mask & 1u) != 0u);
        p.setInverted (1, (mask & 2u) != 0u);

        check (p.toStored() == expected[mask], "a polarity of " + std::to_string (mask)
                                                   + " stores as \"" + p.toStored()
                                                   + "\" rather than \"" + expected[mask] + "\"");

        const auto back = Polarity::fromStored (p.toStored());

        for (int c = 0; c < numChannels; ++c)
            check (back.inverted (c) == p.inverted (c),
                   "channel " + std::to_string (c) + " of \"" + p.toStored()
                       + "\" did not come back as it went in");

        check (back.bits == p.bits, "\"" + p.toStored() + "\" did not round trip");
        check (p.none() == (mask == 0u), "a polarity of " + std::to_string (mask)
                                             + " disagrees with none()");
    }

    // The two that must not be confused, written out as the claim rather than
    // left to follow from the loop above.
    {
        const auto left  = Polarity::fromStored ("10");
        const auto right = Polarity::fromStored ("01");

        check (left.inverted (0) && ! left.inverted (1), "\"10\" is not the left channel alone");
        check (right.inverted (1) && ! right.inverted (0), "\"01\" is not the right channel alone");
        check (left.sign (0) == -1.0 && left.sign (1) == 1.0, "\"10\" does not sign the left alone");
        check (right.sign (1) == -1.0 && right.sign (0) == 1.0, "\"01\" does not sign the right alone");
    }

    // Anything unreadable is no inversion rather than a guess. Losing one is a
    // strip that sounds the way it did before somebody fixed it; guessing one
    // is a strip inverted that was not, and nothing about that looks broken.
    // Nothing in here has a '1' at a channel's own index, which is the whole
    // of what the contract reads. A character per channel is deliberately not
    // a format with syntax in it: "-1" is a right channel inversion rather
    // than a malformed anything, and a four channel string from a later
    // version is read for the two channels this strip has.
    for (const char* text : { "", "0", "00", "2", "x", "ab", " ", "\t", "?0", "0?", "0000", "0010" })
        check (Polarity::fromStored (text).none(), std::string ("\"") + text
                                                       + "\" was read as an inversion");

    // A string shorter than the strip leaves its remaining channels alone
    // rather than reading off the end, which is what the sanitizers and the
    // checked subscript in run.sh are here to see.
    {
        const auto one = Polarity::fromStored ("1");
        check (one.inverted (0) && ! one.inverted (1),
               "a one character \"1\" did not invert the left channel alone");

        const auto longer = Polarity::fromStored ("111");
        check (longer.bits == 3u, "a longer string than the strip did not stop at the strip");
    }

    // Fuzzed over every byte, because the contract is a character per channel
    // and the only safe reading of a character that is not '1' is '0'.
    std::mt19937 rng (0x5705u);
    std::uniform_int_distribution<int> length (0, 5);
    std::uniform_int_distribution<int> byte (1, 255);
    int wrong = 0, outOfMask = 0;

    for (int trial = 0; trial < 50000; ++trial)
    {
        std::string text;
        const int n = length (rng);

        for (int i = 0; i < n; ++i)
            text += (char) (trial % 7 == 0 ? (byte (rng) % 2 == 0 ? '1' : '0') : byte (rng));

        const auto p = Polarity::fromStored (text);

        for (int c = 0; c < numChannels; ++c)
        {
            const bool should = c < (int) text.size() && text[(std::size_t) c] == '1';

            if (p.inverted (c) != should)
                ++wrong;
        }

        if ((p.bits & ~3u) != 0u)
            ++outOfMask;
    }

    check (wrong == 0, std::to_string (wrong) + " fuzzed string(s) put an inversion on the wrong"
                                                " channel or invented one");
    check (outOfMask == 0, std::to_string (outOfMask) + " fuzzed string(s) set a bit outside the"
                                                        " strip");

    // The bounds guards, which the sanitizers see for themselves: a shift by a
    // negative amount or past the width of the type is undefined, and run.sh
    // halts on it.
    {
        Polarity p;
        p.setInverted (0, true);
        const auto bits = p.bits;

        for (int channel : { -1, -1000, numChannels, numChannels + 1, 1000 })
        {
            check (! p.inverted (channel), "channel " + std::to_string (channel)
                                               + " is outside the strip and reads as inverted");
            check (p.sign (channel) == 1.0, "channel " + std::to_string (channel)
                                                + " is outside the strip and is signed");
            p.setInverted (channel, true);
        }

        check (p.bits == bits, "setting a channel outside the strip changed the strip");
    }

    std::printf ("  the stored form round trips per channel, and 50000 fuzzed strings read as"
                 " their own characters\n");
}

// ---------------------------------------------------------------------------
// 11. The stage delays nothing.
//
// This is what makes it safe to add without touching the compensation graph,
// and it is a property of the signal path rather than of the comment that
// claims it: the smoothing is a filter on the gain, not on the audio, so an
// impulse has to come out where it went in and one input sample can only ever
// move one output sample. A group delay of half a sample here would put every
// strip in the mixer out by that much with nothing to say so.

static void checkNothingIsDelayed()
{
    std::mt19937 rng (0x11A7u);
    std::uniform_int_distribution<int> where (0, 511);
    std::uniform_real_distribution<double> db (-20.0, 20.0);
    std::uniform_int_distribution<int> mask (0, 3);

    for (int trial = 0; trial < 200; ++trial)
    {
        const int at = where (rng);
        const Stage stage = stageOf (db (rng), (mask (rng) & 1) != 0, (mask (rng) & 2) != 0);

        std::vector<float> in[numChannels];
        in[0] = dc (512, 0.0f);
        in[1] = dc (512, 0.0f);
        in[0][(std::size_t) at] = 1.0f;
        in[1][(std::size_t) at] = 1.0f;

        Gesture g;
        g.points.push_back ({ 0, stage });

        const auto t = process (g, in, 64, 48000.0, true);

        for (int c = 0; c < numChannels; ++c)
        {
            int taps = 0, firstTap = -1;

            for (int i = 0; i < 512; ++i)
                if (t.out[c][(std::size_t) i] != 0.0f)
                {
                    ++taps;
                    if (firstTap < 0)
                        firstTap = i;
                }

            check (taps == 1 && firstTap == at,
                   "an impulse at " + std::to_string (at) + " came out as "
                       + std::to_string (taps) + " tap(s) starting at "
                       + std::to_string (firstTap) + " on channel " + std::to_string (c));
        }
    }

    // And with the ramp moving, which is where a delay would hide: perturbing
    // one input sample has to move exactly one output sample, whatever the gain
    // is doing at the time.
    {
        const int total = 2048;
        std::vector<float> in[numChannels];
        in[0] = sine (total, 220.0, 48000.0, 0.5);
        in[1] = sine (total, 220.0, 48000.0, 0.5);

        Gesture g;
        g.points.push_back ({ 0,   stageOf (0.0,  false, false) });
        g.points.push_back ({ 256, stageOf (3.0,  true,  false) });
        g.points.push_back ({ 768, stageOf (-5.0, false, true)  });

        const auto plain = process (g, in, 64, 48000.0, true);

        for (int trial = 0; trial < 64; ++trial)
        {
            const int at = 200 + (int) (rng() % 1600u);

            std::vector<float> bumped[numChannels];
            bumped[0] = in[0];
            bumped[1] = in[1];
            bumped[0][(std::size_t) at] += 0.25f;

            const auto t = process (g, bumped, 64, 48000.0, true);
            int moved = 0, movedAt = -1;

            for (int i = 0; i < total; ++i)
                if (! sameBits (t.out[0][(std::size_t) i], plain.out[0][(std::size_t) i]))
                {
                    ++moved;
                    if (movedAt < 0)
                        movedAt = i;
                }

            check (moved == 1 && movedAt == at,
                   "moving input sample " + std::to_string (at) + " moved "
                       + std::to_string (moved) + " output sample(s) starting at "
                       + std::to_string (movedAt));

            int otherMoved = 0;
            for (int i = 0; i < total; ++i)
                if (! sameBits (t.out[1][(std::size_t) i], plain.out[1][(std::size_t) i]))
                    ++otherMoved;

            check (otherMoved == 0, "moving one sample of one channel moved "
                                        + std::to_string (otherMoved)
                                        + " sample(s) of the other");
        }
    }

    std::printf ("  an impulse comes out where it went in, and one input sample moves one"
                 " output sample\n");
}

// ---------------------------------------------------------------------------
// 12. Thousands of generated gestures, because hand picked cases have
//     repeatedly been the weaker half of a test in this project. The awkward
//     settings here are the ones nobody would write down: a flip asked for
//     three samples after the last one, a trim arriving from a corrupt file,
//     a buffer of one.

static void checkRandomGestures()
{
    std::mt19937 rng (0x15B0u);
    std::uniform_real_distribution<double> db (-25.0, 25.0);     // past the range on purpose
    std::uniform_int_distribution<int> blockDist (1, 1024);
    std::uniform_int_distribution<int> changeDist (1, 4);
    std::uniform_int_distribution<int> maskDist (0, 3);
    std::uniform_int_distribution<int> rateDist (0, 5);
    const double rates[] = { 8000.0, 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 };

    int gestures = 0, claimed = 0;

    for (int trial = 0; trial < 1200; ++trial)
    {
        const double rate      = rates[rateDist (rng)];
        const int    blockSize = blockDist (rng);
        const double step      = StripInput::stepPerSample (rate);
        const int    changes   = changeDist (rng);

        // Long enough for the last move to finish whatever came up: the widest
        // possible travel is the top of the range to its inverse, which is
        // twenty gain units.
        const int settleSamples = (int) (20.0 / step) + 2;
        const int spacing       = std::max (1, blockSize / 2) * 3;
        const int total         = spacing * (changes + 1) + settleSamples + blockSize;

        // A third of the moves go back to a strip nobody has touched, because
        // that is the only state canSkip can say yes to and a sweep that never
        // reaches it never asks the question. The moves either side of it are
        // what put the ramps part way home, which is the state a stage must
        // not be skipped in.
        Gesture g;
        for (int c = 0; c <= changes; ++c)
        {
            const int m = maskDist (rng);
            const bool toRest = (rng() % 3u) == 0u;

            g.points.push_back ({ spacing * c,
                                  toRest ? Stage{}
                                         : stageOf (db (rng), (m & 1) != 0, (m & 2) != 0) });
        }

        std::vector<float> in[numChannels];
        in[0] = dc (total, 1.0f);
        in[1] = dc (total, 1.0f);

        const auto t = process (g, in, blockSize, rate, true);
        ++gestures;
        claimed += t.claimedSkips;

        const std::string where = " at " + allDigits (rate) + " Hz and a buffer of "
                                      + std::to_string (blockSize);

        check (t.lyingSkips == 0, std::to_string (t.lyingSkips) + " block(s) were reported"
                                      " skippable and were not no ops" + where);

        for (int c = 0; c < numChannels; ++c)
        {
            const auto gains = gainsFrom (t, c);
            bool outOfRange = false, tooFast = false, outOfLaw = false;

            // The target in force in each block, worked out once: evaluating
            // the law once a sample is a few million powers for nothing.
            std::vector<double> blockTarget;
            for (int at = 0; at < total; at += blockSize)
                blockTarget.push_back (g.stageAt (at).target (c));

            for (std::size_t i = 0; i < gains.size(); ++i)
            {
                // Never past the target it is heading for and never away from
                // it, which together are monotone arrival with no overshoot.
                const double target   = blockTarget[i / (std::size_t) blockSize];
                const double previous = i > 0 ? gains[i - 1] : 1.0;
                const double lo         = std::min (previous, target);
                const double hi         = std::max (previous, target);
                const double slack      = 1.0e-6 * std::max (1.0, std::abs (target));

                if (gains[i] < lo - slack || gains[i] > hi + slack)
                    outOfRange = true;

                if (i > 0 && std::abs (gains[i] - previous) > step + slack)
                    tooFast = true;

                // And never outside what the law can ask for, whatever the file
                // carried: the clamp is the only thing between a corrupt trim
                // and a gain of ten to the twentieth.
                if (! (std::abs (gains[i]) <= 10.0 * (1.0 + 1.0e-6)))
                    outOfLaw = true;
            }

            if (outOfRange) fail ("a generated gesture overshot or reversed on channel "
                                      + std::to_string (c) + where);
            if (tooFast)    fail ("a generated gesture moved faster than the slew rate on channel "
                                      + std::to_string (c) + where);
            if (outOfLaw)   fail ("a generated gesture left the published gain range on channel "
                                      + std::to_string (c) + where);

            // Arrived, exactly, by the end. Read off the ramp rather than off
            // the audio, because this one is an exactness claim.
            if (t.gainAtBlockEnd[c].back() != blockTarget.back())
                fail ("a generated gesture had not arrived on channel " + std::to_string (c)
                          + where + ": " + allDigits (t.gainAtBlockEnd[c].back()) + " against "
                          + allDigits (blockTarget.back()));
        }
    }

    // The soundness check above is only evidence if the question was asked, so
    // the number of times it was asked is a check of its own.
    check (claimed > 1000, "the generated gestures only reached a skippable state "
                               + std::to_string (claimed) + " time(s), so canSkip was barely asked");

    std::printf ("  %d generated gestures held every invariant, with %d block(s) correctly"
                 " reported skippable\n", gestures, claimed);
}

// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// THE RAMPS THE ENGINE ACTUALLY HOLDS.
//
// Everything above drives a pair of loose ramps and the pointer form of
// canSkip, which is the arithmetic. The engine holds a StripInput::Ramps and
// calls three things on it that nothing above reaches: its constructor, its
// latch, and the overload of canSkip that takes it. An audit found all three
// unreached and proved it with four breakages that survived this whole file:
// canSkip (Stage, const Ramps&) returning true, which silences the entire
// feature on every block while the knob still moves and the project still
// saves; Ramps::latch looping channel 0 only, which puts a 45 ms pan on the
// front of every bounce; latch using channel 0's target for both channels; and
// the unity seeding being dropped.
//
// The harness above is also a line for line copy of Ramps::latch, which is the
// thing CLAUDE.md names: a probe that demonstrates a fault against its own
// reimplementation of the code demonstrates nothing. So this runs the real one
// and compares the two.
static void checkTheRampsTheEngineHolds()
{
    // Seeded at unity, which is the whole reason the struct exists rather than
    // two loose ramps in the engine.
    {
        StripInput::Ramps ramps;

        for (int c = 0; c < numChannels; ++c)
            check (ramps[c].value == 1.0,
                   "a fresh Ramps starts channel " + std::to_string (c) + " at "
                       + allDigits (ramps[c].value) + " rather than at exactly unity, "
                         "so every strip would open fading up");

        check (StripInput::canSkip (Stage{}, ramps),
               "a fresh Ramps with a stage at rest is not skippable");
    }

    // The latch is per channel AND per that channel's own target. Asked with a
    // trim no float can hold and one channel inverted, so a latch that reads
    // channel 0's target for both, or only visits channel 0, cannot agree by
    // luck.
    {
        const auto stage = stageOf (-4.5, true, false);

        StripInput::Ramps ramps;
        ramps.latch (stage);

        for (int c = 0; c < numChannels; ++c)
            check (ramps[c].value == stage.target (c),
                   "latch left channel " + std::to_string (c) + " at "
                       + allDigits (ramps[c].value) + " rather than on its own target "
                       + allDigits (stage.target (c)));

        // And the two channels really are different here, so the check above
        // is doing work rather than comparing a number with itself.
        check (stage.target (0) != stage.target (1),
               "the latch case no longer has two different targets, so it proves nothing");

        check (! StripInput::canSkip (stage, ramps),
               "a latched stage that is not at unity claims to be skippable");
    }

    // The overload the engine calls must answer exactly what the arithmetic
    // does, over every state this file knows how to build. A canSkip that
    // always says yes dies here, and that is the breakage that would have
    // shipped a feature which does nothing at all.
    {
        int yes = 0, no = 0;

        for (int mask = 0; mask < 4; ++mask)
            for (const double db : { -20.0, -4.5, 0.0, 0.1, 20.0 })
                for (const bool latched : { false, true })
                {
                    const auto stage = stageOf (db, (mask & 1) != 0, (mask & 2) != 0);

                    StripInput::Ramps ramps;
                    if (latched)
                        ramps.latch (stage);

                    const bool viaRamps   = StripInput::canSkip (stage, ramps);
                    const bool viaPointer = StripInput::canSkip (stage, ramps.per);

                    check (viaRamps == viaPointer,
                           "the two forms of canSkip disagree at " + allDigits (db)
                               + " dB, mask " + std::to_string (mask));

                    // The only yes there is: nothing inverted, no trim, and the
                    // ramps still at home.
                    const bool shouldSkip = mask == 0 && db == 0.0;

                    check (viaRamps == shouldSkip,
                           "canSkip said " + std::to_string (viaRamps) + " at "
                               + allDigits (db) + " dB, mask " + std::to_string (mask));

                    (viaRamps ? yes : no) += 1;
                }

        check (yes > 0 && no > 0,
               "the canSkip sweep never saw both answers, so it is not asking anything");
    }

    // And the real pair, driven the way the engine drives it, produces the same
    // samples as the harness above. One gesture, a flip part way through a
    // block, run twice.
    {
        const double rate = 48000.0;
        const double step = StripInput::stepPerSample (rate);
        const auto   rest = stageOf (0.0, false, false);
        const auto   flip = stageOf (-4.5, true, false);

        constexpr int n = 1024;
        constexpr int at = 300;

        std::vector<float> fromRamps (n, 0.0f), fromHarness (n, 0.0f);

        for (int c = 0; c < numChannels; ++c)
        {
            StripInput::Ramps ramps;
            Engine            harness (rate);

            for (int i = 0; i < n; ++i)
            {
                // A signal that is not symmetric about zero, so a dropped sign
                // shows up in the samples rather than only in the gains.
                const float x = 0.5f + 0.25f * (float) std::sin (2.0 * pi * 110.0 * (double) i / rate);
                const auto& stage = i < at ? rest : flip;

                fromRamps[(size_t) i]   = x;
                fromHarness[(size_t) i] = x;

                StripInput::applyBlock (&fromRamps[(size_t) i],   1, ramps[c],
                                        stage.target (c), step);
                StripInput::applyBlock (&fromHarness[(size_t) i], 1, harness.ramps[c],
                                        stage.target (c), step);
            }

            for (int i = 0; i < n; ++i)
                if (! sameBits (fromRamps[(size_t) i], fromHarness[(size_t) i]))
                {
                    fail ("channel " + std::to_string (c) + " sample " + std::to_string (i)
                          + ": the engine's Ramps gave " + allDigits (fromRamps[(size_t) i])
                          + " where the harness gave " + allDigits (fromHarness[(size_t) i]));
                    break;
                }
        }
    }
}

int main()
{
    std::printf ("StripInput\n");

    std::printf (" polarity is exactly minus one\n");
    checkPolarityIsExactlyMinusOne();

    std::printf (" and inaudible on its own channel, and total in a sum\n");
    checkPolarityIsInaudibleAlone();

    std::printf (" unity, and what may be skipped\n");
    checkUnityAndSkipping();

    std::printf (" the trim law\n");
    checkTrimLaw();

    std::printf (" no discontinuity on the flip\n");
    checkNoDiscontinuity();

    std::printf (" the same samples at every buffer size\n");
    checkBlockSizeIndependence();

    std::printf (" the same time at every sample rate\n");
    checkFlipDurationIsATime();

    std::printf (" and how long across the trim's own range\n");
    checkFlipDurationAcrossTheTrimRange();

    std::printf (" per channel, and across blocks\n");
    checkPerChannelAndAcrossBlocks();

    std::printf (" the latch\n");
    checkLatch();

    std::printf (" the ramps the engine holds\n");
    checkTheRampsTheEngineHolds();

    std::printf (" the stored form\n");
    checkStoredForm();

    std::printf (" nothing is delayed\n");
    checkNothingIsDelayed();

    std::printf (" generated gestures\n");
    checkRandomGestures();

    if (failures > 0)
    {
        std::printf ("\n%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("\nAll checks passed.\n");
    return 0;
}
