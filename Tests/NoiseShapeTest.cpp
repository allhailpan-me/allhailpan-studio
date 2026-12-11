// ---------------------------------------------------------------------------
// Checks the shaping filter: the weighting it is designed against, the design
// itself, the table that ships its output, and the loop's own arithmetic.
//
// DitherTest covers the other half, which is what the quantiser does with a
// filter once it has one. The division is deliberate: both sides of that
// file's spectrum comparison read the same coefficient table, so a wrong table
// satisfies it. **This is the only file that can say the table is the designer's
// output and the designer is right.**
//
// Every one of the following produces a filter that runs, shapes, and is
// wrong:
//
//   * The whole coefficient vector negated. It boosts noise into the band the
//     ear hears best by 5.4 dB, and it keeps the filter monic and keeps its
//     unweighted penalty to the last bit. It does NOT keep minimum phase, and
//     that was measured rather than assumed: the brief this file was written
//     from said the flipped filter keeps a zero log integral so that only the
//     gain at DC could see it, and the flipped sets measure +9.4 to +12.9 dB.
//     So two checks see it, and both are kept, because a positive log integral
//     says only that something is wrong where a lift at DC says what.
//   * A design truncated from a cepstral factorisation, which can push zeros
//     outside the unit circle. The filter still high passes, and the log
//     integral goes positive, which is the theorem saying the filter is
//     strictly worse than its order allows. Nothing else notices.
//   * The weighting interpolated linearly in frequency rather than in its
//     logarithm. Every tabulated point is still exact, so a check on the table
//     passes; the curve between 1 and 2 kHz is then out by 3 dB.
//   * A table that is not the designer's output, which is the whole thing this
//     change is about: the five coefficients this project rejected are
//     unshippable because no source says which rate they are for, and a table
//     here that had drifted from its own derivation would be the same object.
//   * The acceptance window measured against the running rate rather than the
//     designed one. The two differ by a sliver a quarter of a per cent wide at
//     each edge.
//   * A shaper whose history is read in the wrong order, so the coefficient
//     for the most recent error multiplies the oldest. The spectrum is then a
//     different filter's, which is still a filter.
//
// The theory the figures come from, with what each is load bearing for:
//
//   * Jensen's theorem. For a monic filter the mean of the log magnitude over
//     the band equals the sum of the logs of the zeros outside the unit
//     circle, so it is zero exactly when every zero is inside. That is the
//     Gerzon and Craven noise shaping constraint and the minimum phase check
//     in one number, and it is the strongest check in this file.
//   * The optimum under a weighting is the inverse of the weighting, so the
//     best achievable weighted gain is the arithmetic mean of the weighting
//     over its geometric mean. Nothing may beat it, and more order may not
//     make it worse.
//   * ITU-R BS.468-4 table 1, which is the weighting itself.
//
// Randomised and swept over every rate and order rather than checked at one,
// because the entire argument of NoiseShape.h is that a filter is specific to
// a rate.
// ---------------------------------------------------------------------------

#include "NoiseShape.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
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
                   + ", wanted " + std::to_string (expected)
                   + " within " + std::to_string (tolerance));
}

// The mean of the noise transfer function's log magnitude over the band.
//
// Computed here rather than called from the header on purpose: it is the one
// quantity the header does not provide, and providing it there would mean this
// file checking an implementation against itself. Midpoint over a fine grid,
// which is enough for a quantity whose true value is exactly zero.
static double logIntegralDb (const NoiseShape::Filter& f, double sampleRate, int points = 65536)
{
    double sum = 0.0;

    for (int i = 0; i < points; ++i)
        sum += f.ntfDb (sampleRate * 0.5 * ((double) i + 0.5) / (double) points, sampleRate);

    return sum / (double) points;
}

// The impulse response of one over the noise transfer function.
//
// This is the direct form of the minimum phase claim rather than the indirect
// one above: a monic filter is minimum phase exactly when its inverse is
// stable, and the inverse is the recursion the shaper itself would be if its
// output were fed back instead of its error. A filter with a zero outside the
// circle makes this grow without bound.
//
// It is also the recursion DitherTest uses to recover the fed back error from
// the written codes, so a failure here would invalidate that measurement too.
static double inverseFilterPeakAfter (const NoiseShape::Filter& f, int skip, int samples)
{
    std::vector<double> y ((size_t) samples, 0.0);
    double worst = 0.0;

    for (int n = 0; n < samples; ++n)
    {
        double acc = (n == 0 ? 1.0 : 0.0);

        for (int j = 0; j < f.order; ++j)
            if (n - 1 - j >= 0)
                acc += f.c[j] * y[(size_t) (n - 1 - j)];

        y[(size_t) n] = acc;

        if (n >= skip)
            worst = std::max (worst, std::abs (acc));
    }

    return worst;
}

int main()
{
    using namespace NoiseShape;

    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };

    // -----------------------------------------------------------------------
    // The weighting, which everything else is downstream of.
    // -----------------------------------------------------------------------

    // Every tabulated point read back exactly. The recommendation's own
    // reference is 1 kHz at 0 dB, and if the table were shifted or a pair
    // swapped the design would be optimal for a curve nobody specified.
    for (int i = 0; i < numWeightPoints; ++i)
        checkClose (weightDb (weighting[i].hz), weighting[i].db, 1e-12,
                    "the weighting should read its own table at "
                        + std::to_string ((int) weighting[i].hz) + " Hz");

    checkClose (weightDb (1000.0), 0.0, 1e-12, "1 kHz is the recommendation's reference");

    // The frequencies are in order and the curve has one broad peak, at 6.3
    // kHz, which is the shape of the published curve. A table entered out of
    // order would interpolate backwards over that stretch.
    for (int i = 1; i < numWeightPoints; ++i)
        check (weighting[i].hz > weighting[i - 1].hz,
               "the weighting's frequencies should increase");

    double peakDb = -1e9;
    double peakHz = 0.0;

    for (int i = 0; i < numWeightPoints; ++i)
        if (weighting[i].db > peakDb)
        {
            peakDb = weighting[i].db;
            peakHz = weighting[i].hz;
        }

    checkClose (peakHz, 6300.0, 1e-9, "468's peak sensitivity sits at 6.3 kHz");
    checkClose (peakDb, 12.2, 1e-12, "and is 12.2 dB up on 1 kHz");

    // Interpolated in the logarithm of frequency, which is how the
    // recommendation says to read between its points. The geometric mean of
    // two neighbours has to land on the arithmetic mean of their decibels, and
    // nothing else does: interpolated linearly in frequency the point between
    // 1 and 2 kHz reads 2.47 dB where this says 2.80.
    for (int i = 1; i < numWeightPoints; ++i)
    {
        const double mid = std::sqrt (weighting[i - 1].hz * weighting[i].hz);

        checkClose (weightDb (mid), 0.5 * (weighting[i - 1].db + weighting[i].db), 1e-9,
                    "the weighting should interpolate in log frequency");
    }

    // Held flat outside the table, which is the choice the header names as
    // this project's own. Flat matters in both directions: below, because the
    // band from nothing to 31.5 Hz is in every integral, and above, because at
    // 192 kHz it is three quarters of the band.
    for (double hz : { 0.0, 1.0, 10.0, 31.0 })
        checkClose (weightDb (hz), weighting[0].db, 1e-12,
                    "the weighting should hold flat below its table");

    for (double hz : { 31501.0, 50000.0, 96000.0, 1.0e6 })
        checkClose (weightDb (hz), weighting[numWeightPoints - 1].db, 1e-12,
                    "the weighting should hold flat above its table");

    // A power ratio and not an amplitude one. Written out because the factor
    // of two between them is this project's most repeated mistake: the
    // spectrum analyser's 1.76 dB, the true peak meter's 3.01, and a figure in
    // tonight's own research brief that had to be corrected.
    for (double hz : { 50.0, 1000.0, 6300.0, 20000.0 })
        checkClose (weightPower (hz), std::pow (10.0, weightDb (hz) / 10.0), 1e-15,
                    "the weighting's power should be its decibels over ten");

    checkClose (weightPower (1000.0), 1.0, 1e-15, "the reference weighs one");

    // -----------------------------------------------------------------------
    // The design, at every rate and over a sweep of orders.
    // -----------------------------------------------------------------------

    for (double rate : rates)
    {
        const std::string at = " at " + std::to_string ((int) rate) + " Hz";
        const double bound = boundDb (rate);

        // A bound that is not positive would mean the weighting is flat, and
        // then there is nothing for any of this to do.
        check (bound > 1.0, "the bound should leave something to gain" + at);

        double previous = -1e9;

        for (int p : { 1, 2, 3, 5, 9, 16, 32 })
        {
            const std::string what = at + " at order " + std::to_string (p);

            double residual = 0.0;
            const auto f = design (rate, p, &residual);

            checkClose ((double) f.order, (double) p, 0.0, "the design should be the order asked for" + what);

            // The theorem, and the strongest check in the file: zero exactly
            // when every zero of the filter is inside the unit circle, which
            // is what Levinson-Durbin is chosen to guarantee and what the
            // equality case of the bound rests on.
            checkClose (logIntegralDb (f, rate), 0.0, 1.0e-6,
                        "a monic minimum phase filter has a zero log integral" + what);

            // The same claim the other way round, and the one that would
            // catch a zero sitting just outside: the inverse filter has to
            // decay rather than grow.
            // Five thousand samples in, over twenty thousand, which is set
            // from measurement rather than chosen: the slowest decaying design
            // in the whole sweep is order 2 at 192 kHz, whose zero sits close
            // enough to the circle to still read 3e-2 after six hundred
            // samples and 3e-18 after five thousand. A window set from the
            // 44.1 kHz reading, where order 2 is already at 1e-34, would have
            // failed a filter that is perfectly stable.
            const double tail = inverseFilterPeakAfter (f, 5000, 20000);
            check (tail < 1.0e-6, "the inverse of the filter should decay" + what
                                      + ", worst late sample " + std::to_string (tail));

            // Nothing may beat the bound. A design that did would mean the
            // bound is computed on a different grid from the design, which
            // would read as a bug in the design rather than in the comparison.
            const double gain = weightedGainDb (f, rate);

            check (gain <= bound + 1.0e-6,
                   "no filter may beat the bound" + what + ": " + std::to_string (gain)
                       + " against " + std::to_string (bound));

            check (gain > 0.0, "a shaper should be worth something" + what);

            // More order may not be worse. This is what fails if the
            // recursion is badly conditioned or stops early.
            check (gain >= previous - 1.0e-9,
                   "more order should not lose weighted gain" + what);
            previous = gain;

            // Two routes to the same number: the residual the recursion
            // returns, and the transfer function integrated afterwards. They
            // share nothing but the answer, so a disagreement means one of
            // them is measuring something else.
            double r[maxOrder + 1] = {};
            autocorrelation (rate, p, r);
            checkClose (10.0 * std::log10 (r[0] / residual), gain, 0.02,
                        "the recursion's residual and the transfer function should agree" + what);

            // The sign. Asserted at the weighting's own peak rather than at
            // DC, and the difference is a finding rather than a convenience.
            //
            // At 44.1 and 48 kHz the optimum under ITU-R 468 **starts lifting
            // DC** once the order passes nine: measured, 44.1 kHz reads -2.25
            // dB at order 9, -0.36 at 12, +1.35 at 16 and +6.08 at 32. That is
            // the design doing as it is told rather than a fault, because 468
            // calls 31.5 Hz 29.9 dB less audible than 1 kHz, so a filter with
            // taps to spare buys midrange quiet by putting noise down there.
            // It is also a second reason for stopping at nine, beyond the cost
            // of the taps, and it is the kind of thing an order sweep in a
            // probe exists to notice: every shipped design cuts at DC and the
            // margin at 44.1 kHz is only 2.25 dB.
            //
            // So the property that holds at every order and every rate is the
            // one about the band the weighting is about: cut where the ear is
            // sensitive, lift where it is not.
            check (f.ntfDb (6300.0, rate) < 0.0,
                   "the shaper should cut at the ear's most sensitive frequency" + what);
            check (f.ntfDb (rate * 0.5, rate) > 0.0, "and lift at Nyquist" + what);

            // The theorem again, read as the cost: moving noise cannot reduce
            // it. A penalty of nothing would mean the filter is a unit delay
            // and the whole trade is imaginary.
            check (f.unweightedPenaltyDb() > 0.0,
                   "shaping always costs unweighted noise" + what);
        }

        // Order nine is what ships, and it has to be close enough to the bound
        // that the orders above it are not worth their arithmetic. The header
        // claims within 0.4 dB at every rate.
        const auto nine = design (rate, order);

        check (bound - weightedGainDb (nine, rate) < 0.4,
               "order nine should sit within 0.4 dB of the bound" + at);

        // Measured, not rounded to a tidy number: the worst of the six is
        // 0.236 dB at 44.1 kHz, so the claim is a quarter of a decibel.
        checkClose (weightedGainDb (design (rate, 32), rate) - weightedGainDb (nine, rate),
                    0.0, 0.25, "orders past nine should buy under a quarter of a dB" + at);
    }

    // The grid is fine enough that the answer is the integral's and not the
    // grid's. The probe sweeps this; the test pins the conclusion.
    {
        const auto coarse = design (44100.0, order, nullptr, gridPoints);
        const auto fine   = design (44100.0, order, nullptr, gridPoints * 8);

        for (int j = 0; j < order; ++j)
            checkClose (coarse.c[j], fine.c[j], 1.0e-5,
                        "the design should have converged on the shipped grid");
    }

    // -----------------------------------------------------------------------
    // The table, which is the claim this whole change rests on.
    // -----------------------------------------------------------------------

    static_assert (numEntries == 6,
                   "a new designed rate needs adding to the rates swept in this file, "
                   "which the compiler does not force");

    check (numEntries == (int) (sizeof (rates) / sizeof (rates[0])),
           "this file should sweep every rate the table holds");

    for (int i = 0; i < numEntries; ++i)
    {
        const std::string at = " at " + std::to_string ((int) table[i].rate) + " Hz";

        checkClose (table[i].rate, rates[i], 0.0, "the table's rates should be the ones swept here");

        if (i > 0)
            check (table[i].rate > table[i - 1].rate, "the table's rates should increase" + at);

        // **The central check.** A tabulated coefficient set whose derivation
        // is not in the repository is exactly what this project rejected, so
        // the table has to be the designer's output and not merely near it.
        // The tolerance is for the last bits of a different C library's pow,
        // log and cos, which is the reason the table exists at all: it is
        // 1e-9 rather than exact because this must hold on three platforms,
        // and it is nowhere near loose enough to admit a different design.
        const auto designed = design (table[i].rate, order);

        for (int j = 0; j < order; ++j)
            checkClose (table[i].c[j], designed.c[j], 1.0e-9,
                        "the shipped table should be what the designer produces" + at
                            + ", coefficient " + std::to_string (j));

        // And the same claim stated as a property rather than as numbers, so
        // that a table edited to pass the comparison above still has to be a
        // good filter.
        const auto shipped = shippedFor (table[i].rate);

        checkClose ((double) shipped.order, (double) order, 0.0, "the shipped order should be nine" + at);

        // Every shipped design cuts at DC, which the comment on the sign check
        // above explains is not true of every order under this weighting. The
        // margin at 44.1 kHz is 2.25 dB, so this is the check that fails if
        // somebody raises the shipped order without reading that comment.
        check (shipped.ntfDb (0.0, table[i].rate) < 0.0,
               "a shipped design should not lift noise at DC" + at);
        checkClose (logIntegralDb (shipped, table[i].rate), 0.0, 1.0e-6,
                    "the shipped filter should have a zero log integral" + at);
        check (weightedGainDb (shipped, table[i].rate) <= boundDb (table[i].rate) + 1.0e-6,
               "the shipped filter may not beat the bound" + at);
    }

    // Nothing in the audible band is made worse at any rate, which is the
    // claim a musician would check first and the one the header makes. At 44.1
    // kHz the response stays under unity until 12.9 kHz; at the higher rates
    // the crossing is higher still, so 12 kHz is the common floor.
    for (double rate : rates)
    {
        const auto f = shippedFor (rate);

        for (double hz : { 20.0, 50.0, 100.0, 440.0, 1000.0, 3150.0, 4000.0, 6300.0, 8000.0, 12000.0 })
            check (f.ntfDb (hz, rate) < 0.0,
                   "the shaper should not lift noise at " + std::to_string ((int) hz)
                       + " Hz at " + std::to_string ((int) rate) + " Hz");

        // And its deepest cut sits where the ear is most sensitive rather than
        // somewhere arbitrary: within an octave of 468's own peak.
        double deepest = 1e9, deepestHz = 0.0;

        for (int i = 1; i < 2000; ++i)
        {
            const double hz = rate * 0.5 * (double) i / 2000.0;
            const double v  = f.ntfDb (hz, rate);

            if (v < deepest)
            {
                deepest = v;
                deepestHz = hz;
            }
        }

        check (deepestHz > 3150.0 && deepestHz < 12600.0,
               "the deepest cut should sit near the ear's own peak, not at "
                   + std::to_string ((int) deepestHz) + " Hz");
    }

    // -----------------------------------------------------------------------
    // Which filter a running rate gets, and which gets none.
    // -----------------------------------------------------------------------

    for (double rate : rates)
    {
        check (availableAt (rate), "a designed rate should have a design");
        check (entryFor (rate) != nullptr && entryFor (rate)->rate == rate,
               "a designed rate should pick its own entry");
    }

    // Inside one window.
    check (entryFor (45000.0) != nullptr && entryFor (45000.0)->rate == 44100.0,
           "45 kHz should take the 44.1 design");
    check (entryFor (46500.0) != nullptr && entryFor (46500.0)->rate == 48000.0,
           "46.5 kHz should take the 48 design");

    // Inside both, which is the only place the nearest wins rather than the
    // first. Neither rate above is in an overlap: 44.1's window ends at 46305
    // and 48's begins at 45600, so 45000 and 46500 each qualify at exactly one
    // entry and the tie break is never exercised by them. An audit found that
    // out by replacing "nearest" with "first match" and watching both tests
    // pass, which is the comment this replaces claiming a property its inputs
    // could not see.
    //
    // 46100 is in both, and the nearer is 48000 at 1900 Hz against 44100 at
    // 2000. The table is in ascending order, so a first match wins
    // implementation answers 44100 here and nothing else in either test file
    // would notice.
    check (entryFor (46100.0) != nullptr && entryFor (46100.0)->rate == 48000.0,
           "a rate inside two windows should take the nearer design");
    check (entryFor (184700.0) != nullptr && entryFor (184700.0)->rate == 192000.0,
           "and the same at the top of the table");

    // **Nearest, inside the overlap**, which neither of those two asks for and
    // which is where the choice actually lives. The windows are
    // [41895, 46305] and [45600, 50400], so only 45600 to 46305 is claimed by
    // both, and 45000 and 46500 each sit in exactly one of them: a shaper that
    // took the first match rather than the nearest would answer both of the
    // checks above correctly. These two are inside the overlap and they
    // disagree, so they pin the rule in both directions. The same gap exists
    // in the other two overlaps, hence 184.5 kHz.
    //
    // It matters because the two designs are different filters, not two
    // roundings of one: 44.1 and 48 kHz differ by 0.45 dB of weighted gain and
    // in every coefficient, so this decides the noise spectrum of the file.
    check (entryFor (46200.0) != nullptr && entryFor (46200.0)->rate == 48000.0,
           "46.2 kHz is inside both windows and nearer 48");
    check (entryFor (45800.0) != nullptr && entryFor (45800.0)->rate == 44100.0,
           "45.8 kHz is inside both windows and nearer 44.1");
    check (entryFor (184500.0) != nullptr && entryFor (184500.0)->rate == 192000.0,
           "184.5 kHz is inside both windows and nearer 192");

    // And the one rate that is exactly equidistant, where there is no nearer
    // and the answer is whichever the scan reached first. Pinned so that it is
    // a decision rather than whatever the loop happens to do: a device sitting
    // exactly between two designs gets the lower one, deterministically, on
    // every platform.
    check (entryFor (46050.0) != nullptr && entryFor (46050.0)->rate == 44100.0,
           "exactly between two designs should take the lower one, every time");

    // The outside edges of the table, which is the only place the tolerance
    // being five per cent of the designed rate rather than of the running one
    // is observable. A mutation of exactly that survived DitherTest's first
    // pass, which is why both edges are here.
    check (availableAt (44100.0 * 0.95 + 0.5),  "just inside the low edge should be available");
    check (! availableAt (44100.0 * 0.95 - 0.5), "just outside the low edge should not be");
    check (availableAt (192000.0 * 1.05 - 0.5),  "just inside the high edge should be available");
    check (! availableAt (192000.0 * 1.05 + 0.5), "just outside the high edge should not be");

    // **The edges exactly**, which the half hertz either side above cannot
    // see: the rule is `distance <= tolerance * rate`, and turning that into a
    // strict `<` moves only the single point at each end. Both are exactly
    // representable, 0.05 * 44100 being 2205 and 0.05 * 192000 being 9600 with
    // no rounding at all, so this is a clean distinction rather than a
    // coincidence of the arithmetic, and the boundary belongs to the design.
    check (availableAt (41895.0), "the low edge itself is inside the window");
    check (availableAt (201600.0), "the high edge itself is inside the window");

    // The gap between 48 and 88.2 kHz is real and intended: a device at 64 kHz
    // gets flat dither rather than a filter designed two thirds of an octave
    // away. The measurement that justifies refusing it is below.
    for (double rate : { 0.0, -44100.0, 8000.0, 22050.0, 32000.0, 64000.0, 384000.0, 1.0e9 })
    {
        check (! availableAt (rate),
               "no design should be claimed for " + std::to_string ((int) rate) + " Hz");

        const auto none = shippedFor (rate);
        checkClose ((double) none.order, 0.0, 0.0,
                    "an undesigned rate should give an inert filter");
    }

    // -----------------------------------------------------------------------
    // Why a rate without a design gets no shaping rather than the nearest
    // filter. This is the executable form of the argument for the whole file.
    // -----------------------------------------------------------------------
    {
        const auto at96 = design (96000.0, order);
        const double wrong = weightedGainDb (at96, 44100.0);

        check (wrong < 0.0,
               "a 96 kHz design run at 44.1 kHz should be worse than no shaping: got "
                   + std::to_string (wrong));

        const auto at192 = design (192000.0, order);
        check (weightedGainDb (at192, 44100.0) < 0.0,
               "and a 192 kHz design more so");

        // Its DC gain is the reason, and it is the same reading the sign check
        // uses: the filter is cutting a band that no longer exists and lifting
        // one that is now the midrange.
        check (at96.ntfDb (10000.0, 44100.0) > 0.0,
               "the wrong filter lifts noise at 10 kHz, which is the fault");

        // 44.1 and 48 kHz, by contrast, are close enough that one filter could
        // honestly serve both, which is what makes five per cent a reasonable
        // window rather than an arbitrary one.
        const auto at441 = design (44100.0, order);
        const auto at48  = design (48000.0, order);

        check (weightedGainDb (at441, 48000.0) > weightedGainDb (at48, 48000.0) - 0.6,
               "a 44.1 kHz design at 48 kHz should lose under 0.6 dB");
        check (weightedGainDb (at48, 44100.0) > weightedGainDb (at441, 44100.0) - 0.6,
               "and the other way round");
    }

    // -----------------------------------------------------------------------
    // The published sets, measured. Cited rather than copied, and here as a
    // regression target: a designer that could not beat them under its own
    // weighting would not be worth shipping.
    //
    // **These readings are not a verdict on those filters.** They are optimal
    // for a low level audibility curve and are measured here against a noise
    // voltage curve, so the numbers understate them. The comparison that would
    // settle it cannot be made, because the weighting they were designed
    // against could not be obtained. Said here as well as in the backlog
    // because somebody reading only this file would otherwise read 3.4 dB as a
    // poor filter.
    // -----------------------------------------------------------------------
    {
        Filter lip5;
        lip5.order = 5;
        const double published[5] = { 2.033, -2.165, 1.959, -1.590, 0.6149 };

        for (int j = 0; j < 5; ++j)
            lip5.c[j] = published[j];

        // The structural properties hold for the published set too, which is
        // what says this file's own checks are not peculiar to its designer.
        checkClose (logIntegralDb (lip5, 44100.0), 0.0, 1.0e-6,
                    "the published five tap set is monic and minimum phase too");

        checkClose (lip5.ntfDb (0.0, 44100.0), -16.589, 0.01, "its documented cut at DC");
        checkClose (lip5.ntfDb (22050.0, 44100.0), 19.427, 0.01, "and lift at Nyquist");

        const double theirs = weightedGainDb (lip5, 44100.0);
        const double ours   = weightedGainDb (design (44100.0, order), 44100.0);

        checkClose (theirs, 3.385, 0.02, "the five tap set, measured against 468 at 44.1 kHz");
        check (ours > theirs,
               "a design optimal under this weighting should beat one optimal under another");

        // The demonstration the sign check exists for, and it corrected the
        // brief this was written from.
        //
        // The claim handed to this file was that a filter with every
        // coefficient negated keeps every structural property, so that only
        // the gain at DC can see it. **Half of that is wrong, and it is worth
        // having measured rather than repeated.** Negating the coefficients
        // keeps the filter monic and keeps its unweighted penalty to the last
        // bit, because both are about magnitudes. It does not keep minimum
        // phase: the flipped five tap set's log integral is +9.62 dB and the
        // designed ninth order sets go to +9.43 and +12.92, which is Jensen's
        // theorem reporting zeros outside the unit circle, and the inverse
        // filter diverges rather than decaying.
        //
        // So the log integral does catch a sign flip, which makes it a
        // stronger check than it was sold as. The direct checks stay anyway:
        // a reading of +9 dB says only that something is wrong, where a
        // positive gain at DC says what.
        Filter flipped = lip5;

        for (int j = 0; j < 5; ++j)
            flipped.c[j] = -published[j];

        checkClose (flipped.unweightedPenaltyDb(), lip5.unweightedPenaltyDb(), 1.0e-12,
                    "flipping the sign keeps the unweighted penalty exactly");
        check (logIntegralDb (flipped, 44100.0) > 1.0,
               "and loses minimum phase, which the log integral reports");
        check (inverseFilterPeakAfter (flipped, 5000, 20000) > 1.0,
               "so its inverse diverges rather than decaying");
        check (flipped.ntfDb (0.0, 44100.0) > 0.0,
               "and it boosts at DC, which is what says which way round it is wrong");
        check (weightedGainDb (flipped, 44100.0) < 0.0,
               "and it is worse than no shaping at all");
    }

    // -----------------------------------------------------------------------
    // The filter's own reported figures, against closed forms computed here.
    // -----------------------------------------------------------------------
    {
        // Chosen so the coefficients do not sum to one. They did in the
        // first draft, which put a zero of the transfer function exactly at
        // DC: both sides of the comparison below were then minus infinity and
        // their difference was a NaN, which compares false against every
        // tolerance there is. A check that cannot fail and a check that cannot
        // pass look the same from here.
        Filter f;
        f.order = 3;
        f.c[0] = 1.5;
        f.c[1] = -0.75;
        f.c[2] = 0.3;

        // Parseval: the unweighted gain is the sum of the squared transfer
        // function coefficients, and the monic term is one of them. Dropping
        // it is a plausible edit that reads as a tidy up.
        const double sumSquares = 1.0 + 1.5 * 1.5 + 0.75 * 0.75 + 0.3 * 0.3;
        checkClose (f.unweightedPenaltyDb(), 10.0 * std::log10 (sumSquares), 1e-12,
                    "the unweighted penalty is the sum of the squared taps");

        checkClose (f.peakExcursionSteps (1.5), (1.0 + 1.5 + 0.75 + 0.3) * 1.5, 1e-12,
                    "the worst excursion is the sum of the magnitudes times the worst error");

        // The transfer function at DC and Nyquist in closed form, which is
        // where the sign convention is legible: at DC every delay is one, at
        // Nyquist they alternate.
        checkClose (f.ntfDb (0.0, 48000.0),
                    20.0 * std::log10 (std::abs (1.0 - (1.5 - 0.75 + 0.3))), 1e-9,
                    "at DC the coefficients simply sum");
        checkClose (f.ntfDb (24000.0, 48000.0),
                    20.0 * std::log10 (std::abs (1.0 + 1.5 + 0.75 + 0.3)), 1e-9,
                    "at Nyquist they alternate, so the magnitudes add");

        const Filter inert;
        checkClose (inert.unweightedPenaltyDb(), 0.0, 1e-15, "an inert filter costs nothing");
        checkClose (inert.ntfDb (1000.0, 44100.0), 0.0, 1e-15, "and passes the error unchanged");
    }

    // -----------------------------------------------------------------------
    // The loop's own arithmetic: the shaper against a direct convolution.
    // -----------------------------------------------------------------------
    {
        Filter f;
        f.order = 3;
        f.c[0] = 0.5;
        f.c[1] = -0.25;
        f.c[2] = 0.125;   // a stable set, so the loop below is not reading a divergence

        Shaper s (f);

        checkClose (s.correction(), 0.0, 0.0, "a fresh shaper asks for nothing");
        checkClose ((double) s.getOrder(), 3.0, 0.0, "and reports its order");

        // An independent history kept here, so the comparison is against the
        // sum the header says the loop computes rather than against the loop's
        // own idea of it. This is what catches a history read backwards, which
        // is a different filter and still a filter.
        std::vector<double> mine;
        std::uint64_t state = 12345;

        for (int n = 0; n < 200; ++n)
        {
            double wanted = 0.0;

            for (size_t j = 0; j < mine.size() && j < 3; ++j)
                wanted -= f.c[j] * mine[mine.size() - 1 - j];

            checkClose (s.correction(), wanted, 1e-12,
                        "the correction should be minus the weighted sum of recent errors");

            // A spread of errors inside the legitimate range, including the
            // rails of it, so the clamp is approached from both sides without
            // being reached.
            state = state * 6364136223846793005ull + 1442695040888963407ull;
            const double error = ((double) (state >> 11) * 0x1.0p-53 - 0.5) * 2.9;

            s.accept (error);
            mine.push_back (error);
        }

        // **The loop driven at the largest order this file will design**,
        // which is a bounds check and not an arithmetic one, so it is here
        // rather than with the numbers. `Filter::c` and `Shaper::history` are
        // both `maxOrder` long, so at any shipped order a loop running one
        // past the end reads a zero that happens to be sitting there and the
        // sum is unchanged. At `maxOrder` the same loop reads off the end of
        // both arrays, which address sanitizer and `_GLIBCXX_ASSERTIONS` see
        // and plain arithmetic does not.
        //
        // Worth knowing why it was missing: nothing in the studio designs
        // above nine and the probe only measures filters, so a `Shaper` had
        // never been built at 32 anywhere. An off by one in `correction`'s
        // bound therefore survived the whole sanitized suite as a genuine
        // no-op, and would have become a real out of bounds read the first
        // time anybody raised the order. This is the cheapest possible guard
        // against that: one shaper, a few samples, no new assertion.
        {
            const auto widest = design (44100.0, maxOrder);
            checkClose ((double) widest.order, (double) maxOrder, 0.0,
                        "the designer should reach its own maximum");

            Shaper wide (widest);
            std::uint64_t widestate = 99991;

            for (int n = 0; n < 4 * maxOrder; ++n)
            {
                const double asked = wide.correction();
                check (std::isfinite (asked), "the widest loop should stay finite");

                widestate = widestate * 6364136223846793005ull + 1442695040888963407ull;
                wide.accept (((double) (widestate >> 11) * 0x1.0p-53 - 0.5) * 2.9);
            }

            checkClose ((double) wide.getOrder(), (double) maxOrder, 0.0,
                        "and should still report its order after running");
        }

        // The clamp is the public contract, and a clamp made tighter satisfies
        // every bound there is while quietly clipping the loop in ordinary
        // use, so the limit is asserted as an identity rather than as a bound.
        for (double absurd : { 1.0e9, -1.0e9, 32768.0, -32768.0 })
        {
            Shaper t (f);
            t.accept (absurd);
            checkClose (t.correction(), -f.c[0] * (absurd > 0.0 ? Shaper::largestError
                                                               : -Shaper::largestError), 1e-12,
                        "an absurd error should clamp to exactly the legitimate limit");
        }

        checkClose (Shaper::largestError, 1.5, 0.0,
                    "the limit is one step of dither plus half a step of rounding");

        // Inert at order zero, which is what the two unshaped modes hold, so
        // they need no second code path.
        Shaper none;
        checkClose ((double) none.getOrder(), 0.0, 0.0, "a default shaper is inert");
        none.accept (1.0);
        checkClose (none.correction(), 0.0, 0.0, "and stays inert after being fed something");
    }

    // -----------------------------------------------------------------------
    // The correction's bound, at every rate rather than at the one rate where
    // the figure that was written down happens to be true.
    // -----------------------------------------------------------------------
    //
    // The clamp on the fed back error bounds the correction at the sum of the
    // coefficient magnitudes times `largestError`. `DitherTest` forms exactly
    // that product and drives the real loop against it, and does it at 44.1
    // kHz, where it comes to 16.38 steps. The comment in NoiseShape.h said the
    // clamp holds the correction "under 16.4 steps in any case", which is that
    // figure generalised to all six rates, and it is wrong at five of them: at
    // 88.2 kHz the bound is 24.51 steps.
    //
    // So the numbers are sat here per rate, measured rather than asserted in
    // prose, which is the only thing that would have caught it. The same shape
    // as the spectrum analyser's published figures, which CLAUDE.md records as
    // having been measured in the single configuration where they held.
    {
        struct Expected { double rate, sumOfMagnitudes, correction; };

        // Measured over the shipped table. Tight to four decimals, because
        // these come from the tabulated coefficients rather than from a
        // redesign, so no platform's pow or cos is in the way.
        static const Expected expected[] =
        {
            {  44100.0, 10.9190, 16.3785 },
            {  48000.0, 13.3520, 20.0280 },
            {  88200.0, 16.3422, 24.5133 },
            {  96000.0, 12.5971, 18.8957 },
            { 176400.0,  5.7134,  8.5701 },
            { 192000.0,  5.1567,  7.7351 },
        };

        check ((int) (sizeof (expected) / sizeof (expected[0])) == numEntries,
               "every shipped rate should have a correction bound here");

        double worstOverTable = 0.0;

        for (const auto& e : expected)
        {
            const std::string at = " at " + std::to_string ((int) e.rate) + " Hz";
            const auto f = shippedFor (e.rate);

            double sum = 0.0;

            for (int j = 0; j < f.order; ++j)
                sum += std::abs (f.c[j]);

            const double bound = sum * Shaper::largestError;

            checkClose (sum, e.sumOfMagnitudes, 5.0e-4,
                        "the coefficient magnitudes should sum to the measured figure" + at);
            checkClose (bound, e.correction, 5.0e-4,
                        "the correction bound should be the measured figure" + at);

            worstOverTable = std::max (worstOverTable, bound);

            // **The bound is attained, not merely respected**, which is what
            // makes it the right number to quote. The correction is minus the
            // weighted sum of the history, so the pattern that maximises it
            // puts every entry at the limit with the sign opposite its own
            // coefficient. Fed in descending order so that the oldest error
            // ends up furthest back.
            Shaper worst (f);

            for (int j = f.order - 1; j >= 0; --j)
                worst.accept (f.c[j] > 0.0 ? -Shaper::largestError : Shaper::largestError);

            checkClose (worst.correction(), bound, 1.0e-12,
                        "and should be reachable rather than an over estimate" + at);

            // And nothing a caller can feed it goes past the bound, including
            // errors far outside the legitimate range, which the clamp is the
            // only thing standing between the loop and.
            Shaper driven (f);
            std::uint64_t state = 0x5eed'1234'abcdull + (std::uint64_t) e.rate;

            for (int n = 0; n < 4000; ++n)
            {
                check (std::abs (driven.correction()) <= bound + 1.0e-9,
                       "the loop should stay inside its own bound" + at);

                state = state * 6364136223846793005ull + 1442695040888963407ull;

                const double u = (double) (state >> 11) * 0x1.0p-53 - 0.5;

                // Legitimate errors most of the time, absurd ones sometimes,
                // so the clamp is in the path rather than beside it.
                driven.accept ((n % 7 == 0) ? u * 1.0e7 : u * 3.0);
            }
        }

        // The one figure that is true of the whole table, stated as such so
        // that nobody has to pick a rate to quote.
        checkClose (worstOverTable, 24.5133, 5.0e-4,
                    "the worst correction over the shipped table is 88.2 kHz's");
        check (worstOverTable > 16.4,
               "and it is not the 44.1 kHz figure, which is what the comment claimed");
    }

    // -----------------------------------------------------------------------
    // Three places the first mutation pass could not see, because every
    // current caller happens to compensate for them.
    // -----------------------------------------------------------------------

    // **`autocorrelation` fills its output rather than adding to it.** Every
    // caller in the tree hands it a freshly zero initialised array, `design`
    // included, so deleting the loop that clears `r` changes nothing anywhere
    // and the whole designer still produces the shipped table bit for bit. The
    // contract is that the array is filled, so it is checked against a dirty
    // one.
    {
        double clean[maxOrder + 1] = {};
        autocorrelation (44100.0, order, clean);

        double dirty[maxOrder + 1];

        for (int k = 0; k <= maxOrder; ++k)
            dirty[k] = 1234.5 - 7.0 * (double) k;

        autocorrelation (44100.0, order, dirty);

        for (int k = 0; k <= order; ++k)
            checkClose (dirty[k], clean[k], 0.0,
                        "autocorrelation should fill its output, not accumulate into it, at lag "
                            + std::to_string (k));
    }

    // **The order is clamped to what the arrays hold.** `design` sizes `r`,
    // `a`, `next` and `Filter::c` from `maxOrder`, so a larger order asked for
    // would write past the end of all four. Nothing designs above nine and the
    // sweep above stops at `maxOrder`, so the clamp had no check on it at all:
    // removing it is invisible until somebody raises the order, and then it is
    // a stack overflow rather than a wrong number.
    for (int wanted : { maxOrder + 1, maxOrder + 7, 1000, 1 << 20 })
    {
        const auto f = design (44100.0, wanted);

        checkClose ((double) f.order, (double) maxOrder, 0.0,
                    "an order above the maximum should clamp, asked "
                        + std::to_string (wanted));

        // And the filter it gives back is still a filter, rather than the
        // clamp merely stopping the write.
        checkClose (logIntegralDb (f, 44100.0), 0.0, 1.0e-6,
                    "and should still be monic and minimum phase, asked "
                        + std::to_string (wanted));
    }

    for (int wanted : { 0, -1, -1000 })
        checkClose ((double) design (44100.0, wanted).order, 0.0, 0.0,
                    "an order below nothing should clamp to nothing, asked "
                        + std::to_string (wanted));

    // **An infinity is taken as nothing, like a NaN, and not as the limit.**
    // `accept` guards on `isfinite` rather than on `isnan`, so both get zero.
    // Relaxing it to `isnan` lets an infinity through to the clamp, which
    // turns it into a full scale error instead: still bounded, so every bound
    // above still holds, and nothing was looking at which of the two it was.
    // Zero is the answer the header argues for, on the grounds that an error
    // the quantiser cannot produce says nothing about the signal.
    {
        const auto f = shippedFor (44100.0);
        const double inf = std::numeric_limits<double>::infinity();

        for (double bad : { inf, -inf, std::nan ("") })
        {
            Shaper t (f);
            t.accept (bad);

            checkClose (t.correction(), 0.0, 0.0,
                        "an error that is not finite should be taken as nothing");

            // And it leaves nothing behind: the next legitimate error behaves
            // exactly as it would on a fresh loop.
            Shaper fresh (f);
            t.accept (0.5);
            fresh.accept (0.5);

            checkClose (t.correction(), fresh.correction(), 0.0,
                        "and should leave the history clean for the next sample");
        }
    }

    if (failures == 0)
        std::printf ("NoiseShapeTest: all checks passed\n");
    else
        std::printf ("NoiseShapeTest: %d failures\n", failures);

    return failures == 0 ? 0 : 1;
}
