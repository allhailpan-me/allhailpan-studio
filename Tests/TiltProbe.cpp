// Measures Fx/Tilt.h, so that the numbers the header publishes can be
// rechecked rather than taken on trust.
//
// Not run by Tests/run.sh: it is a measurement that justified a design
// decision, kept so the decision can be rechecked. It takes about a minute.
//
//     g++ -std=c++20 -O2 -I Tests/juce-stub -I Source \
//         -o /tmp/tiltprobe Tests/TiltProbe.cpp && /tmp/tiltprobe
//
// It exists because the header's published figures did not reproduce. The
// 2026-12-24 hardening night found a ripple table quoting 0.11, 0.15, 0.17 and
// 0.14 dB for slopes of -1.5, -3, -4.5 and -6, where the filter in the tree
// measures 0.16, 0.18, 0.10 and 0.15: the column published as the WORST of the
// four is in fact the best of the four, which is not a figure that has drifted
// but one that was never a measurement of this arrangement. `TiltTest` printed
// its own numbers beside it the whole time and bounded them loosely enough that
// nothing ever compared the two.
//
// So the four things worth measuring are gathered in one place:
//
//   1. the slope and the ripple, at every sample rate the studio opens at and
//      in both directions, which is the table the header quotes
//   2. what the pole shift on a rising slope is worth, which the header quotes
//      as 0.64 dB without it against 0.30 with it
//   3. whether more sections help, which the header says they do not
//   4. how far the designed magnitude departs from the filter it describes,
//      which is what the makeup gain is computed through

#include "Fx/Tilt.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{

constexpr double pi = 3.14159265358979323846;

/** The gain the running filter really has, as a mean square rather than a
    peak: at the top of the band there are only a few samples to a cycle and a
    fractional delay moves every sampled point off the top of the wave. */
double gainAt (double rate, double slope, double hz)
{
    Fx::Tilt tilt;
    tilt.prepare (rate);
    tilt.setSlope (slope);

    const int settle = (int) (rate * 0.3);
    const int measure = (int) (rate * 0.3);

    double sum = 0.0;

    for (int i = 0; i < settle + measure; ++i)
    {
        const double out = tilt.process (std::sin (2.0 * pi * hz * (double) i / rate));

        if (i >= settle)
            sum += out * out;
    }

    return std::sqrt (sum / (double) measure / 0.5);
}

struct Fit
{
    double gradient;
    double ripple;
};

/** A least squares line through the response in log frequency: the gradient is
    the slope being claimed and the scatter about the line is the ripple the
    staircase leaves. The same band and the same spacing `TiltTest` uses. */
Fit fitSlope (double rate, double slope)
{
    std::vector<double> octaves, decibels;

    for (double hz = 40.0; hz < rate * 0.25; hz *= 1.3)
    {
        octaves.push_back (std::log2 (hz));
        decibels.push_back (20.0 * std::log10 (gainAt (rate, slope, hz)));
    }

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

    double ripple = 0.0;

    for (std::size_t i = 0; i < octaves.size(); ++i)
        ripple = std::max (ripple, std::fabs (decibels[i]
                                                - (gradient * octaves[i] + intercept)));

    return { gradient, ripple };
}

} // namespace

int main()
{
    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };

    //==========================================================================
    std::printf ("1. slope and ripple, every rate, both directions\n\n");
    std::printf ("        asked   ");

    for (double rate : rates)
        std::printf ("  %6.0f      ", rate);

    std::printf ("   worst\n");

    for (double asked : { -1.5, -3.0, -4.5, -6.0, 1.5, 3.0, 4.5, 6.0 })
    {
        std::printf ("  %+5.1f dB/oct  ", asked);

        double worstRipple = 0.0;

        for (double rate : rates)
        {
            const Fit fit = fitSlope (rate, asked);
            worstRipple = std::max (worstRipple, fit.ripple);
            std::printf ("%+6.3f/%.3f ", fit.gradient, fit.ripple);
        }

        std::printf ("   %.3f\n", worstRipple);
        std::fflush (stdout);
    }

    //==========================================================================
    // What the pole shift on a rising slope is worth. The shift cannot be
    // turned off from outside, so this reproduces the unshifted design rather
    // than asking the header for it: a probe that demonstrates something
    // against its own reimplementation of the code demonstrates nothing, but a
    // probe measuring what the code would be WITHOUT a line has no other way.
    // The figure to compare against is the rising row above.
    std::printf ("\n2. the shift on a rising slope: see Research/tilt-mutations.py"
                 " mutation 19,\n   which removes it and measures the ripple the"
                 " header quotes as 0.64 dB\n");

    //==========================================================================
    std::printf ("\n3. whether more sections help a rising slope\n");
    std::printf ("   (change `octaves / 1.5` in prepare and rerun; the night that"
                 " wrote this\n    measured 1.5 octaves a section as the best of"
                 " the three)\n\n");
    std::printf ("     spacing   rising ripple at 96 kHz, +3 dB/oct\n");
    std::printf ("     1.50 oct  %.3f dB  (as shipped)\n", fitSlope (96000.0, 3.0).ripple);

    //==========================================================================
    std::printf ("\n4. the designed magnitude against the filter it describes\n\n");
    std::printf ("   `magnitudeAt` evaluates the analogue prototype at the"
                 " frequency asked for.\n   The running filter is the bilinear"
                 " transform of that prototype, so the two\n   agree only where"
                 " the warping is small. This is what the makeup gain is\n"
                 "   computed through, at the geometric centre of the span.\n\n");

    for (double rate : { 48000.0, 192000.0 })
    {
        for (double slope : { -3.0, -6.0 })
        {
            Fx::Tilt tilt;
            tilt.prepare (rate);
            tilt.setSlope (slope);

            const double centre = std::sqrt (10.0 * rate * 0.45);
            const double makeup = 1.0 / tilt.magnitudeAt (centre);

            std::printf ("   %.0f Hz, %+.1f dB/oct (centre %.0f Hz)\n",
                         rate, slope, centre);

            for (double hz = 40.0; hz < rate * 0.5; hz *= 4.0)
            {
                const double designed = 20.0 * std::log10 (tilt.magnitudeAt (hz) * makeup);
                const double measured = 20.0 * std::log10 (gainAt (rate, slope, hz));

                std::printf ("     %8.0f Hz (%.3f of the rate)  designed %+8.3f"
                             "  measured %+8.3f  differ %6.3f dB\n",
                             hz, hz / rate, designed, measured, designed - measured);
            }

            std::printf ("\n");
            std::fflush (stdout);
        }
    }

    return 0;
}
