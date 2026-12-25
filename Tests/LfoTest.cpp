// Checks Synth/Lfo.h.
//
// An LFO is mostly trivial arithmetic, so the checks here are aimed at the
// three parts of it that are not.
//
// That each shape is the shape it is named after, measured against its own
// known harmonic series rather than against a second copy of the formula. A
// square has odd harmonics falling as one over h and nothing even; a triangle
// has odd harmonics falling as one over h squared; a sawtooth has everything
// falling as one over h. Those are facts about the waveforms, so they catch a
// shape that is subtly the wrong one in a way that reading the code does not.
//
// That the antialiasing works, and by how much. The whole reason this is
// written as an oscillator rather than as a slow wiggle is that the matrix
// declares six octaves of rate modulation, which takes it to audio rate. A
// correction that is present and wrong is worse than none, and the only way
// to tell is to measure the stray partials with it and without it.
//
// And that the rate means what it says, for every shape including the two
// random ones, because a rate control that is right for a sine and wrong for
// sample and hold is the kind of thing nobody notices until a patch is
// supposed to be in time with something.

#include "Synth/Lfo.h"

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
    char buffer[40];
    std::snprintf (buffer, sizeof (buffer), "%.4f", v);
    return buffer;
}

constexpr double pi = 3.14159265358979323846;
constexpr double rate = 48000.0;

using Shape = Synth::Lfo::Shape;

const char* nameOf (Shape s)
{
    switch (s)
    {
        case Shape::sine:          return "sine";
        case Shape::triangle:      return "triangle";
        case Shape::sawUp:         return "saw up";
        case Shape::sawDown:       return "saw down";
        case Shape::square:        return "square";
        case Shape::pulse:         return "pulse";
        case Shape::sampleAndHold: return "sample and hold";
        case Shape::smoothRandom:  return "smooth random";
    }

    return "?";
}

const Shape everyShape[]
{
    Shape::sine, Shape::triangle, Shape::sawUp, Shape::sawDown,
    Shape::square, Shape::pulse, Shape::sampleAndHold, Shape::smoothRandom
};

std::vector<double> run (Shape shape, double hz, int samples,
                         double width = 0.5, bool fromFresh = true)
{
    Synth::Lfo lfo;
    lfo.setSampleRate (rate);
    lfo.setShape (shape);
    lfo.setPulseWidth (width);
    lfo.setRateHz (hz);
    lfo.reset();

    if (fromFresh)
        lfo.noteOn();

    std::vector<double> out;
    out.reserve ((std::size_t) samples);

    for (int i = 0; i < samples; ++i)
        out.push_back (lfo.nextSample());

    return out;
}

/** The amplitude of one harmonic, by hand, over a whole number of cycles so
    that nothing leaks between them. */
double harmonicOf (const std::vector<double>& v, double hz, int h)
{
    double real = 0.0, imaginary = 0.0;

    for (std::size_t i = 0; i < v.size(); ++i)
    {
        const double angle = 2.0 * pi * (double) h * hz * (double) i / rate;

        real += v[i] * std::cos (angle);
        imaginary -= v[i] * std::sin (angle);
    }

    return 2.0 * std::sqrt (real * real + imaginary * imaginary) / (double) v.size();
}

//==============================================================================
/** Every shape stays inside minus one to one and starts where it was told. */
void theShapesAreBounded()
{
    std::printf ("bounded\n");

    for (auto shape : everyShape)
        for (double hz : { 0.01, 1.0, 100.0, 5000.0 })
        {
            const auto rendered = run (shape, hz, 20000);

            double worst = 0.0;

            for (double v : rendered)
                worst = std::max (worst, std::fabs (v));

            // Exactly one, and not a tolerance. This comment used to say the
            // corrected edges overshoot by construction and the bound was
            // 1.35 because of it. They do not overshoot, at any rate or any
            // width: inside the window after the jump the corrected saw is
            // x^2 + 2x(dt - 1), whose extremum is -(1 - dt)^2, and before the
            // jump it is 1 - 2u.dt - (1 - u)^2, whose extremum is (1 - dt)^2,
            // both strictly inside plus or minus one for every step. Swept
            // over four sample rates, six shapes, a hundred and one widths
            // and a hundred and twenty one rates, the largest magnitude
            // anywhere is exactly one, and it is reached by the triangle,
            // which carries no correction at all. The corrected shapes fall
            // SHORT of one by a step, which is what the comment in the depth
            // check says and is the opposite of what this one said.
            //
            // So the real property is that the correction never pushes a
            // modulator outside the range its destinations are scaled for,
            // and 35 per cent of slack was hiding it.
            if (! (worst <= 1.0))
                fail (std::string (nameOf (shape)) + " at " + show (hz)
                      + " Hz reached " + show (worst));

            for (double v : rendered)
                if (! std::isfinite (v))
                {
                    fail (std::string (nameOf (shape)) + " produced something that is"
                                                         " not a number");
                    break;
                }
        }

    std::printf ("    every shape at every rate stays in range\n");
}

/** Each shape has the harmonic series its name implies.

    Measured at a rate low enough that nothing is aliasing, so what this
    catches is a wrong shape rather than a wrong correction.
*/
void theShapesAreTheirOwnSeries()
{
    std::printf ("the series each shape has\n");

    // Twenty cycles of a rate that divides the sample rate exactly, so a
    // whole number of cycles fits the window and every harmonic lands on a
    // bin of its own.
    const double hz = 48000.0 / 4800.0;      // 10 Hz, 4800 samples a cycle
    const int samples = 4800 * 20;

    struct Expected
    {
        Shape shape;
        double second, third, fourth, fifth;    // against the first
    };

    // A sawtooth has every harmonic at one over h. A square and a triangle
    // have only the odd ones, at one over h and one over h squared.
    const Expected expectations[]
    {
        { Shape::sine,     0.0,     0.0,       0.0,    0.0       },
        { Shape::triangle, 0.0,     1.0 / 9.0, 0.0,    1.0 / 25.0 },
        { Shape::sawUp,    1.0 / 2, 1.0 / 3.0, 1.0 / 4, 1.0 / 5.0 },
        { Shape::sawDown,  1.0 / 2, 1.0 / 3.0, 1.0 / 4, 1.0 / 5.0 },
        { Shape::square,   0.0,     1.0 / 3.0, 0.0,    1.0 / 5.0 }
    };

    for (const auto& expected : expectations)
    {
        const auto rendered = run (expected.shape, hz, samples);

        const double first = harmonicOf (rendered, hz, 1);

        const double got[4]
        {
            harmonicOf (rendered, hz, 2) / first,
            harmonicOf (rendered, hz, 3) / first,
            harmonicOf (rendered, hz, 4) / first,
            harmonicOf (rendered, hz, 5) / first
        };

        const double want[4] { expected.second, expected.third,
                               expected.fourth, expected.fifth };

        std::printf ("    %-8s first %.4f, then", nameOf (expected.shape), first);

        for (int h = 0; h < 4; ++h)
            std::printf (" %.4f", got[h]);

        std::printf ("\n");

        if (! (first > 0.2))
            fail (std::string (nameOf (expected.shape)) + " has almost no fundamental");

        for (int h = 0; h < 4; ++h)
            if (std::fabs (got[h] - want[h]) > 0.02)
                fail (std::string (nameOf (expected.shape)) + " harmonic "
                      + std::to_string (h + 2) + " is at " + show (got[h])
                      + " where its series says " + show (want[h]));
    }

    // A pulse is a square when its width is a half, and is not one otherwise:
    // the even harmonics are what the width control brings in.
    {
        const auto wide = run (Shape::pulse, hz, samples, 0.5);
        const auto narrow = run (Shape::pulse, hz, samples, 0.25);

        const double evenWide = harmonicOf (wide, hz, 2) / harmonicOf (wide, hz, 1);
        const double evenNarrow = harmonicOf (narrow, hz, 2) / harmonicOf (narrow, hz, 1);

        std::printf ("    pulse    second harmonic at half width %.4f,"
                     " at a quarter %.4f\n", evenWide, evenNarrow);

        if (! (evenWide < 0.02))
            fail ("a pulse at half width has even harmonics: " + show (evenWide));

        // A pulse of width d has harmonic h at |sin(pi h d)| over h, so at a
        // quarter the second is sin(pi/2)/2 against the first's sin(pi/4),
        // which is about 0.707.
        if (std::fabs (evenNarrow - 0.7071) > 0.03)
            fail ("a quarter width pulse has its second harmonic at "
                  + show (evenNarrow) + " where the series says 0.7071");
    }
}

/** Where each shape starts, and how the pairs relate to each other.

    The harmonic check above measures magnitudes, which is most of what a
    shape is and not all of it. A triangle running the wrong way round, and
    a falling sawtooth that is really a rising one, both have exactly the
    harmonic amplitudes they should and are both wrong: the first means a
    phase offset lands somewhere else than the panel says, and the second
    means two shapes in the menu are one shape.
*/
void theShapesStartWhereTheyShould()
{
    std::printf ("where each shape starts\n");

    // Slow enough that one sample is a tiny part of a cycle, so the start
    // of the waveform is read rather than the edge correction at it.
    const double hz = 2.0;
    const int samples = (int) (rate / hz);

    // A triangle starts at the bottom and climbs.
    {
        const auto rendered = run (Shape::triangle, hz, samples);

        std::printf ("    triangle starts at %s and the next sample is %s\n",
                     show (rendered[0]).c_str(), show (rendered[1]).c_str());

        if (! (rendered[0] < -0.999))
            fail ("a triangle does not start at the bottom: " + show (rendered[0]));

        if (! (rendered[1] > rendered[0]))
            fail ("a triangle does not climb from its start");

        // And it turns over exactly halfway, which is what makes it a
        // triangle rather than a ramp with a corner somewhere else.
        double highest = -2.0;
        std::size_t at = 0;

        for (std::size_t i = 0; i < rendered.size(); ++i)
            if (rendered[i] > highest)
            {
                highest = rendered[i];
                at = i;
            }

        const double where = (double) at / (double) rendered.size();

        std::printf ("    and peaks %s of the way through\n", show (where).c_str());

        if (std::fabs (where - 0.5) > 0.01)
            fail ("a triangle peaks " + show (where) + " of the way through");
    }

    // The two sawtooths are each other upside down, sample for sample.
    {
        const auto up = run (Shape::sawUp, hz, samples);
        const auto down = run (Shape::sawDown, hz, samples);

        double worst = 0.0;

        for (std::size_t i = 0; i < up.size(); ++i)
            worst = std::max (worst, std::fabs (up[i] + down[i]));

        std::printf ("    the two sawtooths differ from being each other's"
                     " negative by %.2e\n", worst);

        if (worst > 1e-12)
            fail ("the falling sawtooth is not the rising one inverted: off by "
                  + show (worst));

        // Which would also be true if both were the same shape and that
        // shape were zero, so one of them has to actually ramp. Read a
        // quarter and three quarters of the way through rather than at the
        // ends: the first sample sits on the discontinuity, where the
        // correction puts a band limited edge through the middle of the
        // jump rather than at the bottom of the ramp.
        if (! (up[up.size() / 4] < -0.4 && up[up.size() * 3 / 4] > 0.4))
            fail ("the rising sawtooth does not ramp: a quarter in it is at "
                  + show (up[up.size() / 4]) + " and three quarters in at "
                  + show (up[up.size() * 3 / 4]));
    }

    // The smooth random arrives at each new value with no corner, which is
    // the entire difference between it and sample and hold.
    {
        const double slowHz = 20.0;
        const int cycle = (int) (rate / slowHz);

        const auto rendered = run (Shape::smoothRandom, slowHz, cycle * 8);

        double atTheJoin = 0.0, inTheMiddle = 0.0;

        // Over a window either side of where the turn is expected rather than
        // at one assumed sample. A rate of 20 Hz on a 48 kHz device is a step
        // of a 2400th, which is not exactly representable, so the cycle does
        // not turn on sample 2400 and reading only that sample compares two
        // samples inside the same cycle. A raised cosine is flat at both ends,
        // so a sample to the side of the join is flat too and the real code
        // passed: so did a version with the interpolation running backwards,
        // which jumps by up to the whole range at every join. It measured
        // 1.2329 and this check read 8.3e-07 and passed it.
        const int window = 3;

        for (int c = 2; c < 7; ++c)
        {
            const std::size_t start = (std::size_t) (c * cycle);

            for (int d = -window; d <= window; ++d)
            {
                const std::size_t at = start + (std::size_t) d;

                atTheJoin = std::max (atTheJoin,
                                      std::fabs (rendered[at] - rendered[at - 1]));

                const std::size_t middle = at + (std::size_t) (cycle / 2);

                inTheMiddle = std::max (inTheMiddle,
                                        std::fabs (rendered[middle] - rendered[middle - 1]));
            }
        }

        std::printf ("    smooth random steps %.2e at a join and %.2e in the middle\n",
                     atTheJoin, inTheMiddle);

        // A raised cosine is flat at both ends and steepest in the middle.
        // Straight lines between the values would move by the same amount
        // everywhere, which is a corner at every join.
        if (! (inTheMiddle > atTheJoin * 10.0))
            fail ("the smooth random has a corner at its joins: it steps "
                  + show (atTheJoin) + " there against " + show (inTheMiddle)
                  + " in the middle");
    }
}

/** The antialiasing is doing something, and the measurement says how much.

    The claim is not that a corrected square is clean. It is that the first
    order of the aliasing is gone, which at these rates is the difference
    between a modulator that is usable high up and one that is not.
*/
void theEdgesAreAntialiased()
{
    std::printf ("antialiasing\n");

    // Off the bin grid on purpose, so the aliases cannot land on harmonics
    // and hide there.
    const double hz = 2371.3;
    const int samples = 16384;

    const auto strayDb = [&] (const std::vector<double>& v)
    {
        std::vector<double> windowed (v.size());

        const double a0 = 0.35875, a1 = 0.48829, a2 = 0.14128, a3 = 0.01168;

        for (std::size_t i = 0; i < v.size(); ++i)
        {
            const double t = 2.0 * pi * (double) i / (double) (v.size() - 1);

            windowed[i] = v[i] * (a0 - a1 * std::cos (t) + a2 * std::cos (2.0 * t)
                                     - a3 * std::cos (3.0 * t));
        }

        const int n = (int) v.size();
        const double binHz = rate / (double) n;

        double loudest = 0.0, stray = 0.0;

        for (int k = 4; k <= n / 2; ++k)
        {
            std::complex<double> sum (0.0, 0.0);

            for (int i = 0; i < n; ++i)
                sum += windowed[(std::size_t) i]
                     * std::exp (std::complex<double> (0.0,
                           -2.0 * pi * (double) k * (double) i / (double) n));

            const double atHz = (double) k * binHz;
            const double magnitude = std::abs (sum);
            const double nearest = std::floor (atHz / hz + 0.5);

            if (nearest >= 1.0 && std::fabs (atHz - nearest * hz) / binHz <= 8.0)
            {
                loudest = std::max (loudest, magnitude);
                continue;
            }

            if (atHz > 20000.0)
                continue;

            stray = std::max (stray, magnitude);
        }

        return 20.0 * std::log10 (stray / (loudest + 1e-300) + 1e-300);
    };

    for (auto shape : { Shape::sawUp, Shape::square })
    {
        const auto corrected = run (shape, hz, samples);

        // The same waveform with the correction taken out, written here so
        // that the comparison is against the thing the correction replaced
        // rather than against a number somebody chose.
        std::vector<double> naive;
        naive.reserve ((std::size_t) samples);

        double phase = 0.0;
        const double increment = hz / rate;

        for (int i = 0; i < samples; ++i)
        {
            naive.push_back (shape == Shape::sawUp ? 2.0 * phase - 1.0
                                                   : (phase < 0.5 ? 1.0 : -1.0));

            phase += increment;

            if (phase >= 1.0)
                phase -= 1.0;
        }

        const double before = strayDb (naive);
        const double after = strayDb (corrected);

        std::printf ("    %-8s naive %s dB, corrected %s dB, better by %s\n",
                     nameOf (shape), show (before).c_str(), show (after).c_str(),
                     show (before - after).c_str());

        if (! (after < before - 8.0))
            fail (std::string (nameOf (shape)) + " is no cleaner with the correction"
                  " than without it: " + show (before) + " against " + show (after));
    }
}

/** The rate means the same thing for every shape, including the two that
    are not waveforms at all. */
void theRateIsTheRate()
{
    std::printf ("the rate\n");

    for (auto shape : everyShape)
    {
        const double hz = 5.0;
        const int samples = (int) (rate * 4.0);

        const auto rendered = run (shape, hz, samples);

        // Counted as upward crossings of the middle, with the signal first
        // smoothed enough that a held random value stepping down and up
        // again is not read as two cycles.
        int crossings = 0;
        bool above = false;

        double mean = 0.0;

        for (double v : rendered)
            mean += v;

        mean /= (double) rendered.size();

        for (std::size_t i = 1; i < rendered.size(); ++i)
        {
            const bool nowAbove = rendered[i] > mean + 0.1;

            if (nowAbove && ! above)
                ++crossings;

            if (rendered[i] < mean - 0.1)
                above = false;
            else if (nowAbove)
                above = true;
        }

        const double measured = (double) crossings / 4.0;

        std::printf ("    %-16s set to %.0f Hz, crosses %.2f times a second\n",
                     nameOf (shape), hz, measured);

        // The random shapes draw a new value each cycle and a new value is
        // not guaranteed to be on the other side of the middle, so they
        // cross less often than they cycle. What is being checked is that
        // the rate is in the right territory for every shape, not that a
        // random sequence is periodic.
        const double lowest = (shape == Shape::sampleAndHold
                                 || shape == Shape::smoothRandom) ? 1.0 : 4.5;

        if (! (measured >= lowest && measured <= 5.5))
            fail (std::string (nameOf (shape)) + " set to 5 Hz measures "
                  + show (measured));
    }
}

/** A fade means the LFO arrives rather than being there from the first
    sample, and it reaches full depth. */
void theFadeArrives()
{
    std::printf ("the fade\n");

    Synth::Lfo lfo;
    lfo.setSampleRate (rate);
    lfo.setShape (Shape::sine);
    lfo.setRateHz (8.0);
    lfo.setFadeSeconds (1.0);
    lfo.reset();
    lfo.noteOn();

    double early = 0.0, late = 0.0;

    for (int i = 0; i < (int) (rate * 3.0); ++i)
    {
        const double v = std::fabs (lfo.nextSample());

        if (i < (int) (rate * 0.25))
            early = std::max (early, v);

        if (i > (int) (rate * 2.0))
            late = std::max (late, v);
    }

    std::printf ("    largest in the first quarter second %s, after two %s\n",
                 show (early).c_str(), show (late).c_str());

    // A quarter of the way through a one second fade, a sine that has been
    // round twice reaches about a quarter of its depth.
    if (! (early < 0.4))
        fail ("the fade did not hold the LFO back: " + show (early));

    if (! (late > 0.98))
        fail ("the fade never reached full depth: " + show (late));

    // And no fade means no holding back at all.
    Synth::Lfo immediate;
    immediate.setSampleRate (rate);
    immediate.setShape (Shape::sine);
    immediate.setRateHz (8.0);
    immediate.setPhaseOffset (0.25);        // starting at its peak
    immediate.setFadeSeconds (0.0);
    immediate.reset();
    immediate.noteOn();

    if (! (std::fabs (immediate.nextSample()) > 0.99))
        fail ("with no fade the LFO still did not start at full depth");
}

/** Retriggering restarts it from its phase offset, and not retriggering
    leaves it where it was. */
void retriggerDoesWhatItSays()
{
    std::printf ("retrigger\n");

    for (bool shouldRetrigger : { true, false })
    {
        Synth::Lfo lfo;
        lfo.setSampleRate (rate);
        lfo.setShape (Shape::sawUp);
        lfo.setRateHz (3.0);
        lfo.setPhaseOffset (0.0);
        lfo.setRetrigger (shouldRetrigger);
        lfo.reset();
        lfo.noteOn();

        // A third of the way round, so it is a long way from where it
        // started and nowhere near wrapping.
        for (int i = 0; i < (int) (rate / 9.0); ++i)
            lfo.nextSample();

        const double before = lfo.getOutput();

        lfo.noteOn();

        // Two samples, not one. The first sample after a retrigger lands
        // exactly on the ramp's discontinuity, and the correction puts a
        // band limited edge through the middle of a jump rather than at
        // either end of it, so it reads zero and is right to: that is what
        // the antialiasing is for. The sample after it is the bottom of the
        // ramp. Reading only the first one measured 0.0 and looked like a
        // retrigger that had not happened.
        lfo.nextSample();

        const double after = lfo.nextSample();

        std::printf ("    %-15s at %s, two samples after a note on %s\n",
                     shouldRetrigger ? "retriggering" : "free running",
                     show (before).c_str(), show (after).c_str());

        if (shouldRetrigger)
        {
            // Back to the start of the ramp, which is minus one.
            if (! (after < -0.95))
                fail ("retriggering did not restart the LFO: it is at " + show (after));
        }
        else
        {
            if (! (std::fabs (after - before) < 0.01))
                fail ("a free running LFO restarted anyway: " + show (before)
                      + " to " + show (after));
        }
    }

    // And the phase offset is where a retrigger lands.
    Synth::Lfo offset;
    offset.setSampleRate (rate);
    offset.setShape (Shape::sawUp);
    offset.setRateHz (3.0);
    offset.setPhaseOffset (0.75);
    offset.reset();
    offset.noteOn();

    const double landed = offset.nextSample();

    std::printf ("    a quarter from the end of the ramp starts at %s\n",
                 show (landed).c_str());

    if (std::fabs (landed - 0.5) > 0.02)
        fail ("a phase offset of three quarters started the ramp at " + show (landed)
              + " rather than at a half");
}

/** Two LFOs seeded differently do not draw the same random numbers, which is
    what stops every voice of a chord moving together. */
void theRandomSequencesDiffer()
{
    std::printf ("random\n");

    Synth::Lfo a, b;

    for (auto* lfo : { &a, &b })
    {
        lfo->setSampleRate (rate);
        lfo->setShape (Shape::sampleAndHold);
        lfo->setRateHz (40.0);
    }

    a.setSeed (1);
    b.setSeed (2);
    a.reset();
    b.reset();

    int same = 0, counted = 0;

    for (int i = 0; i < 40000; ++i)
    {
        const double left = a.nextSample();
        const double right = b.nextSample();

        if (i % 100 == 0)
        {
            ++counted;

            if (std::fabs (left - right) < 1e-9)
                ++same;
        }
    }

    std::printf ("    two seeds agreed on %d of %d readings\n", same, counted);

    if (same > counted / 20)
        fail ("two differently seeded LFOs draw the same numbers");

    // And one of them covers its whole range rather than sitting somewhere.
    double lowest = 10.0, highest = -10.0;

    for (int i = 0; i < 40000; ++i)
    {
        const double v = a.nextSample();
        lowest = std::min (lowest, v);
        highest = std::max (highest, v);
    }

    if (! (lowest < -0.9 && highest > 0.9))
        fail ("the random shape only covers " + show (lowest) + " to " + show (highest));
}

//==============================================================================
/** The additive reference: the same waveform with every harmonic under
    Nyquist and nothing at all above it.

    Written from each waveform's Fourier series rather than from a second
    reading of the header, which is the whole point: a check that recomputes
    the implementation proves only that it can be copied.

        saw up     -(2/pi) sum sin(2 pi k t) / k
        triangle   -(8/pi^2) sum over odd k of cos(2 pi k t) / k^2
        pulse w    (2w - 1) + sum (2/(pi k)) [ sin(2 pi k w) cos(2 pi k t)
                                             + (1 - cos(2 pi k w)) sin(2 pi k t) ]

    A square is the pulse at a half, where the cosine terms vanish and the
    odd sine terms are left at 4/(pi k), and a falling sawtooth is a rising
    one negated.
*/
double bandLimitedAt (Shape shape, double t, double hz, double width)
{
    if (shape == Shape::sine)
        return std::sin (2.0 * pi * t);

    double sum = 0.0;

    if (shape == Shape::pulse || shape == Shape::square)
        sum = 2.0 * (shape == Shape::square ? 0.5 : width) - 1.0;

    const double duty = shape == Shape::square ? 0.5 : width;

    for (int k = 1; (double) k * hz < rate * 0.5; ++k)
    {
        const double angle = 2.0 * pi * (double) k * t;

        switch (shape)
        {
            case Shape::sawUp:
                sum += -(2.0 / (pi * (double) k)) * std::sin (angle);
                break;

            case Shape::sawDown:
                sum += (2.0 / (pi * (double) k)) * std::sin (angle);
                break;

            case Shape::triangle:
                if (k % 2 == 1)
                    sum += -(8.0 / (pi * pi)) * std::cos (angle)
                             / ((double) k * (double) k);
                break;

            case Shape::square:
            case Shape::pulse:
                sum += (2.0 / (pi * (double) k))
                         * (std::sin (2.0 * pi * (double) k * duty) * std::cos (angle)
                            + (1.0 - std::cos (2.0 * pi * (double) k * duty))
                                * std::sin (angle));
                break;

            default:
                break;
        }
    }

    return sum;
}

/** How far a rendered waveform is from the additive reference, as a level in
    decibels against the reference's own level.

    The best fitting scale is divided out first. CLAUDE.md is explicit about
    why: the two are normalised differently, and a tenth of a percent of level
    difference reads as -60 dB and swamps whatever the check is for.
*/
double accuracyDb (const std::vector<double>& v, Shape shape, double hz,
                   double width = 0.5)
{
    std::vector<double> reference (v.size());

    for (std::size_t i = 0; i < v.size(); ++i)
        reference[i] = bandLimitedAt (shape, (double) i * hz / rate, hz, width);

    double dot = 0.0, norm = 0.0;

    for (std::size_t i = 0; i < v.size(); ++i)
    {
        dot += v[i] * reference[i];
        norm += reference[i] * reference[i];
    }

    const double scale = dot / norm;

    double error = 0.0, signal = 0.0;

    for (std::size_t i = 0; i < v.size(); ++i)
    {
        const double d = v[i] - scale * reference[i];

        error += d * d;
        signal += scale * reference[i] * scale * reference[i];
    }

    return 20.0 * std::log10 (std::sqrt (error / signal));
}

/** The same waveform read straight off a phase accumulator, with no
    correction at all. Here so that every accuracy threshold below can be
    pointed at something known to be bad and required to notice it. */
std::vector<double> naiveRender (Shape shape, double hz, int samples,
                                 double width = 0.5)
{
    std::vector<double> out;
    out.reserve ((std::size_t) samples);

    const double increment = hz / rate;
    double phase = 0.0;

    for (int i = 0; i < samples; ++i)
    {
        const double duty = shape == Shape::square ? 0.5 : width;

        out.push_back (shape == Shape::sawUp   ? 2.0 * phase - 1.0
                     : shape == Shape::sawDown ? -(2.0 * phase - 1.0)
                                               : (phase < duty ? 1.0 : -1.0));

        phase += increment;

        if (phase >= 1.0)
            phase -= std::floor (phase);
    }

    return out;
}

//==============================================================================
/** The correction is the polynomial it says it is, and not merely something
    that quietens the aliases.

    This is the check the suite did not have, and the reason it needs one is
    worth keeping. Replacing the residual's parabola with a straight line of
    the same two endpoints is a different and worse correction, and it
    measures BETTER on stray partials alone: -38.6 dB against the parabola's
    -32.6 dB on a sawtooth at 2371.3 Hz. Read that way it looks like an
    improvement. Measured against additive synthesis, which sees error
    wherever it lands rather than only where it is not a harmonic, the
    parabola is about three decibels nearer the band limited waveform at
    every rate. CLAUDE.md records the same lesson from the wavetable: not
    aliasing and being accurate are different claims.

    The other half of why it was invisible. A rate that divides the sample
    rate exactly, which is what the harmonic check uses so that every
    harmonic lands on a bin of its own, puts the phase exactly on zero and
    exactly on one minus the step at every single cycle. Those are the two
    points where every residual with the right endpoints agrees, so at 10 Hz
    on a 48 kHz rate the parabola and the straight line are bit identical.
    Every rate here is deliberately off that grid.
*/
void theCorrectionIsTheShapeItClaims()
{
    std::printf ("the correction against additive synthesis\n");

    const int samples = 16384;

    struct Case { Shape shape; double hz, width, worst; };

    // Thresholds sit about one and a half decibels under the measurement and
    // the same distance above what a straight line residual gives, so there
    // is room for a different library's sine without room for a wrong
    // correction.
    const Case cases[]
    {
        { Shape::sawUp,    600.7,  0.5,  -24.3 },    // measures -25.71
        { Shape::sawUp,   2371.3,  0.5,  -18.2 },    // measures -19.68
        { Shape::sawDown,  600.7,  0.5,  -24.3 },    // measures -25.71
        { Shape::sawDown, 2371.3,  0.5,  -18.2 },    // measures -19.68
        { Shape::square,   600.7,  0.5,  -26.0 },    // measures -27.41
        { Shape::square,  2371.3,  0.5,  -20.2 },    // measures -21.69
        { Shape::pulse,    600.7, 0.25,  -26.0 },    // measures -27.41
        { Shape::pulse,   2371.3, 0.25,  -19.6 }     // measures -21.08
    };

    for (const auto& one : cases)
    {
        const auto rendered = run (one.shape, one.hz, samples, one.width);

        const double got = accuracyDb (rendered, one.shape, one.hz, one.width);
        const double uncorrected = accuracyDb (naiveRender (one.shape, one.hz,
                                                            samples, one.width),
                                               one.shape, one.hz, one.width);

        std::printf ("    %-8s %7.1f Hz width %.2f  corrected %8.4f dB,"
                     " uncorrected %8.4f dB\n",
                     nameOf (one.shape), one.hz, one.width, got, uncorrected);

        if (! (got < one.worst))
            fail (std::string (nameOf (one.shape)) + " at " + show (one.hz)
                  + " Hz is " + show (got) + " dB from the band limited waveform,"
                    " where the correction it claims measures better than "
                  + show (one.worst));

        // And the measurement has to be able to fail, or none of the passes
        // above mean anything: the same waveform with no correction on it
        // must not clear the same bar.
        if (! (uncorrected > one.worst))
            fail (std::string (nameOf (one.shape)) + " at " + show (one.hz)
                  + " Hz: the uncorrected waveform also passes at "
                  + show (uncorrected) + " dB, so the threshold proves nothing");
    }
}

/** The two shapes with no discontinuity carry no correction, which the header
    says in as many words and nothing checked.

    A correction applied where there is no step to correct is not a small
    error. A blep on the sine takes it from exact to 14 dB from a sine, which
    on a vibrato is the difference between a pitch that moves smoothly and one
    that twitches once a cycle. It survived every other check in this file
    because the harmonic check runs at 10 Hz, where one corrected sample in
    4800 is below its tolerance, and the stray partial check only ever ran a
    sawtooth and a square.
*/
void theSmoothShapesCarryNoCorrection()
{
    std::printf ("no correction where there is no step\n");

    const int samples = 16384;

    // A sine is returned straight from std::sin of the same phase, so against
    // a sine of that phase it is exact to the accumulator's own rounding.
    for (double hz : { 600.7, 2371.3, 5003.1 })
    {
        const double got = accuracyDb (run (Shape::sine, hz, samples), Shape::sine, hz);

        std::printf ("    sine     %7.1f Hz  %9.2f dB from a sine\n", hz, got);

        if (! (got < -100.0))
            fail ("the sine is " + show (got) + " dB from a sine at " + show (hz)
                  + " Hz, which means something has been applied to it");
    }

    // A triangle is read naively on purpose. Its corners break the slope and
    // not the value, so what they throw falls away as one over the harmonic
    // squared, and the header's claim that this is far below what a step
    // throws is this number: a sawtooth with no correction at 2371.3 Hz is
    // 12.11 dB from band limited, and the naive triangle is 37.93.
    struct Case { double hz, worst; };

    for (const auto& one : { Case { 100.0, -70.0 }, Case { 2371.3, -34.0 } })
    {
        const double got = accuracyDb (run (Shape::triangle, one.hz, samples),
                                       Shape::triangle, one.hz);

        std::printf ("    triangle %7.1f Hz  %9.2f dB from a band limited triangle\n",
                     one.hz, got);

        if (! (got < one.worst))
            fail ("the triangle at " + show (one.hz) + " Hz is " + show (got)
                  + " dB from band limited, where reading it naively measures"
                    " better than " + show (one.worst));
    }
}

/** Every shape travels the whole way and sits where its name says.

    The bounded check asks only that nothing goes too far, which a modulator
    at half depth passes comfortably. Halving the triangle's amplitude leaves
    it running from minus one to zero: half the movement, and sitting half a
    unit low, which on a pitch destination is a vibrato half as wide on a note
    that is also flat. Nothing in the suite looked at either number.
*/
void everyShapeTravelsAndSitsWhereItShould()
{
    std::printf ("depth and centre\n");

    // A rate that divides the sample rate exactly, so a whole number of
    // cycles is averaged and the centre is the waveform's own and not a
    // fraction of a cycle left over.
    const double hz = 10.0;
    const int samples = 4800 * 20;

    struct Case { Shape shape; double width, centre; };

    const Case cases[]
    {
        { Shape::sine,     0.5,   0.0 },
        { Shape::triangle, 0.5,   0.0 },
        { Shape::sawUp,    0.5,   0.0 },
        { Shape::sawDown,  0.5,   0.0 },
        { Shape::square,   0.5,   0.0 },
        { Shape::pulse,   0.25, -0.5 },    // a pulse sits at twice its width less one
        { Shape::pulse,   0.75,  0.5 }
    };

    for (const auto& one : cases)
    {
        const auto rendered = run (one.shape, hz, samples, one.width);

        double low = 2.0, high = -2.0, mean = 0.0;

        for (double v : rendered)
        {
            low = std::min (low, v);
            high = std::max (high, v);
            mean += v;
        }

        mean /= (double) rendered.size();

        std::printf ("    %-8s width %.2f  travels %+.4f to %+.4f, centred %+.6f\n",
                     nameOf (one.shape), one.width, low, high, mean);

        // A corrected edge passes through the middle of its jump, so the
        // sample at either extreme of a sawtooth is one step short of the
        // end. At these rates that is four parts in ten thousand.
        if (! (low < -0.999 && high > 0.999))
            fail (std::string (nameOf (one.shape)) + " only travels " + show (low)
                  + " to " + show (high) + ", where a shape of this name reaches"
                    " both ends");

        if (std::fabs (mean - one.centre) > 0.002)
            fail (std::string (nameOf (one.shape)) + " at width " + show (one.width)
                  + " is centred on " + show (mean) + " where its own definition"
                    " puts it at " + show (one.centre));
    }

    // The random shapes cannot be asked to reach an end on any one cycle, but
    // they are bipolar and centred over enough of them.
    for (auto shape : { Shape::sampleAndHold, Shape::smoothRandom })
    {
        const auto rendered = run (shape, 400.0, (int) (rate * 4.0));

        double low = 2.0, high = -2.0, mean = 0.0;

        for (double v : rendered)
        {
            low = std::min (low, v);
            high = std::max (high, v);
            mean += v;
        }

        mean /= (double) rendered.size();

        std::printf ("    %-16s travels %+.4f to %+.4f, centred %+.4f\n",
                     nameOf (shape), low, high, mean);

        if (! (low < -0.95 && high > 0.95))
            fail (std::string (nameOf (shape)) + " only travels " + show (low)
                  + " to " + show (high));

        if (std::fabs (mean) > 0.05)
            fail (std::string (nameOf (shape)) + " is centred on " + show (mean));
    }
}

/** A square is a square wherever the width dial happens to be sitting.

    The width belongs to the pulse. They are two entries in the shape menu and
    the square is written as the pulse at a half for exactly one reason: so
    that a patch which has set a width, or is modulating one, cannot turn the
    square into something else. Pointing the square at the dial instead makes
    a square at a width of 0.2 a fifth duty pulse sitting at minus 0.6, which
    is most of a modulator's depth gone and nothing in the menu to say why.
    Every existing check ran the square at the default width, where the two
    agree exactly.
*/
void aSquareIsSquareWhateverTheWidthSays()
{
    std::printf ("the square against the width dial\n");

    const double hz = 10.0;
    const int samples = 4800 * 20;

    for (double width : { 0.5, 0.2, 0.9, 0.02, 0.98 })
    {
        const auto rendered = run (Shape::square, hz, samples, width);

        double above = 0.0, mean = 0.0;

        for (double v : rendered)
        {
            if (v > 0.0)
                above += 1.0;

            mean += v;
        }

        above /= (double) rendered.size();
        mean /= (double) rendered.size();

        std::printf ("    width %.2f  high for %.4f of the cycle, centred %+.6f\n",
                     width, above, mean);

        if (std::fabs (above - 0.5) > 0.01)
            fail ("a square with the width dial at " + show (width)
                  + " is high for " + show (above) + " of its cycle");

        if (std::fabs (mean) > 0.002)
            fail ("a square with the width dial at " + show (width)
                  + " is centred on " + show (mean));
    }
}

/** The smooth random has no jump anywhere in it, not merely none at the
    sample the test happens to look at.

    This replaces a check that was reading one sample to the side of the join.
    A rate of 20 Hz on a 48 kHz device is a step of a 2400th, which is not
    exactly representable, so the cycle does not turn on sample 2400 and the
    old check compared two samples inside the same cycle. Being flat at both
    ends is what a raised cosine is for, so a sample either side of the join
    is flat too and the real code passed.

    So did a version with the interpolation running backwards, from this value
    to the last one instead of from the last to this. That leaves a jump of up
    to the whole range at every cycle: it measured 1.2329 where the steepest
    legitimate step at that rate is 0.0013, and the old check read 8.3e-07 and
    passed it. Looking for the largest step anywhere finds it wherever the
    turn actually lands.
*/
void theSmoothRandomNeverJumps()
{
    std::printf ("the smooth random, end to end\n");

    const double hz = 20.0;
    const int cycle = (int) (rate / hz);
    const auto rendered = run (Shape::smoothRandom, hz, cycle * 8);

    double worstStep = 0.0;
    std::size_t worstAt = 0;

    for (std::size_t i = 1; i < rendered.size(); ++i)
    {
        const double step = std::fabs (rendered[i] - rendered[i - 1]);

        if (step > worstStep)
        {
            worstStep = step;
            worstAt = i;
        }
    }

    // What a raised cosine between two values D apart can step by in one
    // sample is D sin(pi dt / 2), and 2 sin(pi dt / 2) is under pi dt for
    // every step, so pi over the cycle is above the worst case for any pair
    // and any seed rather than merely above this one. At a 2400 sample cycle
    // that is 1.309e-03 for a pair a whole range apart; the worst pair in
    // eight cycles here is 1.27 apart and steps by 8.33e-04. Do not loosen
    // it: it is a bound and not a measurement.
    const double steepestPossible = pi / (double) cycle;

    std::printf ("    largest step anywhere is %.4e at sample %d, and a raised"
                 " cosine cannot exceed %.4e\n",
                 worstStep, (int) worstAt, steepestPossible);

    if (! (worstStep < steepestPossible))
        fail ("the smooth random steps " + show (worstStep) + " somewhere, which"
              " is more than a raised cosine across a whole cycle can");

    // And it does move, or being free of jumps would be free of everything.
    double travelled = 0.0;

    for (std::size_t i = 1; i < rendered.size(); ++i)
        travelled += std::fabs (rendered[i] - rendered[i - 1]);

    std::printf ("    and travels %s over eight cycles\n", show (travelled).c_str());

    if (! (travelled > 2.0))
        fail ("the smooth random barely moves: " + show (travelled)
              + " over eight cycles");
}

/** A note restarts the fade whether or not it restarts the phase.

    The header says so in a comment and means it: a free running LFO is about
    where the movement sits in time, not about whether a new note should hear
    it arrive. Nothing checked the second note of a phrase. Moving the one
    line that does it inside the retrigger branch, which is where somebody
    tidying would put it, leaves every free running patch with a vibrato that
    is there from the attack of every note after the first, which is the exact
    thing the fade exists to prevent.
*/
void theFadeRestartsOnEveryNote()
{
    std::printf ("the fade on the second note\n");

    for (bool shouldRetrigger : { true, false })
    {
        Synth::Lfo lfo;
        lfo.setSampleRate (rate);
        lfo.setShape (Shape::sine);
        lfo.setRateHz (8.0);
        lfo.setRetrigger (shouldRetrigger);
        lfo.setFadeSeconds (1.0);
        lfo.reset();
        lfo.noteOn();

        // Let the first note arrive in full.
        double settled = 0.0;

        for (int i = 0; i < (int) (rate * 2.0); ++i)
        {
            const double v = std::fabs (lfo.nextSample());

            if (i > (int) (rate * 1.5))
                settled = std::max (settled, v);
        }

        // Then play another one and look at the same quarter second the first
        // note was held back over.
        lfo.noteOn();

        double early = 0.0;

        for (int i = 0; i < (int) (rate * 0.25); ++i)
            early = std::max (early, std::fabs (lfo.nextSample()));

        std::printf ("    %-15s first note settles at %s, second note's first"
                     " quarter second %s\n",
                     shouldRetrigger ? "retriggering" : "free running",
                     show (settled).c_str(), show (early).c_str());

        if (! (settled > 0.98))
            fail (std::string (shouldRetrigger ? "a retriggering" : "a free running")
                  + " LFO never arrived on its first note: " + show (settled));

        if (! (early < 0.4))
            fail (std::string (shouldRetrigger ? "a retriggering" : "a free running")
                  + " LFO did not refade on a second note: it reached "
                  + show (early) + " in the first quarter second of it");
    }
}

/** A reset lands on the phase offset on its own, with no note to do it.

    `noteOn` also sets the phase, and it is the default, so a test that calls
    reset and then noteOn cannot see whether reset did anything at all. With
    the retrigger off, which is an ordinary setting and the one a patch uses
    when the movement belongs to the sound rather than to the note, reset is
    the only thing that ever puts the phase where the panel says.
*/
void aResetLandsOnThePhaseOffset()
{
    std::printf ("reset against the phase offset\n");

    for (double offset : { 0.0, 0.25, 0.5, 0.75 })
    {
        Synth::Lfo lfo;
        lfo.setSampleRate (rate);
        lfo.setShape (Shape::sawUp);
        lfo.setRateHz (3.0);
        lfo.setRetrigger (false);
        lfo.setPhaseOffset (offset);
        lfo.reset();

        const double first = lfo.nextSample();

        // A rising sawtooth reads twice its phase less one, except at the
        // wrap itself where the correction puts the edge through the middle.
        const double want = offset < 1.0e-9 ? 0.0 : 2.0 * offset - 1.0;

        std::printf ("    offset %.2f with no retrigger starts at %s,"
                     " and the ramp there is %s\n",
                     offset, show (first).c_str(), show (want).c_str());

        if (std::fabs (first - want) > 0.01)
            fail ("a reset to an offset of " + show (offset) + " started at "
                  + show (first) + " rather than " + show (want));
    }

    // And the first cycle after a reset does not lurch: the two random values
    // are left equal on purpose, so a smooth random holds still until it has
    // drawn somewhere to go.
    Synth::Lfo random;
    random.setSampleRate (rate);
    random.setShape (Shape::smoothRandom);
    random.setRateHz (20.0);
    random.setSeed (7);
    random.reset();

    double moved = 0.0;
    const double firstValue = random.nextSample();

    for (int i = 1; i < (int) (rate / 20.0) - 1; ++i)
        moved = std::max (moved, std::fabs (random.nextSample() - firstValue));

    std::printf ("    and a smooth random moves %.2e in the cycle after a reset\n",
                 moved);

    if (! (moved < 1.0e-9))
        fail ("a smooth random lurched " + show (moved) + " in the first cycle"
              " after a reset, where it has nowhere to go yet");
}

/** The random draws come off the top of the generator and not the bottom.

    The shift by 33 in `nextRandom` is the whole of this, and it is the kind
    of line somebody simplifies away. The bottom bits of a linear
    congruential generator have periods of two, four, eight and so on, so
    taking the low 23 bits instead gives a sequence whose lowest bit
    alternates on every single draw, with a period of two. It still covers the
    range, still passes a test of two seeds disagreeing, and still looks like
    noise on a plot. Nothing audible rides on bit 23 of a modulator, so this
    is pinned for what it protects rather than for what it sounds like: the
    shift is the reason the draws are random at all, and an unchecked line is
    how it goes.
*/
void theRandomComesOffTheTopOfTheGenerator()
{
    std::printf ("the generator's high bits\n");

    Synth::Lfo lfo;
    lfo.setSampleRate (rate);
    lfo.setShape (Shape::sampleAndHold);
    lfo.setRateHz (4800.0);              // a new draw every ten samples
    lfo.setSeed (11);
    lfo.reset();

    std::vector<double> draws;

    for (int i = 0; i < 240000; ++i)
    {
        const double v = lfo.nextSample();

        if (i % 10 == 5)                 // once per cycle, clear of the turn
            draws.push_back (v);
    }

    int flipped = 0;

    for (std::size_t i = 1; i < draws.size(); ++i)
    {
        const auto quantise = [] (double v)
        {
            return (long long) std::llround ((v + 1.0) * 0.5 * (double) 0x7fffff);
        };

        if (((quantise (draws[i]) ^ quantise (draws[i - 1])) & 1) != 0)
            ++flipped;
    }

    const double rateOfFlipping = (double) flipped / (double) (draws.size() - 1);

    std::printf ("    the lowest bit of a draw changes on %.1f%% of steps,"
                 " over %d draws\n", rateOfFlipping * 100.0, (int) draws.size());

    // A sequence of independent draws flips its lowest bit about half the
    // time. The low bits of this generator flip on every step without
    // exception, so anything near one is the bottom of the generator.
    if (! (rateOfFlipping > 0.4 && rateOfFlipping < 0.6))
        fail ("the lowest bit of a draw changes on " + show (rateOfFlipping * 100.0)
              + " per cent of steps, which is a short period pattern rather than"
                " a random one");
}

/** The fade takes the time the dial says, which nothing measured.

    `theFadeArrives` asks that a nominal one second fade is held back over the
    first quarter second and has arrived somewhere between two and three
    seconds. Between them those pin a one second fade only to somewhere
    between about 0.6 and 1.95 seconds, and an auditor demonstrated it:
    making the fade take exactly twice as long as asked passes the whole
    suite. The dial goes to twenty seconds, so a factor of two there is a
    vibrato that the panel says arrives after twenty and which arrives after
    forty, by which time most notes are over.

    Measured against a second LFO identical but for the fade, so dividing one
    by the other gives the fade itself rather than the fade times a waveform.
    A sine at the bottom of the rate dial, started at its peak, stays within a
    few per cent of one over the whole measurement, so the divisor is never
    near zero.
*/
void theFadeTakesTheTimeItIsGiven()
{
    std::printf ("how long the fade takes\n");

    for (double seconds : { 0.25, 1.0, 4.0 })
    {
        Synth::Lfo faded, plain;

        for (auto* lfo : { &faded, &plain })
        {
            lfo->setSampleRate (rate);
            lfo->setShape (Shape::sine);
            lfo->setRateHz (0.01);          // the bottom of the dial
            lfo->setPhaseOffset (0.25);     // starting at the sine's peak
        }

        faded.setFadeSeconds (seconds);
        plain.setFadeSeconds (0.0);

        faded.reset();
        plain.reset();
        faded.noteOn();
        plain.noteOn();

        // The fade advances once per sample, so it reaches one on the sample
        // whose index is the arrival in samples less one.
        const int arrival = (int) (seconds * rate);

        double atQuarter = 0.0, atHalf = 0.0, atThreeQuarters = 0.0, atArrival = 0.0;

        for (int i = 0; i < arrival + 16; ++i)
        {
            const double amount = faded.nextSample() / plain.nextSample();

            if (i == arrival / 4 - 1)       atQuarter = amount;
            if (i == arrival / 2 - 1)       atHalf = amount;
            if (i == (arrival * 3) / 4 - 1) atThreeQuarters = amount;
            if (i == arrival - 1)           atArrival = amount;
        }

        std::printf ("    %.2f s fade is %.4f, %.4f, %.4f of the way up at a"
                     " quarter, a half and three quarters, and %.4f at the end\n",
                     seconds, atQuarter, atHalf, atThreeQuarters, atArrival);

        struct Point { double at, want; };

        for (const auto& point : { Point { atQuarter, 0.25 }, Point { atHalf, 0.5 },
                                   Point { atThreeQuarters, 0.75 },
                                   Point { atArrival, 1.0 } })
            if (std::fabs (point.at - point.want) > 0.002)
                fail ("a fade of " + show (seconds) + " s is " + show (point.at)
                      + " of the way up where the time it was given puts it at "
                      + show (point.want));

        // And it stays there rather than climbing past full depth.
        if (! (atArrival <= 1.0 + 1.0e-12))
            fail ("a fade of " + show (seconds) + " s passed full depth at "
                  + show (atArrival));
    }
}

/** The width dial reaches both of its ends.

    A pulse is the one shape whose whole character is the dial, and the clamp
    in `setPulseWidth` is what decides how far it travels. Narrowing that
    clamp from 0.02 and 0.98 to 0.1 and 0.9, which swallows a fifth of the
    travel at each end, passed the whole suite: the pulse was only ever
    rendered at a quarter, a half and three quarters, and the one check that
    does drive the dial to its ends drives it with a square, which ignores it
    by design.

    A pulse of width w is high for w of its cycle and sits at twice w less
    one, so the dial is checked against the waveform rather than against
    itself.
*/
void theWidthDialReachesItsEnds()
{
    std::printf ("the width dial, end to end\n");

    const double hz = 10.0;
    const int samples = 4800 * 20;

    for (double width : { 0.02, 0.1, 0.25, 0.5, 0.75, 0.9, 0.98 })
    {
        const auto rendered = run (Shape::pulse, hz, samples, width);

        double above = 0.0, mean = 0.0;

        for (double v : rendered)
        {
            if (v > 0.0)
                above += 1.0;

            mean += v;
        }

        above /= (double) rendered.size();
        mean /= (double) rendered.size();

        std::printf ("    width %.2f  high for %.4f of the cycle, centred %+.6f"
                     " against %+.4f\n", width, above, mean, 2.0 * width - 1.0);

        // One sample a cycle either side carries a corrected edge through the
        // middle of its jump, which is a 4800th of the cycle at this rate.
        if (std::fabs (above - width) > 0.002)
            fail ("a pulse asked for a width of " + show (width) + " is high for "
                  + show (above) + " of its cycle");

        if (std::fabs (mean - (2.0 * width - 1.0)) > 0.002)
            fail ("a pulse asked for a width of " + show (width) + " is centred on "
                  + show (mean) + " where that width puts it at "
                  + show (2.0 * width - 1.0));
    }
}

/** The rate dial reaches its bottom, where a cycle is minutes.

    The floor in `setRateHz` is 0.004 Hz, which its comment calls a cycle
    every four minutes, and nothing reproduced it. Two separate breakages of
    that number passed the whole suite: dropping the floor to nothing, which
    freezes the phase, and raising it a hundredfold to 0.4 Hz, which is above
    the bottom of the rate dial itself and would make the slowest two thirds
    of the dial's travel do nothing.

    It is reachable. The dial starts at 0.01 Hz and the matrix takes it eight
    octaves down, which asks for 3.9e-05 Hz, well under the floor. A sweep
    that slow is an ordinary thing to want: it is what moves a pad over the
    length of a section.

    Measured as the distance the waveform travels, which is the one quantity
    that separates a rate of nothing from a slow one and both from a fast one.
    A rising sawtooth at 0.004 Hz covers 0.004 of a cycle a second, so over a
    minute it climbs 0.24 of its travel without wrapping, which is 0.48 of the
    two units it spans. At a floor of nothing it travels nothing at all, and
    at a floor of 0.4 Hz it has been round twenty four times and travelled
    about forty eight.
*/
void theRateDialReachesItsBottom()
{
    std::printf ("the bottom of the rate dial\n");

    Synth::Lfo lfo;
    lfo.setSampleRate (rate);
    lfo.setShape (Shape::sawUp);
    lfo.setPhaseOffset (0.5);           // away from the wrap, so nothing is corrected
    lfo.setRateHz (0.000039);           // the dial at its bottom, eight octaves down
    lfo.setFadeSeconds (0.0);
    lfo.reset();
    lfo.noteOn();

    double previous = lfo.nextSample();
    double travelled = 0.0;

    for (int i = 1; i < (int) (rate * 60.0); ++i)
    {
        const double v = lfo.nextSample();

        travelled += std::fabs (v - previous);
        previous = v;
    }

    std::printf ("    a minute at the floor travels %s of the two units a"
                 " sawtooth spans\n", show (travelled).c_str());

    // Four thousandths of a hertz for sixty seconds is 0.24 of a cycle, and a
    // sawtooth spans two, so 0.48. The window is wide enough to allow a floor
    // written as a round 0.004 and narrow enough to exclude nothing at one
    // end and the next decade at the other.
    if (! (travelled > 0.4 && travelled < 0.6))
        fail ("a minute at the bottom of the rate dial travelled "
              + show (travelled) + ", where a floor of four thousandths of a"
                " hertz travels 0.48");
}

/** An LFO asked for more than the device can carry still moves.

    Two guards stand between the rate dial and a phase step that is not a
    waveform: `setRateHz` holds the rate under 0.45 of the sample rate, and
    `recalculate` holds the step itself under 0.45. Either one alone makes the
    other unreachable from the dial, so neither can be caught by breaking it
    on its own, and both were therefore untested.

    They are not the same guard, and nothing re-clamps the rate when the
    sample rate changes under it, so the second one is what stands behind a
    rate set at one device rate and read at a lower one.

    How far that goes is worth writing down accurately, because the first
    version of this comment overstated it. An auditor established that
    `PanOne::prepareToPlay` calls `Voice::setSampleRate` and `Voice::setPatch`
    in the same loop, and `setPatch` forgets the cached rate modulation, which
    forces `setRateHz` on the first sample of the next block and re-clamps the
    rate against the new device rate. `Voice::setSampleRate` has no other
    caller. So no sample ever reaches a listener through a stale step, and
    this guard is defence in depth rather than something the shipped call
    order leans on. It is kept and checked anyway: the header does not promise
    to be used only from that call order.

    With the step clamp lifted, the rate dial at its top modulated eight
    octaves at 192 kHz and then read at 8 kHz asks for a step of 3.2, not the
    10.8 this comment first claimed, which would need the rate to have been
    clamped at the old ceiling and is reachable from no dial. The output then
    stops being a modulator about a centre: it becomes positive only, 0.1851
    to 1.3684 where the real one stays a bipolar 0.3. The bipolar check below
    is what catches that, at every starting phase. A bound on the magnitude
    does not: the phase orbit at a step of 3.2 is five points, so the peak
    depends on where the phase sat when the rate dropped, and over the twenty
    starting phases either side of this one it ranges from 1.2650 to 1.4727,
    six of them under 1.35. So magnitude is deliberately not asserted here.
*/
void aRatePastWhatTheDeviceCanCarryStillMoves()
{
    std::printf ("a rate past what the device can carry\n");

    for (double hz : { rate * 0.5, rate, rate * 20.0 })
    {
        for (auto shape : { Shape::sawUp, Shape::square, Shape::sine })
        {
            const auto rendered = run (shape, hz, 20000);

            double low = 2.0, high = -2.0;

            for (double v : rendered)
            {
                low = std::min (low, v);
                high = std::max (high, v);
            }

            if (! (high - low > 0.2))
                fail (std::string (nameOf (shape)) + " asked for " + show (hz)
                      + " Hz stopped moving: it covers " + show (low) + " to "
                      + show (high));

            if (! (low < 0.0 && high > 0.0))
                fail (std::string (nameOf (shape)) + " asked for " + show (hz)
                      + " Hz stopped being bipolar: " + show (low) + " to "
                      + show (high));
        }
    }

    std::printf ("    still bipolar and still moving at and past Nyquist\n");

    // And the order the voice uses: the rate pushed in at one device rate,
    // then the device rate dropped under it.
    Synth::Lfo lfo;
    lfo.setSampleRate (192000.0);
    lfo.setShape (Shape::sawUp);
    lfo.setRateHz (100.0 * 256.0);       // the dial at its top, modulated eight octaves
    lfo.reset();
    lfo.noteOn();

    for (int i = 0; i < 1000; ++i)
        lfo.nextSample();

    lfo.setSampleRate (8000.0);

    double low = 2.0, high = -2.0;

    for (int i = 0; i < 20000; ++i)
    {
        const double v = lfo.nextSample();

        low = std::min (low, v);
        high = std::max (high, v);
    }

    std::printf ("    after the device rate drops under the modulated rate:"
                 " %s to %s\n", show (low).c_str(), show (high).c_str());

    if (! (low < -0.1 && high > 0.1))
        fail ("after the device rate dropped under the rate it had been given,"
              " the LFO covers " + show (low) + " to " + show (high)
              + ", which is no longer a modulator about a centre");
}

void nothingUnreasonableBreaksIt()
{
    std::printf ("out of range use\n");

    std::mt19937 rng (8812);
    std::uniform_real_distribution<double> wild (-1e6, 1e6);
    std::uniform_int_distribution<int> whichShape (0, 7);

    for (double sampleRate : { 0.0, -1.0, 8000.0, 192000.0 })
    {
        Synth::Lfo lfo;
        lfo.setSampleRate (sampleRate);

        for (int i = 0; i < 60000; ++i)
        {
            if (i % 250 == 0)
            {
                lfo.setRateHz (wild (rng));
                lfo.setPulseWidth (wild (rng));
                lfo.setPhaseOffset (wild (rng));
                lfo.setFadeSeconds (wild (rng));
                lfo.setShape ((Shape) whichShape (rng));

                if (i % 1000 == 0)
                    lfo.noteOn();
            }

            const double v = lfo.nextSample();

            if (! std::isfinite (v))
            {
                fail ("the output stopped being finite");
                return;
            }

            if (std::fabs (v) > 2.0)
            {
                fail ("the output reached " + show (v));
                return;
            }
        }
    }

    std::printf ("    survives nonsense at every sample rate\n");
}

} // namespace

int main()
{
    std::printf ("Synth::Lfo\n\n");

    theShapesAreBounded();
    theShapesAreTheirOwnSeries();
    theShapesStartWhereTheyShould();
    theEdgesAreAntialiased();
    theCorrectionIsTheShapeItClaims();
    theSmoothShapesCarryNoCorrection();
    everyShapeTravelsAndSitsWhereItShould();
    aSquareIsSquareWhateverTheWidthSays();
    theWidthDialReachesItsEnds();
    theSmoothRandomNeverJumps();
    theRateIsTheRate();
    theFadeArrives();
    theFadeTakesTheTimeItIsGiven();
    theFadeRestartsOnEveryNote();
    retriggerDoesWhatItSays();
    aResetLandsOnThePhaseOffset();
    theRandomSequencesDiffer();
    theRandomComesOffTheTopOfTheGenerator();
    theRateDialReachesItsBottom();
    aRatePastWhatTheDeviceCanCarryStillMoves();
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
