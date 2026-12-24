#pragma once
#include <cmath>
#include <limits>
#include <vector>

//==============================================================================
/** A spectral tilt: a response that falls at a chosen number of decibels per
    octave, right across the band.

    One control, in decibels per octave, and that is the whole interface. At
    nothing it is flat. At minus three it turns white noise into pink. At
    minus six it turns white noise into brown. Anywhere in between is a real
    slope rather than a blend of two sounds, and it is correct at any sample
    rate because it is designed from an analogue prototype at the rate it is
    given rather than from coefficients somebody measured at 44.1 kHz.

    **Why this is not a shelf, a lowpass, or a crossfade between three
    noises.** Pink noise has an established definition: equal energy in every
    octave, which is a power spectrum falling as one over the frequency, which
    is minus three decibels per octave. Nothing made of one pole can do that.
    A single pole falls at minus six, a shelf flattens out, and crossfading
    white noise with a lowpassed copy of it produces a sum of two spectra
    whose slope is not minus three anywhere. All three would be plausible and
    none would be pink, which is exactly the failure CLAUDE.md's research
    section is about: a number that is present, plausible and wrong.

    **How a half order slope is built out of whole order sections.** A first
    order section with its pole below its zero falls at six decibels per
    octave between the two and is flat outside them. Spacing several of those
    so that each one's pole sits where the previous one's zero sat, and
    letting each cover half of the span between consecutive poles, leaves the
    response falling for half of every octave and flat for the other half.
    Averaged over any octave that is three decibels, and the ripple is what
    is left of the staircase.

    This is the classical way these filters are made, and the reason to build
    it rather than copy a coefficient set is that the coefficient sets in
    circulation are all for one sample rate. The best known, Paul Kellett's,
    is specified at 44.1 kHz, and the musicdsp page carrying it has a comment
    giving four different pole sets for four sample rate ranges precisely
    because using one set at another rate degrades it
    (https://www.musicdsp.org/en/latest/Filters/76-pink-noise-filter.html).
    This studio runs at 44.1, 48, 88.2, 96 and 192 kHz.

    **The slope is a continuous control, not three settings.** Each section's
    drop is its pole over its zero, raised to a power. At a power of one the
    cascade averages three decibels an octave; at two it averages six; at
    nothing every section is flat. So asking for minus 1.8 decibels an octave
    gives a response that really falls at 1.8, rather than a mixture of pink
    and white that falls at nothing in particular.

    **The gain is normalised in the middle of the band**, so turning the slope
    does not turn the level. Taken at the geometric centre of the designed
    span, because that is the one frequency a tilt leaves alone: normalising
    at DC would make every downward slope quieter and every upward slope
    louder, which would make a tone control into a volume control.

    **A falling slope is what this is specified for, and a rising one is
    looser.** Measured by `Tests/TiltProbe.cpp` and bounded by `TiltTest`,
    which fits a least squares line through the response in log frequency and
    reads both its gradient and the scatter about it. The worst of the five
    sample rates this studio opens at, which are 44.1, 48, 88.2, 96 and 192
    kHz, since a figure from one rate is not a property of the filter:

        asked      -1.5   -3.0   -4.5   -6.0   +1.5   +3.0   +4.5   +6.0
        measures  -1.479 -2.972 -4.472 -5.978 +1.471 +2.925 +4.358 +5.768
              to  -1.486 -2.983 -4.487 -5.994 +1.481 +2.948 +4.400 +5.831
        ripple     0.163  0.181  0.095  0.147  0.130  0.347  0.711  1.246

    Two things that table is here to say plainly, because the figures it
    replaced said neither. The first is that falling holds its gradient to
    about two hundredths of a decibel an octave and its ripple under two
    tenths of a decibel, and that this is true at every rate rather than at
    one. The second is that **rising degrades as it is pushed**, and keeps
    degrading past the end of this table: the control accepts twelve decibels
    an octave either way, and at the ends of that range it measures -11.95 to
    -12.00 with 1.45 dB of ripple falling, against +11.11 to +11.26 with 5.42
    dB rising. So "a rising slope is looser" is not one figure. It is a
    direction the design does not serve, quoted here across the range the
    control will accept rather than at the one setting that flatters it.

    The reason is structural rather than a matter of spacing: a section is
    flat below its pole and at `k` above it, so its transition runs between
    the pole and the pole over `k`, which falls on the far side of the pole
    when `k` rises. Shifting the pole up by half the section spacing puts
    about half of it back, from 0.640 dB to 0.347 at +3 an octave, and what
    is left does not improve with more sections. Measured at every rate, the
    worst rising ripple at +3 is 0.347 dB at a section every one and a half
    octaves, 0.386 at one every octave and 0.374 at one every three quarters:
    finer spacing is slightly worse, not better. On the falling slopes it is
    worse by more, 0.095 against 0.159 and 0.200 at -4.5 an octave, so the
    spacing this ships with is the best of the three in the direction that
    matters rather than merely adequate.

    Since the thing this was built for is a noise colour, which runs from
    white through pink to brown and never upward, that is where the design
    effort went and the header says so rather than quoting one figure for
    both. `Synth/Voice.h` clamps its colour to the falling half for that
    reason.

    No JUCE.
*/
namespace Fx
{

class Tilt
{
public:
    /** Designs the cascade for a sample rate.

        Allocates, so it belongs wherever the sample rate is set and not on
        the audio thread.
    */
    void prepare (double sampleRate)
    {
        rate = sampleRate > 0.0 ? sampleRate : 44100.0;

        // The span the slope is designed over. The bottom is below anything
        // anybody hears as pitch, and the top stops short of Nyquist because
        // a pole's prewarped tangent runs off to infinity there.
        const double lowest = 10.0;
        const double highest = rate * 0.45;

        // One section every one and a half octaves, which is what leaves the
        // ripple under a third of a decibel. `TiltTest` measures that rather
        // than taking it on trust.
        const double octaves = std::log2 (highest / lowest);
        const int wanted = (int) std::ceil (octaves / 1.5);

        sections.assign ((std::size_t) (wanted > 1 ? wanted : 2), Section {});

        const double step = std::pow (highest / lowest,
                                      1.0 / (double) sections.size());

        for (std::size_t i = 0; i < sections.size(); ++i)
        {
            auto& section = sections[i];

            const double pole = lowest * std::pow (step, (double) i);

            // The zero at the geometric middle of the way to the next pole,
            // so the section falls for half the span and is flat for the
            // other half. That is what averages six decibels an octave down
            // to three.
            const double zero = pole * std::sqrt (step);

            section.poleHz = pole;
            section.ratio = pole / zero;        // below one: a fall
        }

        stepRoot = std::sqrt (step);
        centre = std::sqrt (lowest * highest);

        // A quiet NaN compares unequal to everything including itself, so the
        // guard in `setSlope` is forgotten here and the poles are designed
        // again for the new rate. Seeded the same way, and for the same
        // reason, as the caches in `Synth/Voice.h`: a guard on a value that
        // has not moved is only safe if it is forgotten at the moments the
        // value it was computed from does.
        appliedShift = std::numeric_limits<double>::quiet_NaN();

        // Re-applies the slope the filter is already set to, which is what
        // makes a sample rate change keep the sound: `Synth/Voice.h` pushes a
        // slope only when the colour moves, so a filter that forgot its slope
        // here would run flat until somebody touched the knob.
        setSlope (slopeDbPerOctave);
        reset();
    }

    /** The slope, in decibels per octave. Negative falls with frequency,
        which is the direction a noise colour control goes. */
    void setSlope (double dbPerOctave) noexcept
    {
        slopeDbPerOctave = dbPerOctave < -12.0 ? -12.0
                                               : (dbPerOctave > 12.0 ? 12.0
                                                                     : dbPerOctave);

        // A power of one on each section's own fall averages three decibels
        // an octave, so the power wanted is the slope over three.
        power = -slopeDbPerOctave / 3.0;

        // A section is flat below its pole and at `k` above it, so its
        // transition runs between the pole and the pole over k. For a fall,
        // k is below one and that puts the second corner above the pole,
        // which is where the spacing above expects the transition to be. For
        // a rise, k is above one and the second corner lands below the pole
        // instead, so the whole transition sits an interval lower than the
        // spacing intended and the staircase stops lining up.
        //
        // Shifting the pole up by half the spacing when the slope rises puts
        // the transition back where it belongs. Measured, it takes the
        // ripple on a rising slope from 0.64 dB to about half of that.
        const double shift = power < 0.0 ? stepRoot : 1.0;

        // Where the poles sit depends on the pole, the sample rate and that
        // shift, and the shift depends only on the DIRECTION of the slope. So
        // a slope change that does not cross zero leaves every pole exactly
        // where it was, and recomputing it is a tangent and an arctangent per
        // section thrown away.
        //
        // That is worth a guard rather than being merely untidy, because the
        // noise colour is a modulation destination: `Synth/Voice.h` calls this
        // once a sample, for every voice whose patch points anything at it. A
        // modulated colour measured 300.8 ns a sample against 35.6 still, so
        // 23.1 per cent of a core over sixteen voices against 2.7, which is
        // the same order as the three items CLAUDE.md records taking out of
        // this voice for the same reason.
        //
        // It is a saving and not a change: the tangent of an argument that has
        // not moved returns the double it returned before, so the output is
        // bit identical with the guard and without it. `TiltTest` asserts that
        // rather than leaving it as an argument.
        if (shift != appliedShift)
        {
            appliedShift = shift;

            for (auto& section : sections)
            {
                section.g = std::tan (pi * section.poleHz * shift / rate);

                // The pole back out of its prewarped tangent. Held beside `g`
                // because `magnitudeAt` is called from here on every slope
                // change and would otherwise take that arctangent again for an
                // argument that has not moved.
                //
                // This line used to carry, and `magnitudeAt` used to repeat,
                // the claim that it gives "where the running filter really has
                // the pole rather than where it was asked for". That is a
                // distinction with nothing in it, and mutation 40 in
                // Research/tilt-mutations.py is how that was established:
                // replacing the whole round trip with `poleHz * shift` changes
                // nothing any test can see, because `g` is the tangent of
                // exactly that and the arctangent inverts it. Measured over
                // every pole this filter can place at all five sample rates,
                // shifted and not, 67 of 84 come back bit identical and the
                // other 17 differ by at most 1.4e-16 relative, which is the
                // last place of a double.
                //
                // So prewarping is exactly invertible, which is the point of
                // prewarping: the filter has each pole where it was asked for,
                // and that is a thing to say rather than a correction to
                // apply. The round trip stays because it is the honest way to
                // ask the question and now costs an arctangent only when the
                // slope changes direction, but nobody should read it as
                // fixing a discrepancy.
                section.poleWarped = std::atan (section.g) * rate / pi;
            }
        }

        for (auto& section : sections)
            section.k = std::pow (section.ratio, power);

        makeup = 1.0 / magnitudeAt (centre);
    }

    double getSlope() const noexcept { return slopeDbPerOctave; }

    void reset() noexcept
    {
        for (auto& section : sections)
            section.state = 0.0;
    }

    /** The magnitude of the designed response at a frequency, from the
        analogue prototype rather than by measuring the running filter.

        Exposed because the normalisation needs it and because a test that
        wants to know what the filter is supposed to do should be able to ask
        rather than assume.

        **It is the prototype, so say where it agrees with the filter it
        describes.** The poles are placed by their prewarped tangents, which is
        exactly invertible, so the running filter has each one precisely where
        it was asked for: see the note in `setSlope`, which measured that round
        trip rather than asserting it. What this does not do is prewarp the
        frequency it is asked about, and
        the running filter is the bilinear transform of the prototype, so the
        two part company as the frequency approaches Nyquist. Measured, on a
        falling slope they agree to 0.032 dB up to a tenth of the sample rate
        and then diverge, reaching 0.29 dB at a fifth of the rate at -3 an
        octave and 0.75 dB there at -6.

        Rising is worse, and for a reason worth knowing rather than a
        tolerance worth widening: a rising slope shifts every pole up by half
        the section spacing, so its top sections sit closer to Nyquist, which
        is precisely where the prewarping this does not do is what matters.
        Up to a tenth of the rate it is 0.147 dB at +3 an octave and 0.454 at
        +6, against 0.032 falling.

        That is harmless where it is used and a trap where it is not. The
        makeup gain is taken at the geometric centre of the designed span,
        which is 465 Hz at 48 kHz, a hundredth of the rate and so deep inside
        the agreeing region: measured, the running filter really is unity
        there to 0.004 dB on any falling slope, 0.010 at +3 an octave and
        0.040 at +6. That is the number the normalisation is worth, and it is
        two orders tighter than the 0.6 dB the level check allows, which is
        why it is worth asking for separately.

        A caller asking this about the top of the band is asking about the
        prototype and not about what it will hear. `TiltTest` pins the
        agreement where it is relied on rather than leaving the figure in this
        comment with nothing producing it.
    */
    double magnitudeAt (double hz) const noexcept
    {
        double total = 1.0;

        for (const auto& section : sections)
        {
            // Where the running filter really has the pole, rather than where
            // it was asked for: `setSlope` took the prewarped tangent back out
            // and held it.
            const double atPole = hz / section.poleWarped;

            // One first order shelf: unity below the pole, `k` above it.
            const double numerator = std::sqrt (1.0 + section.k * section.k
                                                        * atPole * atPole);
            const double denominator = std::sqrt (1.0 + atPole * atPole);

            total *= numerator / denominator;
        }

        return total;
    }

    double process (double input) noexcept
    {
        double value = input;

        for (auto& section : sections)
        {
            // One pole, trapezoidally integrated, which is the same form the
            // state variable filter uses and is what keeps the pole where it
            // was designed rather than where a difference equation happens to
            // put it.
            const double v = (value - section.state) * section.g / (1.0 + section.g);
            const double low = v + section.state;

            section.state = low + v;

            // The shelf: all of the low side, and the rest scaled by the
            // section's own fall.
            value = section.k * (value - low) + low;
        }

        return value * makeup;
    }

private:
    static constexpr double pi = 3.14159265358979323846;

    struct Section
    {
        double poleHz = 1000.0; /**< where the pole was designed */
        double g = 0.0;         /**< that pole, prewarped, after any shift */
        double poleWarped = 0.0;/**< `g` taken back out: where the filter has it */
        double ratio = 1.0;     /**< the pole over the zero, below one */
        double k = 1.0;         /**< the ratio raised to the power wanted */
        double state = 0.0;
    };

    std::vector<Section> sections;

    double rate = 44100.0;
    double slopeDbPerOctave = 0.0;
    double power = 0.0;
    double stepRoot = 1.0;
    double appliedShift = 0.0;  /**< the shift the poles above were designed for */
    double centre = 1000.0;
    double makeup = 1.0;
};

} // namespace Fx
