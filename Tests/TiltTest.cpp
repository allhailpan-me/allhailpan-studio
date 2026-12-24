// Checks Fx/Tilt.h.
//
// There is one claim here and it is a quantitative one: the response falls at
// the number of decibels per octave it was asked for, across the band, at any
// sample rate. So the check is a measurement and a line fit rather than a
// comparison against a formula: feed it sines, measure what comes out, fit a
// straight line through the result in log frequency, and look at both the
// slope of that line and how far the response wanders from it.
//
// That matters more than usual because pink noise has an established
// definition, minus three decibels an octave, and three different wrong
// things all look right from the code: a single pole falls at six, a shelf
// flattens out, and a crossfade between white and a filtered copy has no
// particular slope at all. None of those would announce itself. A measured
// slope does.
//
// And at every sample rate, because the whole reason this is designed rather
// than copied is that the coefficient sets in circulation are specified at
// 44.1 kHz.

#include "Fx/Tilt.h"
#include "RealFFT.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace
{

int failures = 0;

void fail (const std::string& what)
{
    std::printf ("  FAIL  %s\n", what.c_str());
    ++failures;
}

std::string show (double v)
{
    char buffer[40];
    std::snprintf (buffer, sizeof (buffer), "%.3f", v);
    return buffer;
}

constexpr double pi = 3.14159265358979323846;

/** The gain the filter really has at a frequency, by running a sine through
    it and measuring the mean square of the steady state.

    A mean square rather than a peak, because at the top of the band there
    are only a few samples to a cycle and a fractional delay moves every
    sampled point off the top of the wave: the wavefolder's probe learned
    that the hard way and read 0.69 dB low with nothing wrong.
*/
double gainAt (double rate, double slope, double hz,
               const Fx::Tilt* existing = nullptr)
{
    // Normally a fresh filter. `existing` measures one that is already set up,
    // by copy so that its state is not disturbed, which is how the check on a
    // sample rate change asks a filter what it is doing without preparing it
    // again and so re-applying the very thing it is testing for.
    Fx::Tilt tilt;

    if (existing != nullptr)
    {
        tilt = *existing;
        tilt.reset();
    }
    else
    {
        tilt.prepare (rate);
        tilt.setSlope (slope);
    }

    const int settle = (int) (rate * 0.3);
    const int measure = (int) (rate * 0.3);

    double sum = 0.0;

    for (int i = 0; i < settle + measure; ++i)
    {
        const double in = std::sin (2.0 * pi * hz * (double) i / rate);
        const double out = tilt.process (in);

        if (i >= settle)
            sum += out * out;
    }

    // Against the input's own mean square, which for a unit sine is a half.
    return std::sqrt (sum / (double) measure / 0.5);
}

//==============================================================================
/** The slope is the slope, measured and fitted, at every sample rate. */
void theSlopeIsTheSlope()
{
    std::printf ("the slope, measured\n");

    // What each setting is allowed, from Tests/TiltProbe.cpp's measurement of
    // all five rates rather than one blanket figure for every setting at one
    // rate. The 2026-12-24 hardening night put this table here: before it, the
    // slope was held to 0.25 dB an octave everywhere and the ripple to 0.2
    // falling and 0.35 rising, which is three numbers doing the work of
    // sixteen. Falling is held ten times tighter than it was, because falling
    // is what the filter is specified for and it really does track to a few
    // hundredths. Rising is held to what it actually achieves, which gets
    // worse the harder it is pushed and is quoted that way in the header
    // instead of being averaged into one figure that holds at +3 and nowhere
    // else.
    //
    // Each bound is the worst of the five rates with about fifteen per cent
    // over it, so a real regression fails and a libm that rounds differently
    // does not. The old +3 ripple bound had 0.003 dB of margin on it.
    struct Allowed { double asked, gradient, ripple; };

    const Allowed allowed[]
    {
        { 0.0,  0.02, 0.03 },   // measures +0.001, ripple 0.013
        { -1.5, 0.05, 0.19 },   // measures -1.479 to -1.486, ripple to 0.163
        { -3.0, 0.05, 0.21 },   // measures -2.972 to -2.983, ripple to 0.181
        { -4.5, 0.05, 0.12 },   // measures -4.472 to -4.487, ripple to 0.095
        { -6.0, 0.05, 0.18 },   // measures -5.978 to -5.994, ripple to 0.147
        { 1.5,  0.05, 0.16 },   // measures +1.471 to +1.481, ripple to 0.130
        { 3.0,  0.10, 0.40 },   // measures +2.925 to +2.948, ripple to 0.347
        { 4.5,  0.18, 0.80 },   // measures +4.358 to +4.400, ripple to 0.711
        { 6.0,  0.28, 1.40 },   // measures +5.768 to +5.831, ripple to 1.246
    };

    // Every rate the studio opens a device at. 88.2 was missing, which is the
    // one gap that matters in a list like this: the whole argument for
    // designing the filter rather than copying a coefficient set is that the
    // sets in circulation are specified at one rate.
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        std::printf ("  at %.0f Hz\n", rate);

        for (const Allowed& bound : allowed)
        {
            const double wanted = bound.asked;

            // Across the range anybody listens in, kept clear of the ends of
            // the designed span where the response is legitimately turning
            // over into flat.
            std::vector<double> octaves, decibels;

            for (double hz = 40.0; hz < rate * 0.25; hz *= 1.3)
            {
                const double gain = gainAt (rate, wanted, hz);

                if (! (gain > 0.0))
                {
                    fail ("the filter produced no output at " + show (hz) + " Hz");
                    return;
                }

                octaves.push_back (std::log2 (hz));
                decibels.push_back (20.0 * std::log10 (gain));
            }

            // Least squares, which is the whole of the measurement: the
            // gradient is the slope being claimed and the scatter about the
            // line is the ripple the staircase leaves.
            const double n = (double) octaves.size();

            double sumX = 0.0, sumY = 0.0, sumXY = 0.0, sumXX = 0.0;

            for (std::size_t i = 0; i < octaves.size(); ++i)
            {
                sumX += octaves[i];
                sumY += decibels[i];
                sumXY += octaves[i] * decibels[i];
                sumXX += octaves[i] * octaves[i];
            }

            const double gradient = (n * sumXY - sumX * sumY) / (n * sumXX - sumX * sumX);
            const double intercept = (sumY - gradient * sumX) / n;

            double worstRipple = 0.0;

            for (std::size_t i = 0; i < octaves.size(); ++i)
                worstRipple = std::max (worstRipple,
                                        std::fabs (decibels[i]
                                                     - (gradient * octaves[i] + intercept)));

            std::printf ("    asked %+5.1f dB an octave, measures %+6.3f,"
                         " ripple %s dB\n",
                         wanted, gradient, show (worstRipple).c_str());

            if (std::fabs (gradient - wanted) > bound.gradient)
                fail ("asked for " + show (wanted) + " dB an octave at "
                      + show (rate) + " Hz and measured " + show (gradient)
                      + ", outside the " + show (bound.gradient) + " allowed");

            if (worstRipple > bound.ripple)
                fail ("the response wanders " + show (worstRipple)
                      + " dB from its own straight line at " + show (wanted)
                      + " dB an octave, outside the " + show (bound.ripple)
                      + " allowed");
        }
    }
}

/** Minus three decibels an octave is pink, which has a definition worth
    checking against directly: equal energy in every octave.

    Measured by transform rather than by sampling a handful of frequencies,
    and that is not a detail. A single reading of a noise spectrum at one
    frequency is a random quantity with as much spread as it has size, so
    twelve of them per octave give an estimate good to about thirty per
    cent. Measured that way, white noise through a flat filter read 5.4
    where doubling says 8, and the check failed a filter that was right.

    A transform gives every bin at once, so an octave at the bottom of the
    band has hundreds of them, and averaging several blocks brings the
    spread down to a couple of per cent.
*/
void minusThreeIsPink()
{
    std::printf ("pink\n");

    const double rate = 48000.0;

    constexpr int size = 1 << 16;
    constexpr int blocks = 8;

    RealFFT fft (size);

    std::vector<std::complex<double>> bins ((std::size_t) fft.getNumBins());
    std::vector<double> power ((std::size_t) fft.getNumBins(), 0.0);

    // Both colours measured from one source, so that the comparison between
    // them is a fact about the filter and not about two noise sequences.
    for (double slope : { 0.0, -3.0 })
    {
        Fx::Tilt tilt;
        tilt.prepare (rate);
        tilt.setSlope (slope);

        std::mt19937 rng (31415);
        std::uniform_real_distribution<double> white (-1.0, 1.0);

        std::fill (power.begin(), power.end(), 0.0);

        std::vector<float> block ((std::size_t) size);

        // Thrown away, so the filter's own state is settled before the
        // first block is kept.
        for (int i = 0; i < 20000; ++i)
            tilt.process (white (rng));

        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < size; ++i)
                block[(std::size_t) i] = (float) tilt.process (white (rng));

            fft.forward (block.data(), bins.data());

            for (std::size_t k = 0; k < power.size(); ++k)
                power[k] += std::norm (bins[k]);
        }

        const double binHz = rate / (double) size;

        const auto energyBetween = [&] (double low, double high)
        {
            double total = 0.0;

            const int from = (int) std::ceil (low / binHz);
            const int to = (int) std::floor (high / binHz);

            for (int k = from; k <= to && k < (int) power.size(); ++k)
                total += power[(std::size_t) k];

            return total;
        };

        const double reference = energyBetween (250.0, 500.0);

        std::printf ("    %+.1f dB an octave, energy per octave against 250 to 500:",
                     slope);

        for (double low : { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 })
        {
            const double ratio = energyBetween (low, low * 2.0) / reference;

            std::printf (" %.2f", ratio);

            if (slope == 0.0)
            {
                // White noise has the same energy in every hertz, so an
                // octave twice as wide carries twice as much. Checked
                // because it is what says the measurement itself is sound
                // before it is used to judge the filter.
                const double doubling = low / 250.0;

                if (std::fabs (ratio - doubling) > doubling * 0.12)
                    fail ("the measurement is not sound: white noise from "
                          + show (low) + " Hz reads " + show (ratio)
                          + " where twice the bandwidth says " + show (doubling));
            }
            else
            {
                // And pink has the same energy in every octave, which is
                // its definition.
                if (! (ratio > 0.85 && ratio < 1.18))
                    fail ("the octave from " + show (low) + " Hz carries "
                          + show (ratio) + " of the energy of the one from 250,"
                            " where pink noise says one");
            }
        }

        std::printf ("\n");
    }
}

/** Turning the slope does not turn the level, which is what makes it a tone
    control rather than a volume control with a side effect. */
void theSlopeDoesNotMoveTheLevel()
{
    std::printf ("level against slope\n");

    const double rate = 48000.0;
    const double centre = std::sqrt (10.0 * rate * 0.45);

    std::printf ("    the geometric middle of the designed span is %.0f Hz\n", centre);

    for (double slope : { 0.0, -1.5, -3.0, -6.0, 3.0, 6.0 })
    {
        const double gain = gainAt (rate, slope, centre);

        std::printf ("      %+5.1f dB an octave: gain there %s\n",
                     slope, show (gain).c_str());

        if (std::fabs (20.0 * std::log10 (gain)) > 0.6)
            fail ("at " + show (slope) + " dB an octave the middle of the band is at "
                  + show (20.0 * std::log10 (gain)) + " dB rather than unity");
    }
}

/** A slope of nothing is a filter that is not there. */
void flatIsFlat()
{
    std::printf ("flat\n");

    const double rate = 48000.0;

    Fx::Tilt tilt;
    tilt.prepare (rate);
    tilt.setSlope (0.0);

    double worst = 0.0;

    for (int i = 0; i < 20000; ++i)
    {
        const double in = std::sin (2.0 * pi * 997.0 * (double) i / rate)
                            * 0.5
                        + std::sin (2.0 * pi * 83.0 * (double) i / rate) * 0.4;

        worst = std::max (worst, std::fabs (tilt.process (in) - in));
    }

    std::printf ("    at no slope the output differs from the input by %.2e\n", worst);

    if (worst > 1e-9)
        fail ("a slope of nothing is not transparent: off by " + show (worst));
}

//==============================================================================
/** `reset()` really clears the state, which nothing asked before.

    The whole of the rest of this file builds a fresh `Tilt` for every single
    measurement, so until the 2026-12-24 hardening night every number in it came
    from a filter in its initial state and `reset()` could have been an empty
    function. Mutation 38 in `Research/tilt-mutations.py` empties it and the
    suite passed.

    It is not a no-op. `Synth/Voice.h` calls it on every note start, and the
    lowest section of this cascade has its pole at 10 Hz, so a state left behind
    decays over something like a tenth of a second. Measured, a voice reused
    without the reset carries up to 0.0809 of full scale of the previous note
    into the new one at brown, which is 21.8 dB down and still a hundredth of
    that 73 ms later: a low frequency excursion arriving under the attack of
    every note that happens to reuse a voice. A thump, in other words, which is
    the fault CLAUDE.md's note about a DC offset into a gate is about.

    Checked as a bit pattern rather than a tolerance, because the claim is
    exact: a filter that has been reset is a filter in its initial state, so it
    must answer the same input with the same bits as one that was just built.
*/
void resetClearsTheState()
{
    std::printf ("reset\n");

    const double rate = 48000.0;

    for (double slope : { 0.0, -3.0, -6.0, 4.5 })
    {
        Fx::Tilt used;
        used.prepare (rate);
        used.setSlope (slope);

        std::mt19937 rng (4242);
        std::uniform_real_distribution<double> white (-1.0, 1.0);

        for (int i = 0; i < 200000; ++i)
            used.process (white (rng));

        used.reset();

        Fx::Tilt fresh;
        fresh.prepare (rate);
        fresh.setSlope (slope);

        // How far the two have to be fed before a difference could no longer
        // be blamed on the state: several times the slowest section's own
        // decay.
        std::mt19937 again (99);
        double worst = 0.0;

        for (int i = 0; i < (int) (rate * 0.5); ++i)
        {
            const double in = white (again);
            const double a = used.process (in);
            const double b = fresh.process (in);

            if (std::memcmp (&a, &b, sizeof (double)) != 0)
                worst = std::max (worst, std::fabs (a - b));
        }

        std::printf ("    %+5.1f dB an octave: a reset filter answers a fresh one"
                     " bit for bit%s\n", slope,
                     worst > 0.0 ? "  NO" : "");

        if (worst > 0.0)
            fail ("after reset() the filter is not in its initial state at "
                  + show (slope) + " dB an octave: off by " + show (worst));
    }
}

/** A sample rate change keeps the slope, which nothing asked either.

    `prepare` designs the cascade for the new rate and then re-applies the slope
    the filter is already set to. Mutation 12 drops that last step and the whole
    suite passed, because every measurement here sets the slope after preparing.

    What makes it a fault rather than an untidiness is the one caller. The voice
    pushes a slope only when the colour has moved:

        if (slope != lastNoiseSlope) { lastNoiseSlope = slope; setSlope (slope); }

    and `lastNoiseSlope` belongs to the voice, not to the filter. So a filter
    that forgot its slope on a re-prepare would never be told again: every
    patch's noise would turn white the moment somebody changed the sample rate
    or the buffer size in Preferences, and stay white until they took hold of
    the colour knob. Nothing would error and nothing would look wrong.
*/
void aSampleRateChangeKeepsTheSlope()
{
    std::printf ("the slope across a sample rate change\n");

    for (double slope : { -3.0, -6.0 })
    {
        Fx::Tilt tilt;
        tilt.prepare (48000.0);
        tilt.setSlope (slope);

        // Exactly what Synth::Voice::setSampleRate does to it, and nothing
        // else: no second setSlope, because the voice does not make one.
        tilt.prepare (96000.0);

        if (tilt.getSlope() != slope)
            fail ("a re-prepare forgot the slope: asked " + show (slope)
                  + ", reports " + show (tilt.getSlope()));

        // And the filter really does fall at it, rather than merely reporting
        // it: the figure the engine would hear.
        const double low = gainAt (96000.0, slope, 200.0, &tilt);
        const double high = gainAt (96000.0, slope, 3200.0, &tilt);
        const double perOctave = 20.0 * std::log10 (high / low) / 4.0;

        std::printf ("    %+5.1f dB an octave asked before the change,"
                     " %+6.3f measured after it\n", slope, perOctave);

        if (std::fabs (perOctave - slope) > 0.1)
            fail ("after a sample rate change the filter measures "
                  + show (perOctave) + " dB an octave where " + show (slope)
                  + " was asked for");
    }
}

/** The designed response agrees with the filter it describes, where the filter
    relies on it.

    `magnitudeAt` is documented as exposed so that "a test that wants to know
    what the filter is supposed to do should be able to ask rather than assume",
    and until this check no test asked. It matters because the makeup gain is
    computed through it: if the design and the filter disagreed at the
    normalising frequency, every slope would move the level and the only thing
    that would notice is the level check below, which allows 0.6 dB.

    They do disagree, and the header now says where. `magnitudeAt` evaluates the
    analogue prototype at the frequency asked for, while the running filter is
    the bilinear transform of that prototype, so the two part company towards
    Nyquist: 0.75 dB apart at a fifth of the sample rate at -6 an octave. The
    normalisation is taken at a hundredth of the rate, which is deep inside the
    region where they agree to a few hundredths. This check pins that region
    rather than leaving the figure in a comment with nothing producing it.
*/
void theDesignAgreesWithTheFilter()
{
    std::printf ("the designed response against the running filter\n");

    // Per direction, because the agreement is not one figure either. A rising
    // slope shifts every pole up by half the section spacing, so its top
    // sections sit closer to Nyquist, where the prewarping the prototype does
    // not do is exactly what bites. Measured: falling agrees to 0.032 dB up to
    // a tenth of the rate, +3 an octave to 0.147 and +6 to 0.454.
    struct Agreement { double slope, acrossTheBand, atTheCentre; };

    const Agreement agreement[]
    {
        { -1.5, 0.05, 0.02 },   // agrees to 0.022 across, 0.001 at the centre
        { -3.0, 0.05, 0.02 },   // 0.032, 0.002
        { -6.0, 0.05, 0.02 },   // 0.028, 0.004
        { 3.0,  0.20, 0.02 },   // 0.147, 0.010
        { 6.0,  0.55, 0.06 },   // 0.454, 0.040
    };

    for (double rate : { 48000.0, 192000.0 })
    {
        for (const Agreement& bound : agreement)
        {
            const double slope = bound.slope;

            Fx::Tilt tilt;
            tilt.prepare (rate);
            tilt.setSlope (slope);

            const double centre = std::sqrt (10.0 * rate * 0.45);

            // At the normalising frequency itself, which is the one the makeup
            // gain is taken at, and where the two must agree or the level moves
            // with the slope.
            const double atCentre = 20.0 * std::log10 (gainAt (rate, slope, centre));

            if (std::fabs (atCentre) > bound.atTheCentre)
                fail ("the normalising frequency is not unity at " + show (slope)
                      + " dB an octave: " + show (atCentre) + " dB");

            // And across the region the header claims agreement over.
            double worst = 0.0;
            double worstHz = 0.0;

            for (double hz = 40.0; hz <= rate * 0.1; hz *= 2.0)
            {
                const double designed = 20.0 * std::log10 (tilt.magnitudeAt (hz)
                                                             / tilt.magnitudeAt (centre));
                const double measured = 20.0 * std::log10 (gainAt (rate, slope, hz));

                if (std::fabs (designed - measured) > worst)
                {
                    worst = std::fabs (designed - measured);
                    worstHz = hz;
                }
            }

            std::printf ("    %.0f Hz, %+5.1f dB an octave: unity at the centre to"
                         " %.3f dB, design and filter agree to %.3f dB up to a"
                         " tenth of the rate\n",
                         rate, slope, std::fabs (atCentre), worst);

            if (worst > bound.acrossTheBand)
                fail ("the designed magnitude and the running filter differ by "
                      + show (worst) + " dB at " + show (worstHz) + " Hz, inside"
                        " the band the makeup gain is taken from");
        }
    }
}

/** Setting a slope twice over gives the same filter as setting it once.

    This pins the guard `setSlope` keeps. Where the poles sit depends on the
    direction of the slope and not on its size, so a slope change that does not
    cross zero leaves them alone and the tangents are not taken again. That
    saves real work on a modulated colour, and it is only a saving and not a
    change if the guard is forgotten exactly when the direction flips.

    The method is two filters fed identical samples, where one of them is handed
    an extra slope on the far side of zero before each real one. `setSlope` does
    not touch the state, so the two differ only through their coefficients, and
    a guard that failed to notice a direction change would leave the second
    filter with the poles of the slope before it. Compared as bit patterns,
    because "the same filter" is an exact claim.
*/
void settingASlopeTwiceOverChangesNothing()
{
    std::printf ("the guard on the pole design\n");

    const double rate = 48000.0;

    Fx::Tilt plain;
    Fx::Tilt detoured;
    plain.prepare (rate);
    detoured.prepare (rate);

    std::mt19937 rng (31337);
    std::uniform_real_distribution<double> white (-1.0, 1.0);

    long compared = 0;
    double worst = 0.0;

    for (int step = 0; step < 240; ++step)
    {
        // A sweep that crosses zero in both directions, which is the only
        // place the guard can be wrong, and that sits exactly on zero twice.
        const double slope = -6.0 * std::cos (2.0 * pi * (double) step / 80.0);

        plain.setSlope (slope);

        // The same slope, but reached from the other side of zero, so the
        // guard has to have noticed.
        detoured.setSlope (-slope - (slope == 0.0 ? 1.0 : 0.0));
        detoured.setSlope (slope);

        for (int i = 0; i < 64; ++i)
        {
            const double in = white (rng);
            const double a = plain.process (in);
            const double b = detoured.process (in);

            ++compared;

            if (std::memcmp (&a, &b, sizeof (double)) != 0)
                worst = std::max (worst, std::fabs (a - b));
        }
    }

    std::printf ("    %ld samples over a slope sweep through zero, reached"
                 " directly and from the far side: %s\n",
                 compared, worst > 0.0 ? "they differ" : "bit identical");

    if (worst > 0.0)
        fail ("reaching a slope from the other side of zero gives a different"
              " filter: off by " + show (worst));
}

/** The slope is clamped, and the clamp is what the header says it is. */
void theSlopeIsClamped()
{
    std::printf ("the clamp\n");

    Fx::Tilt tilt;
    tilt.prepare (48000.0);

    for (double asked : { 12.5, 50.0, 1.0e6 })
    {
        tilt.setSlope (asked);

        if (tilt.getSlope() != 12.0)
            fail ("asked for " + show (asked) + " dB an octave and the filter"
                    " reports " + show (tilt.getSlope()) + " rather than 12");
    }

    for (double asked : { -12.5, -50.0, -1.0e6 })
    {
        tilt.setSlope (asked);

        if (tilt.getSlope() != -12.0)
            fail ("asked for " + show (asked) + " dB an octave and the filter"
                    " reports " + show (tilt.getSlope()) + " rather than -12");
    }

    std::printf ("    held to twelve decibels an octave either way\n");
}

void nothingUnreasonableBreaksIt()
{
    std::printf ("out of range use\n");

    std::mt19937 rng (777);
    std::uniform_real_distribution<double> wild (-1e6, 1e6);

    for (double rate : { 0.0, -1.0, 8000.0, 192000.0 })
    {
        Fx::Tilt tilt;
        tilt.prepare (rate);

        for (int i = 0; i < 60000; ++i)
        {
            if (i % 500 == 0)
                tilt.setSlope (wild (rng));

            const double v = tilt.process (wild (rng) * 1e-6);

            if (! std::isfinite (v))
            {
                fail ("the output stopped being finite");
                return;
            }
        }
    }

    std::printf ("    survives nonsense at every sample rate\n");
}

} // namespace

int main()
{
    std::printf ("Fx::Tilt\n\n");

    flatIsFlat();
    theSlopeIsTheSlope();
    theSlopeDoesNotMoveTheLevel();
    minusThreeIsPink();
    resetClearsTheState();
    aSampleRateChangeKeepsTheSlope();
    theDesignAgreesWithTheFilter();
    settingASlopeTwiceOverChangesNothing();
    theSlopeIsClamped();
    nothingUnreasonableBreaksIt();

    std::printf ("\n");

    if (failures > 0)
    {
        std::printf ("%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("All checks passed.\n");
    return 0;
}
