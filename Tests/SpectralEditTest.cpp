// ---------------------------------------------------------------------------
// Checks that a spectral edit takes out what it was drawn around, by the
// amount it was asked for, and leaves everything else alone.
//
// Two things have to be true for a repair to be worth having, and they pull
// against each other. The edit has to actually remove the cough, and the music
// either side of it has to come back as though nothing happened. Any mask will
// manage the first. The second is what the fades are for, and what this
// measures.
//
// The headline check is the one that justifies the tapered edges existing at
// all. A band of bins switched off with its neighbours left at full level is a
// rectangular window applied to the spectrum, and multiplying in one domain is
// convolving in the other: the transform of a rectangle is a kernel that does
// not decay, so the edit rings for the whole length of the analysis window.
// Feeding an impulse through the edit shows that ringing directly, as energy
// sitting a long way from where the impulse was. Measured here at 48 kHz with
// a 2048 point window:
//
//   hard edge           ringing 33.6 dB below the impulse
//   100 Hz of taper     39.3 dB
//   200 Hz of taper     51.9 dB
//   400 Hz of taper     66.7 dB
//
// A hard edge is the naive version and sounds like a tick added where the
// problem used to be.
//
// The 200 Hz and 400 Hz figures are asserted and not merely printed, with
// about three decibels of margin, because the taper shape is the one thing in
// this header that no other check can see. The other two are printed and held
// only by the monotonic run, which is deliberate: a region with no fade never
// reaches the cosine at all, so the hard edge figure is a property of
// `Spectrogram` and not of the mask. A straight line instead of a raised cosine
// measures 55.4 dB at 400 Hz where the raised cosine measures 66.7, and a
// raised cosine squared measures 45.4 dB at 200 Hz where the raised cosine
// measures 51.9. Both are still smooth, still monotonic, still take the tone
// out and still leave its neighbour alone, so the table is what separates
// them from the shape the header says it has.
//
// The second thing worth knowing before reading on is what is NOT here, and
// it used to be claimed in the header under test. Tapering across time buys
// none of this. Weighted overlap-add already spreads any per frame switch
// over a whole window, so the energy a band switched off abruptly in time puts
// away from itself stays at the floor of the measurement at every taper width
// and at every hop this file tries, which is an eighth, a quarter and a half
// of the window. The fall itself takes less than one window with no taper at
// all, and the taper lengthens it rather than smoothing it. What the time fade
// controls is reach, and that is what gets asserted instead.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "SpectralEdit.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <string>
#include <vector>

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

static constexpr double pi = 3.14159265358979323846;
static constexpr double rate = 48000.0;
static constexpr int fftSize = 2048;

//==============================================================================
/** Runs a clip through an analysis, one edit and a resynthesis, which is what
    the editor will do to a selection. */
static std::vector<float> edited (const std::vector<float>& input, const SpectralRegion& region)
{
    Spectrogram spectrogram;
    spectrogram.prepare (fftSize, fftSize / 4, rate);
    spectrogram.analyse (input.data(), (int) input.size());
    applySpectralRegion (spectrogram, region);

    std::vector<float> output (input.size(), 0.0f);
    spectrogram.synthesise (output.data(), (int) input.size());

    return output;
}

/** The energy a signal carries between two frequencies, by analysing it and
    totalling the bins that fall in the band.

    The frames at either end are left out. A test tone that simply stops at the
    end of the buffer is a step, and a step has energy everywhere, so those
    frames carry a wideband click that has nothing to do with the edit being
    measured and would sit in the band at about fifty decibels down: loud
    enough to be mistaken for an edit that did not work. */
static double bandEnergy (const std::vector<float>& signal, double low, double high)
{
    Spectrogram spectrogram;
    spectrogram.prepare (fftSize, fftSize / 4, rate);
    spectrogram.analyse (signal.data(), (int) signal.size());

    // One analysis window either side, in frames.
    const int margin = fftSize / (fftSize / 4);

    double total = 0.0;

    for (int f = margin; f < spectrogram.getNumFrames() - margin; ++f)
    {
        const auto* bins = spectrogram.frame (f);

        for (int b = 0; b < spectrogram.getNumBins(); ++b)
        {
            const double hertz = spectrogram.binToHertz (b);

            if (hertz >= low && hertz <= high)
                total += std::norm (bins[b]);
        }
    }

    return total;
}

/** Hands a value back as something the optimiser cannot see through.

    Needed wherever a check feeds a number into arithmetic that would be
    undefined if the code under test were wrong. A compiler is free to
    evaluate undefined behaviour at compile time and is under no obligation to
    reproduce what the processor would do at run time, so a literal can make a
    broken function look sound. */
static double runtime (double value)
{
    volatile double held = value;

    return held;
}

static double decibels (double ratio)
{
    return 10.0 * std::log10 (std::max (ratio, 1.0e-30));
}

static std::vector<float> tone (int length, double hertz, double amplitude)
{
    std::vector<float> signal ((size_t) length);

    for (int i = 0; i < length; ++i)
        signal[(size_t) i] = (float) (amplitude * std::sin (2.0 * pi * hertz * (double) i / rate));

    return signal;
}

//==============================================================================
static void aTaperedEdgeRingsFarLessThanAHardOne()
{
    const int length = 16384;
    const int impulseAt = length / 2;

    std::vector<float> impulse ((size_t) length, 0.0f);
    impulse[(size_t) impulseAt] = 1.0f;

    double previous = -1.0e30;
    double hard = 0.0, tapered = 0.0;

    for (double fade : { 0.0, 100.0, 200.0, 400.0 })
    {
        SpectralRegion region;
        region.startSeconds = -1.0;
        region.endSeconds = 10.0;
        region.timeFadeSeconds = 0.0;
        region.lowHertz = 2000.0;
        region.highHertz = 6000.0;
        region.gain = 0.0;
        region.frequencyFadeHertz = fade;

        const auto output = edited (impulse, region);

        double core = 0.0, ringing = 0.0;

        for (int i = 0; i < length; ++i)
        {
            const double energy = (double) output[(size_t) i] * (double) output[(size_t) i];

            if (std::abs (i - impulseAt) <= fftSize / 8)
                core += energy;
            else
                ringing += energy;
        }

        const double below = decibels (core / std::max (ringing, 1.0e-30));

        std::printf ("    %4.0f Hz of taper: ringing %.1f dB below the impulse\n", fade, below);

        // Wider tapers ring less, every step of the way. A single pair of
        // numbers could be a coincidence; a monotonic run of them is the
        // mechanism.
        check (below > previous, "a taper of " + std::to_string ((int) fade)
                                 + " Hz rang more than the narrower one before it");
        previous = below;

        if (fade == 0.0)
            hard = below;

        if (fade == 200.0)
            check (below > 48.5, "200 Hz of taper rang only " + std::to_string (below)
                                 + " dB below the impulse, where a raised cosine edge measures 51.9 "
                                   "and a squared one measures 45.4");

        if (fade == 400.0)
        {
            tapered = below;

            check (below > 63.0, "400 Hz of taper rang only " + std::to_string (below)
                                 + " dB below the impulse, where a raised cosine edge measures 66.7 "
                                   "and a straight line measures 55.4");
        }
    }

    // Thirty rather than twenty five: a straight line manages 21.9 and a
    // squared raised cosine 28.8, and both of those are the shape being ruled
    // out rather than a worse version of the right one.
    check (tapered - hard > 30.0, "tapering the edge only improved the ringing by "
                                  + std::to_string (tapered - hard) + " dB");
}

static void whatIsCoveredGoesAndWhatIsNotStays()
{
    const int length = 24000;

    std::vector<float> both ((size_t) length);
    const auto low = tone (length, 1000.0, 0.5);
    const auto high = tone (length, 5000.0, 0.5);

    for (int i = 0; i < length; ++i)
        both[(size_t) i] = low[(size_t) i] + high[(size_t) i];

    SpectralRegion region;
    region.startSeconds = -1.0;
    region.endSeconds = 10.0;
    region.timeFadeSeconds = 0.0;
    region.lowHertz = 4500.0;
    region.highHertz = 5500.0;
    region.gain = 0.0;
    region.frequencyFadeHertz = 200.0;

    const auto output = edited (both, region);

    const double removedBefore = bandEnergy (both, 4800.0, 5200.0);
    const double removedAfter = bandEnergy (output, 4800.0, 5200.0);
    const double keptBefore = bandEnergy (both, 800.0, 1200.0);
    const double keptAfter = bandEnergy (output, 800.0, 1200.0);

    const double removal = decibels (removedAfter / removedBefore);
    const double damage = decibels (keptAfter / keptBefore);

    std::printf ("    the covered tone fell %.1f dB, the one next to it moved %.3f dB\n",
                 removal, damage);

    check (removal < -60.0, "the tone inside the region only fell " + std::to_string (-removal) + " dB");
    check (std::fabs (damage) < 0.05, "the tone outside the region moved by "
                                      + std::to_string (damage) + " dB");
}

static void anEditStaysInsideItsOwnStretchOfTime()
{
    const int length = 48000;
    const auto input = tone (length, 2000.0, 0.5);

    SpectralRegion region;
    region.startSeconds = 0.4;
    region.endSeconds = 0.6;
    region.timeFadeSeconds = 0.02;
    region.lowHertz = 0.0;
    region.highHertz = 24000.0;
    region.gain = 0.0;
    region.frequencyFadeHertz = 0.0;

    const auto output = edited (input, region);

    // Outside the region, plus its fade, plus the half window either side that
    // any frame touching the region reaches into.
    const int safe = (int) (0.1 * rate);
    const int first = (int) (0.4 * rate) - safe;
    const int last = (int) (0.6 * rate) + safe;

    double outside = 0.0;

    for (int i = 0; i < length; ++i)
        if (i < first || i > last)
            outside = std::max (outside, std::fabs ((double) output[(size_t) i] - (double) input[(size_t) i]));

    double inside = 0.0;

    for (int i = (int) (0.45 * rate); i < (int) (0.55 * rate); ++i)
        inside = std::max (inside, std::fabs ((double) output[(size_t) i]));

    std::printf ("    outside the edit the signal moved by %.2e, inside it %.2e remains\n",
                 outside, inside);

    check (outside < 1.0e-4, "material outside the edited stretch moved by " + std::to_string (outside));
    check (inside < 1.0e-3, "the edited stretch still carries " + std::to_string (inside));
}

static void aGainOfOneChangesNothing()
{
    const int length = 8000;
    const auto input = tone (length, 3000.0, 0.6);

    SpectralRegion region;
    region.startSeconds = 0.0;
    region.endSeconds = 0.1;
    region.lowHertz = 2000.0;
    region.highHertz = 4000.0;
    region.gain = 1.0;
    region.timeFadeSeconds = 0.05;
    region.frequencyFadeHertz = 500.0;

    const auto output = edited (input, region);

    double worst = 0.0;

    for (int i = 0; i < length; ++i)
        worst = std::max (worst, std::fabs ((double) output[(size_t) i] - (double) input[(size_t) i]));

    check (worst < 1.0e-5, "a region asking for no change moved the signal by " + std::to_string (worst));
}

static void theRampIsSmoothAndGoesTheRightWay()
{
    const double low = 100.0, high = 200.0, fade = 50.0;

    check (std::fabs (spectralRegionCoverage (150.0, low, high, fade) - 1.0) < 1.0e-12,
           "the middle of a region is not fully covered");
    check (std::fabs (spectralRegionCoverage (low, low, high, fade) - 1.0) < 1.0e-12,
           "the edge of a region is not fully covered");
    check (spectralRegionCoverage (low - fade, low, high, fade) == 0.0,
           "the far end of the fade is not clear of the region");
    check (spectralRegionCoverage (low - fade - 1.0, low, high, fade) == 0.0,
           "something beyond the fade is still covered");
    check (spectralRegionCoverage (1000.0, low, high, fade) == 0.0, "a long way away is still covered");

    // Monotonic across the fade, and with no step anywhere along it, which is
    // the whole reason for a raised cosine rather than a straight line or a
    // switch.
    double previous = 0.0;

    for (int i = 0; i <= 500; ++i)
    {
        const double x = low - fade + fade * (double) i / 500.0;
        const double c = spectralRegionCoverage (x, low, high, fade);

        check (c >= previous - 1.0e-12, "the ramp into a region goes backwards at " + std::to_string (x));
        check (c - previous < 0.02, "the ramp into a region steps by " + std::to_string (c - previous)
                                    + " at " + std::to_string (x));
        previous = c;
    }

    check (std::fabs (previous - 1.0) < 1.0e-9, "the ramp does not reach the region it leads into");

    // A region given back to front is the same region. Somebody dragging a box
    // upwards and to the left produces one on every other attempt.
    check (std::fabs (spectralRegionCoverage (150.0, high, low, fade) - 1.0) < 1.0e-12,
           "a region given back to front is not the same region");

    // With no fade asked for, the mask is the box and nothing outside it.
    check (spectralRegionCoverage (99.0, low, high, 0.0) == 0.0, "a region with no fade bled outside itself");
    check (spectralRegionCoverage (150.0, low, high, 0.0) == 1.0, "a region with no fade lost its middle");

    // And its own edges, which only a region with no fade can get wrong: with a
    // fade the edge falls through into the ramp at a distance of nothing and
    // comes back fully covered anyway, so the inclusive comparison is load
    // bearing at exactly one setting. A spectral selection that snaps to the
    // grid puts an edge on a bin centre or a frame time every time it is
    // dragged, which is the case that reaches this.
    check (spectralRegionCoverage (low, low, high, 0.0) == 1.0,
           "a region with no fade did not cover its own bottom edge");
    check (spectralRegionCoverage (high, low, high, 0.0) == 1.0,
           "a region with no fade did not cover its own top edge");

    // A position that is not a number is untouched, which is the reason the
    // comparison against the fade is written in the negative. Checked on the
    // ramp directly because nothing reaching it through `applySpectralRegion`
    // can get there: a frame time and a bin frequency are always numbers, and
    // a box with an edge that is not a number is refused above. This is a
    // public function and its comment makes the claim, so the claim is pinned
    // here rather than left to the one caller that cannot exercise it.
    const double notANumber = std::nan ("");

    check (spectralRegionCoverage (notANumber, low, high, fade) == 0.0,
           "a position that is not a number is covered rather than left alone");
    check (spectralRegionCoverage (notANumber, low, high, 0.0) == 0.0,
           "a position that is not a number is covered by a region with no fade");
    check (regionGainAt (SpectralRegion(), notANumber, notANumber) == 1.0,
           "a point of the plane that is not a number is edited rather than left alone");
}

static void thePhaseIsLeftWhereItWasFound()
{
    const int length = 8000;
    const auto input = tone (length, 3000.0, 0.6);

    Spectrogram before, after;
    before.prepare (fftSize, fftSize / 4, rate);
    after.prepare (fftSize, fftSize / 4, rate);
    before.analyse (input.data(), length);
    after.analyse (input.data(), length);

    SpectralRegion region;
    region.startSeconds = -1.0;
    region.endSeconds = 10.0;
    region.timeFadeSeconds = 0.0;
    region.lowHertz = 2500.0;
    region.highHertz = 3500.0;
    region.gain = 0.25;
    region.frequencyFadeHertz = 300.0;

    applySpectralRegion (after, region);

    double worst = 0.0;

    for (int f = 0; f < after.getNumFrames(); ++f)
    {
        const auto* was = before.frame (f);
        const auto* is = after.frame (f);

        for (int b = 0; b < after.getNumBins(); ++b)
        {
            // Only where there was something to have a phase. An empty bin's
            // angle is noise.
            if (std::abs (was[b]) < 1.0e-6)
                continue;

            double turn = std::arg (is[b]) - std::arg (was[b]);

            while (turn > pi) turn -= 2.0 * pi;
            while (turn < -pi) turn += 2.0 * pi;

            worst = std::max (worst, std::fabs (turn));
        }
    }

    check (worst < 1.0e-9, "an edit turned the phase by " + std::to_string (worst) + " radians");
}

static void regionsOffTheEndOfTheWorldAreHarmless()
{
    const int length = 4000;
    const auto input = tone (length, 1000.0, 0.5);

    const double nan = std::nan ("");
    const double huge = 1.0e300;

    SpectralRegion regions[6];

    // Entirely before the clip.
    regions[0] = { -50.0, -40.0, 100.0, 200.0, 0.0, 0.01, 10.0 };
    // Entirely after it.
    regions[1] = { 900.0, 1000.0, 100.0, 200.0, 0.0, 0.01, 10.0 };
    // Below direct current.
    regions[2] = { 0.0, 0.1, -5000.0, -1000.0, 0.0, 0.01, 10.0 };
    // Above Nyquist.
    regions[3] = { 0.0, 0.1, 40000.0, 90000.0, 0.0, 0.01, 10.0 };
    // Numbers no scale should ever produce, but a divide by a zoom level of
    // zero will.
    regions[4] = { -huge, huge, -huge, huge, 1.0, huge, huge };
    regions[5] = { nan, nan, nan, nan, nan, nan, nan };

    for (int i = 0; i < 6; ++i)
    {
        const auto output = edited (input, regions[i]);

        double worst = 0.0;

        for (int s = 0; s < length; ++s)
        {
            check (std::isfinite (output[(size_t) s]), "region " + std::to_string (i)
                                                       + " produced something that is not finite");
            worst = std::max (worst, std::fabs ((double) output[(size_t) s] - (double) input[(size_t) s]));
        }

        check (worst < 1.0e-4, "region " + std::to_string (i) + ", which reaches nothing inside the clip, "
                               "moved the signal by " + std::to_string (worst));
    }
}

static void severalRegionsStack()
{
    const int length = 24000;

    std::vector<float> three ((size_t) length);
    const auto a = tone (length, 1000.0, 0.3);
    const auto b = tone (length, 5000.0, 0.3);
    const auto c = tone (length, 9000.0, 0.3);

    for (int i = 0; i < length; ++i)
        three[(size_t) i] = a[(size_t) i] + b[(size_t) i] + c[(size_t) i];

    std::vector<SpectralRegion> regions;

    for (double centre : { 5000.0, 9000.0 })
    {
        SpectralRegion region;
        region.startSeconds = -1.0;
        region.endSeconds = 10.0;
        region.timeFadeSeconds = 0.0;
        region.lowHertz = centre - 400.0;
        region.highHertz = centre + 400.0;
        region.gain = 0.0;
        region.frequencyFadeHertz = 200.0;
        regions.push_back (region);
    }

    Spectrogram spectrogram;
    spectrogram.prepare (fftSize, fftSize / 4, rate);
    spectrogram.analyse (three.data(), length);
    applySpectralRegions (spectrogram, regions);

    std::vector<float> output ((size_t) length, 0.0f);
    spectrogram.synthesise (output.data(), length);

    check (decibels (bandEnergy (output, 4800.0, 5200.0) / bandEnergy (three, 4800.0, 5200.0)) < -60.0,
           "the first of two regions did not take its tone out");
    check (decibels (bandEnergy (output, 8800.0, 9200.0) / bandEnergy (three, 8800.0, 9200.0)) < -60.0,
           "the second of two regions did not take its tone out");
    check (std::fabs (decibels (bandEnergy (output, 800.0, 1200.0) / bandEnergy (three, 800.0, 1200.0))) < 0.05,
           "two regions between them damaged the tone neither of them covered");
}

//==============================================================================
/** The amount the repair actually takes off, which is the number the person
    using it set.

    `gain` is documented as a linear multiplier on the magnitude, and every
    check above used a gain of nothing or a gain of one. Those are exactly the
    two values where reading an amplitude as a power, or a power as an
    amplitude, makes no difference at all: zero squared is zero and one
    squared is one. So a repair asked for a quarter and delivering a sixteenth
    passed this whole file, and a quarter against a sixteenth is the
    difference between a cough pushed under the music and a hole where the
    room used to be.

    Checked twice over, because the two say different things. Where the region
    fully covers the plane the multiplier has to be the gain itself and
    nothing like it. And a tone sitting inside the region has to come back
    through an analysis and a resynthesis at exactly the decibels that
    multiplier promises, which is what says the number reached the audio
    rather than only the arithmetic. */
static void theDepthAskedForIsTheDepthDelivered()
{
    const int length = 24000;
    const auto input = tone (length, 3000.0, 0.5);

    for (double gain : { 1.0, 0.5, 0.25, 0.125, 0.03125, 2.0 })
    {
        SpectralRegion region;
        region.startSeconds = -1.0;
        region.endSeconds = 10.0;
        region.timeFadeSeconds = 0.0;
        region.lowHertz = 2000.0;
        region.highHertz = 4000.0;
        region.gain = gain;
        region.frequencyFadeHertz = 200.0;

        const double multiplier = regionGainAt (region, 1.0, 3000.0);

        check (std::fabs (multiplier - gain) < 1.0e-12,
               "a region asking for a gain of " + std::to_string (gain)
               + " offers a multiplier of " + std::to_string (multiplier)
               + " where it fully covers the plane");

        // The same figure measured off the audio, as decibels of energy, which
        // is twice the decibels of a magnitude.
        const auto output = edited (input, region);

        const double moved = decibels (bandEnergy (output, 2800.0, 3200.0)
                                       / bandEnergy (input, 2800.0, 3200.0));
        const double promised = 20.0 * std::log10 (gain);

        std::printf ("    a gain of %-8.5f asks for %+7.2f dB and the audio moved %+7.2f dB\n",
                     gain, promised, moved);

        check (std::fabs (moved - promised) < 0.05,
               "a region asking for " + std::to_string (promised) + " dB moved the audio by "
               + std::to_string (moved) + " dB");
    }
}

//==============================================================================
/** The two ramps meet as a product, which is the claim the comment above them
    makes and the reason the mask is smooth diagonally as well as along each
    axis.

    Taking the smaller of the two is the obvious alternative and the one
    somebody would write from the words "inside both". It agrees with the
    product everywhere either ramp is fully open, which is every edge of the
    box, and differs only in the four corners where the two ramps cross. So
    nothing that walks an edge can tell them apart, and nothing above here
    does anything else.

    Two properties separate them. A product is separable: the ratio between
    the mask at two frequencies is the same whatever the time, because the
    time ramp is a common factor. Neither the smaller nor the larger of the
    two is. And the smaller of the two has a crease where the two ramps are
    equal, which is a discontinuity in the first derivative, and a corner in
    the mask rings for the same reason a step does, only more quietly.

    The crease has to be looked for across the line where the ramps cross and
    not along it. Walked along it both ramps are equal, so the smaller of the
    two is one of them and perfectly smooth; it is the path that takes one
    ramp up while the other comes down that turns the corner. */
static void theTwoRampsMeetAsAProduct()
{
    SpectralRegion region;
    region.startSeconds = 1.0;
    region.endSeconds = 2.0;
    region.timeFadeSeconds = 0.5;
    region.lowHertz = 1000.0;
    region.highHertz = 2000.0;
    region.frequencyFadeHertz = 500.0;
    region.gain = 0.0;

    // A gain of nothing makes the multiplier one minus the coverage, so the
    // coverage is read straight back out of it.
    auto coverage = [&region] (double seconds, double hertz)
    {
        return 1.0 - regionGainAt (region, seconds, hertz);
    };

    // Separability. Both of these times sit inside the time fade, so the time
    // ramp is part open at each of them, which is where the difference lives.
    const double inner = region.startSeconds - region.timeFadeSeconds * 0.25;
    const double outer = region.startSeconds - region.timeFadeSeconds * 0.75;

    for (double hertz : { 700.0, 800.0, 900.0, 2100.0, 2300.0, 2400.0 })
    {
        const double a = coverage (inner, hertz) / coverage (inner, 1500.0);
        const double b = coverage (outer, hertz) / coverage (outer, 1500.0);

        check (std::fabs (a - b) < 1.0e-12,
               "the mask at " + std::to_string (hertz) + " Hz is " + std::to_string (a)
               + " of its covered value at one time and " + std::to_string (b)
               + " at another, so the two ramps are not a product");
    }

    // No crease across the line where the ramps cross: the time ramp opens as
    // the frequency ramp closes, so the two are equal halfway along.
    const int steps = 2000;
    std::vector<double> along ((size_t) steps + 1);

    for (int i = 0; i <= steps; ++i)
    {
        const double u = (double) i / (double) steps;

        along[(size_t) i] = coverage (region.startSeconds - region.timeFadeSeconds * (1.0 - u),
                                      region.lowHertz - region.frequencyFadeHertz * u);
    }

    double worst = 0.0;

    for (int i = 1; i < steps; ++i)
        worst = std::max (worst, std::fabs (along[(size_t) (i + 1)]
                                            - 2.0 * along[(size_t) i]
                                            + along[(size_t) (i - 1)]));

    std::printf ("    the worst second difference across the crossing is %.2e\n", worst);

    // A product of two raised cosines has a bounded second derivative, so over
    // a step of one two thousandth its second difference is of order 1e-6. A
    // crease is a first derivative that jumps by a finite amount in one step,
    // which is three orders of magnitude more: the smaller of the two measures
    // 1.6e-3 here.
    check (worst < 1.0e-4, "the mask turns a corner where the two ramps cross, by "
                           + std::to_string (worst));
}

//==============================================================================
/** The bounds in `applySpectralRegion` only decide which frames and bins are
    worth visiting. What each one is multiplied by is decided by `regionGainAt`
    from the frame's own time and the bin's own frequency, and that returns one
    outside the region and its fade. The comment above those bounds says
    exactly that, and if it is true then the mask that was applied equals
    `regionGainAt` over the WHOLE plane and not merely inside the range the
    bounds chose to walk.

    That is the property, and it is worth having as one check rather than as
    eight. Every way of getting the bounds wrong lands here: a fade added where
    it should be taken off, a near edge rounded up instead of down, a loop
    stopping one short, a negative fade left unclamped before the bounds are
    taken. Each of those leaves frames or bins at the edge of a fade unvisited,
    where the mask should have been a hair under one and is exactly one
    instead. Each is worth a fraction of a decibel on its own, which is why
    none of them can be found in the audio, and each is a hard edge in a mask
    whose whole purpose is not having one.

    Randomised over sizes, hops, rates and regions, because the awkward cases
    are the ones nobody would think to write down: a fade that lands between
    two bins, a region that starts before the clip and ends inside it, a top
    edge above Nyquist, a box dragged back to front. */
static void theBoundsOnlyDecideWhatIsVisited()
{
    std::mt19937 rng (20261229);
    std::uniform_real_distribution<double> unit (0.0, 1.0);

    const double rates[] = { 44100.0, 48000.0, 96000.0 };
    const int sizes[] = { 256, 512, 2048 };

    double worst = 0.0;
    int worstTrial = -1;

    for (int trial = 0; trial < 240; ++trial)
    {
        const double sampleRate = rates[trial % 3];
        const int size = sizes[(trial / 3) % 3];
        const int hop = size / (2 + (trial % 3));

        const int length = 600 + (int) (unit (rng) * 3000.0);
        std::vector<float> input ((size_t) length);

        for (int i = 0; i < length; ++i)
            input[(size_t) i] = (float) (0.4 * std::sin (2.0 * pi * 700.0 * (double) i / sampleRate)
                                          + 0.2 * std::sin (2.0 * pi * 5300.0 * (double) i / sampleRate));

        Spectrogram was, is;
        was.prepare (size, hop, sampleRate);
        is.prepare (size, hop, sampleRate);
        was.analyse (input.data(), length);
        is.analyse (input.data(), length);

        const double span = (double) length / sampleRate;

        SpectralRegion region;
        region.startSeconds = (unit (rng) * 1.6 - 0.3) * span;
        region.endSeconds = region.startSeconds + unit (rng) * span;
        region.lowHertz = (unit (rng) * 1.2 - 0.1) * sampleRate * 0.5;
        region.highHertz = region.lowHertz + unit (rng) * sampleRate * 0.3;
        region.gain = unit (rng) < 0.2 ? 0.0 : unit (rng);
        region.timeFadeSeconds = unit (rng) * 0.3 * span;
        region.frequencyFadeHertz = unit (rng) * sampleRate * 0.05;

        // Every seventh one asks for a fade below nothing, which a fader
        // dragged past its own bottom gives. Both the bounds and the mask have
        // to read that as no fade, and they clamp it separately, so a fade
        // left unclamped in one of them narrows the walk inside the box it was
        // drawn as and leaves part of the box unedited.
        if (trial % 7 == 0)
        {
            region.timeFadeSeconds = -region.timeFadeSeconds;
            region.frequencyFadeHertz = -region.frequencyFadeHertz;
        }

        // Every fifth one handed over back to front, which is what a box
        // dragged up and to the left produces.
        if (trial % 5 == 0)
        {
            std::swap (region.startSeconds, region.endSeconds);
            std::swap (region.lowHertz, region.highHertz);
        }

        applySpectralRegion (is, region);

        for (int f = 0; f < is.getNumFrames(); ++f)
        {
            const double seconds = is.frameToSeconds (f);
            const auto* before = was.frame (f);
            const auto* after = is.frame (f);

            for (int b = 0; b < is.getNumBins(); ++b)
            {
                const double magnitude = std::abs (before[b]);

                // An empty bin cannot report what it was multiplied by.
                if (magnitude < 1.0e-12)
                    continue;

                const double applied = std::abs (after[b]) / magnitude;
                const double wanted = regionGainAt (region, seconds, is.binToHertz (b));
                const double error = std::fabs (applied - wanted);

                if (error > worst)
                {
                    worst = error;
                    worstTrial = trial;
                }
            }
        }
    }

    std::printf ("    over 240 regions the applied mask differs from regionGainAt by at most %.2e\n",
                 worst);

    check (worst < 1.0e-9, "the mask that reached the frames differs from the one regionGainAt asks "
                           "for by " + std::to_string (worst) + ", worst at trial "
                           + std::to_string (worstTrial));
}

//==============================================================================
/** A position that ran off one end clamps to that end, and not to the other.

    `toIndex` is the one place in this header that turns a double somebody
    dragged into an index, and the comment above it is right that converting a
    double outside the range of an int is undefined behaviour rather than a
    large int. What is worth knowing is that running the suite cannot find that
    particular undefined behaviour: GCC leaves float to int conversion checking
    out of `-fsanitize=undefined`, and out of `-fno-sanitize-recover` with it,
    so the conversion quietly yields the most negative int and the sanitizers
    say nothing at all. Every other kind of breakage in this header is caught
    by running it. This one has to be asserted.

    What separates clamping before the conversion from clamping after it is
    which end a runaway position lands on. Clamped before, a region above
    Nyquist reaches the top bin, which is the one it ran past. Clamped after,
    the conversion has already turned it into the most negative int and it
    lands on bin zero, at the other end of the spectrum, which is a repair
    applied somewhere else entirely. */
static void aPositionOffTheEndClampsToTheEndItRanPast()
{
    // Every position here goes through `runtime` first, and that is not
    // decoration. Written as a literal, the clamp-after-the-conversion version
    // of this function is folded by the compiler, which evaluates the
    // undefined conversion itself, saturates it, and arrives at the right
    // answer. The first version of this check passed literals and reported
    // that breakage as surviving: it was testing the constant folder and not
    // the function. In the studio a position is always a runtime value,
    // because it comes from a time or a frequency somebody dragged.
    const double notANumber = runtime (std::nan (""));

    check (SpectralEditDetail::toIndex (runtime (1.0e300), 1025) == 1024,
           "a position far above the last bin does not clamp to the last bin");
    check (SpectralEditDetail::toIndex (runtime (1.0e18), 1025) == 1024,
           "a position past the range of an int does not clamp to the last bin");
    check (SpectralEditDetail::toIndex (runtime (-1.0e300), 1025) == 0,
           "a position far below the first bin does not clamp to the first");
    check (SpectralEditDetail::toIndex (notANumber, 1025) == 0,
           "a position that is not a number does not clamp to the first bin");
    check (SpectralEditDetail::toIndex (runtime (3.7), 1025) == 3,
           "a position inside the range is not taken to the bin it falls in");
    check (SpectralEditDetail::toIndex (runtime (0.0), 1025) == 0, "the first bin is not reachable");
    check (SpectralEditDetail::toIndex (runtime (1024.0), 1025) == 1024, "the last bin is not reachable");
    check (SpectralEditDetail::toIndex (runtime (5.0), 0) == 0,
           "an empty container does not give a zero index");
    check (SpectralEditDetail::toIndex (runtime (5.0), 1) == 0,
           "a container of one does not give a zero index");

    // In range for anything at all, which is what keeps the walk inside the
    // frame store, and on the correct side when it runs off one.
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> wide (-1.0e12, 1.0e12);

    for (int i = 0; i < 20000; ++i)
    {
        const int count = 1 + (int) (rng() % 4096u);
        const double position = runtime (i % 7 == 0 ? wide (rng) * 1.0e290 : wide (rng));
        const int index = SpectralEditDetail::toIndex (position, count);

        if (index < 0 || index >= count)
        {
            fail ("toIndex gave " + std::to_string (index) + " for a container of "
                  + std::to_string (count));
            break;
        }

        if (position > (double) count && index != count - 1)
        {
            fail ("toIndex gave " + std::to_string (index) + " for a position of "
                  + std::to_string (position) + " past the end of a container of "
                  + std::to_string (count) + ", which is the wrong end to land on");
            break;
        }
    }
}

//==============================================================================
/** What the time fade really buys, which is not what the header used to say.

    The argument for tapering across frequency is measured at the top of this
    file and it holds: a band switched off with its neighbours left at full
    level rings for the whole analysis window, and 400 Hz of taper is worth 33
    dB of it. The argument for tapering across time was written as the same
    argument a quarter turn round, and it is not, because weighted overlap-add
    has already made it.

    A bin that is on in one frame and off in the next cannot be a step in the
    output. Every output sample is a sum of the frames whose windows reach it,
    four of them at the default hop, each tapered by the synthesis window, so
    the fastest a bin's contribution can change is a window length however
    abruptly the mask switches. The transition is a raised cosine before
    anybody asks for one.

    So this measures the absence rather than the presence. A tone with a band
    taken out over a stretch of time puts no more energy away from itself with
    no taper at all than the unedited tone carries, at either end of the range
    of hops this class allows, and the fall into the edit never comes back up.
    What the time fade does control is reach: how far either side of the box
    the repair starts pulling the material down, in seconds, which is why it is
    in seconds. */
static void theTimeFadeReachesRatherThanSmooths()
{
    const int length = 48000;
    const auto input = tone (length, 2000.0, 0.5);

    const double inBand = bandEnergy (input, 1800.0, 2200.0);
    const double floorEnergy = bandEnergy (input, 4000.0, 20000.0);

    for (int hop : { fftSize / 8, fftSize / 4, fftSize / 2 })
    {
        auto run = [&input, hop] (double timeFade)
        {
            SpectralRegion region;
            region.startSeconds = 0.4;
            region.endSeconds = 0.6;
            region.timeFadeSeconds = timeFade;
            region.lowHertz = 1800.0;
            region.highHertz = 2200.0;
            region.frequencyFadeHertz = 100.0;
            region.gain = 0.0;

            Spectrogram spectrogram;
            spectrogram.prepare (fftSize, hop, rate);
            spectrogram.analyse (input.data(), (int) input.size());
            applySpectralRegion (spectrogram, region);

            std::vector<float> output (input.size(), 0.0f);
            spectrogram.synthesise (output.data(), (int) input.size());

            return output;
        };

        for (double timeFade : { 0.0, 0.02, 0.08 })
        {
            const auto output = run (timeFade);
            const double spray = bandEnergy (output, 4000.0, 20000.0);

            std::printf ("    hop %4d, %2.0f ms of time taper: spray %.1f dB, the unedited tone's "
                         "own leakage %.1f dB\n",
                         hop, timeFade * 1000.0,
                         decibels (spray / inBand), decibels (floorEnergy / inBand));

            check (spray <= floorEnergy * 1.05,
                   "a time taper of " + std::to_string (timeFade) + " at a hop of "
                   + std::to_string (hop) + " put more energy away from the tone than the "
                     "unedited tone carries, so a time edge does spray after all and the header's "
                     "account of this is wrong in the other direction");

            // The fall into the edit never comes back up, which is the property
            // a click would break. Read as a peak per cycle of the tone, 24
            // samples at 2 kHz, so a reversal is the envelope reversing and not
            // the waveform coming back round.
            double previous = 1.0e30, worstRise = 0.0;

            for (int i = (int) (0.30 * rate); i + 24 < (int) (0.48 * rate); i += 24)
            {
                double peak = 0.0;

                for (int k = 0; k < 24; ++k)
                    peak = std::max (peak, std::fabs ((double) output[(size_t) (i + k)]));

                worstRise = std::max (worstRise, peak - previous);
                previous = peak;
            }

            check (worstRise < 1.0e-3, "the fall into an edit with "
                                       + std::to_string (timeFade) + " of taper comes back up by "
                                       + std::to_string (worstRise));
        }

        // How long the fall takes, which is the figure the header used to state
        // as "about thirty milliseconds whatever the fade is set to". It is
        // neither of those: it is under a window length with no taper, and the
        // taper lengthens it. Both halves are asserted here because the number
        // was in a comment with nothing measuring it.
        double previousFall = 0.0;

        for (double timeFade : { 0.0, 0.02, 0.08 })
        {
            const auto output = run (timeFade);

            double from = -1.0, to = -1.0;

            for (int i = (int) (0.30 * rate); i + 24 < (int) (0.60 * rate); i += 24)
            {
                double peak = 0.0;

                for (int k = 0; k < 24; ++k)
                    peak = std::max (peak, std::fabs ((double) output[(size_t) (i + k)]));

                // The tone sits at 0.5, so these are nine tenths and one tenth
                // of what was there before the edit took hold.
                if (from < 0.0 && peak < 0.45)
                    from = (double) i / rate;

                if (to < 0.0 && peak < 0.05)
                    to = (double) i / rate;
            }

            const double fall = (to - from) * 1000.0;

            std::printf ("    hop %4d, %2.0f ms of time taper: the fall takes %.1f ms\n",
                         hop, timeFade * 1000.0, fall);

            check (from > 0.0 && to > from, "the edit at a taper of " + std::to_string (timeFade)
                                            + " never fell from nine tenths to one tenth");

            if (timeFade == 0.0)
                check (fall < 1000.0 * (double) fftSize / rate,
                       "with no time taper at all the fall takes " + std::to_string (fall)
                       + " ms, which is longer than the " + std::to_string (1000.0 * (double) fftSize / rate)
                       + " ms window that is supposed to be setting it");

            check (fall > previousFall, "a time taper of " + std::to_string (timeFade)
                                        + " did not lengthen the fall, which is what it is for");
            previousFall = fall;
        }
    }

    // And what the fade does do. The earliest time the mask takes anything off
    // at all has to be the start of the box less the fade, to the half
    // millisecond this walks in.
    auto firstBite = [] (double timeFade)
    {
        SpectralRegion region;
        region.startSeconds = 0.4;
        region.endSeconds = 0.6;
        region.timeFadeSeconds = timeFade;
        region.lowHertz = 1800.0;
        region.highHertz = 2200.0;
        region.frequencyFadeHertz = 100.0;
        region.gain = 0.0;

        for (int i = 0; i < 800; ++i)
        {
            const double seconds = (double) i * 0.0005;

            if (regionGainAt (region, seconds, 2000.0) < 1.0)
                return seconds;
        }

        return 1.0e30;
    };

    const double none = firstBite (0.0), some = firstBite (0.05), more = firstBite (0.15);

    std::printf ("    with no taper the mask first bites at %s, with 50 ms at %.4f s, "
                 "with 150 ms at %.4f s\n",
                 none > 1.0 ? "its own edge and not before" : "somewhere earlier", some, more);

    check (none > 0.3995, "a region with no time fade reaches back before its own start");
    check (std::fabs (some - 0.35) < 0.001, "50 ms of time fade does not start reaching 50 ms early");
    check (std::fabs (more - 0.25) < 0.001, "150 ms of time fade does not start reaching 150 ms early");
}

//==============================================================================
/** A degenerate drag cannot reach the audio.

    The check above covers a region whose every field is not a number, and that
    one never reaches the arithmetic the guards are written for:
    `std::max (0.0, nan)` is 0.0, so a fade that is not a number is a region
    with no fade and the early return takes it before any comparison matters.

    The case that does reach them is the realistic one, and it was missing. A
    fade is a setting and the box is a drag, so the fade is a perfectly good
    number while the box is the thing that came out of a divide by a zoom level
    of zero. Then the fade is positive, the distance to the region is not a
    number, and the guard that reads that comparison in the negative is the one
    thing between it and a NaN multiplied into somebody's recording. The same
    goes for a gain that is not a number, which has to be read as silence
    rather than passed on. */
static void aDegenerateDragCannotReachTheAudio()
{
    const int length = 4000;
    const auto input = tone (length, 1000.0, 0.5);
    const double notANumber = std::nan ("");

    std::vector<SpectralRegion> regions;

    // The box is not a number but the fades are the ones it ships with.
    SpectralRegion noTimes;
    noTimes.startSeconds = notANumber;
    noTimes.endSeconds = notANumber;
    noTimes.lowHertz = 500.0;
    noTimes.highHertz = 1500.0;
    regions.push_back (noTimes);

    SpectralRegion noFrequencies;
    noFrequencies.startSeconds = 0.0;
    noFrequencies.endSeconds = 0.05;
    noFrequencies.lowHertz = notANumber;
    noFrequencies.highHertz = notANumber;
    regions.push_back (noFrequencies);

    SpectralRegion neither;
    neither.startSeconds = notANumber;
    neither.endSeconds = notANumber;
    neither.lowHertz = notANumber;
    neither.highHertz = notANumber;
    regions.push_back (neither);

    // One edge of the box only, which is what half a drag gives, and which used
    // to be the case this header got wrong. The axis with an edge went on
    // building its ramp, so the mask climbed to within a ten thousandth of full
    // depth over the fade leading up to that edge and then dropped to nothing
    // the instant the position passed it. Both halves of that are faults: the
    // ramp is a repair applied to material nobody selected, and the drop is
    // precisely the step this file exists to keep out of one.
    SpectralRegion half;
    half.startSeconds = 0.01;
    half.endSeconds = notANumber;
    half.lowHertz = 500.0;
    half.highHertz = notANumber;
    regions.push_back (half);

    // The low edge missing is the half that matters more, and it is a different
    // fault rather than the mirror of the other one. With `low` not a number,
    // `x < low` is false for every x, so the distance is measured from the high
    // edge and goes NEGATIVE everywhere below it. The guard against a distance
    // past the fade does not fire on a negative distance, so t runs past one
    // without bound and the ramp becomes a comb: full depth every fade's width,
    // all the way down the axis. Measured against the header before this was
    // fixed, a box from a start that is not a number to 0.32 s took 72 per cent
    // of a tone off in the first millisecond of the clip, as a step.
    SpectralRegion noStart;
    noStart.startSeconds = notANumber;
    noStart.endSeconds = 0.05;
    noStart.lowHertz = 500.0;
    noStart.highHertz = 1500.0;
    regions.push_back (noStart);

    SpectralRegion noBottom;
    noBottom.startSeconds = 0.0;
    noBottom.endSeconds = 0.05;
    noBottom.lowHertz = notANumber;
    noBottom.highHertz = 1500.0;
    regions.push_back (noBottom);

    // Both halves of the guard, read off the mask rather than off the audio.
    // The audio cannot see all of this: a box missing its low frequency edge
    // collapses the walk to bin zero, because `std::min` propagates a NaN in
    // its first argument where `std::max` does not, and bin zero of a tone is
    // nearly empty. So the mask is swept directly, over a grid wide enough to
    // catch a comb as well as a ramp.
    {
        SpectralRegion missing[4];

        missing[0] = half;
        missing[1] = noStart;
        missing[2] = noBottom;

        missing[3].startSeconds = 0.01;
        missing[3].endSeconds = notANumber;
        missing[3].lowHertz = notANumber;
        missing[3].highHertz = 1500.0;

        double deepest = 0.0, worstStep = 0.0;

        for (int which = 0; which < 4; ++which)
        {
            for (int h = 0; h <= 200; ++h)
            {
                const double hertz = (double) h * 120.0;
                double previous = regionGainAt (missing[which], -0.05, hertz);

                for (int i = 1; i <= 1200; ++i)
                {
                    const double seconds = -0.05 + (double) i * 0.0001;
                    const double here = regionGainAt (missing[which], seconds, hertz);

                    worstStep = std::max (worstStep, std::fabs (here - previous));
                    deepest = std::max (deepest, 1.0 - here);
                    previous = here;
                }
            }
        }

        std::printf ("    a box with an edge missing cuts at most %.6f and steps by at most %.6f\n",
                     deepest, worstStep);

        check (deepest < 1.0e-12, "a box with an edge missing still cuts by "
                                  + std::to_string (deepest));
        check (worstStep < 1.0e-12, "a box with an edge missing steps by "
                                    + std::to_string (worstStep)
                                    + ", which is the artefact this file exists to avoid");
    }

    // An edge at infinity is NOT an edge that is missing, and the guard must
    // not catch it. A top edge of infinity is a region that reaches everything
    // above its bottom, which is what a selection dragged off the top of the
    // display means, and it has to go on working. Nothing pinned this, and
    // widening the guard from "not a number" to "not finite" survived the whole
    // file.
    const double forever = std::numeric_limits<double>::infinity();

    SpectralRegion toTheTop;
    toTheTop.startSeconds = -1.0;
    toTheTop.endSeconds = 10.0;
    toTheTop.lowHertz = 1000.0;
    toTheTop.highHertz = forever;
    toTheTop.gain = 0.5;
    toTheTop.frequencyFadeHertz = 100.0;

    check (std::fabs (regionGainAt (toTheTop, 1.0, 5000.0) - 0.5) < 1.0e-12,
           "a region whose top edge is infinity does not reach 5 kHz");
    check (std::fabs (regionGainAt (toTheTop, 1.0, 1.0e9) - 0.5) < 1.0e-12,
           "a region whose top edge is infinity does not reach a gigahertz");
    check (regionGainAt (toTheTop, 1.0, 500.0) == 1.0,
           "a region whose top edge is infinity reaches below its own bottom");

    SpectralRegion fromTheBottom = toTheTop;
    fromTheBottom.lowHertz = -forever;
    fromTheBottom.highHertz = 1000.0;

    check (std::fabs (regionGainAt (fromTheBottom, 1.0, 10.0) - 0.5) < 1.0e-12,
           "a region whose bottom edge is minus infinity does not reach 10 Hz");
    check (regionGainAt (fromTheBottom, 1.0, 5000.0) == 1.0,
           "a region whose bottom edge is minus infinity reaches above its own top");

    for (size_t i = 0; i < regions.size(); ++i)
    {
        const auto output = edited (input, regions[i]);

        double worst = 0.0;

        for (int s = 0; s < length; ++s)
        {
            check (std::isfinite (output[(size_t) s]),
                   "a box that is not a number, with the fades it ships with, put something that "
                   "is not finite into the audio (region " + std::to_string (i) + ")");
            worst = std::max (worst, std::fabs ((double) output[(size_t) s] - (double) input[(size_t) s]));
        }

        check (worst < 1.0e-4, "a box that is not a number moved the signal by "
                               + std::to_string (worst) + " (region " + std::to_string (i) + ")");
    }

    // A gain that is not a number is silence and not a multiplier. The box is a
    // perfectly ordinary one, so the gain is the only thing in question.
    SpectralRegion nanGain;
    nanGain.startSeconds = 0.0;
    nanGain.endSeconds = 1.0;
    nanGain.lowHertz = 500.0;
    nanGain.highHertz = 1500.0;
    nanGain.gain = notANumber;

    check (regionGainAt (nanGain, 0.04, 1000.0) == 0.0,
           "a gain that is not a number is not taken as silence");

    const auto silenced = edited (input, nanGain);

    for (int s = 0; s < length; ++s)
        check (std::isfinite (silenced[(size_t) s]), "a gain that is not a number reached the audio");

    // And one below zero, which has no meaning as a multiplier on a magnitude.
    SpectralRegion negativeGain = nanGain;
    negativeGain.gain = -0.5;

    check (regionGainAt (negativeGain, 0.04, 1000.0) == 0.0, "a gain below zero is not taken as silence");
}

//==============================================================================
/** A spectrogram that reports itself unprepared is left alone.

    `prepare` reports a size or hop it cannot do by returning false and setting
    its own size to nothing, and it does that without clearing the frames it
    already holds. So a spectrogram that was prepared, analysed, and then
    prepared again at a size the transform cannot do still reports its old
    frame count and still hands out pointers into the old frame store, while
    the bin and frame positions this header would work out no longer describe
    that store at all. `isPrepared` is the only thing that tells those apart,
    which is why the walk asks it rather than only asking for a frame count. */
static void anUnpreparedSpectrogramIsLeftAlone()
{
    const int length = 4000;
    const auto input = tone (length, 1000.0, 0.5);

    Spectrogram spectrogram;
    check (spectrogram.prepare (fftSize, fftSize / 4, rate), "a sound size was refused");
    spectrogram.analyse (input.data(), length);

    // Bin 0 and not some bin in the middle. With `fftSize` set to nothing by
    // the failed prepare, `binToHertz` answers zero for every bin and
    // `hertzToBin` answers zero for every frequency, so an edit that got past
    // the guard would walk bin 0 of every frame and nothing else. A check that
    // read bin 42 reported that breakage as surviving.
    std::vector<double> was ((size_t) spectrogram.getNumBins());

    for (int b = 0; b < spectrogram.getNumBins(); ++b)
        was[(size_t) b] = std::abs (spectrogram.frame (4)[b]);

    check (was[0] > 1.0e-9, "the bin this check reads was already empty before it started");

    // 1000 is not a power of two, so this fails and leaves the frames where
    // they are while reporting that there is nothing prepared.
    check (! spectrogram.prepare (1000, 250, rate), "a size that is not a power of two was accepted");
    check (! spectrogram.isPrepared(), "a failed prepare still reports itself prepared");
    check (spectrogram.getNumFrames() > 0, "this check needs a failed prepare to keep its frames");

    SpectralRegion everything;
    everything.startSeconds = -1.0;
    everything.endSeconds = 10.0;
    everything.lowHertz = 0.0;
    everything.highHertz = 1.0e6;
    everything.gain = 0.0;

    applySpectralRegion (spectrogram, everything);

    for (int b = 0; b < spectrogram.getNumBins(); ++b)
        check (std::fabs (std::abs (spectrogram.frame (4)[b]) - was[(size_t) b]) < 1.0e-15,
               "an edit reached bin " + std::to_string (b)
               + " of a spectrogram that reports itself unprepared");
}

//==============================================================================
/** The defaults are the ones the comments argue for.

    The argument above `gain` is that removing all of the energy in a band
    leaves a hole, and that a hole in a broadband sound is as audible as the
    noise was, so the default pulls the region down by a known amount rather
    than taking it out. A default of nothing is the thing that paragraph exists
    to talk somebody out of, and it would arrive as a repair tool that leaves a
    silence where the room used to be. */
static void theDefaultsAreTheOnesTheCommentsArgueFor()
{
    const SpectralRegion fresh;

    check (fresh.gain > 0.0, "the default gain takes the band out entirely, which is the one thing "
                             "the comment above it argues against");
    check (fresh.gain < 1.0, "the default gain does nothing at all");
    check (fresh.timeFadeSeconds > 0.0, "a region ships with no time fade");
    check (fresh.frequencyFadeHertz > 0.0, "a region ships with no frequency fade");

    // The frequency fade's own floor is the spacing of one bin, and the studio
    // analyses at 2048 points. Said here because the default is a number in the
    // header and this is the only thing that reads it against the window it
    // will be used with.
    const double binSpacing = rate / (double) fftSize;

    check (fresh.frequencyFadeHertz >= binSpacing,
           "the default frequency fade of " + std::to_string (fresh.frequencyFadeHertz)
           + " Hz is narrower than the " + std::to_string (binSpacing)
           + " Hz spacing of one bin, which is the floor its own comment names");
}

int main()
{
    std::printf ("spectral edit\n");

    aTaperedEdgeRingsFarLessThanAHardOne();
    whatIsCoveredGoesAndWhatIsNotStays();
    anEditStaysInsideItsOwnStretchOfTime();
    aGainOfOneChangesNothing();
    theRampIsSmoothAndGoesTheRightWay();
    thePhaseIsLeftWhereItWasFound();
    regionsOffTheEndOfTheWorldAreHarmless();
    severalRegionsStack();
    theDepthAskedForIsTheDepthDelivered();
    theTwoRampsMeetAsAProduct();
    theBoundsOnlyDecideWhatIsVisited();
    aPositionOffTheEndClampsToTheEndItRanPast();
    theTimeFadeReachesRatherThanSmooths();
    aDegenerateDragCannotReachTheAudio();
    anUnpreparedSpectrogramIsLeftAlone();
    theDefaultsAreTheOnesTheCommentsArgueFor();

    if (failures > 0)
    {
        std::printf ("\n%d spectral edit check(s) failed\n", failures);
        return 1;
    }

    std::printf ("all spectral edit checks passed\n");
    return 0;
}
