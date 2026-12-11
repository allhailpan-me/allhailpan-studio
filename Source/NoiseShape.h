#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>

//==============================================================================
/** Where the noise goes when a mix is reduced to 16 bit: the weighting that
    says which noise is audible, the filter designed against it, and the error
    feedback loop that applies it.

    Dither makes a word length reduction honest, which `Dither.h` is about.
    Noise shaping is the separate question of **where in the spectrum** the
    noise it buys has to sit. Flat dither spreads it evenly, including straight
    across the few kilohertz the ear is most sensitive to. The ear is nothing
    like flat, so the same noise power moved upward is quieter to listen to
    while being the same number on a meter, and every tool somebody would
    otherwise reach for does it: Logic ships POW-r 1, 2 and 3 and UV22HR,
    Ozone ships MBIT+ with four shapes, Waves IDR ships Moderate, Normal and
    Ultra, Pro Tools has a noise shaping button, WaveLab has three shaped
    options, SoX has eight filters and Audacity defaults to its shaped mode.

    The published figures for what it is worth: Logic documents POW-r 2 as
    extending dynamic range by 5 to 10 dB and POW-r 3 as about 20 dB in the 2
    to 4 kHz region; Waves document their three amounts as 6, 12 and 18 dB of
    perceived noise against 9, 15 and 23 dB of added high frequency; and the
    design this is modelled on claims 10.9 dB.

    **The whole of this file exists because a shaping filter is specified at a
    sample rate, and a studio does not have one.** The five coefficients in
    circulation reach the audio world through SoX into FFmpeg and separately
    through Steve Harris into Ardour's gdither, and the two disagree about
    which rate they are for: gdither's comment says "only really works for
    46kHz-ish signals" while FFmpeg files that set under 44100. Nobody states a
    specification. The references ship the same limitation in their own words:
    Ozone's psychoacoustic shapes are "designed specifically to work at 44.1
    kHz sample rates", SoX says "most filter types are available only with
    44100Hz sample rate", Waves quote their figures for "44.1 or 48kHz", and
    Apogee disable UV22 above 48 kHz entirely.

    It is not a small effect. Measured here, a ninth order shaper designed at
    96 kHz and run at 44.1 kHz comes out **negative**: it boosts noise into the
    band it is supposed to clear. So the filter here is designed against a
    published weighting curve at each rate an interface actually offers, which
    is `Fx/Tilt.h`'s argument in a second place, and the design procedure is in
    this file rather than its results being taken on trust.

    ### What this is, in equations

    The quantiser sits inside a feedback loop. With `c` the feedback
    coefficients, `v` the dither and `e` the error:

    @code
    d[n] = x[n] - sum_j c[j] * e[n-1-j]
    y[n] = round (d[n] + v[n])
    e[n] = y[n] - d[n]
    @endcode

    so the output is the input plus the error passed through

    @code
    NTF(z) = 1 - (c[0] z^-1 + c[1] z^-2 + ... + c[P-1] z^-P)
    @endcode

    which is monic by construction, because `c` indexes from `z^-1`. Monic is
    not a normalisation choice: a constant term would make the loop algebraic,
    the sample depending on itself.

    **Two things about that loop are decisions between published alternatives
    rather than the only way to write it.**

    The first is that the dither is **inside** the loop, so the total error fed
    back is the quantisation error plus the dither and both are shaped. Zoelzer's
    "Digital Audio Signal Processing", 2nd edition, section 2.3 prints both
    variants side by side: equations 2.117 and 2.122 add the dither before the
    quantiser and feed back the quantisation error alone, leaving
    `E1(z) = E(z)(1 - z^-1) + D(z)` with the dither flat, while equations
    2.123, 2.126 and 2.130 put it inside and give
    `E1(z) = E(z)(1 - z^-1) + D(z)(1 - z^-1)`, where "a highpass spectrum
    shaping is obtained for both the error signal and the dither". The second
    is the form the published gains are for, which is the reason to pick it:
    Lipshitz and Vanderkooy's own appendix in "Why 1-Bit Sigma-Delta Conversion
    is Unsuitable for High-Quality Applications" (AES 110th Convention, paper
    5395, 2001) writes `w = x - e[n-1] + v` and `y = w + e - v`, with their
    error taken around the **dithered** quantiser, and FFmpeg's
    `dither_template.c` feeds back its quantiser output minus its pre dither
    value, which is the same thing.

    The second decision is the **sign**. Under the convention above the
    published five tap set is 16.6 dB down at DC and 19.4 dB up at Nyquist,
    which is the point of the exercise. Written with the other sign it is
    **5.4 dB up at DC**, pushing noise into the ear's most sensitive band.

    What the sign does and does not survive was measured rather than reasoned
    about, because the first draft of this comment had it wrong. Negating every
    coefficient keeps the filter monic and keeps its unweighted noise penalty
    to the last bit, both being about magnitudes. It does **not** keep minimum
    phase: the flipped five tap set's log integral comes out at +9.6 dB and the
    designed ninth order sets at +9.4 and +12.9, which is Jensen's theorem
    below reporting zeros outside the unit circle, and the inverse filter
    diverges instead of decaying. So the log integral does see a sign flip.
    `NoiseShapeTest` keeps both checks anyway: a log integral of +9 dB says
    only that something is wrong, where a lift at DC says what.

    ### Why a design is possible at all

    For a monic `NTF` whose zeros all lie inside the unit circle, Jensen's
    theorem gives

    @code
    (1 / 2pi) integral ln |NTF| dtheta = 0
    @endcode

    and for anything else the integral is strictly positive. That is the
    Gerzon and Craven noise shaping theorem, and the "equal areas above and
    below" phrasing in the audio literature is the same statement: Lipshitz
    and Vanderkooy state it as the areas being equal on a linear frequency,
    logarithmic amplitude plot, and note that it "implies a net increase in
    total noise power from noise shaping". **Their preprint, AES 2822 (1989),
    could not be obtained**, so that is assembled from Jensen's inequality as
    Christou's 2008 Waterloo thesis states it and from the restatement in
    arXiv:1609.01383, rather than quoted. Said plainly rather than implied,
    because this project has met the failure of a number with a borrowed
    pedigree often enough.

    Two things follow from it and both are load bearing here.

    **The noise cannot be reduced, only moved.** A zero log integral means
    whatever is taken out of one band comes back in another, and because the
    integral is of the logarithm while the power is of the thing itself, the
    total always rises. So a shaped file is measurably noisier than a dithered
    one and quieter to listen to. That trade is the whole feature, and the
    number for it is at `unweightedPenaltyDb` below.

    **The best filter is the inverse of the weighting.** Minimising weighted
    noise under a zero log integral gives `|NTF| = G / W`, with `G` the
    geometric mean of `W`, so the best achievable weighted gain is the
    arithmetic mean of `W^2` over its geometric mean. Which is to say: it is
    exactly the linear prediction problem for a process whose power spectrum is
    `W^2`, so the design is Levinson-Durbin on the weighting's own
    autocorrelation. That route is taken rather than cepstral factorisation for
    three reasons that are properties and not preferences. It is monic by
    construction. It is minimum phase by the standard guarantee on a positive
    definite Toeplitz system, so the theorem's equality case holds rather than
    being hoped for. And it is optimal for the order. The cepstral route needs
    a window to behave at low order and can push zeros outside the unit circle,
    which destroys the very property the bound rests on.

    No JUCE, so the designer, the bound and the loop all run under the
    sanitizers on their own. See `Tests/NoiseShapeTest.cpp` for the properties
    and `Tests/NoiseShapeProbe.cpp` for the measurements that settled the
    order, the grid and the two choices about the weighting.
*/
namespace NoiseShape
{
    //==========================================================================
    /** ITU-R BS.468-4, table 1: the weighting for "measurement of
        audio-frequency noise voltage".

        Read from the ITU's own PDF of the recommendation and cross checked
        value by value against a second source. Decibels relative to 1 kHz,
        which the recommendation defines as the reference.

        **This is not the curve the paper used, and the difference is named
        rather than glossed.** Lipshitz, Vanderkooy and Wannamaker optimised
        against Fielder's modified E-weighting as a model of the 15 phon
        audibility curve, which is confirmed from their own abstract. No
        numbers for that curve could be found, in Fielder's paper or in any
        document reproducing it, and the same goes for the curves SoX names
        f-weighted and improved-e-weighted. Writing one from memory is exactly
        the failure the research section of `CLAUDE.md` is about, so the
        weighting here is the one whose numbers came from the issuing body.

        The consequence has to be read in both directions. This filter is
        optimal for 468 and the published sets are optimal for a low level
        audibility curve, so measuring them against 468 understates them and
        measuring this one against theirs would understate it. Neither reading
        is the other's correction, and `NoiseShapeProbe` prints both.

        ISO 226:2003's equal loudness contours are the obvious alternative and
        are not used: its table was obtainable but its equations were garbled
        in the only copy available, one published critique says a constant in
        them is misprinted, and the standard declares itself valid only down to
        20 phon while the target here is a 15 phon contour.
    */
    struct WeightPoint
    {
        double hz, db;
    };

    inline constexpr int numWeightPoints = 21;

    inline constexpr WeightPoint weighting[numWeightPoints] =
    {
        {    31.5, -29.9 }, {    63.0, -23.9 }, {   100.0, -19.8 },
        {   200.0, -13.8 }, {   400.0,  -7.8 }, {   800.0,  -1.9 },
        {  1000.0,   0.0 }, {  2000.0,   5.6 }, {  3150.0,   9.0 },
        {  4000.0,  10.5 }, {  5000.0,  11.7 }, {  6300.0,  12.2 },
        {  7100.0,  12.0 }, {  8000.0,  11.4 }, {  9000.0,  10.1 },
        { 10000.0,   8.1 }, { 12500.0,   0.0 }, { 14000.0,  -5.3 },
        { 16000.0, -11.7 }, { 20000.0, -22.2 }, { 31500.0, -42.7 }
    };

    /** How audible noise at this frequency is, in decibels, with 1 kHz as zero.

        Linearly interpolated in decibels against the logarithm of frequency.

        The recommendation does not say to do that for the response, and the
        sentence that looks as though it does is about something else: its
        "intermediate tolerances by linear interpolation on a logarithmic
        frequency graph" is a rule for the tolerance band rather than for the
        curve. The curve itself it specifies as "the theoretical response of
        the passive network shown in Fig. 1a", which is not reproduced here. So
        reading between the points in log frequency is a choice, made because
        the table's own spacing is geometric and a weighting curve is an
        acoustic quantity, and it is named as a choice rather than attributed
        to the ITU.

        **Held flat outside the table, and that is this project's choice rather
        than the ITU's.** The recommendation stops at 31.5 Hz and 31.5 kHz, and
        at 96 or 192 kHz most of the band is past the top of it. The choice
        matters more than it looks: the achievable gain is an arithmetic mean
        over a geometric mean, so a weighting extrapolated towards nothing
        drives the geometric mean towards nothing and the bound towards
        infinity. Continued at the curve's own terminal slope, which is about
        104 dB per decade, the "bound" at 192 kHz comes out at 53 dB, which is
        an artefact of the extrapolation and not a property of hearing. Held
        flat it is 33 dB.

        Flat is also the conservative direction, which is the better reason to
        choose it. It credits the design with less inaudible space than it
        really has, since noise at 90 kHz is certainly less audible than noise
        at 31.5 kHz rather than equally audible. A design that is optimal under
        a weighting that understates its freedom is suboptimal; one built on an
        extrapolation that overstates it is wrong. `NoiseShapeProbe` measures
        both so the choice can be rechecked rather than taken on faith.

        The hold is also what floors the curve, so there is no separate floor
        constant to get wrong: the lowest value this can return is the table's
        own endpoint of -42.7 dB.
    */
    inline double weightDb (double hz) noexcept
    {
        if (hz <= weighting[0].hz)
            return weighting[0].db;

        if (hz >= weighting[numWeightPoints - 1].hz)
            return weighting[numWeightPoints - 1].db;

        for (int i = 1; i < numWeightPoints; ++i)
        {
            if (hz <= weighting[i].hz)
            {
                const double t = (std::log (hz) - std::log (weighting[i - 1].hz))
                               / (std::log (weighting[i].hz) - std::log (weighting[i - 1].hz));
                return weighting[i - 1].db + t * (weighting[i].db - weighting[i - 1].db);
            }
        }

        return weighting[numWeightPoints - 1].db;   // unreachable, guarded above
    }

    /** The weighting as a power ratio, which is what a noise power is weighted
        by. Amplitude squared, so it is the decibels divided by ten and not by
        twenty.
    */
    inline double weightPower (double hz) noexcept
    {
        return std::pow (10.0, weightDb (hz) / 10.0);
    }

    //==========================================================================
    /** The order shipped, and the most this file will design.

        **Nine, which is both where the industry stopped and where the
        measurement stops improving.** Waves' L2 is documented as ninth order
        and POW-r 3 is a ninth order filter, so it is the shipped high water
        mark of the field. Measured here, order 9 lands within 0.4 dB of the
        theoretical bound at every rate, worst 0.340 dB at 44.1 kHz, and order
        32 buys **under a quarter of a decibel** more for four times the
        arithmetic: 0.236 dB at 44.1 kHz, 0.229 at 48, and under 0.19 at every
        higher rate. The sweep is in `NoiseShapeProbe`, and
        `NoiseShapeTest` asserts the quarter of a decibel.

        The figure is written out rather than rounded to a tidy 0.2, because
        0.2 is what it was first written as and it is not true of the two rates
        anybody actually exports at.

        There is a second reason for stopping there, and the order sweep found
        it rather than anybody reasoning it out. **At 44.1 and 48 kHz the
        optimum under this weighting starts lifting DC once the order passes
        nine.** At 44.1 kHz the gain at DC reads 2.25 dB down at order 9, 0.36
        down at 12, and 1.35 and 6.08 **up** at 16 and 32. That is the design
        doing as it is told rather than a fault: ITU-R 468 calls 31.5 Hz 29.9 dB
        less audible than 1 kHz, so a filter with taps to spare buys midrange
        quiet by putting noise down there. It is still an argument for nine,
        because every shipped design cuts at DC and the margin at 44.1 kHz is
        only those 2.25 dB. `NoiseShapeTest` asserts it where somebody raising
        the order will meet it.

        The maximum is larger than the shipped order only so the probe can show
        where the curve flattens. Nothing in the studio designs above `order`.
    */
    inline constexpr int order    = 9;
    inline constexpr int maxOrder = 32;

    /** How many points the integrals over the band use.

        The autocorrelation and the bound are both integrals of the weighting
        over the band, and the weighting is piecewise linear in log frequency,
        so a midpoint rule converges quickly. Measured in the probe: between
        this and sixteen times it the designed coefficients move by 1.4e-11 and
        the weighted gain does not move in the sixth decimal place. Quoted as
        measured rather than as a round number, because what matters is how far
        it sits from the tolerance the test asserts, which is 1e-5.
    */
    inline constexpr int gridPoints = 4096;

    //==========================================================================
    /** A designed shaping filter: the feedback coefficients, and what they are
        worth.

        `c[j]` multiplies the error from `j + 1` samples ago, so the noise
        transfer function is `1 - sum c[j] z^-(j+1)` and the filter is monic
        whatever the coefficients are.
    */
    struct Filter
    {
        int    order = 0;
        double c[maxOrder] = {};

        /** The noise transfer function's magnitude in decibels at a frequency.

            This is what the whole thing is judged by. It must be negative
            where the ear is sensitive and positive where it is not, it must
            average to zero in decibels across the band, and it is the only
            place the sign convention is visible.
        */
        double ntfDb (double hz, double sampleRate) const noexcept
        {
            const double w = 2.0 * 3.14159265358979323846 * hz / sampleRate;

            // Accumulated as a complex sum rather than through std::complex,
            // which is not constexpr friendly and brings nothing here.
            double re = 1.0, im = 0.0;

            for (int j = 0; j < order; ++j)
            {
                const double phase = -w * (double) (j + 1);
                re -= c[j] * std::cos (phase);
                im -= c[j] * std::sin (phase);
            }

            return 10.0 * std::log10 (re * re + im * im);
        }

        /** How much louder the noise is, measured flat, than it would be
            without the shaping.

            The sum of the squared transfer function coefficients, which by
            Parseval is the unweighted noise power gain. **It is always
            positive**, by the theorem above, and it is the price the whole
            feature pays: a shaped export is measurably noisier than a
            dithered one and quieter to listen to.

            **It is a different number at every rate and there is no single
            figure for it**, which is worth saying because the first version of
            this comment gave one. Measured over the shipped table, the penalty
            runs from 8.71 dB at 192 kHz to 17.46 dB at 88.2 kHz, and the
            weighted gain bought with it runs from 8.80 dB at 44.1 kHz to
            32.83 dB at 192 kHz. The two do not move together: 88.2 kHz pays
            the most and 192 kHz pays the least while gaining the most. The
            row for each rate is in the table further down this file.

            Worth knowing before concluding that something has regressed:
            somebody exporting a 192 kHz project and expecting 13 dB of extra
            noise floor, which is what this comment used to promise, would find
            8.7 and go looking for the bug. Nothing in the studio reports such a
            figure today, since the mix report measures the mix rather than the
            written file and so never sees the dither at all, so this is for
            whoever measures the file elsewhere.
        */
        double unweightedPenaltyDb() const noexcept
        {
            double sum = 1.0;   // the monic term

            for (int j = 0; j < order; ++j)
                sum += c[j] * c[j];

            return 10.0 * std::log10 (sum);
        }

        /** The furthest the output can sit from the input, in quantiser steps.

            The sum of the magnitudes of the transfer function's coefficients
            times the largest error the loop can hold, which with 2 LSB peak to
            peak dither is one step of dither plus half a step of rounding.

            **Per rate, not one figure**, and the spread is wide enough that an
            average of it would mislead whoever is deciding how much headroom
            to leave: 17.9 steps at 44.1 kHz, 21.5 at 48, 26.0 at 88.2, 20.4 at
            96, 10.1 at 176.4 and 9.2 at 192. At 16 bit that is -65.3, -63.6,
            -62.0, -64.1, -70.2 and -71.0 dBFS. So the peak does rise, by
            between 3 and 4 dB more at 88.2 kHz than the 44.1 kHz figure alone
            would suggest, and it only matters against material already pinned
            at full scale. Audacity publish the comparable figure for their own
            gentler shaper as plus or minus 3.
        */
        double peakExcursionSteps (double largestError) const noexcept
        {
            double sum = 1.0;

            for (int j = 0; j < order; ++j)
                sum += std::abs (c[j]);

            return sum * largestError;
        }
    };

    /** The weighting's autocorrelation: `r[k]` is the average of `W^2` times
        the cosine of `k` times the angular frequency, over the band.

        Integrated directly on a uniform grid in angular frequency with the
        midpoint rule, rather than through a transform. There is no FFT here on
        purpose: the grid would then have to be a power of two, the summation
        order would be fixed by the butterflies rather than by this file, and
        the whole computation is a few hundred thousand multiplies that run
        once in a test. The direct form is the one that can be read against the
        integral it claims to compute.
    */
    inline void autocorrelation (double sampleRate, int lags, double* r, int points = gridPoints) noexcept
    {
        constexpr double pi = 3.14159265358979323846;

        for (int k = 0; k <= lags; ++k)
            r[k] = 0.0;

        for (int i = 0; i < points; ++i)
        {
            // Midpoint, so neither rail of the band is evaluated: at DC the
            // cosines are all one and at Nyquist they alternate, and a rule
            // that lands on either gives those two points a weight no other
            // point has.
            const double w  = pi * ((double) i + 0.5) / (double) points;
            const double hz = w * sampleRate / (2.0 * pi);
            const double p  = weightPower (hz);

            for (int k = 0; k <= lags; ++k)
                r[k] += p * std::cos (w * (double) k);
        }

        for (int k = 0; k <= lags; ++k)
            r[k] /= (double) points;
    }

    /** The best weighted gain any filter of any order could reach, in
        decibels: the arithmetic mean of the weighting over its geometric mean.

        Computed on the same grid as the design, because a bound measured on a
        finer grid than the design is a bound the design can appear to beat,
        which would read as a bug in the design rather than in the comparison.
    */
    inline double boundDb (double sampleRate, int points = gridPoints) noexcept
    {
        constexpr double pi = 3.14159265358979323846;

        double arithmetic = 0.0, logSum = 0.0;

        for (int i = 0; i < points; ++i)
        {
            const double w  = pi * ((double) i + 0.5) / (double) points;
            const double hz = w * sampleRate / (2.0 * pi);
            const double p  = weightPower (hz);

            arithmetic += p;
            logSum     += std::log (p);
        }

        arithmetic /= (double) points;
        logSum     /= (double) points;

        return 10.0 * std::log10 (arithmetic) - 10.0 * logSum / std::log (10.0);
    }

    /** Designs the shaper for a sample rate, by Levinson-Durbin on the
        weighting's autocorrelation.

        The recursion is the standard one. What it returns matters more than
        how it works, and it is three guarantees rather than one answer: the
        filter is monic, every zero of it lies inside the unit circle, and it
        is the best filter of that order under the weighting. The second is the
        one worth stating twice, because the theorem's equality case needs it
        and nothing downstream could notice its absence: a filter with a zero
        outside the circle still runs, still shapes, and is strictly worse than
        its order allows.

        `residual` comes back as the weighted noise power the design achieves,
        so the weighted gain is `r[0]` over it. Returned rather than
        recomputed, because recomputing it from the coefficients is a second
        implementation of the same quantity and the two could disagree.

        **It is only meaningful as that ratio, never as a level**, and the
        reason is worth a sentence because the wording above invites the other
        reading. The recursion is scale invariant: multiply every lag of the
        autocorrelation by a constant and the coefficients come out bit for bit
        identical while the residual scales with it. Deleting the
        normalisation at the end of `autocorrelation` was tried deliberately
        and changed nothing at all except this number, which came out 4096
        times too large with every shipped coefficient unmoved. So a check on
        `r[0] / residual` is sound and a check on `residual` alone is a check
        on the grid size.
    */
    inline Filter design (double sampleRate, int wanted, double* residual = nullptr,
                          int points = gridPoints) noexcept
    {
        Filter f;
        f.order = std::clamp (wanted, 0, maxOrder);

        double r[maxOrder + 1] = {};
        autocorrelation (sampleRate, f.order, r, points);

        // a[0] is the monic term and is never touched. The sign is flipped
        // into c at the end rather than here: the recursion is the textbook
        // one, and rewriting it with the other sign to save a loop is how a
        // sign error gets in.
        double a[maxOrder + 1] = {};
        a[0] = 1.0;

        double error = r[0];

        for (int m = 1; m <= f.order; ++m)
        {
            double acc = r[m];

            for (int i = 1; i < m; ++i)
                acc += a[i] * r[m - i];

            // A weighting that is positive everywhere gives a positive
            // definite autocorrelation, so this cannot be reached. Guarded
            // anyway, because the alternative to a guard is a division by zero
            // in a file nothing else would notice it in.
            if (! (error > 0.0))
                break;

            const double k = -acc / error;

            double next[maxOrder + 1] = {};

            for (int i = 1; i < m; ++i)
                next[i] = a[i] + k * a[m - i];

            next[m] = k;

            for (int i = 1; i <= m; ++i)
                a[i] = next[i];

            error *= (1.0 - k * k);
        }

        for (int j = 0; j < f.order; ++j)
            f.c[j] = -a[j + 1];

        if (residual != nullptr)
            *residual = error;

        return f;
    }

    /** The weighted noise power a filter leaves, relative to not shaping at
        all, in decibels. Positive is an improvement.

        Measured from the coefficients rather than taken from the design, so
        that a shipped table can be judged without rerunning the designer, and
        so that a filter designed at one rate can be measured at another. That
        second use is the whole argument of this file: a ninth order design
        from 96 kHz, measured here at 44.1 kHz, comes out negative.
    */
    inline double weightedGainDb (const Filter& f, double sampleRate, int points = gridPoints) noexcept
    {
        constexpr double pi = 3.14159265358979323846;

        double unshaped = 0.0, shaped = 0.0;

        for (int i = 0; i < points; ++i)
        {
            const double w  = pi * ((double) i + 0.5) / (double) points;
            const double hz = w * sampleRate / (2.0 * pi);
            const double p  = weightPower (hz);

            double re = 1.0, im = 0.0;

            for (int j = 0; j < f.order; ++j)
            {
                const double phase = -w * (double) (j + 1);
                re -= f.c[j] * std::cos (phase);
                im -= f.c[j] * std::sin (phase);
            }

            unshaped += p;
            shaped   += p * (re * re + im * im);
        }

        return 10.0 * std::log10 (unshaped / shaped);
    }

    //==========================================================================
    /** The shipped designs: one per sample rate an interface actually offers.

        **A table, and the reason is reproducibility rather than cost.**
        `Dither.h` claims that two exports of an unchanged mix are the same
        file, on all three platforms, and that claim is load bearing: it is the
        only way to tell a change in the mix from a change in the noise.
        Designing at export time would break it. The design needs `pow`, `log`
        and `cos`, and no two C libraries are bit identical in those, so the
        coefficients would differ in their last bits between Windows, macOS and
        Linux and so would every dithered sample after them.

        So the designer above runs in the test rather than in the studio, and
        these are its output written down. **`NoiseShapeTest` asserts that this
        table is what the designer produces**, which is the whole difference
        between this and the five coefficients that were rejected: a tabulated
        set whose derivation is in the repository, runs in the test suite, and
        is stated for the rate it was designed at is not the same object as a
        tabulated set that reaches you through two intermediaries who disagree
        about what rate it is for.

        Six rates, because those are the ones hardware offers. A device running
        at anything else gets flat dither rather than the nearest filter, which
        is the rule below.
    */
    struct Entry
    {
        double rate;
        double c[order];
    };

    inline constexpr int numEntries = 6;

    inline constexpr Entry table[numEntries] =
    {
        {  44100.0, {  1.7751497051090377, -2.4739414761936569,  2.2420353884529853,
                      -1.8948556137571391,  1.2091767559425146, -0.80864117233613908,
                       0.3473802196837607, -0.1598162115071543, -0.0079801121284573118 } },
        {  48000.0, {  2.0735204990651526, -2.9644334839961526,  2.8379345601770072,
                      -2.3503518648007846,  1.5388616946462559, -0.97200907916058721,
                       0.43600162570098194, -0.17735436923550149, 0.0015309850569989218 } },
        {  88200.0, {  3.3266907933307568, -4.958034208343375,   3.8971763386943925,
                      -1.2524408639495732, -0.66723525299700548, 1.091850069558524,
                      -0.74640860794179065, 0.3206588863416332, -0.081702630794458095 } },
        {  96000.0, {  3.2708031288790873, -4.4944222108465492,  2.8018936669088856,
                      -0.058532748383094385, -1.1192534935798064, 0.6885761124928903,
                      -0.09597613594352819, -0.056882127604238095, 0.010776939831067769 } },
        { 176400.0, {  2.3079807602413149, -1.0125267849915853, -0.88562769968779009,
                       0.10982572843673261, 0.54182896200590569, 0.24515765674019463,
                      -0.20825993634150738, -0.25796329992084954, 0.14424336184218811 } },
        { 192000.0, {  2.166519874113606,  -0.72451737954871731, -0.87876517748773941,
                      -0.093413401399838017, 0.44040240337057035, 0.34878957890913553,
                      -0.084323887026547556, -0.30502171670534906, 0.1149767653959274 } }
    };

    /** What each of those measures, so the numbers above are not six rows of
        unexplained decimals. Weighted gain against the theoretical bound for
        that rate, then the unweighted penalty, then the gain at DC and at
        Nyquist, all from `NoiseShapeProbe`:

        @code
        rate        gain   bound    penalty    at DC   at Nyquist
        44100      8.796   9.136    13.253    -2.253      21.513
        48000     10.564  10.896    14.942    -4.787      23.138
        88200     24.466  24.680    17.459   -23.167      21.234
        96000     25.857  26.083    16.180   -25.512      19.815
        176400    32.348  32.569     9.362   -36.283      11.631
        192000    32.829  33.086     8.709   -36.276      10.963
        @endcode

        Three things in that table are worth reading rather than scrolling
        past.

        **The gain grows enormously with the rate**, from 8.8 dB at 44.1 kHz to
        32.8 dB at 192 kHz, for the obvious reason once it is said: at 192 kHz
        the band above 20 kHz is four fifths of the spectrum against a tenth of
        it at 44.1 kHz, so there is somewhere vast to put the noise. The six
        fractions are 0.09, 0.17, 0.55, 0.58, 0.77 and 0.79. It is the same
        filter design doing the same thing with more room.

        **Nothing in the audible band is made worse at any rate.** At 44.1 kHz
        the response does not rise above unity until 12.9 kHz, and its deepest
        suppression, about 14 dB, sits between 4 and 8 kHz where the ear is
        most sensitive. At 96 kHz nothing rises until 20 kHz.

        **The published figure for the design this is modelled on is 10.9 dB
        and this is 8.8 dB at the same rate, and that is not this being
        worse.** The two are weighted by different curves. Against ITU-R 468
        the published five tap set measures 3.4 dB and the nine tap set 4.1 dB,
        which does not mean they are poor filters: they are optimal for a low
        level audibility curve, measured here against a noise voltage curve.
        The comparison nobody can make is the one that would settle it, because
        Fielder's weighting could not be obtained.
    */

    /** How far a running rate may sit from a designed one and still use it.

        Five per cent, which is FFmpeg's own rule: it accepts a shaping filter
        when `llabs(out_sample_rate - f->rate) * 20 <= f->rate` and otherwise
        logs that the requested noise shaping is unavailable at this rate and
        falls back to its highpass triangular dither.

        Backed by measurement here rather than taken on trust, because the
        figure is only as good as what it protects against. 44.1 and 48 kHz are
        0.4 dB apart in both directions, so one filter could honestly serve
        both and the tolerance is conservative. Two octaves away it is not
        close: a 96 kHz design run at 44.1 kHz measures **negative**, worse
        than no shaping at all, because the band it clears is above a Nyquist
        that no longer exists and the noise it moved lands in the midrange.
        That measurement is in the probe and the sign of it is asserted in the
        test.
    */
    inline constexpr double rateTolerance = 0.05;

    /** The design for a running rate, or null when none is close enough.

        Null is a real answer and not a failure: `Dither.h` turns it into flat
        triangular dither and the export's status line says so, which is
        FFmpeg's behaviour and is the honest one. Shaping a 64 kHz export with
        a 48 kHz filter would be the alternative, and it is the thing this
        whole file exists to avoid.
    */
    inline const Entry* entryFor (double sampleRate) noexcept
    {
        const Entry* best = nullptr;
        double bestDistance = 0.0;

        for (int i = 0; i < numEntries; ++i)
        {
            const double distance = std::abs (sampleRate - table[i].rate);

            // Against the designed rate rather than the running one, which
            // is FFmpeg's rule exactly and makes the acceptance window a
            // property of the design rather than of whatever device is open.
            // The two forms differ only in a sliver a quarter of a per cent
            // wide at each edge of each window, which is small enough that it
            // took a mutation to find and is the reason the test asserts both
            // outside edges of the table.
            if (distance <= rateTolerance * table[i].rate
                && (best == nullptr || distance < bestDistance))
            {
                best = &table[i];
                bestDistance = distance;
            }
        }

        return best;
    }

    /** True when a rate has a design.

        The only caller is `Dither::resolve`, and that is deliberate rather
        than an omission. The preferences window offers the shaped entry at
        every rate and explains the fallback in prose, because the control is
        a preference that outlives any one device: greying it out while a
        44.1 kHz interface happens to be open would hide a setting that is
        correct for the next session, and the rate a file is written at is the
        export's to know rather than the preference's. What the user is told is
        therefore the export's own status line, which names the dither the file
        actually carries.

        Kept public because it is the predicate that question is asked with,
        and because a caller that wants to ask it before exporting should not
        have to reimplement the window rule. */
    inline bool availableAt (double sampleRate) noexcept
    {
        return entryFor (sampleRate) != nullptr;
    }

    /** The shipped filter for a rate. Order zero, which is inert, when there
        is none, so a caller that ignores `availableAt` gets no shaping rather
        than the wrong shaping. */
    inline Filter shippedFor (double sampleRate) noexcept
    {
        Filter f;

        if (const auto* e = entryFor (sampleRate))
        {
            f.order = order;

            for (int j = 0; j < order; ++j)
                f.c[j] = e->c[j];
        }

        return f;
    }

    //==========================================================================
    /** The error feedback loop's state: one per channel of one file.

        Holds the last `order` errors and hands back the correction to apply to
        the next sample. Deliberately not holding the quantiser as well: the
        rounding, the clipping and the dither all live in `Dither::Quantiser`,
        which was already one object per channel, and splitting them this way
        is what lets the loop be tested against the transfer function it claims
        to have without a quantiser in the way.

        No allocation, no branches on the order beyond the loop bound, and the
        history is shifted rather than indexed around a ring. A ring would save
        eight moves a sample and cost the one thing this file cannot afford,
        which is a reader being unable to see that the oldest error is the one
        that leaves.
    */
    class Shaper
    {
    public:
        Shaper() = default;

        explicit Shaper (const Filter& f) noexcept : filter (f) {}

        /** The largest error the loop can hold, in quantiser steps: one step
            of triangular dither plus half a step of rounding.

            It is a property of the structure rather than a tuning choice, and
            it is the reason this loop needs none of the overload machinery the
            references carry. **What makes it true is feeding back the
            quantiser's own error rather than the written code's.**

            That is a real fork and it is worth the paragraph. The error is
            `round(d + v) - d`, which is the dither plus the rounding error, and
            that is bounded by one and a half steps for every input there is,
            including one far above full scale, a NaN or an infinity. The
            alternative is to feed back the clamped code minus `d`, so that the
            loop knows a sample was clipped and tries to make up for it.

            **The grounds for rejecting it are the bound, and not a
            catastrophe**, and that sentence is the second draft of this
            paragraph. The first said that a clipped sample's error of
            thousands of steps, through coefficients whose magnitudes sum to
            between 5.2 and 16.3 depending on the rate, would move the next
            sample by thousands or tens of thousands and clip it in turn, so
            that a passage above full scale would stop being clipped and start
            being a square wave at the rail. An audit built
            the rejected design both ways and measured it, and that does not
            happen: the loop is self limiting, because as the correction grows
            the clipped error grows the other way, and the clamp below bounds
            the correction whatever a caller does. What the alternative really
            does is saturate the history against that clamp and stop it moving,
            which measures as the spread of the correction falling from 2.23 to
            0.08 while codes are pinned.

            **That bound is a different number at every rate, and an earlier
            draft of this paragraph gave one figure for all six.** It said the
            clamp holds the correction under 16.4 steps in any case. 16.4 is
            the 44.1 kHz figure. The bound is the sum of the coefficient
            magnitudes times `largestError`, and those sums run from 5.16 to
            16.34 across the shipped table, so the correction runs to 24.51
            steps at 88.2 kHz: half again as much as the number that was
            written down as universal.

            It survived because of where it was measured rather than because
            nobody checked. `DitherTest` forms exactly this product and drives
            the real loop against it, at 44.1 kHz, which is the one rate of the
            six where the claim is true. That is the same fault CLAUDE.md
            records against the spectrum analyser, whose published figures were
            all measured in the single configuration where every band resolves
            and written down as general properties. This file had already met
            it twice in its own comments, at `unweightedPenaltyDb` and at
            `peakExcursionSteps`, and both say in as many words that there is
            no single figure. This is the third.

            The per rate bounds, which `NoiseShapeTest` now sweeps rather than
            this comment merely asserting them:

            @code
            rate      sum |c|   correction, steps
            44100    10.9190              16.3785
            48000    13.3520              20.0280
            88200    16.3422              24.5133
            96000    12.5971              18.8957
            176400    5.7134               8.5701
            192000    5.1567               7.7351
            @endcode

            So the grounds are these. The error fed back here is bounded by a
            property of the structure rather than by a constant anybody chose.
            The clipping behaves exactly as it did before the shaper existed,
            which is what `Dither.h` already reasons about: clamped to the
            extreme code, with no headroom reserved. And the correction the
            alternative attempts is the spreading of a clipping event across
            the next nine samples as shaped noise, which is not obviously
            better than the clipping.

            Worth knowing what the references do, since none of them has this
            property. FFmpeg attenuates the signal by a computed fraction so
            that "clips are few if any, but not guaranteed none", Ozone offers a
            limit peaks option and advises about a decibel of headroom, and
            Waves warn about clicks on cheap players rather than preventing
            them.

            The clamp below is therefore not protecting the loop from the
            quantiser, which cannot reach it. It is protecting the loop from a
            caller: `accept` is public, and somebody feeding it the clipped
            code's error, which is exactly the rejected alternative above, would
            otherwise be able to drive the correction to the rail. `DitherTest`
            asserts both halves, that an ordinary export is bit identical with
            the clamp removed and that `accept` bounds an absurd error.
        */
        static constexpr double largestError = 1.0 + 0.5;

        /** What to add to the next input sample, in quantiser steps, before
            the dither and the rounding. */
        double correction() const noexcept
        {
            double sum = 0.0;

            for (int j = 0; j < filter.order; ++j)
                sum -= filter.c[j] * history[j];

            return sum;
        }

        /** Takes the error this sample produced: the code written minus what
            the loop asked for, dither included. */
        void accept (double error) noexcept
        {
            for (int j = filter.order - 1; j > 0; --j)
                history[j] = history[j - 1];

            // A NaN is taken as nothing rather than clamped, because
            // std::clamp hands one straight back: both of its comparisons are
            // false, so the one value a caller could pass that defeats this
            // clamp is the one it would otherwise let through. A single NaN in
            // the history makes every correction after it a NaN, then the
            // rounded value, and converting that to an integer is undefined
            // rather than merely wrong, which is the hazard
            // Dither::Quantiser::code already guards its own input against.
            //
            // Zero rather than the limit, because a NaN carries no sign to
            // clamp towards and zero is the error of a sample that came out
            // exactly. Unreachable from the quantiser, which cannot produce
            // one: by then the sample is finite, the history is bounded, and
            // so their difference is finite. It is reachable from a caller,
            // which is what this clamp is for.
            if (filter.order > 0)
                history[0] = std::isfinite (error)
                                 ? std::clamp (error, -largestError, largestError)
                                 : 0.0;
        }

        int getOrder() const noexcept { return filter.order; }

        const Filter& getFilter() const noexcept { return filter; }

    private:
        Filter filter;
        double history[maxOrder] = {};
    };
}
