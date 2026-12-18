// Checks Fx/WaveFolder.h.
//
// Three different kinds of claim, because the folder makes three.
//
// That it folds. A folder is defined by what it does past its limit: it sends
// the signal back rather than flattening it, so the output stays bounded
// however hard it is driven, and driving harder adds harmonics instead of
// level.
//
// That the antiderivatives are the antiderivatives. The antialiasing stands
// entirely on two closed forms being exactly the integrals of the fold, and of
// the input times the fold. They are checked against the derivative computed
// numerically, which is the definition rather than a second copy of the
// algebra. That check earned its place: an earlier version of this folder had
// a second antiderivative that was wrong by a whole term, the folder still ran
// and still folded, and its aliasing was twenty decibels worse for it.
//
// And that it does not alias inside the range it claims, with the claim
// measured too. A check that only tested where the folder works would be
// hiding the part worth knowing.

#include "Fx/WaveFolder.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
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
    char buffer[32];
    std::snprintf (buffer, sizeof (buffer), "%.2f", v);
    return buffer;
}

/** For the checks whose tolerances are a billionth, where `show` prints every
    failure as "0.00" and tells whoever hits it nothing at all. */
std::string showSmall (double v)
{
    char buffer[32];
    std::snprintf (buffer, sizeof (buffer), "%.3e", v);
    return buffer;
}

constexpr double pi = 3.14159265358979323846;
constexpr double rate = 48000.0;

//==============================================================================
/** How much of the output is not a harmonic of the note, in decibels.

    The note is deliberately off the bin grid, because a signal that repeats
    exactly still repeats exactly after its harmonics have folded, and on the
    grid the folded partials would land on harmonics and be invisible.
*/
double aliasFloorDb (const std::vector<double>& rendered, double frequency)
{
    const int n = (int) rendered.size();

    std::vector<double> windowed ((std::size_t) n);

    const double a0 = 0.35875, a1 = 0.48829, a2 = 0.14128, a3 = 0.01168;

    for (int i = 0; i < n; ++i)
    {
        const double t = 2.0 * pi * (double) i / (double) (n - 1);
        windowed[(std::size_t) i] = rendered[(std::size_t) i]
            * (a0 - a1 * std::cos (t) + a2 * std::cos (2.0 * t) - a3 * std::cos (3.0 * t));
    }

    const double binHz = rate / (double) n;

    double loudest = 0.0, stray = 0.0;
    int strayBins = 0;

    for (int k = 10; k <= n / 2; ++k)
    {
        std::complex<double> sum (0.0, 0.0);

        for (int i = 0; i < n; ++i)
            sum += windowed[(std::size_t) i]
                 * std::exp (std::complex<double> (0.0,
                       -2.0 * pi * (double) k * (double) i / (double) n));

        const double hz = (double) k * binHz;
        const double magnitude = std::abs (sum);
        const double nearest = std::floor (hz / frequency + 0.5);

        if (nearest >= 1.0 && std::fabs (hz - nearest * frequency) / binHz <= 8.0)
        {
            loudest = std::max (loudest, magnitude);
            continue;
        }

        ++strayBins;
        stray = std::max (stray, magnitude);
    }

    // At a low enough note the harmonics are packed so closely that every bin
    // is beside one and there is nothing left to read. Saying so is better
    // than returning a number that looks like silence.
    if (strayBins < 30 || ! (loudest > 0.0))
        return -1000.0;

    return 20.0 * std::log10 (stray / loudest + 1e-300);
}

std::vector<double> foldASine (double drive, double hz, int count, double symmetry = 0.0)
{
    Fx::WaveFolder folder;
    folder.prepare (rate, 256);
    folder.setDrive (drive);
    folder.setSymmetry (symmetry);

    std::vector<double> out;
    out.reserve ((std::size_t) count);

    std::vector<double> block (256);
    double phase = 0.0;

    for (int pass = 0; pass < 8 + count / 256; ++pass)
    {
        for (int i = 0; i < 256; ++i)
        {
            block[(std::size_t) i] = std::sin (2.0 * pi * phase);
            phase += hz / rate;

            if (phase >= 1.0)
                phase -= 1.0;
        }

        folder.process (block.data(), 256);

        if (pass >= 8)
            for (int i = 0; i < 256 && (int) out.size() < count; ++i)
                out.push_back (block[(std::size_t) i]);
    }

    return out;
}

/** The same signal through the entry point an instrument voice uses: the
    caller owns the oversampler, the folder is told the rate it will be called
    at, and `processOneAtCurrentRate` does the nonlinearity and nothing else.

    `Synth/Voice.h` is wired exactly like this. Kept here rather than only in
    `VoiceTest` because the voice has an oscillator, a gate, a filter and six
    modulators in front of it, and none of them is needed to say whether these
    two entry points are the same folder.
*/
std::vector<double> foldASineThroughVoiceWiring (double drive, double hz, int count,
                                                 double symmetry = 0.0,
                                                 double baseRate = rate)
{
    Fx::Oversampler oversampler;
    oversampler.prepare (baseRate, 4, 1);

    Fx::WaveFolder folder;
    folder.prepareAtRate (oversampler.getOversampledRate());
    folder.setDrive (drive);
    folder.setSymmetry (symmetry);

    std::vector<double> out;
    out.reserve ((std::size_t) count);

    const int settle = 8 * 256;
    double phase = 0.0;

    for (int i = 0; i < settle + count; ++i)
    {
        double sample = std::sin (2.0 * pi * phase);
        phase += hz / baseRate;

        if (phase >= 1.0)
            phase -= 1.0;

        double* high = oversampler.upsample (&sample, 1);

        for (int k = 0; k < oversampler.ratio(); ++k)
            high[k] = folder.processOneAtCurrentRate (high[k]);

        oversampler.downsample (&sample, 1);

        if (i >= settle)
            out.push_back (sample);
    }

    return out;
}

//==============================================================================
void foldingIsBoundedAndSymmetric()
{
    std::printf ("the fold characteristic\n");

    std::mt19937 rng (4242);
    std::uniform_real_distribution<double> wild (-1e4, 1e4);

    double biggest = 0.0;

    for (int i = 0; i < 200000; ++i)
    {
        const double x = i < 1000 ? (double) (i - 500) * 0.01 : wild (rng);
        const double y = Fx::WaveFolder::foldOnce (x);

        if (! std::isfinite (y))
        {
            fail ("the fold produced something not finite");
            break;
        }

        biggest = std::max (biggest, std::fabs (y));

        // Odd symmetry, which is what makes a folder give only odd harmonics
        // from a symmetric input, and is what the symmetry control breaks on
        // purpose.
        if (std::fabs (y + Fx::WaveFolder::foldOnce (-x)) > 1e-9)
        {
            fail ("the fold is not symmetric about zero at " + show (x));
            break;
        }
    }

    std::printf ("    never exceeds %s\n", show (biggest).c_str());

    if (! (biggest <= 1.0 + 1e-12))
        fail ("the fold reached " + show (biggest) + ", so it has stopped folding");

    // Near zero it passes the signal rather than doing anything to it, which
    // is what makes drive a usable control: turning it down gives the signal
    // back.
    for (double x : { -0.2, -0.05, 0.0, 0.05, 0.2 })
    {
        const double expected = pi * 0.5 * x;
        const double got = Fx::WaveFolder::foldOnce (x);

        if (! (std::fabs (got - expected) < 0.06 * (std::fabs (expected) + 0.1)))
            fail ("the fold is not roughly linear near zero at " + show (x));
    }
}

/** Each antiderivative is the antiderivative, checked against the derivative
    computed numerically rather than against the algebra again.

    This is the check that found the real bug in this file's history. The
    second antiderivative, of the input times the fold, was built for a
    triangle characteristic by counting whole folding periods and adding the
    part period left over. That construction is right for the first
    antiderivative and wrong for the second, because the second one's
    integrand still carries the unwrapped input, so a term proportional to the
    number of periods goes missing. Differentiating it numerically found it in
    one line, and pointed straight at the size of the missing term.
*/
void theAntiderivativesAreTheAntiderivatives()
{
    std::printf ("antiderivatives\n");

    double worstFirst = 0.0, worstSecond = 0.0;
    double atFirst = 0.0, atSecond = 0.0;

    for (double x = -40.0; x <= 40.0; x += 0.0011)
    {
        const double h = 1e-6;

        const double slopeFirst = (Fx::WaveFolder::foldIntegral (x + h)
                                 - Fx::WaveFolder::foldIntegral (x - h)) / (2.0 * h);

        const double slopeSecond = (Fx::WaveFolder::foldSecondIntegral (x + h)
                                  - Fx::WaveFolder::foldSecondIntegral (x - h)) / (2.0 * h);

        const double offFirst = std::fabs (slopeFirst - Fx::WaveFolder::foldOnce (x));
        const double offSecond = std::fabs (slopeSecond - x * Fx::WaveFolder::foldOnce (x));

        if (offFirst > worstFirst)   { worstFirst = offFirst;   atFirst = x; }
        if (offSecond > worstSecond) { worstSecond = offSecond; atSecond = x; }
    }

    std::printf ("    the fold's integral differentiates back to within %.2e, at %s\n",
                 worstFirst, show (atFirst).c_str());
    std::printf ("    and x times the fold's to within %.2e, at %s\n",
                 worstSecond, show (atSecond).c_str());

    if (! (worstFirst < 1e-6))
        fail ("the first antiderivative differentiates to something else, by "
              + show (worstFirst));

    // Looser, only because a numerical derivative of a function whose values
    // reach into the tens loses digits to the subtraction.
    if (! (worstSecond < 1e-4))
        fail ("the second antiderivative differentiates to something else, by "
              + show (worstSecond));

    if (std::fabs (Fx::WaveFolder::foldIntegral (0.0)) > 1e-12)
        fail ("the first antiderivative is not zero at zero");

    if (std::fabs (Fx::WaveFolder::foldSecondIntegral (0.0)) > 1e-12)
        fail ("the second antiderivative is not zero at zero");
}

/** A steady input is the case the antialiasing is undefined on, and the
    paper's fallback has to take over cleanly: a folder fed a constant has to
    give back the fold of that constant, not a division by zero. */
void aSteadyInputIsJustFolded()
{
    std::printf ("steady input\n");

    for (double level : { -3.0, -0.4, 0.0, 0.4, 1.7, 3.0 })
    {
        Fx::WaveFolder folder;
        folder.prepare (rate, 64);
        folder.setDrive (1.0);

        std::vector<double> block (64, level);

        for (int pass = 0; pass < 40; ++pass)
        {
            std::fill (block.begin(), block.end(), level);
            folder.process (block.data(), 64);
        }

        const double expected = Fx::WaveFolder::foldOnce (level);

        for (int i = 0; i < 64; ++i)
            if (! (std::fabs (block[(std::size_t) i] - expected) < 1e-9))
            {
                char detail[160];
                std::snprintf (detail, sizeof (detail),
                               "a steady %.2f gave %.12f rather than %.12f",
                               level, block[(std::size_t) i], expected);
                fail (detail);
                break;
            }
    }
}

/** A symmetric fold gives odd harmonics, and the symmetry control brings the
    even ones in.

    This is the claim the control is sold on, and it is also what identifies a
    folder by ear: the sound this was built to reach had its even harmonics 20
    to 40 dB below the odd ones, which is a folder near the middle of its
    symmetry, and is not something a filter does to a sawtooth.

    The note has a whole number of cycles in the measurement window, so every
    harmonic lands on a bin and nothing leaks. Measured off the grid instead,
    the strong odd harmonics smear into their neighbours and the even ones
    read 28 dB down on a fold that has none at all.
*/
void symmetryDecidesTheEvenHarmonics()
{
    std::printf ("odd and even harmonics\n");

    const int points = 4096;
    const double hz = rate * 10.0 / (double) points;

    for (double offset : { 0.0, 0.5 })
    {
        const auto rendered = foldASine (4.0, hz, points, offset);

        double odd = 0.0, even = 0.0;

        for (int h = 2; h <= 12; ++h)
        {
            std::complex<double> sum (0.0, 0.0);

            for (int i = 0; i < points; ++i)
                sum += rendered[(std::size_t) i]
                     * std::exp (std::complex<double> (0.0,
                           -2.0 * pi * (double) h * hz * (double) i / rate));

            const double magnitude = std::abs (sum) / (double) points;

            if (h % 2 == 0)
                even = std::max (even, magnitude);
            else
                odd = std::max (odd, magnitude);
        }

        const double ratio = 20.0 * std::log10 (even / (odd + 1e-300) + 1e-300);

        std::printf ("    symmetry %s: evens are %s dB against the odds\n",
                     show (offset).c_str(), show (ratio).c_str());

        if (offset == 0.0)
        {
            if (! (ratio < -60.0))
                fail ("centred, the fold still has even harmonics at " + show (ratio) + " dB");
        }
        else
        {
            if (! (ratio > -12.0))
                fail ("off centre the even harmonics did not arrive: " + show (ratio) + " dB");
        }
    }
}

/** The headline, measured inside the range the folder claims.

    Each drive is tested at the note it says it is clean up to, which is the
    only honest way to test a claim that depends on the setting: a fixed note
    would be trivially inside the range at low drive and outside it at high.
*/
void itIsCleanInsideItsOwnClaim()
{
    std::printf ("stray partials at the edge of the claimed range\n");

    double worst = -1000.0;

    for (double drive : { 2.0, 4.0, 8.0, 16.0 })
    {
        Fx::WaveFolder folder;
        folder.prepare (rate, 256);
        folder.setDrive (drive);

        const double claimed = folder.foldsCleanlyBelow();
        const double hz = claimed * 0.9;        // just inside

        const auto rendered = foldASine (drive, hz + 0.37, 4096);
        const double dB = aliasFloorDb (rendered, hz + 0.37);

        // And the same measurement against what the voice's entry point
        // claims, at the note that claim says is safe. A figure is only worth
        // having if it is measured wherever it is read, and this one is read
        // on both paths.
        //
        // Pointed at the arithmetic that shipped, where the voice claimed four
        // times the range, this fails at a drive of eight: the note it called
        // safe, 3937 Hz, strays at -61 dB. It does not fail at two or four,
        // and the reason is worth knowing before trusting it. A sine that high
        // driven that gently folds to a second or third harmonic and no more,
        // and everything past that lands above Nyquist and is filtered away,
        // so there is almost nothing left for a stray to be measured against.
        // An alias floor read at the top of the keyboard is a weak
        // measurement, which is why `theTwoEntryPointsAreTheSameFolder` is
        // here as well: that one catches the same fault at every drive and
        // every rate, and does not depend on a measurement at all.
        Fx::WaveFolder throughVoice;
        throughVoice.prepareAtRate (rate * 4.0);
        throughVoice.setDrive (drive);

        const double voiceClaim = throughVoice.foldsCleanlyBelow();
        const double voiceHz = voiceClaim * 0.9;

        const auto viaVoice = foldASineThroughVoiceWiring (drive, voiceHz + 0.37, 4096);
        const double voiceDb = aliasFloorDb (viaVoice, voiceHz + 0.37);

        std::printf ("    drive %-5s clean below %6.0f Hz, measures %s dB at %.0f Hz"
                     "   (voice wiring: %6.0f Hz, %s dB)\n",
                     show (drive).c_str(), claimed, show (dB).c_str(), hz,
                     voiceClaim, show (voiceDb).c_str());

        if (dB > -999.0)
            worst = std::max (worst, dB);

        if (voiceDb > -999.0)
            worst = std::max (worst, voiceDb);
    }

    if (! (worst < -70.0))
        fail ("inside its own claimed range the folder strays to " + show (worst) + " dB");
}

/** And the claim itself behaves: more drive means a lower ceiling, and it
    scales with the sample rate, because the whole reason there is a ceiling
    is that there are only so many samples to put harmonics in. */
/** The quantity the second order form claims to compute, by quadrature.

    The paper's second order form is the fold averaged under a triangular
    window two samples wide, centred on the middle sample, with the input
    linear between samples. Written out, that is two ordinary integrals:

        integral over s in [0,1] of f(x1 + s (x0 - x1)) (1 - s) ds
      + integral over s in [0,1] of f(x1 + s (x2 - x1)) (1 - s) ds

    Simpson's rule does those to more places than the closed forms need, and
    comparing against them is the definition rather than a second copy of the
    algebra. CLAUDE.md records that the equivalent check in `SaturatorTest`
    killed six deliberate breakages on its own, "including both of the
    fallbacks that only fire on nearly steady signals, where no other check is
    looking". This folder had no such check and four mutations walked through
    the gap.
*/
double triangleAverage (double x2, double x1, double x0)
{
    auto segment = [] (double from, double to)
    {
        constexpr int panels = 4096;        // even, for Simpson
        const double h = 1.0 / (double) panels;

        double total = 0.0;

        for (int i = 0; i <= panels; ++i)
        {
            const double s = (double) i * h;
            const double weight = (i == 0 || i == panels) ? 1.0
                                                          : (i % 2 ? 4.0 : 2.0);

            total += weight * Fx::WaveFolder::foldOnce (from + s * (to - from))
                            * (1.0 - s);
        }

        return total * h / 3.0;
    };

    return segment (x1, x0) + segment (x1, x2);
}

/** The second order form computes the integral it says it does, including in
    both of its fallbacks.

    The drive is one and the symmetry nothing, so the value the fold sees is
    the input itself and the three samples compared against are the three
    handed in. `processOneAtCurrentRate` is used because it is the
    nonlinearity and nothing else: no oversampler in front of it to filter the
    answer before it can be read.

    Three regimes, and the middle one is reported rather than asserted. The
    closed form divides a difference of two numbers of order one by the square
    of the step, so as the step shrinks towards the ill conditioned threshold
    the cancellation eats the answer: that is the whole reason the fallbacks
    exist, and a test that asserted tightly across the handover would be
    asserting that double precision is better than it is. Below the threshold
    the fallback has no cancellation at all and can be held tight, which is
    where the mutations lived.
*/
void theSecondOrderFormIsTheIntegralItClaims()
{
    std::printf ("the second order form against its own integral\n");

    std::mt19937 rng (90210);
    std::uniform_real_distribution<double> middle (-8.0, 8.0);
    std::uniform_real_distribution<double> ordinary (0.01, 2.0);
    std::uniform_real_distribution<double> tiny (1.0e-9, 9.0e-6);
    std::uniform_int_distribution<int> sign (0, 1);

    double worstOrdinary = 0.0, worstFallback = 0.0, worstBetween = 0.0;

    auto compare = [&] (double x2, double x1, double x0)
    {
        Fx::WaveFolder folder;
        folder.prepareAtRate (192000.0);
        folder.setDrive (1.0);
        folder.setSymmetry (0.0);

        folder.processOneAtCurrentRate (x2);
        folder.processOneAtCurrentRate (x1);

        const double got = folder.processOneAtCurrentRate (x0);

        return std::fabs (got - triangleAverage (x2, x1, x0));
    };

    auto step = [&] (double magnitude) { return sign (rng) ? magnitude : -magnitude; };

    for (int i = 0; i < 3000; ++i)
    {
        const double x1 = middle (rng);

        // Ordinary audio: both steps well clear of the threshold. At a 192 kHz
        // fold rate a 523 Hz sine already steps by about 0.017 a sample, so
        // this is the regime the folder actually runs in.
        worstOrdinary = std::max (worstOrdinary,
                                  compare (x1 + step (ordinary (rng)), x1,
                                           x1 + step (ordinary (rng))));

        // Both fallbacks at once.
        worstFallback = std::max (worstFallback,
                                  compare (x1 + step (tiny (rng)), x1,
                                           x1 + step (tiny (rng))));

        // And each one on its own, which is what separates them: written as
        // copies of each other, only a triple where one step is small and the
        // other is not can tell.
        worstFallback = std::max (worstFallback,
                                  compare (x1 + step (ordinary (rng)), x1,
                                           x1 + step (tiny (rng))));

        worstFallback = std::max (worstFallback,
                                  compare (x1 + step (tiny (rng)), x1,
                                           x1 + step (ordinary (rng))));

        // The handover, reported only.
        std::uniform_real_distribution<double> between (1.0e-5, 1.0e-2);

        worstBetween = std::max (worstBetween,
                                 compare (x1 + step (between (rng)), x1,
                                          x1 + step (between (rng))));
    }

    std::printf ("    ordinary steps %.2e, fallback steps %.2e,"
                 " across the handover %.2e\n",
                 worstOrdinary, worstFallback, worstBetween);

    if (! (worstOrdinary < 1.0e-9))
        fail ("on ordinary audio the second order form is not the integral it"
              " claims, by " + showSmall (worstOrdinary));

    if (! (worstFallback < 1.0e-9))
        fail ("in its fallbacks the second order form is not the integral it"
              " claims, by " + showSmall (worstFallback));

    // Not a correctness bound, a sanity one: the cancellation across the
    // handover is bounded by the machine's own precision over the square of
    // the step, which at a step of 1e-5 is about 1e-5. Anything far past that
    // is a fault rather than arithmetic.
    if (! (worstBetween < 1.0e-3))
        fail ("across the ill conditioned handover the form departs from its"
              " integral by " + showSmall (worstBetween));
}

/** A reset forgets what was played, on both entry points.

    Nothing checked this and two mutations walked through: the history holds
    the last two samples and the integrals at them, so a folder that keeps them
    folds its first sample after a reset against whatever was playing before.
    In the voice that is the first sample of a new note, which is a click at
    every note rather than a wrong number anywhere.
*/
void aResetForgetsWhatWasPlayed()
{
    std::printf ("a reset forgets\n");

    std::mt19937 rng (5150);
    std::uniform_real_distribution<double> loud (-3.0, 3.0);

    std::vector<double> signal (256);

    for (auto& v : signal)
        v = loud (rng);

    // The block path.
    {
        Fx::WaveFolder fresh;
        fresh.prepare (rate, 256);
        fresh.setDrive (6.0);

        auto wanted = signal;
        fresh.process (wanted.data(), 256);

        Fx::WaveFolder used;
        used.prepare (rate, 256);
        used.setDrive (6.0);

        auto rubbish = signal;
        std::reverse (rubbish.begin(), rubbish.end());
        used.process (rubbish.data(), 256);
        used.reset();

        auto got = signal;
        used.process (got.data(), 256);

        double worst = 0.0;

        for (std::size_t i = 0; i < got.size(); ++i)
            worst = std::max (worst, std::fabs (got[i] - wanted[i]));

        std::printf ("    after reset, the block path differs by %.2e\n", worst);

        if (! (worst < 1.0e-12))
            fail ("a reset left the block path remembering, by " + showSmall (worst));
    }

    // The voice path, where the caller owns the oversampler and prepareAtRate
    // is the only thing that can clear the fold's own history.
    {
        Fx::WaveFolder fresh;
        fresh.prepareAtRate (rate * 4.0);
        fresh.setDrive (6.0);

        std::vector<double> wanted;

        for (double v : signal)
            wanted.push_back (fresh.processOneAtCurrentRate (v));

        Fx::WaveFolder used;
        used.prepareAtRate (rate * 4.0);
        used.setDrive (6.0);

        for (auto it = signal.rbegin(); it != signal.rend(); ++it)
            used.processOneAtCurrentRate (*it);

        used.prepareAtRate (rate * 4.0);

        double worst = 0.0;

        for (std::size_t i = 0; i < signal.size(); ++i)
            worst = std::max (worst, std::fabs (used.processOneAtCurrentRate (signal[i])
                                                - wanted[i]));

        std::printf ("    after prepareAtRate, the voice path differs by %.2e\n", worst);

        if (! (worst < 1.0e-12))
            fail ("prepareAtRate left the fold remembering, by " + showSmall (worst));
    }
}

/** The two knobs stop where they say they stop.

    Both clamps were removable without any test noticing, because the checks
    that feed wild values only ask that the output stays bounded and finite,
    which a fold does by construction however it is driven. So they asserted
    the one thing a missing clamp cannot break.

    These read the clamp through something that changes with it instead: the
    clean range figure moves with the drive, and a steady input's output moves
    with the symmetry.
*/
void theKnobsStopWhereTheySay()
{
    std::printf ("the clamps\n");

    Fx::WaveFolder folder;
    folder.prepare (rate, 256);

    folder.setDrive (64.0);
    const double atCeiling = folder.foldsCleanlyBelow();

    folder.setDrive (1.0e6);

    if (! (std::fabs (folder.foldsCleanlyBelow() - atCeiling) < 1.0e-9))
        fail ("a drive past the ceiling was not clamped to it");

    folder.setDrive (0.0);
    const double atFloor = folder.foldsCleanlyBelow();

    folder.setDrive (-5.0);

    if (! (std::fabs (folder.foldsCleanlyBelow() - atFloor) < 1.0e-9))
        fail ("a negative drive was not clamped to nothing");

    // A negative drive is worth its own line rather than only the clamp: the
    // figure divides by 1.6 plus the drive, so a drive of about minus 1.6 is a
    // division by zero and anything past it is a negative frequency.
    for (double amount : { -1.6, -2.0, -100.0 })
    {
        folder.setDrive (amount);

        if (! (folder.foldsCleanlyBelow() > 0.0
                && std::isfinite (folder.foldsCleanlyBelow())))
            fail ("a drive of " + show (amount) + " gave a clean range of "
                  + show (folder.foldsCleanlyBelow()));
    }

    // The symmetry, read through what a steady input folds to. A steady input
    // is folded without any averaging to do, so the answer is the
    // characteristic itself and the clamp is visible in it.
    for (double offset : { 2.0, 50.0, -2.0, -50.0 })
    {
        Fx::WaveFolder steady;
        steady.prepareAtRate (rate * 4.0);
        steady.setDrive (1.0);
        steady.setSymmetry (offset);

        const double level = 0.25;

        for (int i = 0; i < 8; ++i)
            steady.processOneAtCurrentRate (level);

        const double got = steady.processOneAtCurrentRate (level);
        const double clamped = offset > 1.0 ? 1.0 : (offset < -1.0 ? -1.0 : offset);
        const double want = Fx::WaveFolder::foldOnce (level + clamped);

        if (! (std::fabs (got - want) < 1.0e-9))
            fail ("a symmetry of " + show (offset) + " was not clamped: steady"
                  " output " + show (got) + " against " + show (want));
    }

    std::printf ("    the drive stops at 64 and at nothing, the symmetry at"
                 " plus and minus one\n");
}

/** The delay the folder reports is the delay it has.

    Nothing checked it, and two mutations walked through. It matters more than
    an untested figure usually does: CLAUDE.md names delay compensation as the
    calculation here least able to announce that it is wrong, because nothing
    errors and nothing crackles, tracks just sit a few milliseconds apart.

    Measured rather than recomputed. At a drive small enough that the fold is
    linear to a part in ten thousand the whole thing is a linear system, so its
    delay is the slope of its phase: a sine in at a frequency with a whole
    number of cycles in the window, the output correlated against a sine and a
    cosine at that frequency, and the phase divided by the radians a sample
    turns. Three frequencies, because one could be sitting on a wrap.
*/
void theReportedDelayIsTheRealDelay()
{
    std::printf ("the reported delay\n");

    constexpr int window = 8192;
    constexpr int settle = 4096;

    auto measure = [] (double baseRate, int cycles)
    {
        const double hz = baseRate * (double) cycles / (double) window;

        Fx::WaveFolder folder;
        folder.prepare (baseRate, 256);
        folder.setDrive (0.01);

        std::vector<double> block (256), out;
        long long index = 0;

        while ((int) out.size() < settle + window)
        {
            for (int i = 0; i < 256; ++i, ++index)
                block[(std::size_t) i] = std::sin (2.0 * pi * hz * (double) index / baseRate);

            folder.process (block.data(), 256);

            for (double v : block)
                out.push_back (v);
        }

        const double theta = 2.0 * pi * hz / baseRate;

        double withSine = 0.0, withCosine = 0.0;

        for (int i = 0; i < window; ++i)
        {
            const double phase = theta * (double) (settle + i);

            withSine   += out[(std::size_t) (settle + i)] * std::sin (phase);
            withCosine += out[(std::size_t) (settle + i)] * std::cos (phase);
        }

        return std::atan2 (-withCosine, withSine) / theta;
    };

    for (double baseRate : { 44100.0, 48000.0, 96000.0 })
    {
        Fx::WaveFolder folder;
        folder.prepare (baseRate, 256);

        const double claimed = folder.latencySamples();

        double worst = 0.0;

        for (int cycles : { 10, 20, 40 })
            worst = std::max (worst, std::fabs (measure (baseRate, cycles) - claimed));

        std::printf ("    %6.0f Hz: claims %.4f samples, measured to within %.2e\n",
                     baseRate, claimed, worst);

        // The three readings agreed with the claim to four decimal places, so
        // this is loose by three orders of magnitude on purpose: it is here to
        // catch a figure that has drifted from the filters, not to pin the
        // last bit of a phase measurement. The two mutations it exists for
        // move the delay by a quarter of a sample and by three quarters.
        if (! (worst < 0.02))
            fail ("at " + show (baseRate) + " Hz the folder claims "
                  + show (claimed) + " samples of delay and has "
                  + show (claimed + worst));
    }
}

/** The two entry points are the same folder, so they must claim the same
    clean range.

    This is the check the header was missing, and the fault it now pins was
    live. `prepare` oversamples internally; `prepareAtRate` is told the rate
    the caller has already oversampled to. At the same evaluation rate they do
    identical arithmetic on identical samples, which the first half of this
    asserts bit for bit. The second half asserts the obvious consequence: a
    figure describing how cleanly this folder folds cannot differ between two
    paths that fold identically.

    It used to. `foldsCleanlyBelow` scaled its fit by whatever rate the folder
    had been told, and `prepareAtRate` is told the oversampled rate, so the
    voice's folder reported four times the range of a `prepare`d folder
    producing the very same samples. Measured by `Tests/WaveFolderProbe.cpp`,
    the voice's figure sat 2.8 to 3.5 times above the note where the strays
    really cross -70 dB, at every drive.

    Nothing could hear it, which is why it needs a test rather than an ear:
    every sample the folder produced was right. Only the advice about which
    notes are safe was wrong, and it was wrong in the optimistic direction,
    which is the one the header says it deliberately avoided.
*/
void theTwoEntryPointsAreTheSameFolder()
{
    std::printf ("the two entry points\n");

    double worstSample = 0.0, worstClaim = 0.0;

    for (double baseRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        for (double drive : { 0.0, 1.0, 2.0, 4.0, 8.0, 16.0, 64.0 })
        {
            for (double symmetry : { -1.0, -0.25, 0.0, 0.5 })
            {
                Fx::WaveFolder own;
                own.prepare (baseRate, 256);
                own.setDrive (drive);
                own.setSymmetry (symmetry);

                Fx::Oversampler oversampler;
                oversampler.prepare (baseRate, 4, 1);

                Fx::WaveFolder voice;
                voice.prepareAtRate (oversampler.getOversampledRate());
                voice.setDrive (drive);
                voice.setSymmetry (symmetry);

                // A note that is not a factor of the rate, so the two are
                // compared on a signal that never repeats a block.
                const double hz = 523.37;
                double phase = 0.0;

                for (int i = 0; i < 600; ++i)
                {
                    const double x = std::sin (2.0 * pi * phase);
                    phase += hz / baseRate;

                    if (phase >= 1.0)
                        phase -= 1.0;

                    double a = x;
                    own.process (&a, 1);

                    double b = x;
                    double* high = oversampler.upsample (&b, 1);

                    for (int k = 0; k < oversampler.ratio(); ++k)
                        high[k] = voice.processOneAtCurrentRate (high[k]);

                    oversampler.downsample (&b, 1);

                    worstSample = std::max (worstSample, std::fabs (a - b));
                }

                const double mine = own.foldsCleanlyBelow();
                const double theirs = voice.foldsCleanlyBelow();

                worstClaim = std::max (worstClaim,
                                       std::fabs (mine - theirs) / std::max (mine, 1.0));
            }
        }
    }

    std::printf ("    worst sample difference %.2e, worst claim difference %.2e\n",
                 worstSample, worstClaim);

    // The same arithmetic in the same order, so this is exact rather than
    // close. Held at a few bits rather than at zero only because a compiler is
    // allowed to contract a multiply and an add differently in two inlinings
    // of the same function.
    if (! (worstSample < 1.0e-12))
        fail ("the two entry points fold differently, by " + showSmall (worstSample));

    if (! (worstClaim < 1.0e-9))
        fail ("two paths that fold identically claim clean ranges differing by "
              + show (worstClaim * 100.0) + " per cent");
}

void theClaimedRangeBehaves()
{
    std::printf ("the claimed range\n");

    Fx::WaveFolder folder;
    folder.prepare (rate, 64);

    double previous = 1e18;

    for (double drive = 0.5; drive <= 32.0; drive *= 1.4)
    {
        folder.setDrive (drive);

        const double edge = folder.foldsCleanlyBelow();

        if (! (edge < previous))
            fail ("the clean range did not fall as the drive rose");

        previous = edge;
    }

    folder.setDrive (4.0);
    const double at48 = folder.foldsCleanlyBelow();

    Fx::WaveFolder faster;
    faster.prepare (96000.0, 64);
    faster.setDrive (4.0);

    const double at96 = faster.foldsCleanlyBelow();

    std::printf ("    at four times drive: %.0f Hz at 48 kHz, %.0f Hz at 96 kHz\n", at48, at96);

    if (! (std::fabs (at96 - at48 * 2.0) < 1.0))
        fail ("the clean range does not scale with the sample rate");
}

void nothingUnreasonableBreaksIt()
{
    std::printf ("out of range use\n");

    Fx::WaveFolder folder;
    folder.prepare (rate, 128);

    std::mt19937 rng (31337);
    std::uniform_real_distribution<double> audio (-50.0, 50.0);
    std::uniform_real_distribution<double> knob (-100.0, 100.0);

    std::vector<double> block (128);

    for (int pass = 0; pass < 400; ++pass)
    {
        folder.setDrive (knob (rng));
        folder.setSymmetry (knob (rng));

        for (auto& v : block)
            v = audio (rng);

        folder.process (block.data(), 128);

        for (double v : block)
        {
            if (! std::isfinite (v))
            {
                fail ("the output stopped being finite");
                return;
            }

            // However it is driven, the folder cannot hand back more than its
            // own limit, give or take the overshoot of the filters around it.
            if (std::fabs (v) > 2.0)
            {
                fail ("the folder let through " + show (v) + ", which is past its own fold");
                return;
            }
        }
    }

    // A block bigger than it was prepared for is refused rather than written
    // past the end of anything.
    std::vector<double> big (512, 0.5);
    folder.process (big.data(), 512);

    for (double v : big)
        if (! std::isfinite (v))
        {
            fail ("an oversized block produced something not finite");
            break;
        }
}

} // namespace

int main()
{
    std::printf ("Fx::WaveFolder\n\n");

    foldingIsBoundedAndSymmetric();
    theAntiderivativesAreTheAntiderivatives();
    aSteadyInputIsJustFolded();
    symmetryDecidesTheEvenHarmonics();
    theSecondOrderFormIsTheIntegralItClaims();
    aResetForgetsWhatWasPlayed();
    theKnobsStopWhereTheySay();
    theReportedDelayIsTheRealDelay();
    itIsCleanInsideItsOwnClaim();
    theTwoEntryPointsAreTheSameFolder();
    theClaimedRangeBehaves();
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
