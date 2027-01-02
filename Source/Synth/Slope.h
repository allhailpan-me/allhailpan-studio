#pragma once
#include <cmath>

//==============================================================================
/** A rise and a fall, which will either happen once or go round forever.

    The 0-Coast calls this Slope and a Buchla calls it a function generator,
    and the useful thing about both is that they refuse to be one kind of
    module. Fired once it is an envelope. Left to cycle it is an LFO. Cycled
    fast enough it is an oscillator, and since its rise and fall are set
    separately it is an oscillator whose waveform you can sweep from a ramp
    through a triangle to the other ramp while it runs.

    That is why it is here rather than being another entry in the modulation
    matrix's list of LFO shapes. An envelope and an LFO being the same object
    is not a convenience, it is the thing: the slow sweep in a west coast
    patch is an envelope that never stops, and the vibrato is the same module
    turned up, and the growl is the same module turned up again until it is
    in the audible range.

    The recording this was built towards has one of these cycling at about
    0.35 hertz, taking a wavefolder from nearly closed to wide open and back
    every 2.8 seconds. There was no way to make that: `Envelope.h` is an
    ADSR, which holds while a note is held and so cannot cycle, and an LFO
    with a fixed shape cannot have a rise of one length and a fall of
    another.

    **The shape control is a curve, not a selection.** Hardware function
    generators bend between logarithmic, linear and exponential continuously,
    because the interesting settings are the ones in between. At the middle
    this is exactly linear, which matters: a shape control whose centre is
    nearly straight but not straight is the kind of thing nobody notices and
    everybody has to work around.

    No JUCE.
*/
namespace Synth
{

class Slope
{
public:
    void setSampleRate (double newRate) noexcept
    {
        sampleRate = newRate > 0.0 ? newRate : 44100.0;
        updateIncrements();
    }

    /** Seconds to rise, and seconds to fall.

        The floor is a quarter of a millisecond rather than zero: at zero the
        segment would take no time at all, the cycle would have no period, and
        cycling it would be a division by nothing. A quarter of a millisecond
        is already faster than any envelope needs and is four thousand cycles
        a second if both are set to it, which is the top of where this is an
        oscillator rather than a modulator.
    */
    void setTimes (double riseSeconds, double fallSeconds) noexcept
    {
        rise = clampTime (riseSeconds);
        fall = clampTime (fallSeconds);
        updateIncrements();
    }

    /** Bends both segments, from minus one for logarithmic through zero for
        straight to plus one for exponential.

        BOTH NAMES DESCRIBE THE RISE, AND ON THE FALL THE CHARACTER SWAPS.
        The same bend is applied to the fall's own position and the result is
        taken away from one, so a curve that starts slowly going up starts
        slowly going down as well, which is to say it holds near the top and
        then drops.

        Logarithmic rises fast and then eases in, which is what a struck
        thing's envelope does on the way up. Exponential starts slowly and
        then runs away.

        So the end that gives the natural sounding decay, the one a capacitor
        discharging through a resistor has, which falls steeply and then tails
        off, is the LOGARITHMIC end and not the exponential one. Measured a
        tenth of the way through the fall: shape -1 is at 0.5358, a straight
        line is at 0.9000, and shape +1 is still at 0.9990.

        This paragraph used to say the opposite, attaching the capacitor and
        the natural decay to the exponential end. The first sentence of it was
        right about the rise and the second was wrong about the fall, which is
        how a comment claiming the opposite of the code survives a reading:
        half of it checks out.
    */
    void setShape (double amount) noexcept
    {
        // THE SAME QUESTION `clampTime` ASKS, AND FOR THE SAME REASON. Written
        // the obvious way round, every comparison against a value that is not
        // a number is false, so one fell through both of these and was stored:
        // `bend` then raises three to a power that is not a number and the
        // output is not a number for as long as the slope lives. It is worse
        // here than it is for the times, because `reset` clears the position
        // and the output and does not touch the shape, so nothing recovers it
        // except another `setShape`.
        //
        // Not reachable from the instrument, since `PanOneParams.h` declares
        // the shape as a bounded control and nothing modulates it, which is
        // also true of the times. Guarded anyway, so that the discipline this
        // header states in one setter is true of all three of them.
        //
        // IT FALLS BACK TO STRAIGHT AND NOT TO EITHER END, which is the one
        // place this differs from `clampTime`. A time has to be some length
        // and the floor is the least surprising one; a shape has a plainest
        // setting, and it is the middle. That is the discipline
        // `PanOneParams.h` states for a choice nobody recognises: the entry
        // that is safe to land on is the plainest one, not the first in the
        // list. Landing on minus one would make a lost shape the most bent
        // curve the control offers.
        if (std::isnan (amount))
        {
            shape = 0.0;
            return;
        }

        shape = amount < -1.0 ? -1.0 : (amount > 1.0 ? 1.0 : amount);
    }

    /** Whether it goes round again at the end of the fall. */
    void setCycling (bool shouldCycle) noexcept { cycling = shouldCycle; }
    bool isCycling() const noexcept { return cycling; }

    /** Starts a rise from wherever it currently is.

        From wherever rather than from zero, so that retriggering during a
        fall carries on from there rather than stepping down to nothing first,
        which is a click.
    */
    void trigger() noexcept
    {
        // Where the current output sits on the way up, so the rise picks up
        // at the same height rather than at the same time.
        position = positionForOutput (output);
        falling = false;
        running = true;
    }

    void reset() noexcept
    {
        position = 0.0;
        output = 0.0;
        falling = false;
        running = cycling;
    }

    /** True while there is something happening. A cycling slope is always
        running; a triggered one stops at the bottom. */
    bool isRunning() const noexcept { return running; }

    /** The last value produced, from zero to one. */
    double getOutput() const noexcept { return output; }

    /** How many times a second a cycling slope goes round. Worth having
        because it is the question anybody asks of it once it is cycling, and
        because the answer is not either of the two numbers that were set. */
    double cyclesPerSecond() const noexcept { return 1.0 / (rise + fall); }

    //==========================================================================
    double nextSample() noexcept
    {
        if (! running)
        {
            output = 0.0;
            return output;
        }

        // `position` runs from zero to one across whichever segment is
        // current, so both segments are the same arithmetic with different
        // increments and only the direction differs.
        position += falling ? fallIncrement : riseIncrement;

        while (position >= 1.0)
        {
            // THE LEFTOVER IS CONVERTED, NOT CARRIED ACROSS AS IT STANDS.
            //
            // `position` is a fraction of whichever segment is current, so one
            // unit of it is the rise while rising and the fall while falling,
            // and those are different lengths of time. A segment almost never
            // ends exactly on a sample: it ends somewhere inside one, and the
            // remainder is the part of the NEXT segment that has already
            // happened. Subtracting one and going on reads a fraction of the
            // rise as a fraction of the fall.
            //
            // The arithmetic says how much that costs. The rise ends up to
            // one increment past its end, so the leftover is up to
            // 1 / (rise * sampleRate), and read against the fall it skips that
            // fraction of the fall. The period comes out as
            // (rise + fall) + leftover * (rise - fall), so it is exact when
            // the two times are equal, and short by nearly the whole leftover
            // when the rise is the shorter of the two: at the quarter
            // millisecond floor and 44.1 kHz the rise is 11.025 samples, so
            // the most that can be lost is one part in 11.025, nine per cent
            // of the fall.
            //
            // Measured before the conversion was put in: a slope rising in
            // 0.3 ms and falling in 0.35 s at 44.1 kHz came out with a period
            // 5.81 per cent short, which is 6.17 per cent fast in the rate the
            // test prints, while `cyclesPerSecond` reported the rate it was
            // set to. The two figures are the same fault counted from either
            // end and an audit caught them being used interchangeably here. That is the shape of fault this project keeps meeting, a
            // number that is present, plausible and wrong, and it was
            // invisible to the test because every time in it was a whole
            // number of samples at 48 kHz, which leaves no remainder to
            // misread.
            const double leftover  = position - 1.0;
            const double finishing = falling ? fallIncrement : riseIncrement;

            if (! falling)
            {
                falling = true;
            }
            else
            {
                falling = false;

                if (! cycling)
                {
                    running = false;
                    position = 0.0;
                    output = 0.0;
                    return output;
                }
            }

            const double starting = falling ? fallIncrement : riseIncrement;

            // One unit of the finishing segment is `1 / finishing` samples and
            // one of the starting segment is `1 / starting`, so the leftover
            // becomes `leftover * starting / finishing` of the segment it is
            // about to be read against. The guard is for a segment with no
            // increment at all, which cannot be advanced past and so has no
            // leftover to convert: without it that case is 0 * infinity.
            position = finishing > 0.0 ? leftover * (starting / finishing) : 0.0;
        }

        const double travelled = bend (position);

        output = falling ? 1.0 - travelled : travelled;

        return output;
    }

private:
    /** Bends a straight zero to one into a curve, with the middle of the
        control leaving it exactly straight.

        Written as a power so that the two ends are fixed: whatever the shape,
        the segment still starts at zero and ends at one, so changing the
        shape while it runs changes the path and not the destination. A bend
        that moved the endpoints would make the shape control a level control
        as well.
    */
    double bend (double x) const noexcept
    {
        if (x <= 0.0) return 0.0;
        if (x >= 1.0) return 1.0;

        if (shape == 0.0)
            return x;

        // Three at the ends is enough to be clearly a curve and gentle enough
        // that the fast end of it does not become a step.
        const double power = std::pow (3.0, shape);

        return std::pow (x, power);
    }

    /** The inverse of `bend`, for picking up a retrigger at the current
        height rather than at the current time. */
    double positionForOutput (double value) const noexcept
    {
        if (value <= 0.0) return 0.0;
        if (value >= 1.0) return 1.0;

        if (shape == 0.0)
            return value;

        return std::pow (value, 1.0 / std::pow (3.0, shape));
    }

    /** The floor is also what a time that is not a number becomes.

        `setSampleRate` already refuses a rate that is not a number, by asking
        whether it is above zero rather than whether it is below it, and this
        asked the question the other way round: every comparison against a NaN
        is false, so a NaN fell through both tests and was returned as the
        time. The increment is then NaN, `position` is NaN at the next sample,
        every comparison in `nextSample` that would move it on is false, and
        the slope outputs NaN for as long as it lives. A later good
        `setTimes` does not recover it, because `trigger` reads the position
        back out of the output, which is also NaN: only `reset` clears it.

        So one NaN reaching this, from a patch or from a modulation sum,
        silences whatever the slope was driving and leaves nothing to say why.
        Ordered so that the NaN is caught by the first test rather than
        escaping both.
    */
    static double clampTime (double seconds) noexcept
    {
        if (! (seconds > 0.00025)) return 0.00025;
        if (seconds > 600.0)       return 600.0;

        return seconds;
    }

    void updateIncrements() noexcept
    {
        riseIncrement = 1.0 / (rise * sampleRate);
        fallIncrement = 1.0 / (fall * sampleRate);
    }

    double sampleRate = 44100.0;
    double rise = 0.01;
    double fall = 0.30;
    double shape = 0.0;

    // Computed from the times and the rate above rather than left at zero, so
    // that a slope nobody has configured behaves like one set to those times
    // instead of standing still. At zero, `position` never advances, the
    // output is nothing for ever, and `isRunning` says true throughout: a
    // module that reports itself working and produces silence. `Synth::Voice`
    // calls `setSampleRate` on both of its slopes before any note, so this is
    // not reachable from the instrument today; it is the same unconfigured
    // section fault this project has already found elsewhere.
    //
    // WRITTEN AS THE SAME EXPRESSION `updateIncrements` USES, not as the
    // numbers it comes to. These are initialised in declaration order, after
    // the three members above, so the arithmetic is the one arithmetic and
    // there is no second copy of the defaults to fall out of step with the
    // first. An audit found the literal form: three separate mutations of it,
    // a wrong time and a wrong rate and the two swapped, all survived the
    // whole test, because nothing can check a figure that is only stated once
    // against the figure it is supposed to agree with.
    double riseIncrement = 1.0 / (rise * sampleRate);
    double fallIncrement = 1.0 / (fall * sampleRate);

    double position = 0.0;
    double output = 0.0;

    bool falling = false;
    bool cycling = false;
    bool running = false;
};

} // namespace Synth
