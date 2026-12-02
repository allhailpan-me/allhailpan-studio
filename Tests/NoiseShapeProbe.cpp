// ---------------------------------------------------------------------------
// Not run by the suite. This is the measurement record behind NoiseShape.h:
// the order sweep that chose nine, the cross rate matrix that is the argument
// for designing per rate instead of tabulating one filter, the grid
// convergence, the two choices about how the weighting is extended past its
// defined range, and the published coefficient sets measured so they are cited
// against numbers rather than against memory.
//
// Kept so the decisions can be rechecked rather than taken on trust, which is
// what Tests/WaveTableProbe.cpp and Tests/SpectrumProbe.cpp are for in their
// corners. Seconds to run, no third party sources.
//
//   g++ -std=c++20 -O2 -I Source -o /tmp/nsprobe Tests/NoiseShapeProbe.cpp && /tmp/nsprobe
// ---------------------------------------------------------------------------

#include "NoiseShape.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
    constexpr int numRates = 6;

    double logIntegralDb (const NoiseShape::Filter& f, double rate, int points = 65536)
    {
        double sum = 0.0;

        for (int i = 0; i < points; ++i)
            sum += f.ntfDb (rate * 0.5 * ((double) i + 0.5) / (double) points, rate);

        return sum / (double) points;
    }

    // The weighting with its extension past the table replaced, so the choice
    // the header names as this project's own can be seen costing something.
    // Continued at the curve's own terminal slope rather than held flat.
    double slopedWeightPower (double hz)
    {
        using namespace NoiseShape;

        const auto& top  = weighting[numWeightPoints - 1];
        const auto& prev = weighting[numWeightPoints - 2];

        if (hz <= top.hz)
            return weightPower (hz);

        const double slope = (top.db - prev.db) / (std::log10 (top.hz) - std::log10 (prev.hz));
        const double db    = top.db + slope * (std::log10 (hz) - std::log10 (top.hz));

        return std::pow (10.0, db / 10.0);
    }

    double boundWithSlopedTail (double rate, int points = NoiseShape::gridPoints)
    {
        constexpr double pi = 3.14159265358979323846;

        double arithmetic = 0.0, logSum = 0.0;

        for (int i = 0; i < points; ++i)
        {
            const double w  = pi * ((double) i + 0.5) / (double) points;
            const double p  = slopedWeightPower (w * rate / (2.0 * pi));

            arithmetic += p;
            logSum     += std::log (p);
        }

        return 10.0 * std::log10 (arithmetic / (double) points)
             - 10.0 * (logSum / (double) points) / std::log (10.0);
    }
}

int main()
{
    using namespace NoiseShape;

    std::printf ("=== The order sweep, which chose nine ===\n\n");
    std::printf ("Weighted gain in dB against ITU-R BS.468-4 at the running rate.\n");
    std::printf ("The bound is the arithmetic mean of the weighting over its geometric mean,\n");
    std::printf ("which no filter of any order can beat.\n\n");
    std::printf ("%-8s %7s", "rate", "bound");

    const int orders[] = { 1, 2, 3, 5, 7, 9, 12, 16, 24, 32 };

    for (int p : orders)
        std::printf (" %6d", p);

    std::printf ("\n");

    for (double rate : rates)
    {
        std::printf ("%-8.0f %7.2f", rate, boundDb (rate));

        for (int p : orders)
            std::printf (" %6.2f", weightedGainDb (design (rate, p), rate));

        std::printf ("\n");
    }

    std::printf ("\nWhat order nine leaves on the table, and what order 32 would recover:\n\n");
    // Two columns, and there was a third printing an empty string under a
    // header reading "taps x3.5". Removed rather than filled in: the
    // excursion it was presumably going to carry is already a column of the
    // shipped table below, and a probe is a record somebody reads later to
    // recheck a decision, so a header with nothing under it is worse than one
    // column fewer.
    std::printf ("%-8s %9s %9s\n", "rate", "short by", "32 gains");

    for (double rate : rates)
    {
        const double nine = weightedGainDb (design (rate, order), rate);
        std::printf ("%-8.0f %9.3f %9.3f\n", rate, boundDb (rate) - nine,
                     weightedGainDb (design (rate, 32), rate) - nine);
    }

    std::printf ("\n=== The second reason for stopping at nine ===\n\n");
    std::printf ("The gain at DC by order. Under this weighting 31.5 Hz is 29.9 dB less\n");
    std::printf ("audible than 1 kHz, so a filter with taps to spare buys midrange quiet by\n");
    std::printf ("putting noise down there. At 44.1 and 48 kHz that turns into a lift once\n");
    std::printf ("the order passes nine, which is a design doing as it is told rather than a\n");
    std::printf ("fault, and is also an argument for not raising the shipped order.\n\n");
    std::printf ("%-8s", "rate");

    for (int p : orders)
        std::printf (" %7d", p);

    std::printf ("\n");

    for (double rate : rates)
    {
        std::printf ("%-8.0f", rate);

        for (int p : orders)
            std::printf (" %7.2f", design (rate, p).ntfDb (0.0, rate));

        std::printf ("\n");
    }

    std::printf ("\n=== The cross rate matrix, which is the argument for this whole file ===\n\n");
    std::printf ("A ninth order design made for one rate, measured at another. Negative means\n");
    std::printf ("worse than not shaping at all: the filter is clearing a band that no longer\n");
    std::printf ("exists and lifting what is now the midrange.\n\n");
    std::printf ("%-10s", "designed");

    for (double rate : rates)
        std::printf (" %8.0f", rate);

    std::printf ("\n");

    for (double designedAt : rates)
    {
        const auto f = design (designedAt, order);
        std::printf ("%-10.0f", designedAt);

        for (double runAt : rates)
            std::printf (" %8.2f", weightedGainDb (f, runAt));

        std::printf ("\n");
    }

    std::printf ("%-10s", "bound");

    for (double rate : rates)
        std::printf (" %8.2f", boundDb (rate));

    std::printf ("\n");

    std::printf ("\n44.1 and 48 kHz lose under 0.6 dB in either direction, which is why five per\n");
    std::printf ("cent is a reasonable acceptance window and why the industry's \"44.1 or 48\"\n");
    std::printf ("grouping is sound. Two octaves is a different filter entirely.\n");

    std::printf ("\n=== How the weighting is extended past 31.5 kHz ===\n\n");
    std::printf ("Held flat, which is what ships, against continued at the curve's own\n");
    std::printf ("terminal slope of about 104 dB per decade. The sloped column is an artefact:\n");
    std::printf ("the bound is an arithmetic mean over a geometric one, so a weighting running\n");
    std::printf ("towards nothing drives the geometric mean towards nothing and the bound\n");
    std::printf ("towards infinity. Flat is also the conservative direction, crediting the\n");
    std::printf ("design with less inaudible space than it really has.\n\n");
    std::printf ("%-8s %12s %12s\n", "rate", "bound flat", "bound sloped");

    for (double rate : rates)
        std::printf ("%-8.0f %12.2f %12.2f\n", rate, boundDb (rate), boundWithSlopedTail (rate));

    std::printf ("\n=== Grid convergence ===\n\n");
    std::printf ("The autocorrelation and the bound are integrals over the band on a uniform\n");
    std::printf ("grid in angular frequency, taken with the midpoint rule. %d points ship.\n\n",
                 gridPoints);
    std::printf ("%-8s %18s %12s %12s\n", "points", "first coefficient", "gain", "bound");

    for (int points : { 256, 512, 1024, 2048, 4096, 16384, 65536 })
    {
        const auto f = design (44100.0, order, nullptr, points);
        std::printf ("%-8d %18.12f %12.6f %12.6f\n", points, f.c[0],
                     weightedGainDb (f, 44100.0, points), boundDb (44100.0, points));
    }

    std::printf ("\n=== The shipped designs ===\n\n");
    std::printf ("%-8s %8s %8s %9s %9s %9s %9s\n",
                 "rate", "gain", "bound", "penalty", "at DC", "at Nyq", "worst");

    for (double rate : rates)
    {
        const auto f = shippedFor (rate);
        std::printf ("%-8.0f %8.3f %8.3f %9.3f %9.3f %9.3f %9.2f\n", rate,
                     weightedGainDb (f, rate), boundDb (rate), f.unweightedPenaltyDb(),
                     f.ntfDb (0.0, rate), f.ntfDb (rate * 0.5, rate),
                     f.peakExcursionSteps (Shaper::largestError));
    }

    std::printf ("\nThe response of the shipped 44.1 kHz design across the band, which is what\n");
    std::printf ("a musician would want to see: how much quieter the noise is where it can be\n");
    std::printf ("heard, and where it went instead.\n\n");
    std::printf ("%8s %9s %11s\n", "hz", "ntf dB", "weight dB");

    {
        const auto f = shippedFor (44100.0);

        for (double hz : { 31.5, 100.0, 440.0, 1000.0, 2000.0, 3150.0, 4000.0, 6300.0,
                           8000.0, 10000.0, 12500.0, 14000.0, 16000.0, 18000.0, 20000.0, 22050.0 })
            std::printf ("%8.0f %9.2f %11.2f\n", hz, f.ntfDb (hz, 44100.0), weightDb (hz));
    }

    std::printf ("\n=== The published sets, measured ===\n\n");
    std::printf ("Cited rather than copied, and measured here so the citation rests on numbers.\n");
    std::printf ("**These readings are not a verdict on those filters.** They are optimal for a\n");
    std::printf ("low level audibility curve and are measured here against a noise voltage\n");
    std::printf ("curve, so they are understated. The comparison that would settle it cannot be\n");
    std::printf ("made: Fielder's modified E-weighting, which the 1991 paper optimised against,\n");
    std::printf ("could not be obtained in any form.\n\n");
    std::printf ("%-22s %5s %8s %9s %9s %9s %10s\n",
                 "set", "order", "gain", "penalty", "at DC", "at Nyq", "log int");

    struct Published
    {
        const char* name;
        int order;
        double c[12];
    };

    // Zoelzer, "Digital Audio Signal Processing", 2nd ed., chapter 2, which
    // prints these three and attributes them to Wannamaker. The five tap set
    // is also what Ardour's gdither carries and what FFmpeg files as lip44;
    // the nine tap set is FFmpeg's fwe44. No source read states a sample rate
    // for any of them, which is why this project designs rather than copies,
    // and they are here as a regression target rather than as an option.
    const Published sets[] =
    {
        { "Zoelzer h3",  3, { 1.623, -0.982, 0.109 } },
        { "Zoelzer h5",  5, { 2.033, -2.165, 1.959, -1.590, 0.6149 } },
        { "Zoelzer h9",  9, { 2.412, -3.370, 3.937, -4.174, 3.353, -2.205, 1.281, -0.569, 0.0847 } },
        { "gdither 3 tap", 3, { 1.652, -1.049, 0.1382 } }
    };

    for (const auto& set : sets)
    {
        Filter f;
        f.order = set.order;

        for (int j = 0; j < set.order; ++j)
            f.c[j] = set.c[j];

        std::printf ("%-22s %5d %8.3f %9.3f %9.3f %9.3f %10.2e\n", set.name, set.order,
                     weightedGainDb (f, 44100.0), f.unweightedPenaltyDb(),
                     f.ntfDb (0.0, 44100.0), f.ntfDb (22050.0, 44100.0),
                     logIntegralDb (f, 44100.0));
    }

    std::printf ("\nAnd this file's own designs at the same orders, under the same weighting,\n");
    std::printf ("which is the only comparison that is like for like:\n\n");

    for (int p : { 3, 5, 9 })
    {
        const auto f = design (44100.0, p);
        std::printf ("%-22s %5d %8.3f %9.3f %9.3f %9.3f %10.2e\n", "designed here", p,
                     weightedGainDb (f, 44100.0), f.unweightedPenaltyDb(),
                     f.ntfDb (0.0, 44100.0), f.ntfDb (22050.0, 44100.0),
                     logIntegralDb (f, 44100.0));
    }

    std::printf ("\n=== The sign, which is the mistake nothing structural catches ===\n\n");
    std::printf ("Negating every coefficient keeps the filter monic and keeps its unweighted\n");
    std::printf ("penalty exactly, because both are about magnitudes. The brief this was built\n");
    std::printf ("from claimed it also keeps minimum phase and the zero log integral, so that\n");
    std::printf ("only the gain at DC could see it. Measured, that half is wrong: the log\n");
    std::printf ("integral goes positive, which is Jensen's theorem reporting zeros outside the\n");
    std::printf ("unit circle. Both checks are kept, because a positive log integral says only\n");
    std::printf ("that something is wrong where a lift at DC says what.\n\n");
    std::printf ("%-24s %9s %9s %10s\n", "", "at DC", "gain", "log int");

    for (double rate : { 44100.0, 96000.0 })
    {
        const auto f = design (rate, order);
        Filter flipped = f;

        for (int j = 0; j < order; ++j)
            flipped.c[j] = -f.c[j];

        char label[64];
        std::snprintf (label, sizeof (label), "%.0f as designed", rate);
        std::printf ("%-24s %9.3f %9.3f %10.2e\n", label,
                     f.ntfDb (0.0, rate), weightedGainDb (f, rate), logIntegralDb (f, rate));

        std::snprintf (label, sizeof (label), "%.0f sign flipped", rate);
        std::printf ("%-24s %9.3f %9.3f %10.2e\n", label,
                     flipped.ntfDb (0.0, rate), weightedGainDb (flipped, rate),
                     logIntegralDb (flipped, rate));
    }

    std::printf ("\n");
    return 0;
}
