#pragma once

#include <algorithm>
#include <cmath>
#include <string>

#include "GainRamp.h"

/*
    The input stage of a mixer strip: a polarity invert per channel, and an
    input trim.

    WHAT THE CONTROLS ARE FOR. A polarity invert multiplies a channel by minus
    one. It is the control that fixes a wiring error or a microphone facing the
    other way, and the fault it fixes is the usual reason a blend of two
    recordings of one source sounds thin: a microphone and a direct box on the
    same guitar, or two microphones on one cabinet, where the two paths
    disagree about which way is up and cancel each other in the middle of the
    spectrum. A trim is a gain in front of everything else on the strip, which
    is what lets two such paths be matched in level without moving either
    fader, and what lets a plugin be fed a sensible level rather than whatever
    the recording happened to come in at.

    POLARITY IS NOT PHASE, and the distinction is load bearing here rather than
    pedantry. AES26-2001 (s2017) is the standard for the quantity and calls it
    polarity throughout. The AES Pro Audio Reference's usage note is the
    sentence worth keeping: "Being 180 degrees out-of-phase and having inverse
    polarity are DIFFERENT things. We wrongly say something is out-of-phase
    when we mean it is inverted. One takes time; the other does not."

    That is why the latency finding below holds. An inversion is a multiply by
    minus one: broadband, instantaneous, no state. A phase shift is frequency
    dependent and takes time, so a phase rotator or an all pass alignment, the
    thing some plugins offer next to a polarity button, would have group delay
    and would have to be declared to the compensation graph. This control does
    not, and the two must not be confused by being put side by side.

    There is no standardised graphic symbol for it. Ardour and SSL's ORIGIN
    print a slashed zero, SSL's own channel strip documentation prints a phi,
    and the careful sources mix the words themselves: Ardour's class is
    PolarityProcessor, its control is PhaseControl and the attribute it saves is
    "phase-invert", while SSL names the control POLARITY and then describes it
    as inverting the phase. The studio says polarity, and prints the slashed
    zero the control room section already prints.

    WHERE THE STAGE SITS. First in the strip: before the effect slots, before
    the fader, before the sends, and before the meter. Every reference that
    publishes an order agrees, which is rare enough to be worth recording.
    Ardour's Route::setup_invisible_processors pushes trim to the front of the
    processor list (route.cc:5841) and inserts polarity immediately ahead of it
    (route.cc:5926-5932). Harrison's Mixbus manual says it in words: the input
    trim "is applied immediately after track playback, and BEFORE any plugins in
    the redirect box". Cubase's Pre rack holds Gain and Phase and its manual says
    the Pre-Gain slider changes the level "before it reaches the EQ and the
    effects section". Studio One's Input Gain adjusts the signal "before it is
    sent anywhere else". SSL's channel strip documents the flow as input, trim,
    polarity, then the rest of the strip.

    Ardour orders them polarity then trim and SSL orders them trim then
    polarity. It makes no difference to a single sample, because a sign and a
    scalar commute, so that disagreement is recorded rather than resolved and
    this header folds them into one number.

    PER CHANNEL, NOT PER STRIP. Ardour holds a bitset with inverted (chn)
    (phase_control.h:50-58) and applies it per channel in
    PolarityProcessor::run (polarity_processor.cc:70-73); Studio One gives a
    stereo channel two polarity buttons that "work independently". Reaper is the
    dissenter, with one boolean per track (B_PHASE). Per channel is taken because
    it is the only arrangement that can fix the case the control exists for: one
    microphone of a pair, or one side of a stereo recording that was wired up
    wrong. A per strip switch flips both halves together, which changes nothing
    about how they sit against each other.

    LATENCY IS UNCHANGED, and this is a finding rather than an assumption,
    because it is what makes the stage safe to add without touching the
    compensation graph. Neither Ardour's Amp nor its PolarityProcessor overrides
    Processor::signal_latency, which returns zero (processor.h:85), so neither
    contributes anything to its delay lines, and PolarityProcessor::configure_io
    refuses to change the channel count, which is the other thing that would
    force a recompute. Here the reason is the same and it is structural: what
    follows is a per sample multiply, and the smoothing is a filter on the gain
    rather than on the audio, so nothing in it delays a sample.

    What the test can assert, and does, is the half that is about this code: an
    impulse comes out of the stage at the sample it went in at, and one input
    sample moves exactly one output sample even while the gain is in motion.
    What it cannot assert is the other half, because there is nothing to assert
    against: LatencyGraph::Insert has no term a sign or a scalar could
    contribute to, so the claim that the compensation graph does not move is
    kept true by this stage declaring nothing to it rather than by a check.
    Said this way round deliberately. An earlier draft of this paragraph
    claimed "the test asserts it against LatencyGraph", which is the shape
    CLAUDE.md keeps warning about: a comment claiming a check that does not
    exist, in a file whose whole subject is a number that is present, plausible
    and wrong.
*/
namespace StripInput
{
    /** A strip is stereo throughout the mixer, so the polarity has two bits.
        Named rather than written as 2 at each use, because the stored form
        below is a character per channel and a reader has to be able to tell
        which loop bound is which. */
    inline constexpr int numChannels = 2;

    /** Plus and minus 20 dB, which is the figure with two independent primary
        sources behind it. Ardour publishes the range as a coefficient pair with
        the decibels in the comment, lower = .1 and upper = 10
        (parameter_descriptor.cc:76-81), and SSL's input trim is "+/-20 dB" in
        SSL's own words. Studio One's is plus and minus 24 in 0.1 dB steps, and
        Pro Tools' Trim is an attenuator from minus infinity to +6 or +12, which
        is a different control with a different job.

        The control is linear in decibels across its travel, which is what
        Ardour's interface mapping does, and it has a detent at unity: Ardour's
        knob carries an ArdourKnob::Detent (mixer_strip.cc:131) and Neve's 88RS
        line gain is "-15 to +15 with a centre detent". The detent belongs to the
        control rather than to the arithmetic, so it is in the mixer strip, but
        what makes it worth having is here: unity is exactly 1.0, so a trim
        parked in its detent is not a gain at all. */
    inline constexpr double trimRangeDb = 20.0;

    /** How long a gain in this stage takes to travel one unit, which makes a
        polarity flip at the detent, a travel of two, take twice this. Away
        from the detent it takes longer or less, in proportion to the trim, for
        the reason set out at the end of this comment.

        This figure is the project's own choice and that is admitted here rather
        than implied otherwise, which is the same admission GainRamp.h makes
        about levelSeconds and for the same reason: no reference publishes a
        ramp time for either of these controls, and no audibility threshold for
        the artifact exists in the literature.

        What the references do say is that the artifact is real and that exactly
        one of them does anything about it. A polarity flip on a running signal
        is a step of twice the sample value, which is a click, and a trim read
        once a block steps by however far it travelled in that block, which is
        the zipper GainRamp.h derives. Ardour smooths both: its
        PolarityProcessor never multiplies by plus or minus one but holds a per
        channel current gain and ramps toward the sign through Amp::apply_gain,
        a one pole on the linear gain at a = 156.825f / sample_rate
        (amp.cc:260-286), which is 24.959 Hz, a 6.37 ms time constant at every
        sample rate, crossing zero about 4.4 ms in and landing within 1e-5 of
        the target after about 78 ms. Its trim is an ordinary Amp and gets the
        same treatment. JUCE 9.0.3 has no polarity facility anywhere, and
        dsp::Gain's default ramp duration is zero, so out of the box it steps;
        its Multiplicative smoothing cannot change sign at all and asserts on a
        target of zero, which is worth knowing before reaching for it. No manual
        from any of the studios read mentions the click in either direction.

        Set to GainRamp::levelSeconds, deliberately, so that a trim and a fader
        of the same travel move at the same speed and the mixer has one feel
        rather than two. It is a constant of its own rather than a use of that
        one because it governs a travel of two units rather than one, so a later
        night that wants the dip shorter can change this without changing every
        fader in the studio.

        At this figure a flip at the detent is 10 ms, of which about 1 ms is
        spent within a tenth of zero. That is a short dip rather than a click.

        THE 10 MS IS A TRAVEL AND NOT A TIME, so it scales with the trim, and
        an earlier version of this comment published it as the whole answer.
        Two decisions multiply. The polarity is folded into the trim's gain as
        its sign below, so a flip travels twice the trim's gain rather than
        twice unity; and the ramp is a slew limiter rather than a one pole, so
        what it takes is that distance over a fixed step rather than a time
        constant. Across the trim's own range the product is a factor of ten in
        each direction, measured at every rate the studio opens at: 1 ms at
        -20 dB, 10 ms at the detent, 100 ms at +20 dB.

        So flipping a quiet direct injection that has been trimmed up to +20 dB
        while the transport rolls ducks that strip out and back over a tenth of
        a second rather than a hundredth. That is the whole of what is wrong
        with it: it is still smooth, it still cannot click, and the blend still
        comes good at the end of it.

        What does not scale is the half of the claim that decides between a dip
        and a click, which is why the duration is written down here rather than
        corrected in the code. The worst move from one sample to the next is the
        step times the sample, so it is the same at every trim: a flip at +20 dB
        is ten times as long and moves no faster. And the time the gain spends
        within a tenth of full scale is two tenths of a unit of travel wherever
        it starts, so it is about 1 ms at every trim in range. Both are asserted
        across the range in StripInputTest, which also pins the ratios, so a
        later night that decides the dip at the top is too long has to change
        that number rather than quietly making the old claim true again.

        ARDOUR IS NOT A CORROBORATION OF THE 10 MS and the earlier comment
        should not have read it as one. Its PolarityProcessor ramps a gain
        between plus and minus one only, never scaled by its trim, which is a
        separate Amp (polarity_processor.cc:70-73), and Amp::apply_gain is a one
        pole, whose time to arrive does not depend on how far it has to go
        (amp.cc:277-283). A flip there is the same duration at every trim for
        two independent reasons. This one is not, for the one reason that it
        takes the fold from Ardour's sends and the timing from Ardour's routes,
        and Ardour never has both at once. The 1.28 ms its one pole spends near
        zero is comparable to the 1 ms figure above, which is the trim
        independent one, and to nothing else here. */
    inline constexpr double rampSeconds = GainRamp::levelSeconds;

    /** The trim in decibels, held to its range.

        Clamped rather than trusted because this is also the loading path: a
        file carrying a trim of 400 dB, whether through corruption or through a
        later version with a wider range, must come back as a strip somebody can
        still hear rather than as a gain of ten to the twentieth. */
    inline double clampTrimDb (double db) noexcept
    {
        if (! (db == db))       // NaN, which compares false against everything
            return 0.0;

        return std::clamp (db, -trimRangeDb, trimRangeDb);
    }

    /** The gain a trim setting means.

        Exactly 1.0 at 0 dB, and the exactness is a property the test asserts
        rather than a detail. It is what lets the engine skip the whole stage on
        a strip nobody has touched, which is the common case by a long way, and
        it is what makes a trim parked in its detent bit identical to no trim at
        all rather than a multiply by 0.99999999 that a bounce could differ by.
        std::pow is exact at an exponent of zero, but the early return says so
        where a reader can see it instead of leaving it to be trusted. */
    inline double trimGain (double db) noexcept
    {
        const auto clamped = clampTrimDb (db);

        if (clamped == 0.0)
            return 1.0;

        return std::pow (10.0, clamped / 20.0);
    }

    /** Which channels of a strip are inverted.

        A bit per channel rather than a boolean per strip, for the reason in the
        file comment, and held as a mask rather than as two members so that it
        is one atomic the audio thread can read.

        Stored as a character per channel, channel 0 first, so the left channel
        inverted is "10". Deliberately not an index into a list of the four
        combinations: an index is the failure CLAUDE.md keeps meeting, where
        inserting one entry in the middle leaves every saved project meaning
        something else, and here it would silently move an inversion from one
        microphone to the other.

        A character per channel is Ardour's idea, and the order is not.
        PhaseControl::get_state prints its bitset through boost
        (phase_control.cc:73-81), and boost's contract for both to_string and
        the dynamic_bitset string constructor is that character i is bit
        size() - 1 - i, most significant first, while its channel 0 is bit 0. So
        Ardour writes "01" for the case this writes "10": the same two
        characters with opposite meanings. An earlier draft of this comment
        claimed the format was Ardour's, which an audit caught, and the claim
        was the whole of the fault: nothing here is misread, because the save,
        the load and the test all agree, but anybody who believed the comment
        and then wrote an import would have put the inversion on the wrong
        microphone.

        Channel 0 first is kept, because it is the order that survives the strip
        getting wider: a third channel appends a character and leaves the first
        two meaning what they meant, where in Ardour's order it renumbers every
        existing one. */
    struct Polarity
    {
        unsigned bits = 0;

        bool inverted (int channel) const noexcept
        {
            if (channel < 0 || channel >= numChannels)
                return false;

            return (bits & (1u << channel)) != 0u;
        }

        void setInverted (int channel, bool shouldInvert) noexcept
        {
            if (channel < 0 || channel >= numChannels)
                return;

            const auto bit = 1u << channel;
            bits = shouldInvert ? (bits | bit) : (bits & ~bit);
        }

        /** Nothing inverted, which is the test the engine skips on. */
        bool none() const noexcept { return (bits & ((1u << numChannels) - 1u)) == 0u; }

        /** The sign a channel's samples are multiplied by. Exactly plus or
            minus one: a sign that arrived through a decibel conversion would be
            off by an ulp and a polarity invert would not cancel. */
        double sign (int channel) const noexcept { return inverted (channel) ? -1.0 : 1.0; }

        std::string toStored() const
        {
            std::string s;
            for (int c = 0; c < numChannels; ++c)
                s += inverted (c) ? '1' : '0';

            return s;
        }

        /** Anything unreadable comes back as no inversion at all.

            Losing an inversion is a strip that sounds the way it did before
            somebody fixed it, which is recoverable by ear and by one click.
            Guessing one is a strip inverted that was not, which is the worse
            failure for the reason the modulation matrix already records: a
            patch that is wrong looks no different from one that is right.
            Characters other than '0' and '1' are therefore read as '0', and a
            string shorter than the strip leaves its remaining channels alone
            rather than reading off the end. */
        static Polarity fromStored (const std::string& text) noexcept
        {
            Polarity p;
            const int n = std::min ((int) text.size(), numChannels);

            for (int c = 0; c < n; ++c)
                p.setInverted (c, text[(size_t) c] == '1');

            return p;
        }
    };

    /** Both controls of one strip's input stage, and the gain they come to.

        The polarity is folded into the trim's gain as its sign rather than
        applied separately, so there is one moving number per channel instead of
        a ramp and a switch. Three things come out of that, and the first is the
        reason for it:

        A flip travels continuously through zero to the other side, because the
        ramp below carries it, so there is no step to click. Ardour does exactly
        this for the polarity of a send, where Delivery::target_gain multiplies
        its target by minus one (delivery.cc:723-725).

        Folding them is the same arithmetic with one state, in the steady state.
        It is not the same while the gain is moving, and that is the price of it
        rather than an argument against it: ramping a product is not ramping the
        sign and then applying the scalar, so the travel carries the trim's
        magnitude and the duration goes with it. The figure and the measurement
        are at rampSeconds above. Ardour keeps a separate processor for a
        route's polarity, which is what holds its own flip to a travel of two
        whatever its trim is doing; that its strip is a list of processors is
        how it is able to, not why it bothers.

        A flip and a trim move at the same moment cannot fight each other, which
        two independent ramps multiplied together could: each would be part way
        through its own travel and the product would dip further than either.

        And a render has one number per channel to latch rather than two. */
    struct Stage
    {
        double   trimDb = 0.0;
        Polarity polarity;

        /** Where a channel's gain is going: the trim, signed by the polarity.

            Costs a std::pow, so it is read once a block and handed to
            applyBlock, never called per sample. That is the same discipline as
            the voice's setter guards in CLAUDE.md, and the same reason: a
            control that has not moved must not be recomputed for every sample
            of a block it is constant over. */
        double target (int channel) const noexcept
        {
            return polarity.sign (channel) * trimGain (trimDb);
        }

        /** Exactly unity on every channel, which is a strip nobody has touched.

            Exact equality, deliberately, the way GainRamp::Ramp::settled is
            exact and for the same reason: it is what lets the engine pass the
            buffer through untouched rather than multiplying it by a number that
            is almost one. Reachable because trimGain returns exactly 1.0 at
            0 dB and the sign is exactly plus one. */
        bool isUnity() const noexcept
        {
            for (int c = 0; c < numChannels; ++c)
                if (target (c) != 1.0)
                    return false;

            return true;
        }
    };

    /** The pair of moving gains one strip's input stage needs, seeded at unity.

        A home for them rather than two loose ramps in the engine, and the
        reason is the default: GainRamp::Ramp default constructs at 0.0, which
        is silence, so a strip holding a bare pair would fade up over the first
        few milliseconds every time the mixer state was rebuilt, with canSkip
        false until it arrived. GainRamp.h guards the same fault one struct over
        and says so there, at `Ramp solo { 1.0 }`: "a strip default constructed
        at zero would open the studio fading up". Making the correct seeding the
        only thing a caller can spell is worth more than a comment asking for
        it.

        It also makes the out of bounds read unspellable. canSkip reads
        numChannels entries, so a caller passing one channel's ramp to the
        pointer form below would read past it, and there is now a form that
        cannot be passed the wrong thing. */
    struct Ramps
    {
        GainRamp::Ramp per[numChannels] { { 1.0 }, { 1.0 } };

        GainRamp::Ramp&       operator[] (int channel) noexcept       { return per[channel]; }
        const GainRamp::Ramp& operator[] (int channel) const noexcept { return per[channel]; }

        /** Both channels put where they are going, for the first block of an
            offline render and for a device opening or changing its rate. The
            argument for it is GainRamp::Ramp::latch's own: without it a bounce
            taken straight after a polarity flip starts with the tail of that
            flip on the front of the file. */
        void latch (const Stage& stage) noexcept
        {
            for (int c = 0; c < numChannels; ++c)
                per[c].latch (stage.target (c));
        }
    };

    /** The per sample step for this stage's ramps.

        Through GainRamp::stepPerSample rather than computed here, so that the
        guards against a sample rate of zero, and the derivation of what a step
        means, live in one place. */
    inline double stepPerSample (double sampleRate) noexcept
    {
        return GainRamp::stepPerSample (sampleRate, rampSeconds);
    }

    /** One channel of one block, advanced sample by sample.

        Here rather than in the engine because it is the whole of what the stage
        does to audio, and a copy of it in the engine would be a copy of the
        thing the test is checking. The engine supplies the pointer; this
        supplies the arithmetic.

        Nothing is skipped inside this function. The decision not to touch a
        buffer at all belongs to the caller, because it depends on both channels
        being settled at unity and this sees one channel. */
    inline void applyBlock (float* samples, int numSamples,
                            GainRamp::Ramp& ramp, double target, double step) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
            samples[i] = (float) ((double) samples[i] * ramp.next (target, step));
    }

    /** Whether the stage can be left out of a block entirely.

        Both the controls and the ramps have to be in it: a stage whose targets
        are unity but whose ramps are still travelling back to unity is a stage
        that is still doing something, and skipping it there would be a jump to
        full level part way through the fade. That is the fault this function
        exists to prevent, and it is why the test flips a polarity back off and
        checks the samples immediately after rather than only the settled
        state. */
    inline bool canSkip (const Stage& stage, const GainRamp::Ramp* ramps) noexcept
    {
        if (! stage.isUnity())
            return false;

        for (int c = 0; c < numChannels; ++c)
            if (! ramps[c].settled (1.0))
                return false;

        return true;
    }

    /** The same question asked of a Ramps, which is what the engine holds. */
    inline bool canSkip (const Stage& stage, const Ramps& ramps) noexcept
    {
        return canSkip (stage, ramps.per);
    }
}
