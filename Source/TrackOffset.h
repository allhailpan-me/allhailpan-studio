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

    THE INSTRUMENT HALF, WHICH IS BUILT NOW AND WAS NOT WHEN THE PARAGRAPHS
    ABOVE WERE WRITTEN. An instrument channel is generated rather than read, so
    it cannot be pre read the way a clip can, and its notes are scheduled per
    channel while this control is per insert. For two releases a strip carrying
    a VST instrument showed a control that did nothing to it.

    It is the first of the two ways out that shipped: the part is read at a
    shifted position, in `AudioEngine::scheduleMidi`, exactly as
    `renderAudioClips` reads a clip at one. The other way, padding every other
    path, is the Pro Tools model and needs the compensation graph.

    **APPLE MOVES A SOFTWARE INSTRUMENT'S MATERIAL RATHER THAN DELAYING ITS
    OUTPUT, and that is what is sourced here. The particular control is not.**
    The distinction was drawn by an audit and it matters, because the first
    version of this paragraph said the choice was Apple's and leaned on a
    quotation that is about Logic's AUTOMATIC plug-in latency compensation
    rather than about its Delay parameter. Those are two mechanisms and only the
    second is the control this header is about.

    What the two quotations together do establish is the thing the choice rests
    on: that in Logic a track carrying a software instrument is one whose
    material gets moved. The Logic Pro User Guide for Mac, "Work with plug-in
    latencies", documents two mechanisms and says which applies where:
    "Logic Pro automatically shifts the regions on the individual tracks in real
    time", chosen "If only audio or software instrument channel strips contain
    latency-causing plug-ins", against "Logic Pro delays the audio streams of
    each channel strip individually to keep them all synchronized" for auxes and
    outputs, which have no regions to move. The Logic Pro 9.1.6 manual says the
    same in plainer words. So the manufacturer groups software instrument tracks
    with audio tracks as the ones whose material is moved, and names delaying
    everything else as the fallback for a path with nothing to move. And the
    Delay parameter itself, which IS this control, is documented as "applied to
    regions on the track" rather than to the track's output, with one of the
    reasons the guide gives for wanting a negative one being that "The sound
    generator is reacting too slowly to the incoming note on messages", which
    nothing but moving the note on messages can fix. That second quotation is
    the one carrying the claim; the first says only that Apple moves material on
    a software instrument track, in the one place Apple explains a mechanism at
    all.

    **Only the user's offset reaches the note read, and the compensation
    deliberately does not.** The audio half reads back by compensation plus
    offset together, through `readShift`, because playlist audio has no delay
    line in front of it and reading further back is the only delay it has. An
    instrument channel does have one: `ChannelSlot::align` is what the
    compensation graph already uses to hold that instrument back to match the
    longest one. Folding the compensation into the note read as well would
    delay that channel twice, by its own compensation in notes and again in
    samples, and the symptom would be an instrument that drifts further out the
    more latency anything else in the mixer has. So `scheduleMidi` calls
    `samplesFor` and never `readShift`, and that is why this header has two
    composition points and not one.

    **THREE THINGS A SHIFTED PART DOES THAT A SHIFTED CLIP DOES NOT**, found by
    an audit asking what somebody will meet and find nothing about. None is a
    fault under the design above and each is a real consequence of it.

    - **A tempo synced generator inside the instrument stays on the transport's
      grid.** The play head handed to a plugin carries the block's own beat, not
      the shifted one, so an arpeggiator, an internal sequencer or a synced LFO
      inside a shifted instrument runs where the song is while its notes arrive
      early or late. Shifting the play head instead would be a different claim
      about what the control is: Reaper names a VST instrument's latency as the
      reason the feature exists, and a plugin told it is somewhere the transport
      is not would report that position to a host sync or a recorded take. The
      same is already true of a tempo synced effect on an offset strip.
    - **A late part loses its last material at a loop wrap, and a note it is
      still holding is cut there.** `renderAudioClips` has the same loss and the
      paragraph below says so; for a part there is a second half to it, because
      a wrap asks for clip note offs and those arrive at the top of the block
      whatever the shift. So a late channel's note is released up to the shift
      early, rather than ringing, which is the right way round and is not the
      length the part draws.
    - **An instrument's output recorded on an offset strip is written down
      unshifted and then played back shifted.** The recorders tap the arrangement
      at the transport's own position, which is `RecordAlign.h`'s question and
      not this one. Printing a shifted instrument and dropping the print on a
      track routed back to the same strip therefore moves it twice. Avid says
      only that its own offset "affects playback only"; the compounding is this
      studio's to state, and this is the statement.

    **Which insert governs a channel's notes, what a change of shift does to a
    sounding note, and the live and recording cases** are each a decision this
    project had to make for itself, and each is written down at the function
    that makes it: `notesInsert` and `readMoved` below. Live MIDI is untouched
    for the same reason a live input is, and that reason is this project's own
    rather than anybody's specification: Apple's "cannot be shifted forward in
    time" is said of a live audio stream under latency compensation, and
    extending it to a live note is an argument by analogy. It is a good one, and
    an audit was right that calling it the same authority overstated it. The
    engine had to be careful about it either way: live notes arrive through
    `liveMidi` rather than through the part, so the shape of the engine already
    gave it.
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

    //==========================================================================
    /** WHICH INSERT'S OFFSET GOVERNS THE NOTES OF ONE CHANNEL.

        An instrument channel is generated rather than read, so the only way to
        move it is to read its part at a shifted position, which is what
        `AudioEngine::scheduleMidi` now does. That raises a question the audio
        half never had to answer: the notes are scheduled per channel and this
        control is per insert, so a channel whose output buses are split across
        several strips has several offsets and one note stream.

        **No host documents the case, and in Logic it cannot even be asked.** A
        multi output instrument there sends its extra buses to aux channel
        strips, and an aux has no Delay parameter at all and is compensated by
        delaying everything else rather than by moving anything. In REAPER the
        offset is a property of a track, so one instrument has one of them.
        Nothing in Avid's or Steinberg's documentation of their own offsets
        mentions multiple outputs. So this is a choice, and it is declared here
        rather than left to be inferred from the engine.

        **The rule is the insert the channel's first output bus is heard on**,
        resolved exactly the way `AudioEngine::mixChannelOutput` resolves where
        that bus goes, which is the channel's own insert unless a split bus
        names another. One note stream cannot be read at two positions at once:
        that would be two instruments, and the second one would cost a second
        plugin instance that nobody asked for.

        Two consequences, both surprising enough to be worth saying out loud
        rather than leaving somebody to find:

        - Offsetting the strip that a split drum machine's first bus lands on
          moves the whole kit, because every bus of it comes from one note
          stream. It is the honest answer rather than a compromise: there is no
          arrangement of delay lines that can move one bus early.
        - Offsetting one of that instrument's other strips moves none of that
          instrument. It still moves any playlist audio on that strip, so the
          control is not dead there, and it is the same control doing the same
          thing to the only material on that strip it can reach.

        **Why the first bus rather than any other rule.** A rule has to survive
        somebody turning splitting on and off, which is a menu item two clicks
        away from the offset. `setChannelSplitsBuses` does not touch
        `busInsert`, and an untouched `busInsert` is zero, which
        `mixChannelOutput` reads as "this bus goes to the channel's own insert".
        So resolving the first bus the way the mixer resolves it means that
        splitting a channel with the default routing cannot change its timing.
        Taking the largest offset of the buses, or the smallest, or refusing to
        shift a split channel at all, each changes the timing of a channel that
        was working the moment somebody splits it, with nothing on screen to say
        why.

        `numInserts` is passed rather than taken from the engine's constant
        because this header carries no JUCE and no project dimensions, which is
        what lets `TrackOffsetTest` sweep rack sizes the studio does not ship.

        A rack of nothing answers zero, and that is a defined answer rather than
        a usable one: there is no index into an empty rack, so what this buys is
        that the caller gets the same number every time instead of arithmetic on
        a negative size. An audit corrected the sentence that used to be here,
        which argued the opposite way round and called zero the master, as
        though an empty rack had one. Nothing reaches it: `kNumInserts` is
        seventeen. */
    inline int notesInsert (bool splitsBuses, int outputBuses, int channelInsert,
                            int firstBusInsert, int numInserts) noexcept
    {
        if (numInserts <= 0)
            return 0;

        const int own = std::max (0, std::min (numInserts - 1, channelInsert));

        // The same two conditions `mixChannelOutput` takes the split path on.
        // A channel with one output bus is not split however the flag is set,
        // because there is nothing to split it into.
        if (! splitsBuses || outputBuses <= 1)
            return own;

        // And the same reading of a bus's destination: zero means the
        // channel's own insert rather than the master, which is what keeps
        // splitting with the default routing from moving anything.
        //
        // CLAMPED DOWNWARD ONLY, which is where the mixer's own
        // `jlimit (1, kNumInserts - 1, routed)` has a lower bound and this does
        // not. The branch has already established that the destination is at
        // least one, so there is nothing for a lower clamp to do, and writing
        // one anyway is how the first version of this returned insert 1 of a
        // rack holding only insert 0: it clamped up to one and then had nothing
        // left to clamp down. `TrackOffsetTest` sweeps rack sizes this studio
        // does not ship and found it on the first run.
        //
        // Said this way round after an audit, which mutated the lower clamp out
        // of the version that replaced it and watched the suite pass. It was a
        // no-op, in every configuration, and the paragraph here was crediting it
        // with the fix. The fix is the absence of it.
        if (firstBusInsert > 0)
            return std::min (numInserts - 1, firstBusInsert);

        return own;
    }

    //==========================================================================
    /** WHICH SAMPLE OF THE BLOCK AN EVENT AT A GIVEN BEAT LANDS ON.

        The note read works in spans: a block, or a segment of one where the
        loop wraps inside it, covers a half open span of beats, and shifting the
        read moves that span through the part. `beatRead` moves the span and
        `spanHoldsBeat` says which events fall in it; this says where in the
        block each one goes.

        It is a function rather than a lambda in the render loop, which is what
        it was before the shift existed, because the shift makes it a pair with
        the span and a pair that can disagree. `readStart` has to be the start
        of the **shifted** span: left as the block's own first beat while the
        span moved, every event would be placed at a sample offset equal to the
        shift and the part would be heard at the right time only by accident,
        at a shift of nothing. That is a fault with no sound of its own, which
        is the kind this file exists for: the notes are all there, the spacing
        inside a block is right, and the part sits a block's length away from
        where it should be, drifting in and out as the shift changes.

        **Clamped into the segment rather than trusted.** The caller has already
        asked `spanHoldsBeat`, so an event is inside the span by the time it
        gets here, but the span's own end is one sample past its last sample and
        rounding at the top of it would write past the end of the buffer. The
        clamp is what the engine's lambda already did, kept rather than removed,
        because the thing it guards against is a MIDI buffer index.

        **A tempo of nothing places everything at the first sample.** A rate or
        a tempo of zero or less, or a NaN, makes `beatsPerSample` useless, and
        dividing by it gives an infinity or a NaN that casts to an int as
        undefined behaviour. `TrackOffset::clampMs` carries the measurement of
        where that goes on the audio thread: the sanitized build halts on it.
        The first sample is the honest answer, because a block in which no time
        passes has only one place to put anything. */
    inline int sampleFor (double eventBeat, double readStart, double beatsPerSample,
                          int firstSample, int lastSample) noexcept
    {
        if (lastSample < firstSample)
            return firstSample;

        if (! (beatsPerSample > 0.0))
            return firstSample;

        const double into = (eventBeat - readStart) / beatsPerSample;

        // Refused rather than cast, for the reason above: the cast is what is
        // undefined, and a NaN beat reaches here only from a hand edited
        // project file, which is exactly where the width attribute's own
        // guard came from.
        if (! (into >= 0.0))
            return firstSample;

        const double limited = std::min (into, (double) (lastSample - firstSample));

        return firstSample + (int) limited;
    }

    //==========================================================================
    /** WHETHER A CHANGE OF SHIFT HAS TO RELEASE WHAT IS SOUNDING.

        The header says above that a change to the offset is a splice and that
        nothing can ramp it. For audio a splice is a click. For a part it is
        worse, and no manufacturer documents the case: Apple, Avid, Steinberg
        and Cockos are all silent on what happens to a note that is already
        sounding when a track's delay moves.

        Move the read and the stretch of the part the read has just left is
        never visited again, so the note off that would have ended a sounding
        note is in it. The note hangs: not a click, not a wrong number, a drone
        that lasts until the next stop, and `AudioEngine::stopTrackedNotes` is
        the only thing that would end it.

        So a shift that moves releases the notes the part no longer holds at the
        new read position, through `AudioEngine::releaseStaleClipNotes`, which
        is the mechanism an edit to a clip already uses for the same reason. The
        cost is that moving the control during playback can retrigger a note
        rather than only moving the ones that start afterwards, and that is the
        right side to err on: a retrigger is audible and finishes, and a hung
        note is audible and does not.

        **A note the part still holds at the new position is deliberately left
        alone.** A small change inside a long note moves the read within that
        note, which keeps holding it, so the note plays on and takes its note
        off from the part whenever the read reaches it. Releasing it as well
        would make every nudge of the control a retrigger of whatever was
        sounding, which is a worse studio for the one use this control has while
        the transport is rolling, which is nudging a part until it sits right.

        **What is not fixed by any of this**, and is written down rather than
        implied: a shift that moves the read backwards over a note that is
        already sounding visits that note's on a second time, so the part
        delivers a second note on for a note the receiver already has down. Most
        instruments retrigger, which is the same audible cost as the release
        above, and both ends still arrive. Suppressing it would mean refusing a
        note on for any pitch already sounding on that channel, which the
        arrangement is allowed to ask for honestly with two overlapping notes of
        one pitch, so the cure is worse.

        It is a comparison and not arithmetic, and it is here for the reason the
        span tests next door are here: it is a decision, it cannot announce a
        mistake, and the thing it decides is reached from one line in a six
        thousand line file. */
    inline bool readMoved (int previousShiftSamples, int shiftSamples) noexcept
    {
        return previousShiftSamples != shiftSamples;
    }
}
