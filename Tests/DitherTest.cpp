// ---------------------------------------------------------------------------
// Checks what the dither does to the error a word length reduction leaves
// behind, against the constants the published theory gives for it.
//
// This is arithmetic that cannot announce that it is wrong, and the ways it
// can be wrong are unusually close to right. Every one of the following
// produces a file that plays, meters correctly, and is wrong:
//
//   * No dither at all. The error is then a deterministic function of the
//     signal, so it is distortion rather than noise, and its level follows the
//     music. Measured here, swept across amplitude: the worst harmonic of a
//     low level sine stands at least 36.6 dB clear of the record's own noise
//     floor undithered and at most 4.1 dB clear of it dithered, and the
//     noise floor wanders by 3.5 dB as that sine fades.
//   * One uniform draw instead of two summed. The mean goes flat and the
//     variance does not, which the 1992 survey names noise modulation.
//   * Two draws differenced instead of summed. Identical density, identical
//     variance, identical flat moments, and a high pass spectrum. Only the
//     check on the spectrum tells these apart, which is why it is here.
//   * Half the amplitude, that is triangular over one LSB rather than two.
//     The variance is then a quarter of what it should be and the second
//     moment is not flattened at all.
//   * A quantiser that truncates rather than rounding. Floor is still
//     uniform, so the moments still flatten, and half an LSB of DC goes into
//     the file underneath them. This is not hypothetical: it is what JUCE's
//     own float writer does, and it is why the quantiser is in Dither.h.
//   * lrint in place of floor(x + 1/2), which reads as a simplification and
//     ties to even rather than up, following a floating point rounding mode
//     nothing here sets. The same mix then exports differently on different
//     platforms, and at 24 bit, which is never dithered, there is no draw to
//     carry the decision off the tie.
//   * The clamp applied after the conversion to int rather than before it.
//     Every code stays in range and every enormous positive sample comes out
//     at the bottom rail, because the conversion itself is undefined that far
//     out. GCC's -fsanitize=undefined does not include float-cast-overflow,
//     so nothing raises: only asserting which rail can see it.
//
// The shaped mode adds a loop around that quantiser, and its own list of ways
// to be plausibly wrong is longer rather than shorter:
//
//   * The error fed back with the wrong sign, which pushes noise into the band
//     the ear hears best instead of out of it. The filter is still monic and
//     its unweighted penalty is unchanged to the last bit. It is not still
//     minimum phase, which NoiseShapeTest measures: the flipped sets read +9.4
//     to +12.9 dB of log integral where a correct one reads zero. From here
//     the gain at direct current is what sees it.
//   * The dither left outside the loop, which is a published alternative
//     rather than a slip: Zoelzer prints both forms side by side. It gives
//     almost the same spectrum and almost the same total power, and it
//     unflattens the second moment, so the noise modulation Theorem 8 exists
//     to kill comes back at the level the filter leaves it.
//   * The history shifted the wrong way, off by one, or not at all, each of
//     which is a different transfer function out of the same coefficients.
//   * The written code's error fed back rather than the quantiser's own,
//     which is identical on every sample that is not clipped and turns a
//     passage above full scale into a loop driving itself at the rail.
//   * A shaper not reset between files, which puts the end of the last one
//     into the first few samples of the next.
//   * A rate with no design shaped anyway, which `shippedFor` answers with an
//     inert filter, so the file is flat dithered and the export says it was
//     shaped.
//
// So the properties below are the theory's, measured, and not the header's
// formulas restated. The figures come from Lipshitz, Wannamaker and
// Vanderkooy, "Quantization and Dither: A Theoretical Survey", JAES vol 40,
// no 5, pp 355 to 375 (1992 May):
//
//   * Theorem 8: summing n independent 1 LSB rectangular draws makes the
//     first n moments of the total error independent of the input, with a
//     total error power of (n + 1) q^2 / 12. So two draws give q^2 / 4, flat.
//   * Equation (11): an undithered quantiser's error power is q^2 / 12.
//   * Section 5.3: one draw leaves the variance "clearly signal dependent".
//
// and, for the loop, from the Gerzon and Craven noise shaping theorem as
// NoiseShape.h assembles it:
//
//   * The written error is the quantiser's own error passed through
//     NTF(z) = 1 - sum_j c[j] z^-(j+1), so its spectrum is (q^2 / 4) |NTF|^2
//     and its total power is (q^2 / 4) sum_k h_k^2, which is the dither's
//     power times `Filter::unweightedPenaltyDb`.
//   * That penalty is strictly positive for any monic transfer function with
//     its zeros inside the unit circle. The noise cannot be reduced, only
//     moved, and the whole feature is that trade.
//
// Randomised and swept rather than hand picked, because the whole claim is
// about what happens for every input rather than for some of them.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "Dither.h"
#include "RealFFT.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <iterator>
#include <limits>
#include <random>
#include <string>
#include <vector>

static int failures = 0;

static void fail (const std::string& what)
{
    ++failures;

    if (failures <= 20)
        std::printf ("  FAIL  %s\n", what.c_str());
    else if (failures == 21)
        std::printf ("  ... further failures not printed\n");
}

static void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

static void checkClose (double actual, double expected, double tolerance, const std::string& what)
{
    if (! (std::abs (actual - expected) <= tolerance))
        fail (what + ": got " + std::to_string (actual)
                   + ", expected " + std::to_string (expected)
                   + " within " + std::to_string (tolerance));
}

static void checkExact (double actual, double expected, const std::string& what)
{
    if (! (actual == expected))
        fail (what + ": got " + std::to_string (actual)
                   + ", expected exactly " + std::to_string (expected));
}

// A mean and a variance accumulated in one pass, which is all any of these
// need. Kept in double over a float signal, because the quantity being
// measured is a few tenths of one least significant bit.
struct Moments
{
    long   n   = 0;
    double sum = 0.0, sumSq = 0.0;

    void add (double v) noexcept { ++n; sum += v; sumSq += v * v; }

    double mean()     const noexcept { return n > 0 ? sum / (double) n : 0.0; }
    double power()    const noexcept { return n > 0 ? sumSq / (double) n : 0.0; }

    // Scaled by twelve throughout, because every figure the theory gives is a
    // multiple of q^2 / 12 and comparing 3.0 against 3.0 is easier to read,
    // and easier to get right, than comparing 0.25 against 0.25.
    double powerTimes12() const noexcept { return 12.0 * power(); }
};

// The error one quantiser leaves on one input, in units of a least
// significant bit, which is the unit every figure in the paper is in.
static double errorInSteps (Dither::Quantiser& q, double sampleInSteps, double scale)
{
    const int code = q.code ((float) (sampleInSteps / scale));
    return (double) code - sampleInSteps;
}

// The averaged periodogram of a sequence, in units of q^2 / 12 per bin, so
// that an error of the dithered quantiser's own power, spread flat, reads 3.0
// in every one of them.
//
// Averaged over many blocks because one periodogram of a noise process has as
// much spread as it has size, which is the lesson TiltTest records for the
// same job. The normalisation is the one the flat check below derives: the
// transform is unscaled, so a real signal's n/2 + 1 distinct bins each carry
// an expected n * v rather than n * v / 2.
//
// **Windowed, and that is a correction rather than a refinement.** The flat
// check further down takes its periodogram raw, which is right for a flat
// spectrum. The shaped error's is not flat: it covers 24 dB between its
// quietest and loudest band at 44.1 kHz and 48 dB at 192 kHz, and a
// rectangular periodogram of a process that steep leaks the loud end into the
// quiet one by more than the quiet end is worth. Measured over the six shipped
// designs, the worst band of a plain periodogram reads out by 0.17, 0.28,
// 8.76, 10.57, 8.28 and 9.93 dB at a block of 8192, and lengthening the block
// to 65536 only halves that. Every one of those is the measurement rather than
// the loop.
//
// So this is the hazard CLAUDE.md records about an oversampling probe reading
// -55 dB whatever it measured, met in a second place, and the remedy carries
// the same requirement: know the window's own floor before believing a number.
// Blackman-Harris, four terms, whose sidelobes are 92 dB down, which is a long
// way below the 48 dB of range in the steepest of these spectra. Its main lobe
// is eight bins wide and the narrowest band here is 256, so the smearing it
// costs is at the edges of a band and is immaterial.
//
// Windowed, the worst band over the same six designs reads 0.14, 0.22, 0.15,
// 0.14, 0.35 and 0.14 dB, which is estimation spread and no longer a floor.
//
// Normalised by the sum of the squared window rather than by the block length,
// which is what makes a white error of variance v read 12v whatever window is
// used: a windowed bin of white noise has an expected power of v times that
// sum.
template <typename Next>
static std::vector<double> averagedSpectrum (Next next, int n, int blocks)
{
    RealFFT fft (n);
    const int bins = fft.getNumBins();

    std::vector<double> window ((size_t) n);
    double windowPower = 0.0;

    for (int i = 0; i < n; ++i)
    {
        const double t = 2.0 * 3.14159265358979323846 * (double) i / (double) n;

        window[(size_t) i] = 0.35875 - 0.48829 * std::cos (t)
                                     + 0.14128 * std::cos (2.0 * t)
                                     - 0.01168 * std::cos (3.0 * t);

        windowPower += window[(size_t) i] * window[(size_t) i];
    }

    std::vector<double> psd ((size_t) bins, 0.0);
    std::vector<float>  block ((size_t) n);
    std::vector<std::complex<double>> spectrum ((size_t) bins);

    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < n; ++i)
            block[(size_t) i] = (float) (next() * window[(size_t) i]);

        fft.forward (block.data(), spectrum.data());

        for (int k = 0; k < bins; ++k)
        {
            const double mag = std::abs (spectrum[(size_t) k]);
            psd[(size_t) k] += mag * mag;
        }
    }

    for (int k = 0; k < bins; ++k)
        psd[(size_t) k] *= 12.0 / ((double) blocks * windowPower);

    return psd;
}

static double bandAverage (const std::vector<double>& psd, int from, int to)
{
    double sum = 0.0;
    int    count = 0;

    for (int k = std::max (0, from); k < to && k < (int) psd.size(); ++k)
    {
        sum += psd[(size_t) k];
        ++count;
    }

    return count > 0 ? sum / (double) count : 0.0;
}

// What the theory says the shaped mode's error spectrum is, bin by bin: the
// dithered quantiser's own error power, q^2 / 4 by Theorem 8, times the
// squared magnitude of the noise transfer function.
//
// Taken from the transfer function's own closed form rather than from a second
// run of the loop. That is the distinction CLAUDE.md draws, and here it is the
// only thing that can tell an error feedback loop from a filter laid over the
// dither: both put the same shape on the spectrum, and only the loop also
// shapes the rounding error.
//
// Averaged over the bins of a band rather than evaluated at the band's centre,
// because |NTF|^2 moves by more than 20 dB across the lowest few bands and the
// value at the middle of one is not the average over it.
static std::vector<double> closedFormSpectrum (const NoiseShape::Filter& f, double rate, int n)
{
    std::vector<double> expected ((size_t) (n / 2 + 1));

    for (int k = 0; k < (int) expected.size(); ++k)
        expected[(size_t) k] = 3.0 * std::pow (10.0, f.ntfDb ((double) k * rate / (double) n, rate) / 10.0);

    return expected;
}

// The sum of the magnitudes of a filter's feedback coefficients, which is what
// bounds the correction the loop can ask for.
static double sumOfMagnitudes (const NoiseShape::Filter& f)
{
    double sum = 0.0;

    for (int j = 0; j < f.order; ++j)
        sum += std::abs (f.c[j]);

    return sum;
}

int main()
{
    using namespace Dither;

    // =====================================================================
    // The depth and mode tables, and the policy over them
    // =====================================================================

    // The two defaults, pinned, because they are decisions with consequences
    // rather than arbitrary starting points and because every other check in
    // this section is blind to them: the out of range checks below compare
    // what an unrecognised id gives against the default, which is satisfied
    // whatever the default is.
    //
    // 24 bit is what every export before this feature existed was written at,
    // and `Prefs::exportBitDepth` derives its own stored default from this
    // one, so moving it would quietly change what a project that has never
    // touched the setting writes. Triangular, because the policy below turns
    // dither off everywhere it would be wrong anyway, so the only thing a
    // default of none could do is leave a 16 bit master undithered with
    // nothing to say so.
    checkExact ((double) (int) defaultDepth, (double) (int) Depth::int24,
                "the default export depth should be 24 bit");
    checkExact ((double) (int) defaultMode, (double) (int) Mode::triangular,
                "the default dither should be triangular");

    // A stored id nobody recognises has to land on the default rather than
    // past the end of the list. It is the same discipline Prefs::choiceId
    // exists for, and the reason is the same: these come out of a settings
    // file people edit by hand.
    for (int stored : { -1000, -1, numDepths, numDepths + 1, 99999 })
        checkExact (depthToStored (depthFromStored (stored)), depthToStored (defaultDepth),
                    "an out of range stored depth should read as the default");

    for (int stored : { -1000, -1, numModes, 7 })
        checkExact (modeToStored (modeFromStored (stored)), modeToStored (defaultMode),
                    "an out of range stored mode should read as the default");

    // The same thing asked of depthAt directly, which is the only reason the
    // check above holds. Removing depthFromStored's range guard altogether is
    // a genuine no-op today, because depthAt's own default answers with the
    // same depth, and the mutation pass found it so. The guard is kept
    // because a function that is only right by virtue of another function's
    // default is a trap for whoever edits the other function, and this is
    // what fails on the day somebody does.
    for (int stored : { -1000, -1, numDepths, 99999 })
        checkExact ((double) (int) depthAt (stored), (double) (int) defaultDepth,
                    "an unrecognised index should reach depthAt's default, "
                    "which has to be the default depth");

    // A known gap, still open, written down so it cannot quietly become a lie.
    //
    // It used to say the bound in modeFromStored was unobservable from outside
    // while there were exactly two modes and the default was the second of
    // them, because an out of range id falling through the guard would land on
    // the ternary's else branch, which was the default anyway, and that the day
    // a third mode arrived was the day it would stop being true. **The third
    // mode has arrived and it is still not true**, which is worth more than the
    // prediction was: the ternary became modeAt, modeAt has its own default
    // answering with the default mode, so removing modeFromStored's range
    // guard altogether is still a genuine no-op and an audit confirmed it by
    // doing exactly that and watching this file and PreferencesTest both pass.
    // The first draft of this comment claimed the gap had closed. It had not;
    // it had moved one function along, which is precisely what the depth side
    // already records about depthFromStored.
    //
    // So the check is the depth side's check, for the reason given there: a
    // function that is only right by virtue of another function's default is a
    // trap for whoever edits the other function, and this is what fails on the
    // day somebody gives modeAt a different default.
    for (int stored : { -1000, -1, numModes, 99999 })
        checkExact (modeToStored (modeAt (stored)), modeToStored (defaultMode),
                    "an unrecognised index should reach modeAt's default, "
                    "which has to be the default mode");

    static_assert (numModes == 3,
                   "a new mode needs adding to everyMode below, and to modeAt, name "
                   "and modeToStored, none of which the compiler forces");

    // Every id the list really has has to survive a round trip, or a setting
    // somebody chose turns into a different one on the next launch.
    for (int i = 0; i < numDepths; ++i)
        checkExact (depthToStored (depthFromStored (i)), i,
                    "a stored depth in range should round trip");

    for (int i = 0; i < numModes; ++i)
        checkExact (modeToStored (modeFromStored (i)), i,
                    "a stored mode in range should round trip");

    // Every entry the enum has, written out by hand deliberately. The
    // reachability check further down asks whether some stored id reaches
    // each one, which a list built out of depthAt could not ask at all.
    //
    // Nothing in C++ counts an enum's entries, so what keeps this list honest
    // is the assertion under it, which is the discipline the Mode bound above
    // uses and the one VoiceTest uses for the destinations nothing reaches
    // yet. A new depth cannot be reached from a stored id without numDepths
    // moving, and numDepths cannot move without this failing to compile and
    // sending whoever moved it here.
    const Depth everyDepth[] = { Depth::int16, Depth::int24, Depth::float32 };

    static_assert (numDepths == 3,
                   "a new depth needs adding to everyDepth below, and to bitsFor, "
                   "name and depthToStored, none of which the compiler forces");

    // The properties below are checked over the depths a stored id really
    // reaches rather than over the list above. The list is what somebody
    // updates by hand; the stored ids are what the preferences window builds
    // its menu from and what the engine exports at. They coincide today, and
    // the reachability check is what says so.
    for (int i = 0; i < numDepths; ++i)
    {
        const Depth d = depthAt (i);

        // The name is what the preferences menu shows and what the export's
        // own report says it wrote, so a swapped pair is a studio telling
        // somebody it wrote a 24 bit file when it wrote a 16 bit one.
        // Asserted as a property rather than against the strings: a name has
        // to carry its own word length, which no other entry's does.
        check (name (d) != nullptr && name (d)[0] != '\0', "a depth with no name");

        check (std::string (name (d)).find (std::to_string (bitsFor (d))) != std::string::npos,
               std::string ("a depth's name should say its word length: ") + name (d));

        // The policy, asserted as a property rather than as the expression
        // that implements it: only a reduction to 16 bit is dithered. A
        // greyed control in the window is not this, because the engine would
        // still be free to disagree with it.
        checkExact ((double) (int) modeFor (d, Mode::triangular),
                    (double) (int) (d == Depth::int16 ? Mode::triangular : Mode::none),
                    std::string ("only 16 bit should be dithered, and ") + name (d) + " disagrees");

        // Asking for none never turns dither on, which is the direction
        // somebody would notice least.
        checkExact ((double) (int) modeFor (d, Mode::none), (double) (int) Mode::none,
                    std::string ("asking for no dither should give none at ") + name (d));

        // The shaped mode is bound by the same depth policy as the flat one,
        // and at a rate that does have a design, so that this is the depth
        // half of the policy on its own. A 24 bit or float export asking for
        // shaping gets no dither at all rather than the flat dither: there is
        // no word length reduction worth linearising at 24 bit, and shaping
        // noise into a file that is going to be worked on further is the one
        // thing every vendor read says not to do.
        checkExact ((double) (int) resolve (d, Mode::shaped, 44100.0),
                    (double) (int) (d == Depth::int16 ? Mode::shaped : Mode::none),
                    std::string ("only 16 bit should be shaped, and ") + name (d) + " disagrees");

        // **And the two halves composed**, which neither of the checks above
        // nor anything in the rate section below asks for: a depth that must
        // not be dithered, at a rate that has no design, with shaping
        // selected. The answer has to be the depth policy's, because the rate
        // policy is only ever a fallback from shaping to flat dither and has
        // no business turning dither on for a depth that must not have it.
        //
        // This is here because the obvious way to write `resolve` gets it
        // wrong and nothing else notices. Guarding on `asked` rather than on
        // the depth resolved answer sends a 24 bit export at 64 kHz to
        // triangular, and then `describeFormat` prints "24 bit, triangular
        // dither" over a file the policy says must not be dithered. It is one
        // word different in the source, it survived the whole suite, and an
        // audit found it rather than a test.
        checkExact ((double) (int) resolve (d, Mode::shaped, 64000.0),
                    (double) (int) (d == Depth::int16 ? Mode::triangular : Mode::none),
                    std::string ("an undesigned rate may not dither ") + name (d));
    }

    // =====================================================================
    // The rate half of the policy
    // =====================================================================
    //
    // A shaping filter is designed for one sample rate, and the studio runs at
    // whatever the interface is set to. A rate with no design falls back to
    // flat triangular dither rather than borrowing the nearest filter, and the
    // reason that is a policy and not caution is measured in NoiseShape.h: two
    // octaves away a shaper does not merely work less well, it works
    // backwards, pushing noise into the midrange.
    //
    // Asserted through `resolve`, which is what both the export and the
    // quantiser call, rather than through `availableAt`, which is what a menu
    // calls. The two agreeing is the point.
    {
        // Every rate the table ships a design for keeps the shaping, including
        // the two at the top where the designs look least like each other.
        for (int i = 0; i < NoiseShape::numEntries; ++i)
        {
            const double rate = NoiseShape::table[i].rate;

            checkExact ((double) (int) resolve (Depth::int16, Mode::shaped, rate),
                        (double) (int) Mode::shaped,
                        "a designed rate should keep the shaping: "
                            + std::to_string ((long) rate));

            check (NoiseShape::availableAt (rate),
                   "a designed rate should be available: " + std::to_string ((long) rate));
        }

        // Inside the tolerance, which is five per cent and is FFmpeg's own
        // rule. 46500 is 3.1 per cent from 48000, so it keeps the 48 kHz
        // design: a device running a hair off its nominal rate is not a reason
        // to drop a feature.
        checkExact ((double) (int) resolve (Depth::int16, Mode::shaped, 46500.0),
                    (double) (int) Mode::shaped,
                    "a rate inside the tolerance should keep the shaping");

        // And the window is five per cent **of the designed rate**, which is
        // what NoiseShape.h says it is measured against and is a different
        // window from five per cent of the running rate. The two differ only
        // in a sliver at each edge, about a quarter of a per cent wide, so
        // nothing in the middle of the band can see which one is in force: the
        // edges are where it is observable at all.
        //
        // Checked at the outside edges of the table, where no neighbouring
        // entry's window overlaps and the answer is therefore one entry's
        // alone. The lowest design is 44100, whose window reaches down to
        // 41895, and the highest is 192000, whose window reaches up to 201600.
        // Measured against the running rate instead, the first of those
        // becomes 42000 and the second 202105.
        check (NoiseShape::availableAt (41896.0),
               "a rate just inside the bottom of the lowest design's window should be "
               "available");
        check (! NoiseShape::availableAt (41894.0),
               "a rate just outside the bottom of the lowest design's window should not be "
               "available");
        check (NoiseShape::availableAt (201599.0),
               "a rate just inside the top of the highest design's window should be available");
        check (! NoiseShape::availableAt (201601.0),
               "a rate just outside the top of the highest design's window should not be "
               "available");

        // And outside it the fallback is flat dither rather than no dither,
        // because the word length reduction still needs linearising. 64000 is
        // between two designs and close to neither, 8000 is below the lowest.
        for (double rate : { 8000.0, 22050.0, 32000.0, 64000.0, 384000.0 })
        {
            checkExact ((double) (int) resolve (Depth::int16, Mode::shaped, rate),
                        (double) (int) Mode::triangular,
                        "an undesigned rate should fall back to flat dither: "
                            + std::to_string ((long) rate));

            check (! NoiseShape::availableAt (rate),
                   "an undesigned rate should not be available: " + std::to_string ((long) rate));
        }

        // The rate never reaches past the shaped mode. Asking for flat dither
        // at a rate with no design must not turn it off, which is the error a
        // guard written one level too high would make.
        for (double rate : { 8000.0, 44100.0, 64000.0 })
        {
            checkExact ((double) (int) resolve (Depth::int16, Mode::triangular, rate),
                        (double) (int) Mode::triangular,
                        "the rate policy should not reach flat dither");

            checkExact ((double) (int) resolve (Depth::int16, Mode::none, rate),
                        (double) (int) Mode::none,
                        "the rate policy should not turn dither on");
        }

        // And the quantiser reports what it applied rather than what it was
        // asked for, which is what the export's status line reads.
        for (auto [rate, expected] : { std::pair<double, Mode> { 44100.0, Mode::shaped },
                                       { 46500.0, Mode::shaped },
                                       { 64000.0, Mode::triangular },
                                       {  8000.0, Mode::triangular } })
        {
            Quantiser q (Depth::int16, Mode::shaped, 1ull, rate);

            checkExact ((double) (int) q.getMode(), (double) (int) expected,
                        "a quantiser should report the mode it applied at "
                            + std::to_string ((long) rate));

            // The filter it holds has to agree with the mode it reports.
            // Shaping with an inert filter is the shape of fault this whole
            // header exists to prevent: the status line says the file was
            // shaped and the file carries flat dither, with nothing anywhere
            // to say which.
            checkExact ((double) q.getShaper().getOrder(),
                        expected == Mode::shaped ? (double) NoiseShape::order : 0.0,
                        "a quantiser's filter should agree with its mode at "
                            + std::to_string ((long) rate));
        }

        for (auto d : { Depth::int24, Depth::float32 })
        {
            Quantiser q (d, Mode::shaped, 1ull, 44100.0);

            checkExact ((double) q.getShaper().getOrder(), 0.0,
                        std::string ("nothing should be shaped at ") + name (d));
        }
    }

    // The dither mode's name has to identify the mode for the same reason,
    // and distinctness is not enough on its own: a swapped pair is still two
    // different strings. So the dithered one names the density it is and the
    // undithered one does not.
    check (std::string (name (Mode::triangular)).find ("triangular") != std::string::npos,
           std::string ("the dithered mode should name its density: ") + name (Mode::triangular));
    check (std::string (name (Mode::none)).find ("triangular") == std::string::npos,
           std::string ("the undithered mode should not name a density: ") + name (Mode::none));

    // The shaped mode has to say that it is shaped, and the flat one has to
    // not. Asserted as the property rather than against the literal string so
    // that the wording can be improved without failing, and asserted at all
    // because nothing did: returning "triangular dither" from the shaped arm
    // survived the whole suite, and it is not a cosmetic fault. The
    // preferences menu is built by looping `name (modeFromStored (i))`, so it
    // would offer two entries reading "triangular dither" and no way to tell
    // which was which, and `ExportJob::describeFormat` would report a shaped
    // file as triangular in the status bar, in every progress tick and in the
    // completion message. Both that header and this one say in as many words
    // that what the status line says is what the file carries, and this is the
    // check that holds them to it.
    check (std::string (name (Mode::shaped)).find ("shap") != std::string::npos,
           std::string ("the shaped mode should say it is shaped: ") + name (Mode::shaped));
    check (std::string (name (Mode::triangular)).find ("shap") == std::string::npos,
           std::string ("the flat mode should not claim shaping: ") + name (Mode::triangular));
    check (std::string (name (Mode::none)).find ("shap") == std::string::npos,
           std::string ("the undithered mode should not claim shaping: ") + name (Mode::none));

    // Every entry the enum has must be reachable from some stored id, which
    // is a different claim from the round trips above and from the out of
    // range checks, because both of those are bounded by the counts
    // themselves and so cannot see a count that is one short.
    //
    // The counts are also what builds the menu: PreferencesWindow fills its
    // two boxes with depthAt (i) and modeFromStored (i) for i below them. A
    // count one short therefore drops an entry from the menu and turns the
    // setting it had saved into the default on the next launch, with nothing
    // anywhere to say that the choice has gone.
    for (auto d : everyDepth)
    {
        bool reachable = false;

        for (int i = 0; i < numDepths; ++i)
            if (depthAt (i) == d)
                reachable = true;

        check (reachable, std::string ("no stored id reaches ") + name (d));
    }

    // No two depths may share a word length or a name.
    //
    // This is the check that catches a new depth added to the enum and to the
    // stored ids but not to bitsFor, whose switch has no default to stop at:
    // it falls through to the return after the closing brace, which is the 24
    // bit answer. Nothing in the project is built with -Werror, so the
    // unhandled case is three warnings in a CI log and a build that works.
    //
    // What it would then do is worth writing down, because it is this
    // project's recurring fault in a new place. Adding 8 bit at the end, which
    // the note in Dither.h about stored indices expressly contemplates, would
    // give it the 24 bit word length, the 24 bit scale, the 24 bit rails and
    // the 24 bit shift, while the menu and the export's own status line both
    // say "8 bit" over a file that is 24. And modeFor would answer none, so
    // the one depth that needs dither more than any other would be written
    // without it. Nothing errors.
    for (int i = 0; i < numDepths; ++i)
        for (int j = i + 1; j < numDepths; ++j)
        {
            const Depth a = depthAt (i), b = depthAt (j);

            check (bitsFor (a) != bitsFor (b),
                   std::string ("two depths share a word length: ") + name (a)
                       + " and " + name (b) + " are both " + std::to_string (bitsFor (a)) + " bit");

            check (std::string (name (a)) != name (b),
                   std::string ("two depths share a name: ") + name (a));
        }

    // Written out by hand for the reason everyDepth is, and kept honest by the
    // count assertion above rather than by anybody remembering.
    const Mode everyMode[] = { Mode::none, Mode::triangular, Mode::shaped };

    for (auto m : everyMode)
    {
        bool reachable = false;

        for (int i = 0; i < numModes; ++i)
            if (modeFromStored (i) == m)
                reachable = true;

        check (reachable, std::string ("no stored id reaches ") + name (m));
    }

    checkExact ((double) bitsFor (Depth::int16),   16.0, "16 bit should be 16 bits");
    checkExact ((double) bitsFor (Depth::int24),   24.0, "24 bit should be 24 bits");
    checkExact ((double) bitsFor (Depth::float32), 32.0, "32 bit float should be 32 bits");

    check (  isFixedPoint (Depth::int16),   "16 bit is a word length reduction");
    check (  isFixedPoint (Depth::int24),   "24 bit is a word length reduction");
    check (! isFixedPoint (Depth::float32), "32 bit float is not a word length reduction");

    // The rails, which have to match what JUCE's own integer path produces or
    // moving the export onto this path moves them by a least significant bit.
    checkExact (scaleFor (Depth::int16),      32768.0,   "16 bit scale");
    checkExact (scaleFor (Depth::int24),    8388608.0,   "24 bit scale");
    checkExact ((double) lowestCode  (Depth::int16),  -32768.0, "16 bit lowest code");
    checkExact ((double) highestCode (Depth::int16),   32767.0, "16 bit highest code");
    checkExact ((double) lowestCode  (Depth::int24), -8388608.0, "24 bit lowest code");
    checkExact ((double) highestCode (Depth::int24),  8388607.0, "24 bit highest code");

    // =====================================================================
    // The contract with JUCE's shift
    // =====================================================================
    //
    // write (const int**, n) takes codes spanning the whole 32 bit range and
    // the WAV writer narrows them with an arithmetic right shift. Checked
    // exhaustively at 16 bit, where every code can be tried, and over the
    // rails and a randomised spread at 24, because an export that is off by
    // one shift is an export that is wrong by 48 dB and nothing says so.
    for (int code = lowestCode (Depth::int16); code <= highestCode (Depth::int16); ++code)
        if ((leftJustified (code, Depth::int16) >> 16) != code)
        {
            fail ("a 16 bit code should survive JUCE's shift: " + std::to_string (code));
            break;
        }

    {
        std::mt19937 rng (20261022u);
        std::uniform_int_distribution<int> any (lowestCode (Depth::int24), highestCode (Depth::int24));

        bool ok = true;
        for (int i = 0; i < 200000 && ok; ++i)
        {
            const int code = i == 0 ? lowestCode (Depth::int24)
                           : i == 1 ? highestCode (Depth::int24)
                           : i == 2 ? 0
                           : i == 3 ? -1
                                    : any (rng);

            if ((leftJustified (code, Depth::int24) >> 8) != code)
            {
                fail ("a 24 bit code should survive JUCE's shift: " + std::to_string (code));
                ok = false;
            }
        }
    }

    // =====================================================================
    // The generator is the one it says it is
    // =====================================================================
    //
    // Everything else in this file measures the dither's distribution, which
    // is what the paper specifies and what the sound depends on. Two
    // breakages of the generator pass all of it: making the additive constant
    // even, which freezes the low bit of the state and halves the period, and
    // dropping the final avalanche step. Neither moves the density, the
    // moments, the flatness of the spectrum or the independence of two
    // channels by anything a measurement over a few million draws can see,
    // because what they cost is quality a long way out, so the only check
    // that can see them at all is the identity of the stream itself.
    //
    // Pinned against the reference implementation's own output for a seed of
    // zero, from Vigna's splitmix64.c, and not against this code's answer: a
    // figure generated by the thing under test moves when it moves and
    // pins nothing. Dither.h names SplitMix64 by name, so this is also what
    // makes that claim checkable rather than decorative.
    {
        const std::uint64_t published[] = { 0xe220'a839'7b1d'cdafull,
                                            0x6e78'9e6a'a1b9'65f4ull,
                                            0x06c4'5d18'8009'454full,
                                            0xf88b'b8a8'724c'81ecull,
                                            0x1b39'896a'51a8'749bull,
                                            0x53cb'9f0c'747e'a2eaull };

        std::uint64_t state = 0;

        for (size_t i = 0; i < std::size (published); ++i)
        {
            const std::uint64_t got = nextRandom (state);

            if (got != published[i])
            {
                char said[128];
                std::snprintf (said, sizeof (said),
                               "draw %zu of SplitMix64 from seed 0 should be %016llx, not %016llx",
                               i, (unsigned long long) published[i], (unsigned long long) got);
                fail (said);
                break;
            }
        }
    }

    // =====================================================================
    // The dither's own density
    // =====================================================================
    //
    // Triangular over two least significant bits, so its variance is
    // q^2 / 6, which is 2.0 in units of q^2 / 12. This is the check that
    // catches the two amplitude mistakes that are invisible from the output
    // of the quantiser alone: a triangular draw half this wide reads 0.5, and
    // a uniform draw this wide reads 4.0.
    {
        std::uint64_t state = 0x1234'5678'9abc'def0ull;
        Moments m;
        double lowest = 1.0e9, highest = -1.0e9;

        const long count = 1 << 22;
        for (long i = 0; i < count; ++i)
        {
            const double v = triangularDraw (state);
            m.add (v);
            lowest  = std::min (lowest, v);
            highest = std::max (highest, v);
        }

        checkClose (m.mean(), 0.0, 0.003, "the dither should have no mean");
        checkClose (m.powerTimes12(), 2.0, 0.02, "the dither's variance should be q^2 / 6");

        check (lowest  >= -1.0, "the dither should not reach below one step below");
        check (highest <=  1.0, "the dither should not reach above one step above");

        // And it really does use the whole span, so a draw that was quietly
        // narrower would not pass by sitting in the middle.
        check (lowest  < -0.97, "the dither should reach most of the way down");
        check (highest >  0.97, "the dither should reach most of the way up");

        // Triangular rather than merely bounded: a uniform draw of the same
        // span would put a tenth of its samples in each tenth of the range,
        // while a triangular one puts far more in the middle. Checked as the
        // fraction landing within half a step of zero, which is 0.75 for a
        // triangle on plus or minus one and 0.5 for a uniform.
        std::uint64_t again = 0x1234'5678'9abc'def0ull;
        long inner = 0;
        for (long i = 0; i < count; ++i)
            if (std::abs (triangularDraw (again)) <= 0.5)
                ++inner;

        checkClose ((double) inner / (double) count, 0.75, 0.005,
                    "the dither's density should be triangular rather than uniform");
    }

    // =====================================================================
    // The moments of the total error, swept across one step
    // =====================================================================
    //
    // The sharpest form of the whole claim. A direct current input swept
    // across one quantisation step is the worst case for noise modulation,
    // because an undithered quantiser's error there goes from nothing at a
    // level to half a step between levels, and one uniform draw's variance
    // goes from nothing to q^2 / 4 over the same sweep.
    //
    // Theorem 8 says both the mean and the variance are flat. So: the mean is
    // zero at every one of these positions, and the variance is 3.0 in units
    // of q^2 / 12 at every one of them.
    {
        const int  positions = 32;
        const long perPos    = 1 << 18;
        const double scale   = scaleFor (Depth::int16);

        double worstMean = 0.0, lowestVar = 1.0e9, highestVar = -1.0e9;
        double undWorstMean = 0.0, undLowestVar = 1.0e9, undHighestVar = -1.0e9;
        double worstAbsError = 0.0;

        for (int p = 0; p < positions; ++p)
        {
            // Offset by a whole number of steps as well as a fraction, so the
            // check is not sitting at the bottom of the range where a
            // quantiser can look better behaved than it is.
            const double x = 1000.0 + (double) p / (double) positions;

            Quantiser dithered   (Depth::int16, Mode::triangular, 0xabcdef00ull + (std::uint64_t) p, 44100.0);
            Quantiser undithered (Depth::int16, Mode::none,       0xabcdef00ull + (std::uint64_t) p, 44100.0);

            Moments d, u;

            for (long i = 0; i < perPos; ++i)
            {
                d.add (errorInSteps (dithered,   x, scale));

                const double ue = errorInSteps (undithered, x, scale);
                u.add (ue);
                worstAbsError = std::max (worstAbsError, std::abs (ue));
            }

            worstMean  = std::max (worstMean, std::abs (d.mean()));
            lowestVar  = std::min (lowestVar,  d.powerTimes12());
            highestVar = std::max (highestVar, d.powerTimes12());

            undWorstMean  = std::max (undWorstMean, std::abs (u.mean()));
            undLowestVar  = std::min (undLowestVar,  u.powerTimes12());
            undHighestVar = std::max (undHighestVar, u.powerTimes12());
        }

        // The first moment, flat and zero. This is also the check that would
        // catch the quantiser being changed back to a truncation, which reads
        // about -0.4997 here.
        check (worstMean < 0.01,
               "the dithered error's mean should be zero at every position: worst was "
                   + std::to_string (worstMean));

        // The second moment, flat at the published figure. Both halves
        // matter: a wrong constant means the wrong amount of dither, and a
        // spread means noise modulation whatever the constant is.
        checkClose (0.5 * (lowestVar + highestVar), 3.0, 0.02,
                    "the dithered error's power should be q^2 / 4");

        // In decibels, because that is the unit the claim means anything in
        // and because it does not have to be rescaled when the sample count
        // changes. Measured at 0.07 dB over 32 positions of a quarter of a
        // million samples each.
        //
        // Deliberately not given a decibel figure to beat for the undithered
        // case, because it does not have one: across this same sweep the
        // undithered error power runs from exactly 0 to exactly q^2 / 4, a
        // ratio with a zero in the bottom of it. A direct current input
        // sitting on a code has no error at all and one sitting half a step
        // off has the most there is. The undithered comparison that does
        // have a figure is the fading sine below, at 3.5 dB.
        const double movedDb = 10.0 * std::log10 (highestVar / lowestVar);
        check (movedDb < 0.25,
               "the dithered error's power should not move across the sweep: it moved by "
                   + std::to_string (movedDb) + " dB");

        // And the undithered quantiser fails both, which is what says the
        // checks above are measuring something rather than passing anything.
        check (undWorstMean > 0.05,
               "an undithered quantiser's error should have a signal dependent mean");

        check (undHighestVar - undLowestVar > 0.5,
               "an undithered quantiser's error power should move across the sweep");

        // Round to nearest, asserted directly on the error rather than on the
        // expression. A floor has its error in (-1, 0] and a round to nearest
        // in [-0.5, 0.5], so this one line is the difference between the
        // quantiser the theory assumes and the one JUCE would have given.
        check (worstAbsError <= 0.5 + 1.0e-9,
               "an undithered error should never exceed half a step: worst was "
                   + std::to_string (worstAbsError));
    }

    // =====================================================================
    // An exact tie rounds up
    // =====================================================================
    //
    // Mid tread round to nearest leaves exactly one case to decide, and
    // Dither.h decides it: floor(x + 1/2) sends a sample sitting exactly half
    // a step between two codes to the upper one. The two alternatives that
    // read as simplifications, lrint and nearbyint, follow the current
    // floating point rounding mode, which ties to even by default, so the
    // same mix would export differently on a platform or inside a host that
    // had set that mode to anything else. Nothing in this studio sets it,
    // which is exactly why nothing would notice.
    //
    // Not a curiosity of measure zero either. A tie needs the scaled sample
    // to land on a half, which is any float that is an odd multiple of half a
    // step: 2^-16 at 16 bit and 2^-24 at 24 bit, both exactly representable
    // and both ordinary numbers for a quiet tail to pass through. And 24 bit
    // is never dithered, so there is no draw to carry the decision off the
    // tie and the whole file is written this way.
    //
    // Both signs and both parities of the code, because ties to even agrees
    // with ties up on half of them, and which half depends on the sign.
    {
        for (auto d : { Depth::int16, Depth::int24 })
        {
            Quantiser q (d, Mode::none, 0ull, 44100.0);
            const double scale = scaleFor (d);

            for (int code : { -4, -3, -2, -1, 0, 1, 2, 3 })
            {
                // An odd numerator over twice the scale, so the float is
                // exact and the scaled double is exactly a half.
                const float sample = (float) (((double) code + 0.5) / scale);

                checkExact ((double) q.code (sample), (double) (code + 1),
                            std::string ("a sample exactly half a step above code ")
                                + std::to_string (code) + " should round up at " + name (d));
            }
        }
    }

    // =====================================================================
    // Noise modulation under a fading sine
    // =====================================================================
    //
    // The same property as above in the form somebody actually hears it: the
    // noise floor of a fade out should not follow the fade. Checked at levels
    // down to the bottom of a 16 bit word, because that is where it matters
    // and where an undithered quantiser is worst.
    {
        const double scale = scaleFor (Depth::int16);
        // Starting below full scale rather than at it, and this is a real
        // property rather than a convenience. A sine peaking at exactly 0
        // dBFS reaches the top code, so the dither pushes it past the top and
        // the clamp engages on the peaks. That is the documented decision in
        // Dither.h, it is what both reference implementations do, and it does
        // add a little to the measured error power, which would otherwise read
        // here as the dither failing to be flat. Clipping is checked on its
        // own below, where it is the subject rather than a contaminant.
        const double dbs[] = { -6.0, -20.0, -40.0, -60.0, -80.0, -90.0, -96.0 };

        double lowestVar = 1.0e9, highestVar = -1.0e9;
        double undLowestVar = 1.0e9, undHighestVar = -1.0e9;

        for (double db : dbs)
        {
            const double amp = std::pow (10.0, db / 20.0) * scale;

            Quantiser dithered   (Depth::int16, Mode::triangular, 0x5eed'0001ull, 44100.0);
            Quantiser undithered (Depth::int16, Mode::none,       0x5eed'0001ull, 44100.0);

            Moments d, u;

            // An irrational number of samples per cycle, so the sine does not
            // land on the same few phases over and over: at an exact divisor
            // of the sample rate an undithered quantiser repeats one short
            // pattern and reads far better than it is.
            const long count = 1 << 18;
            const double w = 2.0 * 3.14159265358979323846 * 1000.0 / 48000.0;

            for (long i = 0; i < count; ++i)
            {
                const double x = amp * std::sin (w * (double) i);
                d.add (errorInSteps (dithered,   x, scale));
                u.add (errorInSteps (undithered, x, scale));
            }

            lowestVar  = std::min (lowestVar,  d.powerTimes12());
            highestVar = std::max (highestVar, d.powerTimes12());

            undLowestVar  = std::min (undLowestVar,  u.powerTimes12());
            undHighestVar = std::max (undHighestVar, u.powerTimes12());
        }

        const double movedDb = 10.0 * std::log10 (highestVar / lowestVar);

        check (movedDb < 0.25,
               "the dithered noise floor should not move as a sine fades: it moved by "
                   + std::to_string (movedDb) + " dB");

        checkClose (0.5 * (lowestVar + highestVar), 3.0, 0.05,
                    "the dithered noise floor should sit at q^2 / 4 at every level");

        // Measured at 3.5 dB of wander undithered against 0.03 dB dithered,
        // so a threshold of 1 dB separates them with room to spare.
        const double undWanderDb = 10.0 * std::log10 (undHighestVar / undLowestVar);
        check (undWanderDb > 1.0,
               "an undithered noise floor should move as a sine fades: it moved by "
                   + std::to_string (undWanderDb) + " dB");
    }

    // =====================================================================
    // A signal below one least significant bit
    // =====================================================================
    //
    // The property the thing exists for, rather than a statistic about it: a
    // sine a quarter of a step high is below the resolution of the word and
    // comes through anyway, because the dither moves the quantiser's decision
    // around it. Undithered the same sine quantises to a constant and is
    // gone.
    //
    // Recovered by correlating against the known frequency, which is what a
    // transform would do at that bin and is simpler to read.
    {
        const double scale = scaleFor (Depth::int16);
        const double amp   = 0.25;                    // a quarter of one step

        // A whole number of cycles, so that the sine and cosine sums over the
        // record are exactly zero and a constant code contributes exactly
        // nothing to the correlation. Without this the input's own offset
        // leaks into the reading: at 2097152 samples of a 48 sample cycle the
        // leftover part cycle put 0.05 of a step of apparent signal into the
        // undithered case, which is a fifth of the amplitude being measured.
        const long   cycles = 43690;                  // 48 samples each
        const long   count  = cycles * 48;
        const double w      = 2.0 * 3.14159265358979323846 * 1000.0 / 48000.0;

        Quantiser dithered   (Depth::int16, Mode::triangular, 0xfeed'0002ull, 44100.0);
        Quantiser undithered (Depth::int16, Mode::none,       0xfeed'0002ull, 44100.0);

        double dSin = 0.0, dCos = 0.0, uSin = 0.0, uCos = 0.0;
        bool undCodeVaried = false;
        int firstUndCode = 0;

        for (long i = 0; i < count; ++i)
        {
            const double phase = w * (double) i;
            const double x     = 1000.0 + amp * std::sin (phase);

            const int dCode = dithered.code ((float) (x / scale));
            const int uCode = undithered.code ((float) (x / scale));

            if (i == 0)
                firstUndCode = uCode;
            else if (uCode != firstUndCode)
                undCodeVaried = true;

            dSin += (double) dCode * std::sin (phase);
            dCos += (double) dCode * std::cos (phase);
            uSin += (double) uCode * std::sin (phase);
            uCos += (double) uCode * std::cos (phase);
        }

        const double got = 2.0 * std::hypot (dSin, dCos) / (double) count;
        const double und = 2.0 * std::hypot (uSin, uCos) / (double) count;

        // Within a quarter of a decibel of the amplitude that went in.
        checkClose (20.0 * std::log10 (got / amp), 0.0, 0.25,
                    "a sine a quarter of a step high should survive dithering");

        // Undithered it is not merely attenuated, the output is one constant
        // code, so there is nothing of it left at all.
        check (! undCodeVaried,
               "an undithered quantiser should flatten a sub step sine to one code");

        check (und < 0.02 * amp,
               "an undithered quantiser should leave nothing of a sub step sine: "
                   + std::to_string (und / amp) + " of it survived");
    }

    // =====================================================================
    // Harmonic distortion of a low level sine
    // =====================================================================
    //
    // The other half of what the undithered error being a function of the
    // signal means: its energy lands on harmonics of the note, so it arrives
    // as distortion rather than hiss and it follows the music.
    //
    // Swept across amplitude rather than measured at one, and that is a
    // correction rather than a flourish. The draft of this test took a sine
    // four steps high, called four steps "where it is worst", and asserted
    // the worst harmonic stood above -40 dB. Every part of that was wrong.
    // Undithered distortion depends on where the sine's peaks fall relative
    // to the codes, so it swings by up to 14.1 dB between neighbouring half
    // steps: measured, -25.4 dB at three and a half steps, -39.5 at four,
    // -28.6 at four and a half. Four steps is a local best case, and the
    // threshold sat 0.55 dB from red, so moving the amplitude to the more
    // representative five would have turned the suite red with nothing
    // wrong in Dither.h at all. Tests/DitherProbe.cpp has the sweep the
    // figures come from.
    //
    // So what is asserted is the property rather than a figure: at every
    // amplitude, the undithered worst harmonic stands clear of the record's
    // own noise floor and the dithered one does not. Measured over this
    // sweep the two do not come close to meeting, undithered clearing by at
    // least 36.6 dB and dithered by at most 4.1 dB.
    //
    // Against the record's own floor rather than a fixed number of decibels,
    // because a fixed number is a statement about this record length and
    // nothing else: the floor falls as the square root of the number of
    // samples, so a fixed threshold becomes unreachable or meaningless the
    // moment somebody changes n.
    //
    // Honestly, that makes this form less sensitive to n rather than
    // independent of it. The distortion sits at a fixed level and the floor
    // moves, so the clearance moves with n just as hard, in the other
    // direction. Measured, the worst clearance over this sweep is 13.3 dB at
    // n = 2^13, 24.4 at 2^15, 36.6 at 2^17 and 42.6 at 2^18, so halving n
    // twice to make this section faster, which is the obvious thing to try,
    // turns it red with nothing wrong. The same goes for the top of the
    // sweep: clearance falls with amplitude and crosses 20 dB between 96 and
    // 128 steps, so extending the sweep upward needs the threshold looked at
    // rather than assumed. What is asserted is a property of this quantiser
    // at these amplitudes and this record length, which is what a
    // measurement can carry.
    {
        const double scale = scaleFor (Depth::int16);
        const int    n     = 1 << 17;
        const int    bin   = 97;               // an odd bin, so harmonics are distinct
        const double w     = 2.0 * 3.14159265358979323846 * (double) bin / (double) n;

        RealFFT fft (n);
        const int bins = fft.getNumBins();

        std::vector<float> out ((size_t) n);
        std::vector<std::complex<double>> spectrum ((size_t) bins);

        // The worst harmonic and the level of everything that is not one,
        // both relative to the fundamental.
        auto measure = [&] (double amp, Mode mode)
        {
            Quantiser q (Depth::int16, mode, 0xbeef'0003ull, 44100.0);

            for (int i = 0; i < n; ++i)
                out[(size_t) i] = (float) q.code ((float) (amp * std::sin (w * (double) i) / scale));

            fft.forward (out.data(), spectrum.data());

            const double fundamental = std::abs (spectrum[(size_t) bin]);

            double worstHarmonic = 0.0, floorSum = 0.0;
            int    floorCount = 0;

            for (int k = 2; k < bins; ++k)
            {
                const double mag = std::abs (spectrum[(size_t) k]) / fundamental;

                // A harmonic of the fundamental, including the fundamental's
                // own bin and its immediate neighbours, which carry leakage
                // and are not distortion.
                const bool isHarmonic = (k % bin) == 0 || std::abs (k - bin) <= 2;

                if (isHarmonic)
                {
                    // A true harmonic, and only those. The condition above
                    // also keeps the fundamental's neighbours out of the
                    // floor, where they would be leakage rather than noise,
                    // but they are not distortion either and they must not
                    // reach this maximum: k / bin is 0 or 1 for all of them,
                    // so a test on k / bin alone lets every one of them
                    // through. With the sine on an exact bin they hold
                    // ordinary noise and nothing shows, and the first person
                    // to move it off the grid, which is the obvious way to
                    // make this more realistic, would see the dithered check
                    // fail at -0.04 dB and go looking at the dither.
                    if (k % bin == 0 && k / bin >= 2 && k / bin <= 7)
                        worstHarmonic = std::max (worstHarmonic, mag);
                }
                else
                {
                    floorSum += mag * mag;
                    ++floorCount;
                }
            }

            struct Result { double worstDb, floorDb; };
            return Result { 20.0 * std::log10 (worstHarmonic),
                            20.0 * std::log10 (std::sqrt (floorSum / (double) std::max (1, floorCount))) };
        };

        // From one and a half steps, which is about the quietest a sine can
        // be and still cross more than two codes, up to sixteen, by which
        // point the distortion is falling away on its own.
        for (double amp : { 1.5, 2.0, 2.5, 3.0, 3.5, 4.0, 4.5, 5.0, 6.0, 8.0, 12.0, 16.0 })
        {
            const auto und = measure (amp, Mode::none);
            const auto dit = measure (amp, Mode::triangular);

            const std::string at = " at " + std::to_string (amp) + " steps";

            // Twenty decibels of clearance, against a measured worst case of
            // 36.6, so this has sixteen decibels in hand at the tightest
            // amplitude in the sweep.
            check (und.worstDb > und.floorDb + 20.0,
                   "an undithered low level sine should show harmonic distortion" + at
                       + ": worst harmonic " + std::to_string (und.worstDb)
                       + " dB against a floor of " + std::to_string (und.floorDb) + " dB");

            // Dithered, the largest harmonic is one more sample of the same
            // noise the rest of the spectrum is made of. Measured, the worst
            // case over this sweep is 4.1 dB, against a threshold of 10.
            //
            // What sets that margin is the exponential tail of one noise
            // bin's power rather than how many bins are looked at, which is
            // six. Swept over 700 seeds against all twelve amplitudes, four
            // of the 8400 draws cleared more than 10 dB and the largest was
            // 10.9, so a different seed would redden this check roughly once
            // in 175 tries. The seed is fixed, so the test is deterministic
            // and cannot flake in CI, but changing it is not the free edit
            // it looks like: anybody who does should re-run that sweep
            // rather than just the one new seed. Rare event counts are
            // themselves noisy, so read it as an order of magnitude.
            check (dit.worstDb < dit.floorDb + 10.0,
                   "a dithered low level sine should show no harmonic above the noise" + at
                       + ": worst harmonic " + std::to_string (dit.worstDb)
                       + " dB against a floor of " + std::to_string (dit.floorDb) + " dB");
        }
    }

    // =====================================================================
    // The error spectrum is flat
    // =====================================================================
    //
    // The only check here that tells this dither from the one Ardour ships
    // under the same name. Differencing successive draws rather than summing
    // two fresh ones gives the same triangular density, the same variance of
    // q^2 / 6, the same flat first and second moments and the same total
    // error power, and a first order high pass spectrum: about q^2 / 12 at low
    // frequency rising to five times that at Nyquist. Every other check in
    // this file passes for both.
    //
    // Averaged over many blocks, because one periodogram of a noise process
    // has as much spread as it has size. That is the same lesson TiltTest
    // records for measuring a noise spectrum.
    {
        const double scale  = scaleFor (Depth::int16);
        const int    n      = 1 << 12;
        const int    blocks = 64;

        RealFFT fft (n);
        const int bins = fft.getNumBins();

        std::vector<double> power ((size_t) bins, 0.0);
        std::vector<float>  block ((size_t) n);
        std::vector<std::complex<double>> spectrum ((size_t) bins);

        Quantiser q (Depth::int16, Mode::triangular, 0xc0ff'ee04ull, 44100.0);

        // A slow sine under it rather than silence, so the quantiser is
        // actually working: with a constant input the error would be the
        // dither folded through one fixed decision and the test would be
        // measuring less than it looks.
        const double w = 2.0 * 3.14159265358979323846 * 220.0 / 48000.0;
        long sample = 0;

        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < n; ++i, ++sample)
            {
                const double x = 3000.0 * std::sin (w * (double) sample);
                block[(size_t) i] = (float) errorInSteps (q, x, scale);
            }

            fft.forward (block.data(), spectrum.data());

            for (int k = 0; k < bins; ++k)
            {
                const double mag = std::abs (spectrum[(size_t) k]);
                power[(size_t) k] += mag * mag;
            }
        }

        // Six bands from the bottom of the range to Nyquist, each averaged,
        // and each expressed in units of q^2 / 12 so the expected value is
        // 3.0 across all of them. Direct current and the first few bins are
        // left out: the sine under the test is at 220 Hz and its own
        // quantised fundamental lives down there.
        const double expected = 3.0;
        double lowest = 1.0e9, highest = -1.0e9;

        for (int band = 0; band < 6; ++band)
        {
            const int from = std::max (8, (int) ((double) bins * (double) band / 6.0));
            const int to   = (int) ((double) bins * (double) (band + 1) / 6.0);

            double sum = 0.0;
            int    count = 0;

            for (int k = from; k < to && k < bins; ++k)
            {
                ++count;
                sum += power[(size_t) k];
            }

            if (count == 0)
                continue;

            // Normalised so that a white error of variance v reads v.
            //
            // The transform is unscaled, so Parseval gives a total of n^2 v
            // across all n bins of a block. A real signal's bins mirror, so
            // the n/2 + 1 distinct bins each carry an expected n * v, not
            // n * v / 2: getting that factor of two wrong is why this read
            // 6.0 against an expected 3.0 on the first run, which is the
            // argument for the test asserting a figure the theory predicts
            // rather than whatever the first run happened to produce.
            const double density = 12.0 * (sum / (double) count)
                                        / ((double) blocks * (double) n);

            lowest  = std::min (lowest, density);
            highest = std::max (highest, density);

            checkClose (density, expected, 0.25,
                        "the error spectrum should be flat in band " + std::to_string (band));
        }

        // And flat across the bands rather than merely near the right level
        // in each, which is the form that catches a tilt. A first order high
        // pass would read about 1.0 at the bottom and 5.0 at the top, so a
        // ratio of 1 dB is far more than any plausible estimation spread and
        // far less than the 7 dB that error would show.
        const double tiltDb = 10.0 * std::log10 (highest / lowest);
        check (tiltDb < 1.0,
               "the error spectrum should not be tilted: it tilted by "
                   + std::to_string (tiltDb) + " dB");
    }

    // =====================================================================
    // Two channels get independent dither
    // =====================================================================
    //
    // Checked by cancellation, which is the method Synth/Lfo.h's test already
    // uses for the same question: two identical streams subtract to exactly
    // nothing, and two independent ones subtract to twice the power. Without
    // this, a stereo export would carry the same noise on both channels,
    // which images it in the centre rather than spreading it across the
    // field.
    {
        const double scale = scaleFor (Depth::int16);

        Quantiser left  (Depth::int16, Mode::triangular, 1, 44100.0);
        Quantiser right (Depth::int16, Mode::triangular, 2, 44100.0);
        Quantiser same  (Depth::int16, Mode::triangular, 1, 44100.0);

        Moments independent, identical;

        const long count = 1 << 20;
        const double w = 2.0 * 3.14159265358979323846 * 330.0 / 48000.0;

        for (long i = 0; i < count; ++i)
        {
            const double x = 500.0 * std::sin (w * (double) i);

            const double l = errorInSteps (left,  x, scale);
            const double r = errorInSteps (right, x, scale);
            const double s = errorInSteps (same,  x, scale);

            independent.add (l - r);
            identical.add (l - s);
        }

        // Two independent errors of power q^2 / 4 each, so the difference has
        // twice that: 6.0 in units of q^2 / 12.
        checkClose (independent.powerTimes12(), 6.0, 0.05,
                    "two channels' dither should be independent");

        // The same seed is the degenerate case, and it has to read as exactly
        // nothing or the check above is not measuring what it claims.
        checkExact (identical.power(), 0.0,
                    "two quantisers from one seed should produce identical output");
    }

    // =====================================================================
    // Clipping, nonsense, and the bounds of a code
    // =====================================================================
    {
        for (auto d : { Depth::int16, Depth::int24 })
        {
            Quantiser q (d, Mode::triangular, 0xdead'0005ull, 44100.0);

            // The rails are asserted undithered, because they are a claim
            // about the quantiser rather than about the dither. Dithered, full
            // scale negative legitimately comes back one code up when the
            // draw goes that way, which is the linearisation working and not
            // a rail moving.
            {
                Quantiser plain (d, Mode::none, 0ull, 44100.0);

                checkExact ((double) plain.code (-1.0f), (double) lowestCode (d),
                            std::string ("full scale negative should be the lowest code at ") + name (d));

                // Full scale positive is one code past the top, so it clamps.
                // The same thing JUCE's integer path does, where INT_MAX >> 16
                // is 32767 rather than 32768.
                checkExact ((double) plain.code (1.0f), (double) highestCode (d),
                            std::string ("full scale positive should clamp to the highest code at ") + name (d));

                // A NaN or an infinity has to be defined rather than merely
                // unlikely: converting either to an integer is undefined, and
                // carrying it into the file would put the extreme code there
                // with the loudest possible click on it. Read as silence,
                // which then goes through the ordinary path, so dithered it is
                // dithered silence rather than exactly zero.
                checkExact ((double) plain.code (std::numeric_limits<float>::quiet_NaN()), 0.0,
                            std::string ("a NaN sample should be silence at ") + name (d));
                checkExact ((double) plain.code (std::numeric_limits<float>::infinity()), 0.0,
                            std::string ("an infinite sample should be silence at ") + name (d));
                checkExact ((double) plain.code (-std::numeric_limits<float>::infinity()), 0.0,
                            std::string ("a negative infinite sample should be silence at ") + name (d));
            }

            for (float nonsense : { std::numeric_limits<float>::quiet_NaN(),
                                    std::numeric_limits<float>::infinity(),
                                    -std::numeric_limits<float>::infinity() })
                check (std::abs (q.code (nonsense)) <= 1,
                       std::string ("nonsense should be within a step of silence at ") + name (d));

            // Nothing, however absurd, may leave the range the file can hold.
            // A code outside it is not a loud sample, it is a wrapped one,
            // which is full scale noise of the opposite sign.
            std::mt19937 rng (7u);
            std::uniform_real_distribution<float> wild (-1000.0f, 1000.0f);

            for (int i = 0; i < 200000; ++i)
            {
                const float s = i == 0 ? 0.0f
                              : i == 1 ? -0.0f
                              : i == 2 ? std::numeric_limits<float>::denorm_min()
                              : i == 3 ? -std::numeric_limits<float>::max()
                              : i == 4 ? std::numeric_limits<float>::max()
                                       : wild (rng);

                const int code = q.code (s);

                if (code < lowestCode (d) || code > highestCode (d))
                {
                    fail (std::string ("a code left the range at ") + name (d) + ": "
                              + std::to_string (code) + " from " + std::to_string (s));
                    break;
                }
            }

            // Silence in is silence out, dither or no dither. The dither is
            // added before the quantiser, so a draw of more than half a step
            // on a silent input would round to a non zero code: a quarter of
            // the samples of a digital black file would be plus or minus one
            // least significant bit. That is correct, it is what makes the
            // quantiser linear, and it is also why a file exported from
            // silence is not bit for bit empty. Asserted in that direction so
            // nobody later "fixes" it.
            Quantiser quiet (d, Mode::triangular, 0x1111ull, 44100.0);
            bool anyNonZero = false;

            for (int i = 0; i < 1000; ++i)
                if (quiet.code (0.0f) != 0)
                    anyNonZero = true;

            if (modeFor (d, Mode::triangular) == Mode::triangular)
                check (anyNonZero, "dithered silence should not be bit for bit empty");
            else
                check (! anyNonZero, "undithered silence should be exactly empty");
        }
    }

    // =====================================================================
    // What clipping costs, and that the clamp is what does it
    // =====================================================================
    //
    // The decision in Dither.h is to clamp rather than to reserve headroom,
    // and the argument for it is that the dither can push a sample past full
    // scale by at most one step. These are the two halves of that argument,
    // measured.
    //
    // Measured on the error rather than on the code, and that distinction
    // cost two attempts at this check, both of which are worth recording
    // because both looked right.
    //
    // Reaching the highest code is not clipping: a mix that peaks at the
    // highest code is supposed to produce it. And a sine peaking at exactly
    // full scale almost never shows the clamp at all, because it would need a
    // sample landing within a hair of the peak and a dither draw near the top
    // of its range at that same sample, which over a quarter of a million
    // samples did not once happen. A property that needs two independent
    // coincidences is not a property, it is a lottery, and a check built on
    // one passes or fails by the seed.
    {
        const double scale = scaleFor (Depth::int16);
        const double w     = 2.0 * 3.14159265358979323846 * 997.0 / 48000.0;
        const long   count = 1 << 18;

        // Half of the argument: within full scale, and at it, the file is
        // never further from the mix than the rounding plus the dither, which
        // is half a step plus one step. At 16 bit that bound is -86.8 dBFS, so
        // no headroom is worth reserving against it.
        for (double peakSteps : { 1.0, 100.0, scale / 2.0, scale - 2.0, scale })
        {
            Quantiser q (Depth::int16, Mode::triangular, 0x9999ull, 44100.0);
            double worst = 0.0;

            for (long i = 0; i < count; ++i)
            {
                const double x = peakSteps * std::sin (w * (double) i);
                worst = std::max (worst, std::abs (errorInSteps (q, x, scale)));
            }

            check (worst <= 1.5 + 1.0e-9,
                   "a mix within full scale should never be further off than the rounding plus the "
                   "dither: at a peak of " + std::to_string (peakSteps)
                       + " steps the worst error was " + std::to_string (worst) + " steps");
        }

        // The other half: past full scale the clamp is what happens, and it
        // lands exactly on the rail rather than somewhere near it or wrapped
        // round to the other one. A wrapped code is not a loud sample, it is
        // full scale noise of the opposite sign.
        //
        // Carried out to the largest float there is, and at both depths,
        // because the thing that is not enough here is checking that the code
        // stayed in range. Clamping after the conversion to int rather than
        // before it reads as the tidier line and is the mistake the comment
        // in Dither.h is about: every code stays in range, and every large
        // positive sample lands on the bottom rail, because the conversion
        // itself is undefined past about 2^31 and gives the most negative
        // integer in practice, which the clamp then passes through as being
        // perfectly in bounds. Nothing raises, either: GCC's
        // -fsanitize=undefined does not include float-cast-overflow. The only
        // check that can see it is one that says which rail.
        {
            for (auto d : { Depth::int16, Depth::int24 })
            {
                Quantiser q (d, Mode::none, 0ull, 44100.0);

                for (float over : { 1.0001f, 1.5f, 2.0f, 1000.0f, 1.0e20f, 1.0e30f,
                                    std::numeric_limits<float>::max() })
                {
                    checkExact ((double) q.code (over), (double) highestCode (d),
                                std::string ("a sample above full scale should clamp to the highest "
                                             "code at ") + name (d) + ": " + std::to_string (over));
                    checkExact ((double) q.code (-over), (double) lowestCode (d),
                                std::string ("a sample below full scale should clamp to the lowest "
                                             "code at ") + name (d) + ": " + std::to_string (over));
                }
            }
        }

        // And with the dither on, so that a draw cannot carry a clamped sample
        // back off the rail in the wrong direction.
        {
            Quantiser q (Depth::int16, Mode::triangular, 0xaaaaull, 44100.0);
            long offRail = 0;

            for (long i = 0; i < count; ++i)
                if (q.code (2.0f) != highestCode (Depth::int16))
                    ++offRail;

            checkExact ((double) offRail, 0.0,
                        "a dithered sample well above full scale should still clamp to the rail");
        }
    }

    // =====================================================================
    // The shaped mode: the error spectrum is (q^2 / 4) |NTF(f)|^2
    // =====================================================================
    //
    // The single most important check in here, and the only one that can tell
    // an error feedback loop from a filter laid over the dither. The written
    // code is the input plus the quantiser's own error passed through
    // NTF(z) = 1 - sum_j c[j] z^-(j+1), so the error's power spectral density
    // is the flat q^2 / 4 that Theorem 8 gives, multiplied by |NTF(f)|^2.
    //
    // Compared against that closed form, computed from the coefficients
    // through `Filter::ntfDb`, rather than against a second run of the loop.
    // Three different things all produce a spectrum of roughly this shape and
    // only one of them is this loop:
    //
    //   * The dither filtered and the quantiser's error left flat, which is
    //     what feeding back `rounded - dithered` gives. The dither is then
    //     outside the loop in Zoelzer's sense, the shaped part is the rounding
    //     error alone, and the spectrum comes out as a flat q^2 / 6 with a
    //     shaped q^2 / 12 on top of it: 2.6 where this expects 1.6 at the
    //     bottom of the band and 143 where it expects 423 at the top.
    //   * The error fed back with the wrong sign, which gives |NTF(f)|^2 with
    //     the coefficients negated: 1.7 dB up at the bottom of the band rather
    //     than 2.3 dB down. Still monic, and not still minimum phase, which is
    //     NoiseShapeTest's to see rather than this measurement's.
    //   * The history shifted the wrong way or not at all, which gives a
    //     different transfer function out of the same coefficients.
    //
    // What this does not check is the coefficients themselves. They come out
    // of `shippedFor`, which is also what `ntfDb` is asked about, so a wrong
    // table satisfies both sides of this comparison. That is NoiseShapeTest's
    // job, and the two figures pinned below as literals from NoiseShape.h's
    // own published table are what makes a wrong table visible from here as
    // well.
    {
        const double scale = scaleFor (Depth::int16);
        const double rate  = 44100.0;

        // Long blocks and a window, for the measurement floor recorded above
        // averagedSpectrum. Without the window the quiet bands here read 0.3
        // dB high from the loud end of the same spectrum leaking into them,
        // and at the higher rates the same reading is out by 10 dB.
        const int n      = 1 << 14;
        const int blocks = 48;

        Quantiser onDc   (Depth::int16, Mode::shaped, 0x5a9e'0001ull, rate);
        Quantiser onSine (Depth::int16, Mode::shaped, 0x5a9e'0002ull, rate);

        const NoiseShape::Filter filter = onDc.getShaper().getFilter();

        checkExact ((double) filter.order, (double) NoiseShape::order,
                    "the shaped mode at 44.1 kHz should hold the shipped order");

        // Mid scale direct current, which is the cleanest input there is for
        // this: the quantiser is working on every sample, the loop is the only
        // thing moving the decision point, and nothing of the input itself
        // lands anywhere in the error spectrum to be mistaken for noise. The
        // half step keeps it off a code, where an undithered quantiser would
        // have no error at all.
        auto dcError = [&] { return errorInSteps (onDc, 1000.5, scale); };

        // And a low level sine as well, because direct current is also the one
        // input for which every sample's correction comes from the same place.
        // 997 Hz is prime against the block length, so the error record does
        // not repeat.
        long sample = 0;
        const double w = 2.0 * 3.14159265358979323846 * 997.0 / rate;
        auto sineError = [&]
        {
            const double x = 1000.5 + 3000.0 * std::sin (w * (double) sample++);
            return errorInSteps (onSine, x, scale);
        };

        const auto dcPsd   = averagedSpectrum (dcError,   n, blocks);
        const auto sinePsd = averagedSpectrum (sineError, n, blocks);
        const auto expected = closedFormSpectrum (filter, rate, n);

        const int bins = (int) dcPsd.size();

        // Sixteen bands from direct current to Nyquist. Bin zero is kept
        // rather than skipped, which it has to be for this input: the error of
        // a direct current input has no fundamental in it to contaminate the
        // bottom of the band, and the gain at direct current is the one figure
        // the sign of the whole design turns on.
        double worstDc = 0.0, worstSine = 0.0;

        for (int band = 0; band < 16; ++band)
        {
            const int from = (int) ((double) bins * (double) band / 16.0);
            const int to   = (int) ((double) bins * (double) (band + 1) / 16.0);

            const double want = bandAverage (expected, from, to);
            const double gotDc   = 10.0 * std::log10 (bandAverage (dcPsd,   from, to) / want);
            const double gotSine = 10.0 * std::log10 (bandAverage (sinePsd, from, to) / want);

            worstDc   = std::max (worstDc,   std::abs (gotDc));
            worstSine = std::max (worstSine, std::abs (gotSine));
        }

        // Measured at 0.074 dB on the direct current input and 0.094 dB on
        // the sine, over 786432 samples a side. A threshold of 0.5 dB is five
        // times that and a long way under the smallest of the errors listed
        // above, the quietest of which moves a band by 2 dB.
        check (worstDc < 0.5,
               "the shaped error spectrum should be (q^2 / 4) |NTF|^2 on a direct current "
               "input: the worst band was out by " + std::to_string (worstDc) + " dB");

        check (worstSine < 0.5,
               "the shaped error spectrum should be (q^2 / 4) |NTF|^2 under a sine: "
               "the worst band was out by " + std::to_string (worstSine) + " dB");

        // The two figures NoiseShape.h publishes for this rate, pinned as
        // literals rather than read back out of the filter, so that a
        // coefficient set which is not the one the designer produces is
        // visible from here and not only from NoiseShapeTest.
        //
        // The gain at direct current is also the one place the sign convention
        // shows: written with the other sign the published five tap set is 5.4
        // dB up here rather than down, and every structural property of it
        // still holds.
        const double atDc  = 10.0 * std::log10 (bandAverage (dcPsd, 0, 17) / 3.0);
        const double atNyq = 10.0 * std::log10 (bandAverage (dcPsd, bins - 48, bins) / 3.0);

        // Measured at -2.317 and 21.484. Both are band averages over bins
        // next to the two rails rather than readings at them, so each sits a
        // few hundredths of a decibel off the point figure before any
        // estimation spread, which is what the tolerance is for. The breakages
        // it is there to see are a long way outside it: the sign flipped reads
        // +1.81 dB at direct current and one coefficient zeroed reads +5.58.
        checkClose (atDc, -2.2534, 0.4,
                    "the shaped error should sit at the published gain at direct current");
        checkClose (atNyq, 21.5131, 0.4,
                    "the shaped error should sit at the published gain at Nyquist");

        check (atDc < 0.0,
               "the shaping must take noise out of the bottom of the band, not add it: "
               "it measured " + std::to_string (atDc) + " dB there");

        // The measurement pointed at something known, in both directions,
        // because a band comparison that cannot fail proves nothing. White
        // noise of the same total power as the dithered quantiser's error is
        // what the triangular mode produces and what every one of the
        // breakages above tends towards, and it has to be rejected; the same
        // noise convolved with the transfer function has to be accepted.
        {
            std::uint64_t flatState = 0x7e57'0003ull;

            // Uniform over plus or minus sqrt(3)/2, so its variance is q^2 / 4
            // exactly: the point is that the shape is wrong, not the level.
            auto white = [&] { return uniformDraw (flatState) * std::sqrt (3.0); };

            std::uint64_t shapedState = 0x7e57'0004ull;
            double history[NoiseShape::maxOrder] = {};

            auto throughNtf = [&]
            {
                const double e = uniformDraw (shapedState) * std::sqrt (3.0);
                double y = e;

                for (int j = 0; j < filter.order; ++j)
                    y -= filter.c[j] * history[j];

                for (int j = filter.order - 1; j > 0; --j)
                    history[j] = history[j - 1];

                history[0] = e;
                return y;
            };

            const auto flatPsd   = averagedSpectrum (white,      n, blocks);
            const auto shapedPsd = averagedSpectrum (throughNtf, n, blocks);

            double worstFlat = 0.0, worstShaped = 0.0;

            for (int band = 0; band < 16; ++band)
            {
                const int from = (int) ((double) bins * (double) band / 16.0);
                const int to   = (int) ((double) bins * (double) (band + 1) / 16.0);
                const double want = bandAverage (expected, from, to);

                worstFlat   = std::max (worstFlat,
                                        std::abs (10.0 * std::log10 (bandAverage (flatPsd,   from, to) / want)));
                worstShaped = std::max (worstShaped,
                                        std::abs (10.0 * std::log10 (bandAverage (shapedPsd, from, to) / want)));
            }

            // Measured, the flat error is rejected by 21.4 dB and the
            // convolution is accepted to 0.10 dB.
            check (worstFlat > 10.0,
                   "the band comparison should reject a flat error of the right power: it was "
                   "out by only " + std::to_string (worstFlat) + " dB");

            check (worstShaped < 0.5,
                   "the band comparison should accept the right spectrum from a plain "
                   "convolution, or its own floor is what it is measuring: it was out by "
                       + std::to_string (worstShaped) + " dB");
        }
    }

    // =====================================================================
    // Every shipped design, through the loop
    // =====================================================================
    //
    // The same claim at every rate the table carries, because a design that
    // reaches the loop at one rate and not at another is the fault the whole of
    // NoiseShape.h is about. Coarser than the 44.1 kHz check above, four bands
    // and a quarter of the record, because what it is looking for is a
    // transfer function that is not the one the entry declares rather than a
    // tenth of a decibel.
    //
    // The two highest rates are the ones worth having here. Their designs look
    // nothing like the 44.1 kHz one, 36 dB down at direct current against 2.3,
    // and they are the ones where a loop that quietly used the wrong entry
    // would still produce a plausibly shaped file.
    {
        const double scale = scaleFor (Depth::int16);
        const int n = 1 << 13, blocks = 24;

        for (int e = 0; e < NoiseShape::numEntries; ++e)
        {
            const double rate = NoiseShape::table[e].rate;

            Quantiser q (Depth::int16, Mode::shaped, 0x4a7e'0000ull + (std::uint64_t) e, rate);
            const NoiseShape::Filter filter = q.getShaper().getFilter();

            auto next = [&] { return errorInSteps (q, 1000.5, scale); };

            const auto psd      = averagedSpectrum (next, n, blocks);
            const auto expected = closedFormSpectrum (filter, rate, n);
            const int  bins     = (int) psd.size();

            double worst = 0.0;

            for (int band = 0; band < 4; ++band)
            {
                const int from = (int) ((double) bins * (double) band / 4.0);
                const int to   = (int) ((double) bins * (double) (band + 1) / 4.0);

                worst = std::max (worst, std::abs (10.0 * std::log10 (bandAverage (psd, from, to)
                                                                      / bandAverage (expected, from, to))));
            }

            // Measured, the worst of the four bands over the six designs
            // runs from 0.079 to 0.116 dB.
            check (worst < 0.6,
                   "the loop should realise the design shipped for "
                       + std::to_string ((long) rate) + " Hz: the worst band was out by "
                       + std::to_string (worst) + " dB");

            // And the total, which is the trade this feature makes, against
            // the figure the entry itself declares. Measured over the same
            // record as the spectrum.
            double sumSq = 0.0;
            long   count = 0;

            Quantiser again (Depth::int16, Mode::shaped, 0x4a7e'1000ull + (std::uint64_t) e, rate);

            for (long i = 0; i < (1L << 19); ++i)
            {
                const double err = errorInSteps (again, 1000.5, scale);
                sumSq += err * err;
                ++count;
            }

            const double penaltyDb = 10.0 * std::log10 (12.0 * sumSq / (double) count / 3.0);

            checkClose (penaltyDb, filter.unweightedPenaltyDb(), 0.1,
                        "the shaped error's total power should be the dither's times the "
                        "filter's unweighted penalty at " + std::to_string ((long) rate) + " Hz");
        }
    }

    // =====================================================================
    // What the whole trade costs, and what it buys
    // =====================================================================
    //
    // Theorem 8 gives the dithered quantiser's error a power of q^2 / 4, and
    // Parseval turns the filter into a factor of sum_k h_k^2 on top of it,
    // which is 1 + sum_j c[j]^2 because the transfer function is monic. So the
    // total is (q^2 / 4) (1 + sum c^2), and NoiseShape.h publishes that for
    // 44.1 kHz as 13.253 dB.
    //
    // Pinned against the published literal as well as against the filter's own
    // figure, for the reason the spectrum section gives: the filter's figure
    // comes from the same coefficients the loop is using, so the two agree
    // whatever the coefficients are.
    //
    // By the Gerzon and Craven theorem this number cannot be negative, and
    // that is worth asserting rather than assuming: a shaped export is louder
    // on a meter than a flat dithered one, always, and somebody reading a mix
    // report has to be able to find out why.
    {
        const double scale = scaleFor (Depth::int16);
        const double rate  = 44100.0;
        const long   count = 1L << 21;

        Quantiser shaped (Depth::int16, Mode::shaped,     0x70'7a1ull, rate);
        Quantiser flat   (Depth::int16, Mode::triangular, 0x70'7a1ull, rate);

        const NoiseShape::Filter filter = shaped.getShaper().getFilter();

        Moments s, t;

        const double w = 2.0 * 3.14159265358979323846 * 311.0 / rate;

        for (long i = 0; i < count; ++i)
        {
            const double x = 1000.5 + 2000.0 * std::sin (w * (double) i);
            s.add (errorInSteps (shaped, x, scale));
            t.add (errorInSteps (flat,   x, scale));
        }

        // The flat mode is the reference and has to still read what the rest
        // of this file says it reads, or the comparison means nothing.
        checkClose (t.powerTimes12(), 3.0, 0.05,
                    "the flat mode's error power should still be q^2 / 4");

        const double measuredPenalty = 10.0 * std::log10 (s.powerTimes12() / t.powerTimes12());

        // Measured at 13.255 dB over two million samples, against the 13.253
        // the table publishes.
        checkClose (measuredPenalty, 13.253, 0.1,
                    "the shaped mode should cost the published 13.253 dB of flat noise at "
                    "44.1 kHz");

        checkClose (measuredPenalty, filter.unweightedPenaltyDb(), 0.1,
                    "the shaped mode's cost should be the filter's own unweighted penalty");

        check (filter.unweightedPenaltyDb() > 0.0,
               "the noise cannot be reduced, only moved: the unweighted penalty must be "
               "positive");

        // And the mean is still nothing, which is the first moment of
        // Theorem 8 surviving the loop. A shaper that leaked a constant would
        // put direct current into the file under the noise, which is what the
        // truncation this header replaced did.
        check (std::abs (s.mean()) < 0.01,
               "the shaped error should have no mean: it was " + std::to_string (s.mean()));
    }

    // =====================================================================
    // The user facing claim, in the terms a musician would state it
    // =====================================================================
    //
    // Everything above is about transfer functions. This is the sentence the
    // feature exists to make true: in the few kilohertz the ear hears best,
    // the shaped file is quieter than the flat dithered one, and the price is
    // that it is louder overall.
    //
    // Both halves have to be asserted. Each one on its own is satisfied by
    // something useless: a filter that simply attenuated everything would pass
    // the first, and flat dither at a higher level would pass the second.
    {
        const double scale = scaleFor (Depth::int16);
        const double rate  = 44100.0;
        const int    n     = 1 << 14;
        const int    blocks = 48;

        Quantiser shaped (Depth::int16, Mode::shaped,     0xea9'0001ull, rate);
        Quantiser flat   (Depth::int16, Mode::triangular, 0xea9'0002ull, rate);

        auto shapedError = [&] { return errorInSteps (shaped, 1000.5, scale); };
        auto flatError   = [&] { return errorInSteps (flat,   1000.5, scale); };

        const auto shapedPsd = averagedSpectrum (shapedError, n, blocks);
        const auto flatPsd   = averagedSpectrum (flatError,   n, blocks);

        // 2 to 8 kHz, which is where ITU-R BS.468-4 puts its maximum and where
        // Logic quotes POW-r 3's own figure.
        const int from = (int) (2000.0 * (double) n / rate);
        const int to   = (int) (8000.0 * (double) n / rate) + 1;

        const double quieterDb = 10.0 * std::log10 (bandAverage (flatPsd,   from, to)
                                                  / bandAverage (shapedPsd, from, to));

        // Measured at 11.70 dB, against a closed form of 11.62 for the band.
        // Logic documents POW-r 2 at 5 to 10 dB and POW-r 3 at about 20 dB in
        // the 2 to 4 kHz region, and Waves document 6, 12 and 18 dB for their
        // three amounts, so this sits in the middle of the published range for
        // one shaping amount and the threshold below is deliberately well
        // under it rather than fitted to it.
        check (quieterDb > 8.0,
               "the shaped mode should be materially quieter than the flat one between 2 and "
               "8 kHz: it was " + std::to_string (quieterDb) + " dB quieter");

        checkClose (quieterDb, 11.7, 0.4,
                    "the shaped mode's suppression between 2 and 8 kHz");

        // And the price, over the whole band. Measured from the same two
        // spectra so that the two halves of the claim are the same
        // measurement read two ways.
        const double louderDb = 10.0 * std::log10 (bandAverage (shapedPsd, 0, (int) shapedPsd.size())
                                                 / bandAverage (flatPsd,   0, (int) flatPsd.size()));

        check (louderDb > 8.0,
               "the shaped mode should be louder than the flat one across the whole band, "
               "which is what the theorem says it must be: it was "
                   + std::to_string (louderDb) + " dB louder");

        // Measured at 13.284, against the 13.253 the table publishes. Read
        // off the spectrum rather than from the total power above, which is
        // the same quantity by Parseval and a differently noisy estimate of
        // it.
        checkClose (louderDb, 13.253, 0.4,
                    "the shaped mode's cost across the whole band");
    }

    // =====================================================================
    // Theorem 8 with the loop closed
    // =====================================================================
    //
    // The same sweep the flat mode gets above, over a direct current input
    // across one quantisation step, which is the worst case for noise
    // modulation. The mean and the variance of the total error must not depend
    // on where in the step the input sits.
    //
    // This is what fails if the dither ends up outside the loop. The quantiser
    // error is the dither plus the rounding error and only the sum of those
    // two has moments the theorem flattens: the rounding error on its own is
    // as signal dependent as an undithered quantiser's, so shaping it alone
    // and adding flat dither on top puts the modulation straight back, at the
    // level the filter leaves it.
    {
        const int    positions = 32;
        const long   perPos    = 1 << 18;
        const double scale     = scaleFor (Depth::int16);

        double worstMean = 0.0, lowestVar = 1.0e9, highestVar = -1.0e9;

        for (int p = 0; p < positions; ++p)
        {
            const double x = 1000.0 + (double) p / (double) positions;

            // A different stream per position, so a flat reading cannot come
            // from every position seeing the same draws.
            Quantiser q (Depth::int16, Mode::shaped, 0x5eed'0000ull + 7919ull * (std::uint64_t) p, 44100.0);

            Moments m;

            for (long i = 0; i < perPos; ++i)
                m.add (errorInSteps (q, x, scale));

            worstMean  = std::max (worstMean, std::abs (m.mean()));
            lowestVar  = std::min (lowestVar,  m.powerTimes12());
            highestVar = std::max (highestVar, m.powerTimes12());
        }

        check (worstMean < 0.01,
               "the shaped error's mean should be zero at every position in the step: worst "
               "was " + std::to_string (worstMean));

        const double movedDb = 10.0 * std::log10 (highestVar / lowestVar);

        // 0.3 dB rather than the 0.25 the flat mode gets, and the difference is
        // the measurement's own spread rather than a weaker claim. The shaped
        // error is correlated over the length of the filter, so a variance
        // taken over the same number of samples is a noisier estimate of it:
        // measured, this sweep moves by 0.11 dB at 2^18 samples a position,
        // 0.08 at 2^19 and 0.06 at 2^20, which is an estimate converging
        // rather than an input dependence.
        check (movedDb < 0.3,
               "the shaped error's power should not move across the sweep: it moved by "
                   + std::to_string (movedDb) + " dB");

        // At the level the penalty says, so a sweep that was flat at the wrong
        // level could not pass.
        checkClose (0.5 * (lowestVar + highestVar), 3.0 * std::pow (10.0, 13.253 / 10.0), 1.0,
                    "the shaped error's power should sit at the published penalty at every "
                    "position in the step");
    }

    // =====================================================================
    // The error the loop feeds back is the quantiser's own, and bounded
    // =====================================================================
    //
    // The claim at `NoiseShape::Shaper::largestError`, measured rather than
    // argued. What the loop feeds back is `round(d + v) - d`, the dither plus
    // the rounding error, which is bounded by one and a half steps for every
    // input there is. Feeding back the written code's error instead would put
    // thousands of steps in there on a clipped sample.
    //
    // Recovered from the written file rather than read out of the loop, which
    // is what makes it a check on the loop rather than on a copy of it. The
    // total error is NTF applied to the fed back error, so running that
    // relation forward,
    //
    //   e[n] = t[n] + sum_j c[j] e[n-1-j]
    //
    // gives the error back from the total. It is a stable recursion exactly
    // because every zero of the transfer function lies inside the unit circle,
    // which is the guarantee Levinson-Durbin is chosen for and which nothing
    // downstream of the designer could otherwise notice the absence of. So
    // this also fails, by diverging, on a loop whose history is shifted the
    // wrong way or whose sign is reversed: the recursion then inverts
    // something other than what produced the record.
    {
        const double scale = scaleFor (Depth::int16);
        const double rate  = 44100.0;

        for (int which = 0; which < 3; ++which)
        {
            Quantiser q (Depth::int16, Mode::shaped, 0xb0'0'd5ull + (std::uint64_t) which, rate);
            const NoiseShape::Filter filter = q.getShaper().getFilter();

            const long count = 1L << 19;
            std::vector<double> recovered ((size_t) count, 0.0);

            Moments m;
            double worst = 0.0;

            const double w = 2.0 * 3.14159265358979323846 * 997.0 / rate;

            for (long i = 0; i < count; ++i)
            {
                const double x = which == 0 ? 1000.5
                               : which == 1 ? 3000.0 * std::sin (w * (double) i)
                                            : 0.0;

                const double t = errorInSteps (q, x, scale);

                double e = t;

                for (int j = 0; j < filter.order; ++j)
                {
                    const long k = i - 1 - j;

                    if (k >= 0)
                        e += filter.c[j] * recovered[(size_t) k];
                }

                recovered[(size_t) i] = e;
                worst = std::max (worst, std::abs (e));
                m.add (e);
            }

            const std::string at = which == 0 ? " on direct current"
                                 : which == 1 ? " under a sine"
                                              : " on silence";

            // One step of dither plus half a step of rounding, and nothing
            // ever reaches it: measured, the worst over half a million samples
            // is 1.4897 steps.
            check (worst <= NoiseShape::Shaper::largestError,
                   "the fed back error should never exceed one and a half steps" + at
                       + ": worst was " + std::to_string (worst));

            // And it is the dithered quantiser's own error, so Theorem 8's
            // figure holds for it: q^2 / 4, flat, with no mean. This is the
            // check that the dither is inside the loop rather than beside it.
            // Feeding back `rounded - dithered` leaves the rounding error in
            // here instead, whose power is nearer q^2 / 12 and which this
            // recursion no longer inverts, so it reads neither the right level
            // nor within the bound.
            checkClose (m.powerTimes12(), 3.0, 0.05,
                        "the fed back error should have the dithered quantiser's own power"
                            + at);

            check (std::abs (m.mean()) < 0.005,
                   "the fed back error should have no mean" + at + ": it was "
                       + std::to_string (m.mean()));

            // Strictly inside the clamp in `accept`, on every one of those
            // samples, which is the other half of what that clamp claims: it
            // is protecting the loop from a caller and not from the quantiser,
            // so an ordinary export never reaches it. Were it reached, the
            // spectrum and the power checks above would both be measuring a
            // clipped loop.
            check (worst < NoiseShape::Shaper::largestError,
                   "the clamp in accept should never fire in ordinary operation" + at);
        }
    }

    // =====================================================================
    // The loop is bounded for every input there is
    // =====================================================================
    //
    // Nothing a plugin can hand the engine may push the written code out of
    // range or the loop out of its bound, and that includes samples far above
    // full scale, a NaN and an infinity, mixed into ordinary material so that
    // the loop carries state across them rather than meeting each one fresh.
    //
    // The bound is a property of the structure: the correction is at most the
    // sum of the coefficient magnitudes times the largest error the loop can
    // hold, and the sample itself adds a step of dither and half a step of
    // rounding, which is `Filter::peakExcursionSteps`. 17.88 steps for the
    // 44.1 kHz design, which at 16 bit is -65 dBFS.
    {
        const double scale = scaleFor (Depth::int16);
        const double rate  = 44100.0;

        Quantiser q (Depth::int16, Mode::shaped, 0x7'71'dull, rate);
        const NoiseShape::Filter filter = q.getShaper().getFilter();

        const double excursionBound  = filter.peakExcursionSteps (NoiseShape::Shaper::largestError);
        const double correctionBound = sumOfMagnitudes (filter) * NoiseShape::Shaper::largestError;

        checkClose (excursionBound, 17.8785, 0.001,
                    "the 44.1 kHz design's peak excursion");

        std::mt19937 rng (424242u);
        std::uniform_real_distribution<float> ordinary (-0.9f, 0.9f);

        double worstExcursion = 0.0, worstCorrection = 0.0;
        long   outOfRange = 0;

        for (long i = 0; i < 400000; ++i)
        {
            // Mostly ordinary material, with nonsense and absurd levels woven
            // through it at intervals that are coprime, so every combination
            // of a wild sample landing on a loop that is already excited comes
            // up.
            const float s = (i % 97 == 0)  ? std::numeric_limits<float>::quiet_NaN()
                          : (i % 101 == 0) ? std::numeric_limits<float>::infinity()
                          : (i % 103 == 0) ? -std::numeric_limits<float>::infinity()
                          : (i % 31 == 0)  ? ordinary (rng) * 1.0e6f
                          : (i % 37 == 0)  ? ordinary (rng) * 2.0f
                          : (i % 41 == 0)  ? std::numeric_limits<float>::max()
                          : (i % 43 == 0)  ? -std::numeric_limits<float>::max()
                                           : ordinary (rng);

            const int code = q.code (s);

            if (code < lowestCode (Depth::int16) || code > highestCode (Depth::int16))
                ++outOfRange;

            // The excursion is a claim about an input the file can hold.
            // Outside full scale the clamp is what happens and the distance
            // from the code to the input is the clipping, which is the
            // subject of the next section rather than this one. Inside it,
            // the clamp can only move the written code towards the input, so
            // the bound covers the rails as well.
            const double x = std::isfinite (s) ? (double) s * scale : 0.0;

            if (x >= (double) lowestCode (Depth::int16) && x <= (double) highestCode (Depth::int16))
                worstExcursion = std::max (worstExcursion, std::abs ((double) code - x));

            worstCorrection = std::max (worstCorrection, std::abs (q.getShaper().correction()));
        }

        checkExact ((double) outOfRange, 0.0,
                    "a shaped code left the range the file can hold");

        // Measured at 10.20 steps against a bound of 17.88, which is the
        // ordinary gap between a sum of magnitudes and what a random walk
        // through them actually reaches.
        check (worstExcursion <= excursionBound,
               "the shaped error should stay inside the design's peak excursion: it reached "
                   + std::to_string (worstExcursion) + " of " + std::to_string (excursionBound)
                   + " steps");

        check (worstCorrection <= correctionBound,
               "the correction should stay inside the sum of the coefficient magnitudes: it "
               "reached " + std::to_string (worstCorrection) + " of "
                   + std::to_string (correctionBound));

        // And it really does get most of the way there, so the bound is not
        // passing by being nowhere near anything.
        check (worstExcursion > 0.25 * excursionBound,
               "this stress should drive the loop somewhere near its bound: it only reached "
                   + std::to_string (worstExcursion) + " steps");
    }

    // =====================================================================
    // Clipping, and coming back from it
    // =====================================================================
    //
    // The decision in NoiseShape.h is to feed back the quantiser's own error
    // rather than the written code's, so clipping behaves exactly as it did
    // before the shaper existed, and the error stays bounded by a property of
    // the structure rather than by a constant.
    //
    // **What the rejected alternative actually does was measured, and it is
    // not what the first draft of this comment said.** That draft said a
    // clipped sample's error of thousands of steps, through coefficients whose
    // magnitudes sum to 10.9, would move the next sample by tens of thousands
    // and clip it in turn, so that a passage above full scale would become a
    // square wave at the rail and stay one. An audit built it both ways and
    // measured the loop self limiting: as the correction grows the clipped
    // error grows the other way, and `accept`'s clamp holds the correction
    // under 16.4 steps in any case, so the codes sit at the rail exactly as
    // they do here and recovery takes under nine samples either way.
    //
    // That has a consequence for the three checks below on where the codes
    // sit, and it is worth being plain about it rather than leaving them
    // looking stronger than they are: at 0.3 of full scale the input is 22937
    // steps from the rail and no version of this loop can reach it, so those
    // three cannot fail under the design they were written to exclude. They
    // are kept as cheap invariants. **The one that distinguishes the two
    // designs is the spread of the correction while codes are pinned**, which
    // reads 2.21 here against 0.08 for the alternative, because the
    // alternative saturates its history against the clamp and stops moving.
    // That is the check with something to say.
    {
        const double scale = scaleFor (Depth::int16);
        const double rate  = 44100.0;

        Quantiser q (Depth::int16, Mode::shaped, 0xc11'9'5ull, rate);
        const NoiseShape::Filter filter = q.getShaper().getFilter();
        const double excursionBound = filter.peakExcursionSteps (NoiseShape::Shaper::largestError);

        // Ordinary material first, so the loop is already carrying state.
        for (int i = 0; i < 400; ++i)
            q.code (0.3f);

        // First: the rail, and only the rail. Not oscillating between the two
        // of them, which is what a loop chasing its own clipped error does.
        long notAtRail = 0, atTheOtherRail = 0;
        Moments duringClip;

        for (int i = 0; i < 4000; ++i)
        {
            const int code = q.code (1.5f);

            if (code != highestCode (Depth::int16))
                ++notAtRail;

            if (code == lowestCode (Depth::int16))
                ++atTheOtherRail;

            duringClip.add (q.getShaper().correction());
        }

        checkExact ((double) notAtRail, 0.0,
                    "a passage above full scale should sit at the rail");
        checkExact ((double) atTheOtherRail, 0.0,
                    "a passage above full scale should never reach the other rail");

        // Second, and this is the one that distinguishes the two designs while
        // the clipping is going on rather than afterwards. The loop is being
        // fed `rounded - wanted`, which is still the dither plus the rounding
        // error even while every written code is pinned to the rail, so the
        // correction keeps moving exactly as much as it does in ordinary
        // material. A loop fed the clipped code's error instead sees a figure
        // thousands of steps out, which `accept` clamps to its own limit, so
        // its correction stops moving and sits at a constant.
        Quantiser quiet (Depth::int16, Mode::shaped, 0xc11'9'5ull, rate);
        Moments ordinary;

        for (int i = 0; i < 400; ++i)
            quiet.code (0.3f);

        for (int i = 0; i < 4000; ++i)
        {
            quiet.code (0.3f);
            ordinary.add (quiet.getShaper().correction());
        }

        const double clipSpread = std::sqrt (std::max (0.0, duringClip.power()
                                                            - duringClip.mean() * duringClip.mean()));
        const double plainSpread = std::sqrt (std::max (0.0, ordinary.power()
                                                             - ordinary.mean() * ordinary.mean()));

        // Measured at 2.211 against 2.234, so the ratio is well inside a
        // hundredth. The threshold is a quarter, and the failure it is there
        // for reads zero.
        check (clipSpread > 0.75 * plainSpread,
               "the loop should still see its own dither while the output is clipped: the "
               "correction moved by " + std::to_string (clipSpread) + " against "
                   + std::to_string (plainSpread) + " in ordinary material");

        // Third: coming back. Within the order of the filter, which is how
        // many samples of history there are, the output has to be ordinary
        // again. The hazard is the loop holding a clipped sample's error and
        // re-clipping from it, which would keep the output at the rail long
        // after the music came down.
        double worstAfter = 0.0;
        long   railsAfter = 0;
        Moments after;

        for (int i = 0; i < 60000; ++i)
        {
            const double x = 0.3 * scale;
            const int code = q.code (0.3f);

            if (i < NoiseShape::order)
                continue;

            const double err = (double) code - x;

            worstAfter = std::max (worstAfter, std::abs (err));
            after.add (err);

            if (code == highestCode (Depth::int16) || code == lowestCode (Depth::int16))
                ++railsAfter;
        }

        checkExact ((double) railsAfter, 0.0,
                    "the output should not still be at a rail after the level comes down");

        check (worstAfter <= excursionBound,
               "the error should be inside the design's bound within "
                   + std::to_string (NoiseShape::order) + " samples of the level coming down: "
                   "worst was " + std::to_string (worstAfter));

        // And ordinary rather than merely bounded: the error power is back at
        // the penalty the design costs, which a loop still ringing from the
        // clipping would not be. Measured at 64.09 against the 63.45 the
        // penalty predicts, over sixty thousand samples.
        checkClose (after.powerTimes12(), 3.0 * std::pow (10.0, filter.unweightedPenaltyDb() / 10.0), 4.0,
                    "the error power should be ordinary again after the clipping");
    }

    // =====================================================================
    // What `accept` promises about an absurd error, and that nothing uses it
    // =====================================================================
    //
    // `accept` is public, and the one thing a caller could do with it that the
    // quantiser cannot is hand it the clipped code's error, which is the
    // design NoiseShape.h rejects. So it clamps, and the clamp is a promise to
    // a caller rather than a part of the loop: the section above measures the
    // loop never reaching it.
    {
        const NoiseShape::Filter filter = NoiseShape::shippedFor (44100.0);
        const double bound = sumOfMagnitudes (filter) * NoiseShape::Shaper::largestError;

        for (double absurd : { 1.0e9, -1.0e9, 32768.0, -32768.0, 1.6, -1.6,
                               std::numeric_limits<double>::max() })
        {
            NoiseShape::Shaper s (filter);
            s.accept (absurd);

            // Clamped to the limit exactly, which is the contract stated.
            // Asserted as an identity rather than as a bound, because a clamp
            // made tighter satisfies every bound there is while quietly
            // clipping the loop in ordinary operation.
            const double wanted = -filter.c[0] * (absurd > 0.0 ? NoiseShape::Shaper::largestError
                                                               : -NoiseShape::Shaper::largestError);

            checkExact (s.correction(), wanted,
                        "accept should clamp an absurd error to the loop's own limit: "
                            + std::to_string (absurd));

            check (std::abs (s.correction()) <= bound,
                   "an absurd error should not drive the correction past the bound: "
                       + std::to_string (absurd));
        }

        // The value that defeated the clamp, which an audit found and which
        // the list above had left out. std::clamp hands a NaN straight back,
        // because both of its comparisons are false, so the one thing a caller
        // can pass that the clamp would not bound was the one thing with no
        // sign to bound it towards. It reads as nothing now, and the check is
        // that it does not become sticky: a NaN in the history would make
        // every correction after it a NaN, then the rounded value, and the
        // cast of that to an integer is undefined rather than merely wrong,
        // which this file's own header already records about float casts and
        // the sanitizers.
        for (double notANumber : { std::numeric_limits<double>::quiet_NaN(),
                                   -std::numeric_limits<double>::quiet_NaN() })
        {
            NoiseShape::Shaper s (filter);
            s.accept (notANumber);

            checkExact (s.correction(), 0.0, "a NaN error should read as nothing");

            s.accept (0.5);
            s.accept (-0.25);

            check (std::isfinite (s.correction()),
                   "and should not make every correction after it a NaN");
        }

        // An error inside the limit passes through untouched, which is what
        // says the clamp is a clamp and not an attenuation.
        for (double ordinary : { 0.0, 0.5, -0.5, 1.4999, -1.4999 })
        {
            NoiseShape::Shaper s (filter);
            s.accept (ordinary);

            checkExact (s.correction(), -filter.c[0] * ordinary,
                        "accept should pass an ordinary error through untouched: "
                            + std::to_string (ordinary));
        }

        // A shaper with nothing in it yet asks for no correction, which is
        // what a quantiser starting on a new file has to be. A loop that
        // carried history over from the last file would put the end of it into
        // the first few samples of the next.
        for (double rate : { 44100.0, 96000.0, 192000.0 })
        {
            Quantiser fresh (Depth::int16, Mode::shaped, 99ull, rate);

            checkExact (fresh.getShaper().correction(), 0.0,
                        "a new quantiser should ask for no correction at "
                            + std::to_string ((long) rate));

            // And so the first sample it writes is within the rounding and the
            // dither alone, with none of the design's excursion on it.
            const double scale = scaleFor (Depth::int16);

            check (std::abs (errorInSteps (fresh, 1000.5, scale)) <= NoiseShape::Shaper::largestError,
                   "a new quantiser's first sample should carry no history at "
                       + std::to_string ((long) rate));
        }

        // The modes that do not shape hold an inert shaper rather than a
        // special case, which is what lets `code` have one path through it.
        for (auto m : { Mode::none, Mode::triangular })
        {
            Quantiser q (Depth::int16, m, 5ull, 44100.0);

            checkExact ((double) q.getShaper().getOrder(), 0.0,
                        std::string ("the ") + name (m) + " mode should hold an inert shaper");
            checkExact (q.getShaper().correction(), 0.0,
                        std::string ("the ") + name (m) + " mode should ask for no correction");
        }
    }

    // =====================================================================
    // The fallback is flat dither, really and not nominally
    // =====================================================================
    //
    // A rate with no design gets the flat mode, and what that has to mean is
    // the error spectrum of the flat mode rather than the word triangular in a
    // status line. The failure it excludes is a policy that ignored the rate:
    // `shippedFor` then hands back an inert filter, the mode still reads
    // shaped, and the file is flat dithered with the export saying it was
    // shaped.
    {
        const double scale = scaleFor (Depth::int16);
        const int n = 1 << 13, blocks = 24;

        for (double rate : { 64000.0, 8000.0 })
        {
            Quantiser q (Depth::int16, Mode::shaped, 0xfa11'0000ull, rate);

            checkExact ((double) (int) q.getMode(), (double) (int) Mode::triangular,
                        "an undesigned rate should report flat dither at "
                            + std::to_string ((long) rate));

            auto next = [&] { return errorInSteps (q, 1000.5, scale); };

            const auto psd  = averagedSpectrum (next, n, blocks);
            const int  bins = (int) psd.size();

            double lowest = 1.0e9, highest = -1.0e9;

            for (int band = 0; band < 6; ++band)
            {
                const int from = (int) ((double) bins * (double) band / 6.0);
                const int to   = (int) ((double) bins * (double) (band + 1) / 6.0);
                const double density = bandAverage (psd, from, to);

                lowest  = std::min (lowest, density);
                highest = std::max (highest, density);

                checkClose (density, 3.0, 0.25,
                            "the fallback's error spectrum should be the flat mode's at "
                                + std::to_string ((long) rate) + " Hz, band "
                                + std::to_string (band));
            }

            const double tiltDb = 10.0 * std::log10 (highest / lowest);

            check (tiltDb < 1.0,
                   "the fallback's error spectrum should not be tilted at "
                       + std::to_string ((long) rate) + " Hz: it tilted by "
                       + std::to_string (tiltDb) + " dB");
        }
    }

    // =====================================================================
    // Two exports of an unchanged mix are the same file
    // =====================================================================
    //
    // Dither.h claims this out loud, and it is load bearing: it is the only
    // way to tell a change in the mix from a change in the noise. The shaped
    // mode has to be as deterministic as the others, which is also the reason
    // the coefficients are a table rather than designed at export time, since
    // no two C libraries agree in the last bits of `pow` and `cos`.
    {
        const long count = 20000;

        auto render = [&] (Mode mode, std::uint64_t seed, double rate)
        {
            Quantiser q (Depth::int16, mode, seed, rate);
            std::vector<int> codes ((size_t) count);
            const double w = 2.0 * 3.14159265358979323846 * 997.0 / 44100.0;

            for (long i = 0; i < count; ++i)
                codes[(size_t) i] = q.code ((float) (0.4 * std::sin (w * (double) i)
                                                     + 0.0001 * std::sin (w * 7.0 * (double) i)));

            return codes;
        };

        for (auto m : everyMode)
        {
            check (render (m, 12345ull, 44100.0) == render (m, 12345ull, 44100.0),
                   std::string ("two exports with the same seed should be the same file in ")
                       + name (m));
        }

        // Two channels of one file, seeded differently, must not carry the
        // same noise, or a stereo export images it in the centre instead of
        // spreading it. Checked here for the shaped mode specifically: the
        // shaper is per channel and a shared one would correlate them however
        // the dither was seeded.
        check (render (Mode::shaped, 1ull, 44100.0) != render (Mode::shaped, 2ull, 44100.0),
               "two channels' shaped noise should differ");

        // And the rate is part of what decides the file, because the filter
        // is. 44.1 and 48 kHz are 0.4 dB apart in weighted gain and their
        // coefficients are nothing like each other.
        check (render (Mode::shaped, 1ull, 44100.0) != render (Mode::shaped, 1ull, 48000.0),
               "the shaped mode's output should depend on the rate it was designed for");

        // The flat mode does not depend on the rate at all, which is the other
        // half of that: a rate reaching the dither rather than the filter
        // would make a flat dithered export of the same mix differ between two
        // devices.
        check (render (Mode::triangular, 1ull, 44100.0) == render (Mode::triangular, 1ull, 96000.0),
               "the flat mode's output should not depend on the sample rate");
    }

    // =====================================================================
    // A float export is not quantised at all
    // =====================================================================
    //
    // There is no word length reduction, so there is nothing to linearise and
    // adding noise would be pure loss. Ardour makes this structural rather
    // than a default, hard coding no dither in its float converter, and
    // nothing read recommends dithering a float export.
    checkExact ((double) (int) modeFor (Depth::float32, Mode::triangular), (double) (int) Mode::none,
                "a float export should never be dithered");

    if (failures == 0)
        std::printf ("DitherTest: all checks passed\n");
    else
        std::printf ("DitherTest: %d check(s) failed\n", failures);

    return failures == 0 ? 0 : 1;
}
