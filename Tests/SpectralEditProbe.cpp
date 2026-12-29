// ---------------------------------------------------------------------------
// The measurements behind two decisions in Source/SpectralEdit.h, kept so the
// decisions can be rechecked. Not run by run.sh: this is minutes of sweeping,
// and what the suite holds instead is the thresholds these figures justified.
//
// FIRST: the shape of the edge. The header says a raised cosine, and the
// reason given is that its slope is zero at both ends, so the mask joins the
// untouched material without a corner. Three other shapes are perfectly
// plausible from the same description and all of them are smooth, monotonic,
// take the tone out and leave its neighbour alone. This is what separates
// them, and it is where the two thresholds asserted in SpectralEditTest.cpp
// come from.
//
// SECOND: whether the rounding on the visiting bounds is load bearing.
// `applySpectralRegion` floors the near edge and takes the ceiling of the far
// one, and the comment says that only makes the walk a little too wide. Two
// mutations that reverse those two roundings survive the suite, and the
// hardening log calls both genuine no-ops. This measures the claim that holds
// them up: that the frames and bins the rounding adds are multiplied by one.
// They are, to within double rounding at the boundary, and the second half of
// this probe is what says how much rounding that is. An audit was right to
// ask: against random regions the departure is exactly zero, and that is a
// property of where random regions land rather than of the arithmetic.
//
//   g++ -std=c++20 -O2 -I Tests/juce-stub -I Source
//       -o /tmp/sep Tests/SpectralEditProbe.cpp && /tmp/sep
// ---------------------------------------------------------------------------

#include "SpectralEdit.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <vector>

static constexpr double pi = 3.14159265358979323846;

//==============================================================================
// The shape of the edge.
//==============================================================================
static double coverageWithShape (double x, double low, double high, double fade,
                                 const std::function<double (double)>& shape)
{
    if (x >= low && x <= high)
        return 1.0;

    if (fade <= 0.0)
        return 0.0;

    const double distance = x < low ? low - x : x - high;

    if (! (distance < fade))
        return 0.0;

    return shape (1.0 - distance / fade);
}

static double ringingFor (double rate, int fftSize, double fade,
                          const std::function<double (double)>& shape, bool squareTheProduct)
{
    const int length = 16384;
    const int impulseAt = length / 2;

    std::vector<float> impulse ((size_t) length, 0.0f);
    impulse[(size_t) impulseAt] = 1.0f;

    Spectrogram spectrogram;
    spectrogram.prepare (fftSize, fftSize / 4, rate);
    spectrogram.analyse (impulse.data(), length);

    for (int f = 0; f < spectrogram.getNumFrames(); ++f)
    {
        auto* bins = spectrogram.frame (f);

        for (int b = 0; b < spectrogram.getNumBins(); ++b)
        {
            double coverage = coverageWithShape (spectrogram.binToHertz (b), 2000.0, 6000.0, fade, shape);

            if (squareTheProduct)
                coverage *= coverage;

            bins[b] *= 1.0 + coverage * (0.0 - 1.0);
        }
    }

    std::vector<float> output ((size_t) length, 0.0f);
    spectrogram.synthesise (output.data(), length);

    double core = 0.0, ringing = 0.0;

    for (int i = 0; i < length; ++i)
    {
        const double energy = (double) output[(size_t) i] * (double) output[(size_t) i];

        (std::abs (i - impulseAt) <= fftSize / 8 ? core : ringing) += energy;
    }

    return 10.0 * std::log10 (core / std::max (ringing, 1.0e-30));
}

static void theShapeOfTheEdge()
{
    auto raised = [] (double t) { return 0.5 - 0.5 * std::cos (pi * t); };
    auto linear = [] (double t) { return t; };
    auto squared = [] (double t) { const double c = 0.5 - 0.5 * std::cos (pi * t); return c * c; };
    auto quarter = [] (double t) { return std::sin (0.5 * pi * t); };

    std::printf ("\nThe shape of the edge: ringing below the impulse, in dB, at 48 kHz and 2048 points\n\n");
    std::printf ("%9s %13s %10s %13s %13s %17s\n",
                 "fade Hz", "raised cos", "linear", "quarter sine", "cos squared", "product squared");

    for (double fade : { 0.0, 50.0, 100.0, 200.0, 400.0, 800.0 })
        std::printf ("%9.0f %13.1f %10.1f %13.1f %13.1f %17.1f\n", fade,
                     ringingFor (48000.0, 2048, fade, raised, false),
                     ringingFor (48000.0, 2048, fade, linear, false),
                     ringingFor (48000.0, 2048, fade, quarter, false),
                     ringingFor (48000.0, 2048, fade, squared, false),
                     ringingFor (48000.0, 2048, fade, raised, true));

    std::printf ("\nThe raised cosine is the only one of these that the suite's two thresholds,\n"
                 "48.5 dB at 200 Hz and 63.0 dB at 400 Hz, let through. The quarter sine is\n"
                 "the closest of the rejected shapes and is the one worth watching: it has a\n"
                 "slope of zero at one end only, which is the half of the argument that counts\n"
                 "least, and it costs a few decibels for it.\n");

    std::printf ("\nAnd at the other sizes and rates the studio opens at, raised cosine only:\n\n");
    std::printf ("%9s %9s %13s %13s %13s\n", "rate", "points", "100 Hz", "200 Hz", "400 Hz");

    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int size : { 1024, 2048, 4096 })
            std::printf ("%9.0f %9d %13.1f %13.1f %13.1f\n", rate, size,
                         ringingFor (rate, size, 100.0, raised, false),
                         ringingFor (rate, size, 200.0, raised, false),
                         ringingFor (rate, size, 400.0, raised, false));

    std::printf ("\nWorth reading down the columns as well as across. A fade in hertz buys\n"
                 "less the coarser the analysis is: 400 Hz is seventeen bins at 48 kHz and\n"
                 "2048 points, where it is worth 66.7 dB, and four bins at 96 kHz and 1024,\n"
                 "where it is worth 37.0. The useful floor named in the header is the spacing\n"
                 "of one bin, and this says the useful SETTING scales with it too, so a\n"
                 "fade offered in hertz asks the person to re-set it whenever the session\n"
                 "rate or the window changes. An editor would do better to offer it in bins\n"
                 "and convert, which is a note for whoever builds that and not a fault in\n"
                 "the mask.\n");
}

//==============================================================================
// Whether the rounding on the visiting bounds is load bearing.
//==============================================================================
struct Departure
{
    double worst = 0.0;
    long positions = 0;
    double rate = 0.0;
    int fftSize = 0, hop = 0, frame = 0;
    double startSeconds = 0.0, fade = 0.0;
};

static void measureNearEdge (Departure& result, Spectrogram& spectrogram, const SpectralRegion& region,
                             double rate, int fftSize, int hop)
{
    const double timeFade = std::max (0.0, region.timeFadeSeconds);
    const double firstSecond = std::min (region.startSeconds, region.endSeconds) - timeFade;

    const int numFrames = spectrogram.getNumFrames();
    const int numBins = spectrogram.getNumBins();

    const int lower = SpectralEditDetail::toIndex (std::floor (spectrogram.secondsToFrame (firstSecond)), numFrames);
    const int upper = SpectralEditDetail::toIndex (std::ceil (spectrogram.secondsToFrame (firstSecond)), numFrames);

    // The frames the floor adds that the ceiling would not have visited. If the
    // comment on those bounds is right, every one is multiplied by exactly one.
    for (int f = lower; f < upper; ++f)
    {
        for (int b = 0; b < numBins; ++b)
        {
            const double departure = std::fabs (regionGainAt (region, spectrogram.frameToSeconds (f),
                                                              spectrogram.binToHertz (b)) - 1.0);
            ++result.positions;

            if (departure > result.worst)
            {
                result.worst = departure;
                result.rate = rate;
                result.fftSize = fftSize;
                result.hop = hop;
                result.frame = f;
                result.startSeconds = region.startSeconds;
                result.fade = region.timeFadeSeconds;
            }
        }
    }
}

static void theRoundingOnTheBounds()
{
    std::mt19937 rng (20261229);
    std::uniform_real_distribution<double> unit (0.0, 1.0);

    const double rates[] = { 44100.0, 48000.0, 96000.0, 176400.0, 192000.0 };
    const int sizes[] = { 128, 256, 512, 1024, 2048, 4096 };

    Departure random, aimed, settable;

    for (int trial = 0; trial < 60000; ++trial)
    {
        const double rate = rates[trial % 5];
        const int size = sizes[(trial / 5) % 6];
        const int hop = 1 + (int) (rng() % (unsigned) (size / 2));
        const int length = 600 + (int) (unit (rng) * 3000.0);

        Spectrogram spectrogram;

        if (! spectrogram.prepare (size, hop, rate))
            continue;

        std::vector<float> silence ((size_t) length, 0.0f);
        spectrogram.analyse (silence.data(), length);

        const double span = (double) length / rate;

        SpectralRegion region;
        region.gain = 0.0;
        region.lowHertz = (unit (rng) * 1.2 - 0.1) * rate * 0.5;
        region.highHertz = region.lowHertz + unit (rng) * rate * 0.3;
        region.frequencyFadeHertz = unit (rng) * rate * 0.05;

        // Half the trials put the edges anywhere, which is what a person
        // dragging a box does. The other half aim the near edge of the fade at
        // a frame time on purpose, across eleven orders of magnitude of fade,
        // because that is the only place the two roundings can disagree about a
        // frame with any coverage at all.
        if (trial % 2 == 0)
        {
            region.startSeconds = (unit (rng) * 1.6 - 0.3) * span;
            region.endSeconds = region.startSeconds + unit (rng) * span;
            region.timeFadeSeconds = unit (rng) * 0.3 * span;

            measureNearEdge (random, spectrogram, region, rate, size, hop);
        }
        else
        {
            const int frame = (int) (rng() % (unsigned) std::max (1, spectrogram.getNumFrames()));

            region.timeFadeSeconds = std::pow (10.0, -3.0 - unit (rng) * 10.0);
            region.startSeconds = spectrogram.frameToSeconds (frame) + region.timeFadeSeconds;
            region.endSeconds = region.startSeconds + unit (rng) * span;

            measureNearEdge (aimed, spectrogram, region, rate, size, hop);

            // The same aim again, but only counting fades a person could set.
            // A microsecond is already a thousand times finer than the shortest
            // fade any editor would offer.
            if (region.timeFadeSeconds >= 1.0e-6)
                measureNearEdge (settable, spectrogram, region, rate, size, hop);
        }
    }

    std::printf ("\nThe rounding on the visiting bounds: how far the frames the floor adds\n"
                 "depart from a multiplication by exactly one\n\n");

    std::printf ("  regions dragged anywhere: %ld positions, worst departure %.3e\n",
                 random.positions, random.worst);
    std::printf ("  near edge aimed at a frame time: %ld positions, worst departure %.3e\n",
                 aimed.positions, aimed.worst);
    std::printf ("  the same, fades of a microsecond and up: %ld positions, worst departure %.3e\n",
                 settable.positions, settable.worst);

    if (aimed.worst > 0.0)
        std::printf ("  the worst of those was at rate %.0f, %d points, hop %d, frame %d,\n"
                     "    start %.17g, fade %.17g\n",
                     aimed.rate, aimed.fftSize, aimed.hop, aimed.frame, aimed.startSeconds, aimed.fade);

    std::printf ("\nSo the claim holds to within double rounding at the boundary and not\n"
                 "exactly. `low - fade` and the two conversions between seconds and frames\n"
                 "are not exact inverses, so a frame can sit one ulp inside the fade while\n"
                 "the bound rounds it one ulp outside. It takes a fade of a tenth of a\n"
                 "picosecond to see that at all, and at every fade a person could set, a\n"
                 "microsecond and up, the departure is exactly zero over three quarters of a\n"
                 "million positions aimed straight at the boundary. So both roundings are\n"
                 "no-ops in anything a studio will do, which is what the hardening log\n"
                 "records them as. The exactly zero that regions dragged anywhere report is a\n"
                 "fact about where those regions land rather than a property of the\n"
                 "arithmetic, and saying which is which is the point of this half of the\n"
                 "probe.\n");
}

int main()
{
    std::printf ("spectral edit probe\n");

    theShapeOfTheEdge();
    theRoundingOnTheBounds();

    return 0;
}
