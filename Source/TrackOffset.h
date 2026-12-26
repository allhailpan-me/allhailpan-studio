#pragma once
#include <algorithm>
#include <cmath>

/**
    A TIME OFFSET ON ONE STRIP, AND WHICH WAY IT MOVES THE MUSIC

    A guitar recorded twice does not line up. A cabinet microphone and a direct
    signal taken from the same guitar do not line up either, and the amount
    they are out by is a fact about air: a foot of distance is about 0.89 ms,
    and summing a signal with a copy of itself delayed by `t` puts a null at
    `1/(2t)` and a null every `1/t` above it, so a foot of microphone position
    puts the first null near 560 Hz and takes a hole out of the middle of the
    instrument. Fixing that by dragging a clip on a grid that snaps is not
    fixing it. This is the control that does.

    THERE IS NO STANDARD FOR THIS, which is the first thing the research found
    and the reason this heading is as long as it is. A per track offset is a
    product convention, and the references disagree on the unit, on the sign,
    on whether musical time exists at all, and on how a negative offset is
    realised. So what follows is what each reference actually does, and every
    place where the choice is this project's own is marked as a choice.

    - **Pro Tools documents it best, and it is signed and in absolute time.**
      The control is the "User Offset (+/-) Field" in the Mix window's delay
      compensation view. Avid: "This field lets you adjust track delays
      manually while Delay Compensation is enabled", "The User Offset is added
      to or subtracted from the amount of delay applied by Track
      Compensation", a negative number with the minus modifier gives "a
      negative delay (earlier in time)", and "Delay values can be specified in
      either samples or milliseconds" as chosen by a preference.
    - **Logic is the only reference with musical time, and it keeps it as a
      second stored value rather than as a second view of one number.** Apple:
      "Click Delay to choose whether to display the delay value in ticks or in
      milliseconds", "The Delay values for each format are independent", "You
      can set different values for delay in ticks and in milliseconds". The
      sign convention is documented on the region level control: "Positive
      values shift regions ahead in time... negative values shift regions back
      in time for a pre-delay".
    - **Reaper stores it in seconds, with samples as an alternate reading.**
      Its ReaScript API reference is the authoritative statement:
      `D_PLAY_OFFSET` is the offset and `I_PLAY_OFFSET_FLAG` is "&1=bypassed,
      &2=offset value is measured in samples (otherwise measured in seconds)".
      Its own name for the feature is a media playback offset, which is the
      precedent for the deferral at the bottom of this comment.
    - **Cubase is not cited here for anything.** Steinberg's entire
      documentation of the track Delay parameter, identical across five of
      their own documents from Cubase 9 to Cubase Pro 15, is "Allows you to
      adjust the playback timing of the track." No unit, no range, no sign. It
      is widely repeated that it is in milliseconds and signed and it is
      probably true, and writing that down as though Steinberg had said it is
      exactly the failure CLAUDE.md's research section is about.
    - **Ardour does not have this feature at all**, read from source at
      `060b6c53`. The three things that look like it on a search are not it:
      `Processor::set_playback_offset` (`processor.h:96-97`) is latency
      machinery fed from the route's own computed latency (`route.cc:4891`),
      `Latent::set_user_latency` (`latent.h:69-72`) is a per processor latency
      override reached from the plugin latency dialog, and the Alignment menu
      (`route_time_axis.cc:751-815`) chooses where a new take is written down,
      which is this studio's `RecordAlign.h` question. The most careful open
      source host about compensation solves the microphone case by moving the
      region instead.

    MILLISECONDS, AND NOT BEATS, WHICH IS A DECISION AND NOT A SPECIFICATION.
    Two of the three references that publish a unit at all offer only absolute
    time, and the third offers musical time as well rather than instead. The
    count is put that way after an audit: "three of the four that have the
    feature" leans on Cubase's unit by arithmetic, in the sentence next to the
    one refusing to assert it, and the true statement is just as strong. The
    physical uses are facts about air and about hearing and must not move when
    somebody changes the tempo: a microphone alignment that drifts when a song
    is sped up is worse than no control at all, because it was right once. The
    one use with an argument for musical time is nudging a part for feel, which
    is the use Logic documents ticks for, and it is not enough to make every
    other use wrong.

    STORED IN MILLISECONDS AND NOT IN SAMPLES, for the same kind of reason one
    step further out. A sample count means a different amount of time at every
    sample rate, so a project written at 48 kHz and opened at 96 kHz would
    have every offset in it halved, with nothing on screen to say so. Reaper
    stores seconds natively for what is presumably the same reason. The
    conversion to samples happens on the way to the audio thread and nowhere
    else.

    QUANTISED TO WHOLE SAMPLES on that conversion, because the per insert shift
    it folds into is a whole sample figure. One sample at 48 kHz is 0.021 ms,
    which is seven millimetres of air, so the quantisation is far below the
    thing being corrected. It is said here rather than implied, because a
    control that reads finer than it acts is a number that is present,
    plausible and not quite what it says. This one does read finer than it
    acts: `ControlText::offsetStepMs` is a hundredth of a millisecond and
    `formatOffsetMs` prints two decimals, so at 48 kHz the readout resolves
    about half a sample and a figure of 0.01 ms arrives at the audio thread as
    no offset at all. The first version of this paragraph said three decimal
    places, which is the kind of figure beside an argument that a reader checks
    the comment against.

    PLUS OR MINUS 500 ms, WHICH NO REFERENCE PUBLISHES. It is a choice. It
    covers a microphone array at a few tenths of a millisecond, a Haas double
    at ten to thirty, and a feel nudge at one to twenty, with room left over,
    and it is small enough that a figure typed by accident cannot push a clip
    out of the part of the song anybody is listening to.

    WHAT IT DOES NOT TOUCH, AND WHY THAT IS FREE RATHER THAN CAREFUL.
    `AudioEngine::renderAudioClips` already shifts playlist audio per insert by
    reading further back in the arrangement, which is how compensation reaches
    a path with no plugin in front of it to delay it. This offset is that same
    read with the sign allowed to go the other way, so:

    - **A live input is never shifted**, because the shift is applied where the
      arrangement is read and a monitored input does not come through there.
      Pro Tools arrives at the same place by a different route: on a record
      armed track "the track's Delay Compensation is automatically suspended
      (and the Track Compensation indicator displays 0)", and the user offset
      is a term in that same sum. Nothing in any reference delays a live input.
    - **A send out of that insert carries the same shift as the dry path**,
      because a send is a copy of material that was already shifted at the
      read. That agreement is not optional: CLAUDE.md records what happens when
      a copy of a monitored path is treated differently from the path itself,
      which is a slap back that moves whenever a plugin is loaded elsewhere.
    - **The compensation graph is never told about any of this.** Nothing else
      in the project has to move when one strip is offset, so there is nothing
      for `LatencyGraph` to recompute and
      `AudioEngine::setInsertTimeOffsetMs` does not call `updateLatency`.
      `TrackOffsetTest` runs the real `compute` over randomised mixers either
      side of every offset this control can produce and requires every figure
      back bit identical. What that proves is that the graph is a pure
      function of its own `Setup`, so an offset cannot reach it through
      anything shared; what it cannot prove is that a later version could not
      put an offset into that `Setup`, because no test in C++ can assert the
      absence of an input. So if somebody reimplements this as a delay line in
      the insert, that test goes on passing, and the gap is written down in
      `Research/BACKLOG.md` rather than papered over here. The first version
      of this paragraph said the test asserted the whole claim, and an audit
      found four copies of that sentence and no such test.
    - **A bounce carries it, and no reference says so in a sentence.** Avid
      never closes the loop between the user offset and a bounce, and
      Steinberg and Cockos do not mention rendering at all. The argument is
      CLAUDE.md's own, the one `exportingFullyCompensated`, `mixChannelOutput`
      and `routeSends` already make: an offset is a mix decision and not a
      monitoring one, so a bounce that left it out would sound different from
      what was heard. Here it comes free, because `renderOffline` calls the
      same `renderAudioClips`.

    WHAT A LATE STRIP LOSES OFF THE END, which is not a divergence and is
    worth knowing before somebody meets it. `renderAudioClips` runs only while
    the render is still inside the song, so the highest arrangement beat any
    insert reads is the end of the render less its own shift: a strip at plus
    half a second has its last half second of material read by nothing. That is
    already true of compensation, and live playback loses the same material
    because the transport wraps at the end of the song, so a bounce and what
    was heard still agree. But a plugin's few milliseconds have become a
    control that goes to half a second, so the amount is now worth stating. The
    fix is to extend the render's end by the window rather than to change
    anything here, and that is in the export rather than in the mixer.

    A CHANGE TO THE OFFSET IS A SPLICE, AND NOTHING CAN RAMP IT. A gain can be
    ramped and a read position cannot: moving it smoothly is varispeeding the
    track, which is a different instrument. So the control is written to the
    engine when a drag finishes rather than on every pixel of it, which is the
    discipline CLAUDE.md already states for an edit against a mouse movement,
    and a typed figure applies at once because it is one edit. Inside a render
    it is latched for the whole bounce, the way the pan law is, so a slider
    moved during an export cannot put a join in the middle of the file.

    IT APPLIES ON INSERT 0 LIKE ANY OTHER, which is a departure from the trim,
    the polarity and the pan law, and the reason is worth stating so nobody
    "fixes" it. Those three are refused on the master because the master is
    what every other insert is summed into, so a control there moves the whole
    mix rather than one source in it. This one does not: a playlist track can
    be routed to the master insert, the studio draws that destination as
    "Master", and an offset there shifts exactly the clips routed there and
    nothing else. There is no asymmetry to protect against, so refusing it
    would be a special case with no reason behind it.

    THE HALF THAT IS NOT BUILT, NAMED RATHER THAN QUIETLY MISSING. An
    instrument channel is generated rather than read, so it cannot be pre read,
    and its notes are scheduled per channel while this control is per insert.
    A strip carrying a VST instrument therefore shows a control that does
    nothing to it. Reaper's own name for the feature, a media playback offset,
    is the precedent for media only, which makes this defensible and does not
    make it finished. The two ways to finish it are to shift the MIDI read for
    the channels that fold into that insert, or to pad every other path, which
    is the Pro Tools model and needs the compensation graph.
*/
namespace TrackOffset
{
    /** What an insert with no stored offset is, and what every project written
        before this existed means by saying nothing. */
    inline constexpr double defaultMs = 0.0;

    /** The travel in each direction, in milliseconds. A choice, not a
        specification: see the header comment for what it is sized to cover. */
    inline constexpr double limitMs = 500.0;

    //==========================================================================
    /** A stored figure made safe to act on: clamped to the travel, and with a
        number that is not a number read as no offset at all.

        The NaN guard is here rather than at the one place that currently
        parses the attribute, because `Research/BACKLOG.md` carries an open
        question about exactly this: a hand typed `nan` in a project file
        silences a strip, and the stereo width is the only attribute in the
        file guarded against it.

        A NaN offset is worse than a silent strip rather than better, and what
        it actually does is **not** what the first four copies of this
        paragraph said. They said every comparison against a NaN is false, so
        the clip span test would reject every sample and the strip would play
        nothing. The first half is true and the conclusion is backwards: both
        span tests are written as refusals, so comparisons that are all false
        mean the sample is **accepted**, not rejected. An audit measured where
        that goes, in `Tests/TrackOffsetProbe.cpp`:

        - the per sample test accepts a NaN beat
        - the range test in front of the read accepts the NaN frame it produces
        - `ClipResampler::read` at a NaN position casts it to an int, which is
          undefined, and then adds a tap offset to the `-2147483648` that comes
          out of that, which is a signed overflow. The sanitized build halts on
          it at `ClipResampler.h:839`

        So the outcome the old paragraph named is roughly what a release build
        happens to do, because `INT_MIN` fails the kernel's own bounds test and
        every tap is dropped. It arrives there through undefined behaviour on
        the audio thread rather than through a refusal, and a reader who
        checked the stated mechanism would have found it false and been free to
        conclude the guard was belt and braces. It is not: it is the only thing
        between a hand edited attribute and that path. The two span tests below
        now refuse a NaN themselves, so the defined behaviour is the one the
        paragraph always claimed, and this guard and that refusal are both kept
        rather than one being trusted to cover the other. */
    inline double clampMs (double ms) noexcept
    {
        if (! (ms == ms))
            return defaultMs;

        return std::max (-limitMs, std::min (limitMs, ms));
    }

    //==========================================================================
    /** The stored figure as a whole number of samples at a given rate, which is
        the only form the audio thread ever sees.

        Rounded rather than truncated, so that the quantisation error is at
        most half a sample in either direction instead of up to a whole sample
        in one of them. Truncation would also break the symmetry the control
        has to have: an offset of plus 0.9 samples and one of minus 0.9 samples
        would become zero and minus one, so moving a part late by a figure too
        small to act on would do nothing while moving it early by the same
        figure would move it.

        An unusable rate gives no offset rather than an arbitrary one. A rate
        of zero or less is what the engine reports before a device has been
        opened, and a NaN rate multiplied through would put a NaN into the read
        position, which the paragraph above has the shape of. */
    inline int samplesFor (double ms, double sampleRate) noexcept
    {
        if (! (sampleRate > 0.0))
            return 0;

        const double limited = clampMs (ms);
        const double samples = std::round (limited * 0.001 * sampleRate);

        // Clamped again, in samples this time, because the ceiling that
        // matters to the caller is the one in samples: the window arithmetic
        // below adds these figures up and hands the total to a buffer index.
        // `limitMs` at 768 kHz is 384000 samples, which is far from an int
        // overflow, so this is a guard against a future rate rather than
        // against anything reachable today.
        const double ceiling = std::round (limitMs * 0.001 * sampleRate);

        return (int) std::max (-ceiling, std::min (ceiling, samples));
    }

    /** The same figure the other way, for anything that has a sample count and
        has to show it as time. A rate of zero or less reads as no offset for
        the reason `samplesFor` gives. */
    inline double millisecondsFor (int samples, double sampleRate) noexcept
    {
        if (! (sampleRate > 0.0))
            return defaultMs;

        return (double) samples * 1000.0 / sampleRate;
    }

    //==========================================================================
    /** How far back in the arrangement one insert reads, compensation and user
        offset together.

        This is the one composition point, and it exists as a function rather
        than as a plus sign in the engine for the same reason
        `SendEnable::levelTarget` does: there are two figures with different
        meanings and one of them may be negative, so the place where they meet
        is worth being able to test.

        **The two are not the same kind of quantity.** The compensation is
        never negative and is the studio's own answer to how long the other
        paths are; the offset is the user's instruction and may be either sign.
        They add rather than one overriding the other, which is also what
        Pro Tools does: "The User Offset is added to or subtracted from the
        amount of delay applied by Track Compensation."

        **The sum may be negative, and that is the point.** A negative shift
        reads further forward in the arrangement, which is how a part is moved
        early without reading a live signal from the future. Nothing clamps the
        sum at zero, because clamping it there would silently refuse every
        negative offset on an insert that happened to carry no compensation,
        which is most of them. */
    inline int readShift (int compensationSamples, int offsetSamples) noexcept
    {
        return compensationSamples + offsetSamples;
    }

    //==========================================================================
    /** How far outside the block's own span of beats the clip search has to
        look, in samples, once the shifts are known.

        `renderAudioClips` decides which clips are worth reading by comparing
        their edges against the lowest and highest beat in the block. Shifting
        the read moves which beats are actually asked for, so a clip that the
        unshifted comparison would reject can still be needed, and a clip
        rejected wrongly is not a wrong number: it is silence where the music
        was, at the front or the back of a clip, which is the shape of fault
        this studio keeps meeting.

        The two directions are both needed and they are not symmetrical in use.
        `back` is what the studio has always had, from compensation, which is
        never negative. `forward` is new with the offset and is zero in every
        project that has none, which is what keeps this change bit identical
        for anybody who never touches the control. */
    struct Window
    {
        int back    = 0;    // extra beats to look at below the block's lowest
        int forward = 0;    // extra beats to look at above the block's highest
    };

    /** Folds one insert's shift into the window.

        Taken one at a time rather than over an array, because the caller is
        already walking the inserts to resolve each shift and a second pass
        over a copy of them would be two places that could disagree about which
        shift belonged to which insert. */
    inline void widen (Window& window, int shiftSamples) noexcept
    {
        window.back    = std::max (window.back,    shiftSamples);
        window.forward = std::max (window.forward, -shiftSamples);
    }

    //==========================================================================
    /** The shift as a distance in beats, which is the form the read uses.

        Split from the subtraction below so that the product is computed once
        per clip and the subtraction once per sample, which is what the render
        loop already did before this existed. Two functions rather than one
        with the multiply inside it, because the alternative is either a
        multiply per sample on the audio thread or a second copy of the sign
        convention hoisted into the engine, and this project has already
        watched a second copy of a decision beside the first turn into an
        export fault. */
    inline double shiftBeats (int shiftSamples, double beatsPerSample) noexcept
    {
        return (double) shiftSamples * beatsPerSample;
    }

    /** The beat an insert reads at, for a given beat of the block.

        One subtraction, and it is here rather than inline in the engine
        because it is where the sign convention lives, and a sign convention is
        the thing this project has already watched survive every other check:
        CLAUDE.md records a modulation destination whose direction was inverted
        deliberately and which nothing in the suite noticed, because both
        directions changed the sound. Here both directions move the music, so
        only a test that knows which way is which can tell them apart.

        **A positive shift reads an earlier beat, so the music is heard
        later.** That is the whole of it, and it is the direction a reader gets
        wrong half the time. The offset the user types follows the same
        convention as every reference that documents one: positive is later.

        **A shift of zero returns the beat unchanged, bit for bit.** Not
        nearly: `shiftBeats` of zero is a literal zero whatever the tempo, and
        subtracting it changes no bit of the position, so every project that
        has no offsets reads exactly the positions it read before this existed.
        That is what makes "nothing moves for anybody who does not use this" a
        provable claim rather than an intention. */
    inline double beatRead (double blockBeat, double shiftInBeats) noexcept
    {
        return blockBeat - shiftInBeats;
    }

    //==========================================================================
    /** THE TWO SPAN TESTS, WHICH HAVE TO AGREE WITH EACH OTHER AND WITH THE
        WINDOW, and which were a pair of comparisons written out in the engine
        until this audit moved them here.

        `renderAudioClips` asks two questions about every clip. Once per clip:
        could this block reach the span at all, given the widened window?
        Then, once per sample: does this insert's read position land inside it?
        The second is the one that decides what is heard and the first is only
        there to skip clips cheaply, so the first must never refuse a clip the
        second would have read. That is the whole contract, and it is three
        facts about four comparison operators: nothing in it is arithmetic,
        which is exactly why it went untested for as long as it was two `if`
        statements in a six thousand line file.

        They are here for the same reason `shiftBeats` and `beatRead` are. A
        comparison that is a decision is a decision, and this one cannot
        announce a mistake: widen the refusal by one sample and the front or
        the back of a clip is silence, with no click, no error and nothing on
        screen. `TrackOffsetTest` asserts the implication directly, with clip
        edges placed exactly on the beats an insert reads, because a randomly
        generated edge lands on a boundary with probability zero and the
        boundary is the whole of what these say.

        **Written as what is accepted rather than as what is refused, and that
        is the second half of the correction above.** The engine had
        `if (clipEnd <= lo || clip.start > hi) continue;` and
        `if (beat < clip.start || beat >= clipEnd) continue;`. For any pair of
        ordinary numbers those are these functions negated, exactly. For a NaN
        they are not: a refusal built from comparisons that are all false
        refuses nothing, so a NaN read position was accepted by both tests and
        handed to `ClipResampler::read`, which is undefined for it. Phrased as
        an acceptance, a NaN fails to be accepted and the sample is skipped,
        which is the behaviour every comment here claimed it already had. */
    inline bool spanCouldBeRead (double clipStart, double clipEnd,
                                 double lowestBeat, double highestBeat) noexcept
    {
        return clipEnd > lowestBeat && clipStart <= highestBeat;
    }

    /** Whether one insert's read position lands inside one clip.

        Half open, taking the start and not the end, because a clip's end is
        the next clip's start and a beat on the join belongs to one of them and
        not to both. */
    inline bool spanHoldsBeat (double beat, double clipStart, double clipEnd) noexcept
    {
        return beat >= clipStart && beat < clipEnd;
    }
}
