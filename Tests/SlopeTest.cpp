// Checks Synth/Slope.h.
//
// The thing to get right is that one object is honestly three. Fired once it
// is an envelope, left to cycle it is an LFO, and cycled fast it is an
// oscillator, and all three have to be true of the same arithmetic rather
// than being three code paths that happen to share a name.
//
// So the checks are mostly about the claims that span those uses. That the
// rate it goes round at is really the two times added together, which is the
// question anybody asks of it once it is cycling and is not either of the
// numbers they set. That the shape control bends the path without moving
// either end, so changing it while something is running changes the sound and
// not the level. And that retriggering it part way through picks up at the
// same height rather than stepping to zero first, which would be a click
// exactly when a patch is at its busiest.

#include "Synth/Slope.h"

#include <algorithm>
#include <cmath>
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
    std::snprintf (buffer, sizeof (buffer), "%.4f", v);
    return buffer;
}

constexpr double rate = 48000.0;

Synth::Slope make (double rise, double fall, bool cycling, double shape = 0.0)
{
    Synth::Slope s;
    s.setSampleRate (rate);
    s.setTimes (rise, fall);
    s.setShape (shape);
    s.setCycling (cycling);
    s.reset();

    if (! cycling)
        s.trigger();

    return s;
}

//==============================================================================
/** Fired once it rises to the top, comes back down, and stops. */
void firedOnceItIsAnEnvelope()
{
    std::printf ("fired once\n");

    auto slope = make (0.05, 0.20, false);

    double peak = 0.0;
    int peakAt = 0;
    int ran = 0;

    for (int i = 0; i < (int) (rate * 2.0); ++i)
    {
        const double v = slope.nextSample();

        if (v > peak)
        {
            peak = v;
            peakAt = i;
        }

        if (slope.isRunning())
            ran = i;

        if (! (v >= 0.0 && v <= 1.0))
        {
            fail ("the output left zero to one: " + show (v));
            break;
        }
    }

    const double peakSeconds = (double) peakAt / rate;
    const double totalSeconds = (double) ran / rate;

    std::printf ("    peaks at %s s, finishes at %s s\n",
                 show (peakSeconds).c_str(), show (totalSeconds).c_str());

    if (! (peak > 0.999))
        fail ("it only reached " + show (peak) + " rather than the top");

    if (! (std::fabs (peakSeconds - 0.05) < 0.002))
        fail ("it peaked at " + show (peakSeconds) + " s rather than after its rise");

    if (! (std::fabs (totalSeconds - 0.25) < 0.002))
        fail ("it finished at " + show (totalSeconds) + " s rather than after both");

    // And having finished, it stays finished and stays at nothing.
    for (int i = 0; i < 1000; ++i)
        if (slope.nextSample() != 0.0 || slope.isRunning())
        {
            fail ("it started again after finishing");
            break;
        }
}

/** Left to cycle, it goes round at the rate it says it does.

    MEASURED AGAINST AN EXACT LANDMARK AND AT TIMES THAT ARE NOT A WHOLE
    NUMBER OF SAMPLES, which is what this check lacked and is why a real
    fault lived under it.

    The old version counted, over six seconds, the samples where the output
    stopped falling and started rising, divided by six, and allowed two per
    cent of the claimed rate plus 0.2 Hz. Two things were wrong with that.
    The 0.2 Hz makes the tolerance 58 per cent of a slope going round at
    0.357 Hz, so almost any rate passed for a slow one. And every time it was
    given was a whole number of samples at 48 kHz: 0.5, 2.3, 0.01, 1.4, 0.002
    and 0.004 are 24000, 110400, 480, 67200, 96 and 192 samples. A segment
    that ends exactly on a sample leaves no remainder behind, and the
    remainder was the thing that was being got wrong.

    So the rate is measured here by the one unambiguous landmark in the
    waveform, the sample after which the output starts going down, counted
    between the first and the last of them and divided by how many gaps there
    were. That is exact to the sample, so the tolerance can be too: a couple
    of samples on the average of a dozen cycles, rather than a fifth of a
    hertz.
*/
void cyclingItIsAnLfo()
{
    std::printf ("cycling\n");

    struct Case { double rise, fall, sampleRate; };

    // The first four are the cases this check used to have, kept so that
    // nothing it did prove is lost. The rest are the ones it needed: times
    // that land between samples, at every rate the studio opens at, and with
    // the rise both much shorter and much longer than the fall, because the
    // error the conversion exists to prevent goes as rise minus fall over
    // rise plus fall and so cancels exactly when they are equal.
    const Case cases[] =
    {
        { 0.5,     2.3,    48000.0 },
        { 0.01,    0.01,   48000.0 },
        { 1.4,     1.4,    48000.0 },
        { 0.002,   0.004,  48000.0 },

        { 0.0003,  0.35,   44100.0 },
        { 0.0007,  0.5,    48000.0 },
        { 0.00025, 2.0,    44100.0 },
        { 0.35,    0.0003, 44100.0 },
        { 0.0013,  0.017,  88200.0 },
        { 0.00031, 0.11,   96000.0 },
        { 0.0017,  0.9,    192000.0 },
        { 0.123,   0.0011, 48000.0 },
        { 0.00025, 0.00025, 44100.0 },
        { 0.041,   0.0037, 44100.0 },
    };

    for (const auto& c : cases)
    {
        Synth::Slope slope;
        slope.setSampleRate (c.sampleRate);
        slope.setTimes (c.rise, c.fall);
        slope.setCycling (true);
        slope.reset();

        const double claimed = slope.cyclesPerSecond();

        // The peaks: a sample higher than the one before it and the one
        // after. With a rise and a fall there is exactly one per cycle.
        double a = slope.nextSample(), b = slope.nextSample();
        long long first = -1, last = -1;
        long long peaks = 0;
        const long long limit = (long long) (c.sampleRate * (c.rise + c.fall) * 14.0) + 4000;

        for (long long n = 2; n < limit; ++n)
        {
            const double v = slope.nextSample();

            if (b > a && v < b)
            {
                if (first < 0) first = n - 1;
                last = n - 1;
                ++peaks;
            }

            a = b; b = v;
        }

        if (peaks < 4)
        {
            fail ("only " + show ((double) peaks) + " cycles were seen");
            continue;
        }

        const double measured = (double) (last - first) / (double) (peaks - 1) / c.sampleRate;
        const double samplesOut = std::fabs (measured - 1.0 / claimed) * c.sampleRate;

        std::printf ("    rise %-8s fall %-8s at %-9s claims %-10s Hz, runs at %-10s Hz  (%s samples out)\n",
                     show (c.rise).c_str(), show (c.fall).c_str(), show (c.sampleRate).c_str(),
                     show (claimed).c_str(), show (1.0 / measured).c_str(),
                     show (samplesOut).c_str());

        // HALF A SAMPLE, on the average of a dozen cycles, and the tightness
        // is the point of measuring it this way.
        //
        // A segment can only end on a sample boundary, so any one cycle is up
        // to a sample long. The average over N of them is not, because the
        // conversion carries the remainder forward rather than discarding it:
        // the total elapsed is N periods plus whatever is in hand, so the
        // average is out by at most one sample over N. At the fourteen cycles
        // below that is 0.07, and the worst of these cases measures 0.0762.
        //
        // Two samples was the first tolerance written here and it was too
        // loose by exactly the interesting amount: discarding the remainder
        // instead of converting it rounds every segment up, which at the
        // quarter millisecond floor is 1.95 samples on a 22 sample cycle,
        // nearly nine per cent of the rate. That mutation survived a two
        // sample tolerance and is caught by this one.
        if (! (samplesOut < 0.5))
            fail ("rise " + show (c.rise) + " fall " + show (c.fall) + " at " + show (c.sampleRate)
                      + " claims " + show (claimed) + " Hz and runs at " + show (1.0 / measured)
                      + " Hz, which is " + show (samplesOut) + " samples out");

        // And the claim is the two times added together, which is the whole
        // point of saying it out loud.
        const double expected = 1.0 / (c.rise + c.fall);

        if (! (std::fabs (claimed - expected) < 1e-9))
            fail ("the claimed rate is not one over the two times together");
    }
}

/** The same property on the fired-once path: a fall is not shortened by the
    rise that came before it.

    This is the envelope half of the conversion, and it is worth its own
    check because it is the half somebody hears. A percussive patch has a
    rise at the floor and a fall of a second or two, which is exactly the
    ratio at which reading a fraction of the rise as a fraction of the fall
    costs the most: the fall loses up to one over the rise in samples of
    itself, a ninth of it at the quarter millisecond floor.

    `firedOnceItIsAnEnvelope` above cannot see it. Its times are 0.05 and
    0.20 at 48 kHz, which are 2400 and 9600 samples, so there is no remainder
    to misread.
*/
void theFallIsNotShortenedByTheRise()
{
    std::printf ("fired once, at times that land between samples\n");

    struct Case { double rise, fall, sampleRate; };

    const Case cases[] =
    {
        { 0.00025, 2.0,   44100.0 },
        { 0.0003,  0.35,  44100.0 },
        { 0.0007,  0.5,   48000.0 },
        { 0.00031, 0.11,  96000.0 },
        { 0.0013,  0.017, 88200.0 },
        { 0.0051,  1.3,   192000.0 },
    };

    for (const auto& c : cases)
    {
        Synth::Slope slope;
        slope.setSampleRate (c.sampleRate);
        slope.setTimes (c.rise, c.fall);
        slope.setCycling (false);
        slope.reset();
        slope.trigger();

        long long ran = 0;
        const long long limit = (long long) (c.sampleRate * (c.rise + c.fall) * 3.0) + 4000;

        for (long long n = 0; n < limit; ++n)
        {
            slope.nextSample();

            if (slope.isRunning())
                ran = n + 1;
        }

        const double finished = (double) ran / c.sampleRate;
        const double wanted   = c.rise + c.fall;
        const double samplesOut = std::fabs (finished - wanted) * c.sampleRate;

        std::printf ("    rise %-8s fall %-8s at %-9s finishes at %-10s s, wanted %-10s s  (%s samples out)\n",
                     show (c.rise).c_str(), show (c.fall).c_str(), show (c.sampleRate).c_str(),
                     show (finished).c_str(), show (wanted).c_str(), show (samplesOut).c_str());

        // Each segment rounds up to a whole sample, so two samples covers
        // both. The first case above was 7779 samples short before the fix,
        // which is 176 ms of a two second decay.
        if (! (samplesOut < 2.0))
            fail ("rise " + show (c.rise) + " fall " + show (c.fall) + " at " + show (c.sampleRate)
                      + " finished at " + show (finished) + " s rather than " + show (wanted)
                      + " s, which is " + show (samplesOut) + " samples out");
    }
}

/** The shape bends the path and does not change how long the path takes.

    Stated separately from the check that it leaves both ends alone, because
    the two are different claims and only one of them is about time. The
    shape is applied to the position within a segment and the position is
    advanced by an increment that knows nothing about the shape, so bending
    it cannot move the period. A bend that did would make the shape control a
    rate control as well, and on a cycling slope driving a vibrato that is a
    shape knob that detunes.
*/
void theShapeDoesNotMoveThePeriod()
{
    std::printf ("shape against period\n");

    const double sampleRate = 44100.0;
    const double rise = 0.0009, fall = 0.237;       // neither a whole sample

    double straight = 0.0;

    for (double shape : { -1.0, -0.6, -0.2, 0.0, 0.2, 0.6, 1.0 })
    {
        Synth::Slope slope;
        slope.setSampleRate (sampleRate);
        slope.setTimes (rise, fall);
        slope.setShape (shape);
        slope.setCycling (true);
        slope.reset();

        // Counted by the turns into the fall, which is where the output
        // stops rising, rather than by a level: a bent curve crosses any
        // given level at a different time by design, and the period is what
        // is being measured.
        double a = slope.nextSample(), b = slope.nextSample();
        long long first = -1, last = -1, peaks = 0;
        const long long limit = (long long) (sampleRate * (rise + fall) * 14.0);

        for (long long n = 2; n < limit; ++n)
        {
            const double v = slope.nextSample();

            if (b > a && v < b)
            {
                if (first < 0) first = n - 1;
                last = n - 1;
                ++peaks;
            }

            a = b; b = v;
        }

        if (peaks < 4) { fail ("at shape " + show (shape) + " too few cycles were seen"); continue; }

        const double measured = (double) (last - first) / (double) (peaks - 1) / sampleRate;

        if (shape == 0.0)
            straight = measured;

        std::printf ("    shape %-7s period %s s\n", show (shape).c_str(), show (measured).c_str());

        if (! (std::fabs (measured - (rise + fall)) * sampleRate < 2.0))
            fail ("at shape " + show (shape) + " the period is " + show (measured)
                      + " s rather than " + show (rise + fall));
    }

    if (straight <= 0.0)
        fail ("the straight shape was never measured");
}

/** Which way round the fall bends, which the header's comment got wrong.

    The comment used to attach the capacitor and the natural sounding decay
    to the exponential end. The same bend is applied to the fall's position
    and subtracted from one, so the character swaps: the end that falls
    steeply and then tails off, which is what a discharging capacitor does,
    is the logarithmic one. Pinned with numbers so that the corrected comment
    is enforced rather than merely asserted, and so that flipping the sign of
    the shape is a failure rather than a different opinion.
*/
void theFallBendsTheWayTheCommentSays()
{
    std::printf ("which way the fall bends\n");

    const double sampleRate = 48000.0;
    const double fall = 1.0;

    // Below anything the fall can read, so the first shape has something to
    // be above.
    double previous = -1.0;

    for (double shape : { -1.0, -0.5, 0.0, 0.5, 1.0 })
    {
        Synth::Slope slope;
        slope.setSampleRate (sampleRate);
        slope.setTimes (0.00025, fall);
        slope.setShape (shape);
        slope.setCycling (false);
        slope.reset();
        slope.trigger();

        while (slope.getOutput() < 1.0 && slope.isRunning())
            slope.nextSample();                         // up to the top

        for (int i = 0; i < (int) (sampleRate * fall * 0.1); ++i)
            slope.nextSample();                         // a tenth of the way down

        const double tenth = slope.getOutput();

        std::printf ("    shape %-7s a tenth of the way down the fall: %s\n",
                     show (shape).c_str(), show (tenth).c_str());

        // Monotonic in the shape: the more exponential it is, the longer it
        // holds near the top. This is the direction, and it is the thing an
        // inverted sign would break.
        if (! (tenth > previous - 1e-9))
            fail ("at shape " + show (shape) + " the fall held less than at the shape below it");

        previous = tenth;
    }

    // And the logarithmic end really is the steep-then-tailing one, which is
    // the claim the comment makes. A tenth of the way down it has already
    // lost a third of its level, where a straight line has lost a tenth.
    Synth::Slope log;
    log.setSampleRate (sampleRate);
    log.setTimes (0.00025, fall);
    log.setShape (-1.0);
    log.setCycling (false);
    log.reset();
    log.trigger();

    while (log.getOutput() < 1.0 && log.isRunning())
        log.nextSample();

    for (int i = 0; i < (int) (sampleRate * fall * 0.1); ++i)
        log.nextSample();

    if (! (log.getOutput() < 0.7))
        fail ("the logarithmic fall is not the steep one: a tenth of the way down it is at "
                  + show (log.getOutput()));
}

/** A reset puts it back to nothing, and a trigger after one starts from
    nothing.

    Found as a gap by the mutation sweep: taking `output = 0.0` out of
    `reset` survived the whole test. It is reachable and it is audible.
    `Synth::Voice::kill` resets both of its slopes and `noteOn` triggers them
    without resetting, and `trigger` picks the position up out of the output
    so that a retrigger part way through a fall does not click. So a voice
    killed while a slope was at 0.6 and then handed a new note would start
    that note's slope at 0.6: on a patch with a slope on the folder or the
    filter, the first note after a panic, or any stolen voice, comes in part
    way open.

    Checked through `getOutput` and through what a trigger does next, because
    those are the two things that read it.
*/
void aResetPutsItBackToNothing()
{
    std::printf ("reset\n");

    Synth::Slope slope;
    slope.setSampleRate (rate);
    slope.setTimes (0.02, 0.40);
    slope.setCycling (false);
    slope.reset();
    slope.trigger();

    for (int i = 0; i < (int) (rate * 0.10); ++i)
        slope.nextSample();

    const double partWay = slope.getOutput();

    if (! (partWay > 0.2 && partWay < 0.99))
    {
        fail ("the test did not get it part way through: " + show (partWay));
        return;
    }

    slope.reset();

    std::printf ("    part way through at %s, after a reset %s\n",
                 show (partWay).c_str(), show (slope.getOutput()).c_str());

    if (slope.getOutput() != 0.0)
        fail ("after a reset it still reads " + show (slope.getOutput()));

    // And the trigger that follows starts from nothing rather than from where
    // the last note left it.
    slope.trigger();

    const double first = slope.nextSample();

    std::printf ("    and the first sample after a trigger is %s\n", show (first).c_str());

    // One increment in, which at these times is small. The thing being
    // excluded is it picking up at `partWay`.
    if (! (first < 0.05))
        fail ("a trigger after a reset started at " + show (first) + " rather than from nothing");
}

/** The two ends of the range it says it takes.

    Found as a gap: shortening the ceiling from ten minutes to one survived
    the whole test, because nothing in it asked for a time over sixty
    seconds. Both ends are a declared range rather than an implementation
    detail, so both are pinned: the floor is what makes a cycle have a length
    at all, and the ceiling is the longest sweep the module offers.
*/
void theDeclaredRangeIsTheRange()
{
    std::printf ("the range of times\n");

    struct Case { double asked, expected; const char* what; };

    const Case cases[] =
    {
        { 600.0,  1200.0, "ten minutes each way is taken as asked" },
        { 1.0e9,  1200.0, "anything longer is held at ten minutes" },
        { 0.00025, 0.0005, "a quarter millisecond each way is taken as asked" },
        { 1.0e-9,  0.0005, "anything shorter is held at a quarter millisecond" },
        { -5.0,    0.0005, "a negative time is held there too" },
    };

    for (const auto& c : cases)
    {
        Synth::Slope slope;
        slope.setSampleRate (rate);
        slope.setTimes (c.asked, c.asked);

        const double period = 1.0 / slope.cyclesPerSecond();

        std::printf ("    %-52s period %s s\n", c.what, show (period).c_str());

        if (! (std::fabs (period - c.expected) < c.expected * 1e-9))
            fail (std::string (c.what) + ": the period is " + show (period)
                      + " s rather than " + show (c.expected));
    }
}

/** A slope nobody configured still moves.

    `Synth::Voice` calls `setSampleRate` on both of its slopes before any
    note, so this is not reachable from the instrument. It is checked
    because the failure it guards against is the one this project keeps
    meeting in other costumes: the increments were left at zero until a
    setter ran, so a default constructed slope reported `isRunning` true and
    produced silence for ever. A module that says it is working and is not is
    worse than one that refuses.
*/
void anUnconfiguredSlopeStillMoves()
{
    std::printf ("unconfigured\n");

    Synth::Slope slope;
    slope.trigger();

    double peak = 0.0;

    for (int i = 0; i < 400000; ++i)
        peak = std::max (peak, slope.nextSample());

    std::printf ("    peak over 400000 samples without a single setter: %s\n", show (peak).c_str());

    if (! (peak > 0.999))
        fail ("a slope nobody configured only reached " + show (peak));
}

/** The shape bends the path and leaves both ends where they were. */
void theShapeMovesThePathAndNotTheEnds()
{
    std::printf ("shape\n");

    for (double shape : { -1.0, -0.5, 0.0, 0.5, 1.0 })
    {
        auto slope = make (0.10, 0.10, false, shape);

        std::vector<double> rising;

        double peak = 0.0;

        for (int i = 0; i < (int) (rate * 0.2); ++i)
        {
            const double v = slope.nextSample();

            peak = std::max (peak, v);

            if (i < (int) (rate * 0.1) - 2)
                rising.push_back (v);
        }

        // Both ends fixed, whatever the shape.
        if (! (peak > 0.999))
            fail ("at shape " + show (shape) + " it only reached " + show (peak));

        // It starts from nothing, checked before a sample is taken rather
        // than after one. A logarithmic shape climbs steeply at the start, so
        // one sample in it is already at 0.06 with nothing wrong: the claim
        // is that the curve passes through zero, not that it is slow to leave
        // it.
        {
            auto fresh = make (0.10, 0.10, false, shape);

            if (fresh.getOutput() != 0.0)
                fail ("at shape " + show (shape) + " it did not start from nothing");
        }

        // Rising the whole way, whatever the bend.
        for (std::size_t i = 1; i < rising.size(); ++i)
            if (! (rising[i] >= rising[i - 1]))
            {
                fail ("at shape " + show (shape) + " the rise went backwards");
                break;
            }

        // And the middle is where the shape actually shows: a log shape is
        // already past halfway at the halfway point, an exponential is not,
        // and the centre of the control is exactly straight.
        const double halfway = rising[rising.size() / 2];

        std::printf ("    shape %-6s halfway through the rise it is at %s\n",
                     show (shape).c_str(), show (halfway).c_str());

        if (shape == 0.0 && ! (std::fabs (halfway - 0.5) < 0.01))
            fail ("the middle of the shape control is not straight: halfway it is at "
                  + show (halfway));

        if (shape < 0.0 && ! (halfway > 0.55))
            fail ("a logarithmic shape is not ahead at halfway: " + show (halfway));

        if (shape > 0.0 && ! (halfway < 0.45))
            fail ("an exponential shape is not behind at halfway: " + show (halfway));
    }
}

/** Retriggering part way through carries on from the same height. */
void retriggeringDoesNotStep()
{
    std::printf ("retrigger\n");

    for (double shape : { -0.7, 0.0, 0.7 })
    {
        auto slope = make (0.05, 0.50, false, shape);

        // Let it get up and come half way down. Half way rather than a
        // fifth, because an exponential fall has barely moved a fifth of the
        // way through and the test would be catching it at the top.
        for (int i = 0; i < (int) (rate * 0.30); ++i)
            slope.nextSample();

        const double before = slope.getOutput();

        if (! (before > 0.2 && before < 0.95))
        {
            fail ("the test did not catch it part way down: " + show (before));
            continue;
        }

        slope.trigger();

        const double after = slope.nextSample();

        std::printf ("    shape %-6s retriggered at %s, next sample %s\n",
                     show (shape).c_str(), show (before).c_str(), show (after).c_str());

        // The step across the retrigger has to be no worse than a normal
        // sample to sample move, which at these times is tiny.
        if (! (std::fabs (after - before) < 0.01))
            fail ("retriggering stepped from " + show (before) + " to " + show (after));

        // And it is going up again afterwards.
        if (! (slope.nextSample() > after))
            fail ("after retriggering it was not rising");
    }
}

/** Cycled fast enough it is an oscillator, which is the third thing it
    claims to be. With both times equal it is a triangle, and a triangle's
    harmonics are the odd ones falling off as one over their square. */
void cycledFastItIsAnOscillator()
{
    std::printf ("cycled at audio rate\n");

    const double wanted = 220.0;

    // Both halves equal, so a triangle at that rate.
    auto slope = make (0.5 / wanted, 0.5 / wanted, true);

    std::printf ("    asked for %s Hz, claims %s Hz\n",
                 show (wanted).c_str(), show (slope.cyclesPerSecond()).c_str());

    if (! (std::fabs (slope.cyclesPerSecond() - wanted) < 0.5))
        fail ("at audio rate it claims " + show (slope.cyclesPerSecond()) + " Hz");

    const int points = 4096;
    std::vector<double> rendered ((std::size_t) points);

    for (int i = 0; i < points; ++i)
        rendered[(std::size_t) i] = slope.nextSample() - 0.5;

    // The harmonics, by hand. A triangle has the odd ones at one over h
    // squared and nothing even.
    const auto harmonic = [&] (int h)
    {
        double real = 0.0, imaginary = 0.0;

        for (int i = 0; i < points; ++i)
        {
            const double angle = 2.0 * 3.14159265358979323846 * (double) h * wanted
                               * (double) i / rate;

            real += rendered[(std::size_t) i] * std::cos (angle);
            imaginary -= rendered[(std::size_t) i] * std::sin (angle);
        }

        return std::sqrt (real * real + imaginary * imaginary) / (double) points;
    };

    const double first = harmonic (1);
    const double second = harmonic (2);
    const double third = harmonic (3);

    std::printf ("    harmonics: second is %s of the first, third is %s\n",
                 show (second / first).c_str(), show (third / first).c_str());

    if (! (second / first < 0.05))
        fail ("it has an even harmonic at " + show (second / first) + " of the first, "
              "so it is not a triangle");

    // A ninth of the first, give or take the window.
    if (! (std::fabs (third / first - 1.0 / 9.0) < 0.03))
        fail ("the third harmonic is at " + show (third / first) + " rather than a ninth");
}

void nothingUnreasonableBreaksIt()
{
    std::printf ("out of range use\n");

    std::mt19937 rng (606);
    std::uniform_real_distribution<double> wild (-1e4, 1e4);

    // The last three are absurd and are in here on purpose. `setSampleRate`
    // takes any rate above zero, and below about 4 kHz a segment at the
    // quarter millisecond floor is shorter than a single sample: the position
    // then jumps past the end of a segment by many whole segments at a time,
    // which is the only case in which the `while` that walks the boundaries
    // has to go round more than once and the only case in which a position
    // past the end could reach `bend`. Without them both of those guards are
    // unreachable, and a mutation sweep said so: removing either survived the
    // whole test, and so did removing both together. A guard nothing can
    // reach is a guard somebody deletes.
    for (double sampleRate : { 0.0, -1.0, 8000.0, 192000.0, 1000.0, 100.0, 50.0 })
    {
        Synth::Slope slope;
        slope.setSampleRate (sampleRate);

        for (int i = 0; i < 40000; ++i)
        {
            if (i % 300 == 0)
            {
                slope.setTimes (wild (rng), wild (rng));
                slope.setShape (wild (rng));
                slope.setCycling (i % 600 == 0);

                if (i % 900 == 0)
                    slope.trigger();
            }

            const double v = slope.nextSample();

            if (! std::isfinite (v))
            {
                fail ("the output stopped being finite");
                return;
            }

            if (! (v >= 0.0 && v <= 1.0))
            {
                fail ("the output left zero to one: " + show (v));
                return;
            }
        }
    }

    // Times of zero cannot make a cycle of no length, which would be a rate
    // of infinity and a division by nothing.
    Synth::Slope instant;
    instant.setSampleRate (rate);
    instant.setTimes (0.0, 0.0);

    if (! std::isfinite (instant.cyclesPerSecond()))
        fail ("with both times at zero the rate is not a number");

    // A TIME THAT IS NOT A NUMBER, which the sweep above cannot produce: a
    // uniform distribution never draws one, however wide it is. `setTimes`
    // used to pass a NaN through both of its comparisons, because every
    // comparison against a NaN is false, and the slope then output NaN for
    // as long as it lived. Nothing recovered it: a later good `setTimes`
    // left `position` at NaN, and so did a `trigger`, which reads the
    // position back out of the output.
    for (double bad : { std::nan (""), -std::nan ("") })
    {
        Synth::Slope poisoned;
        poisoned.setSampleRate (rate);
        poisoned.setTimes (bad, 0.3);
        poisoned.setCycling (true);
        poisoned.reset();

        if (! std::isfinite (poisoned.cyclesPerSecond()))
            fail ("a time that is not a number made the rate not a number");

        for (int i = 0; i < 4000; ++i)
        {
            const double v = poisoned.nextSample();

            if (! (std::isfinite (v) && v >= 0.0 && v <= 1.0))
            {
                fail ("a time that is not a number made the output " + show (v));
                break;
            }
        }

        // And the other way round, so neither argument is the only one
        // guarded.
        Synth::Slope other;
        other.setSampleRate (rate);
        other.setTimes (0.01, bad);
        other.trigger();

        for (int i = 0; i < 4000; ++i)
            if (! std::isfinite (other.nextSample()))
            {
                fail ("a fall time that is not a number made the output stop being finite");
                break;
            }
    }
}

} // namespace

int main()
{
    std::printf ("Synth::Slope\n\n");

    firedOnceItIsAnEnvelope();
    theFallIsNotShortenedByTheRise();
    cyclingItIsAnLfo();
    theShapeMovesThePathAndNotTheEnds();
    theShapeDoesNotMoveThePeriod();
    theFallBendsTheWayTheCommentSays();
    retriggeringDoesNotStep();
    cycledFastItIsAnOscillator();
    aResetPutsItBackToNothing();
    theDeclaredRangeIsTheRange();
    anUnconfiguredSlopeStillMoves();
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
