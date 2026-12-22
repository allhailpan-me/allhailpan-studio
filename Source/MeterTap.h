#pragma once

#include <algorithm>

#include "MonitorRule.h"

/*
    THE METERING POINT: where on a mixer strip the level meter reads.

    WHAT THIS EXISTS TO FIX. The studio had one meter tap per insert and it was
    the last thing on the strip, after the fader, the pan, the mute and the
    whole chord of gain ramps. Both recorders are upstream of the strip: the
    input ones at the device, the instrument one at a channel's own output, as
    the comment at the top of AudioEngine::processInsert's input stage already
    says. So on an armed, monitored strip the meter did not show what was being
    recorded. It showed the take after a trim, after eight effect slots, after
    a fader and after a pan, and the file on disk carried none of them. A fader
    at minus ten read minus ten quieter than the take, and setting a preamp
    level by that meter set it by a number that was present, plausible and
    wrong.

    THERE IS NO STANDARD FOR WHERE A METER TAPS, and this is said plainly
    rather than left to look like an omission. IEC 60268-10 specifies peak
    programme level meters and IEC 60268-17 the standard volume indicator;
    both specify the instrument, its ballistics, its scale and its accuracy.
    AES-R7-2018 is about peak against true peak accuracy and inter sample
    peaks. ITU-R BS.1770-4 and EBU Tech 3341, which this studio already follows
    in LoudnessMeter.h, specify a measurement and its compliance readings. Not
    one of them says where in a console the signal is taken from. The tap point
    is a convention each product sets, and the conventions differ, which is the
    next paragraph. IEC TR 60268-18 is paywalled and was not read, so nothing
    here claims anything about its contents.

    WHAT THE REFERENCES DO. Ardour has five positions, in
    libs/ardour/ardour/types.h:229-235: MeterInput, MeterPreFader,
    MeterPostFader, MeterOutput, MeterCustom. Where each taps comes from
    Route::setup_invisible_processors (route.cc:5693-6033), and for an ordinary
    audio track the order is

        [Input] -> disk writer -> disk reader -> polarity -> trim
          -> plugins -> [PreFader] -> fader -> [PostFader]
          -> main outs {mute, panner} -> [Output]

    so MeterInput is before the trim and the polarity and immediately before
    the disk writer, and MeterPostFader is before the panner and the mute,
    which live inside Delivery::run. Harrison's Mixbus ships the same five per
    strip. Cubase has three, global, under "Global Meter Settings > Meter
    Position": Input, Post-Fader and Post-Panner. Pro Tools has two, global
    (Options > Pre-Fader Metering, which "toggles track metering between pre-
    and post-fader operation"). Logic has two, global (Mix > Pre-Fader
    Metering), and Apple state the default in words: "The level meters normally
    show you the signal level after the channel strip volume fader." Reaper has
    two, as an application preference. Studio One and Bitwig document none.

    WHY THE LAST POSITION HERE IS CALLED output AND NOT post fader. Because
    "post fader" is not one tap point across those references, and this
    studio's existing tap is not what either product that defines the word
    means by it:

        Ardour, Mixbus  Post Fader   pre pan,  pre mute
        Ardour, Mixbus  Output       post pan, post mute
        Cubase          Post-Fader   pre pan,  explicitly
        Cubase          Post-Panner  post pan
        Pro Tools, Logic             neither says anything about pan

    The tap this studio has always had is after the fader, the pan, the mute
    and the ramps, so it is Ardour's MeterOutput and Cubase's Post-Panner.
    Naming it post fader would have shipped a word that disagrees with both
    references that define it, and resolving the word the other way, by moving
    the tap to where Ardour and Cubase put their post fader, would have changed
    the reading of every project already mixed here the moment a strip is
    panned off centre or muted. So the name follows the behaviour and the
    behaviour does not move.

    WHY THREE POSITIONS AND NOT FIVE. Two of Ardour's are missing and each is
    missing for a reason rather than for effort.

    There is no separate post fader position, and that is a fact about this
    engine. GainRamp::Strip travels the fader, the pan and the cut together and
    processInsert multiplies by one product per sample, which GainRamp.h
    explains is the only arrangement that keeps the size of a move off the
    buffer size. There is no instant in this code where the fader has been
    applied and the pan has not, so a post fader position would have to be
    manufactured by splitting that chord, which is the per sample restructuring
    CLAUDE.md warns about in the one place it is most expensive. Pro Tools,
    Logic and Reaper ship two positions and Cubase three, so three is not a
    thin set.

    There is no custom position. Ardour's is a draggable processor in the
    processor box, limited by its own comment to "after trim to before
    panner/main_outs", and there is no processor box here to drag one in.

    THE INPUT POSITION READS A SOCKET, AND THE INSTRUMENT RECORDER IS NOT
    METERED BY ANY POSITION. Written down rather than left to be discovered,
    because the paragraph at the top of this file says the point of this
    position is to show what is being recorded, and that is true of one of the
    studio's two recorders and not of the other.

    The input recorders tap the device, so the input position measures exactly
    the samples they write: Recorder::push copies them with no gain of any
    kind. The instrument recorder does not tap a socket at all. It taps a
    channel's own output inside the mixer, which is why RecordAlign gives it no
    offset: there is no round trip in front of it. Nothing here meters that
    tap.

    So on a strip fed by an instrument rather than by an input, the input
    position reads silence, because that strip has no device input to read.
    That is the truth rather than a fault, and the mixer declines to offer the
    position on a strip with no input assigned so it cannot be chosen by
    accident, though a project could still carry the choice from before an
    input was cleared. A fourth position for the instrument tap is the obvious
    next thing in this corner and is deliberately not guessed at: it reads a
    different signal from the other three, ahead of the fold to stereo, and it
    wants the sources read rather than an afternoon's work.

    PER STRIP, AGAINST THE COUNT, WHICH IS WORTH BEING HONEST ABOUT. Global is
    the majority: Cubase, Pro Tools, Logic and Reaper, five to two counting
    Harrison's Fender Studio Pro, whose manual calls its pre fader metering "a
    global on/off setting that applies to all meters". Per strip is Ardour and
    Mixbus, which are also the only two that offer more than three positions
    and the only two that move the meter when a track is armed. Per strip is
    taken here because every other choice on this strip is already per insert,
    the pan mode, the monitor override and the send tap alike, and because the
    two per strip references are the two whose behaviour below is being
    followed. The third reason is practical and is not dressed up as a
    principle: a global switch wants a toolbar control, and a strip control can
    be built where the pan mode's already is.
*/
namespace MeterTap
{
    /** The stages of a strip, in the order the signal meets them.

        Three rather than the five or six a console has, because these are the
        stages this engine actually applies in processInsert, and a stage list
        that described a strip the code does not have would be the ordinary
        form of the fault this project keeps meeting.

        **THERE IS A FOURTH STAGE IN processInsert AND IT IS DELIBERATELY NOT
        IN THIS LIST.** The stereo width matrix (StereoWidth.h) runs between
        the effects and the strip gains, so four of the strip's stages have run
        by Moment::afterStripGains and this list says three. Written down by
        name, with the reason, rather than left for somebody to discover,
        because a list of known gaps that is not written down is how a list of
        known gaps becomes a lie.

        It is out because every consumer of this enumeration models a stage as
        a gain per channel: MeterTapTest's `stageGain` returns one double for
        one channel and multiplies them along the chain, which is what lets it
        check a reading against the product of the stages it carries. A width
        is a matrix across the pair and couples the two channels, so it is not
        a gain per channel and cannot be modelled that way. Adding it means
        reshaping that model to carry a pair, which is a change to the metering
        and not to the width, and it was not worth making at the end of the
        night the width landed.

        **Nothing reads at the wrong instant today**, which is why this is a
        gap and not a fault: readAt still maps input to 0, preFader to 2 and
        output to 3, the engine still calls takeReading at exactly those three
        moments, and the width sits between moments 2 and 3, so every position
        reads where it always did. The cost is to the next change. Whoever adds
        a stage: there are now two things in processInsert that this list does
        not mention, count both, and expect to reshape MeterTapTest's strip
        model before the numbers here can be trusted again.

        stripGains is one stage and not three on purpose: the fader, the pan,
        the mute and the cut are one chord of ramps multiplied per sample. See
        the note above on why that cannot be split. */
    enum class Stage
    {
        inputStage = 0,   /**< the trim and the polarity. See StripInput.h */
        effects,          /**< the eight effect slots */
        stripGains        /**< the fader, the pan, the mute and the cut, together */
    };

    constexpr int numStages = 3;

    /** The moments in processInsert at which a reading could be taken, named
        by how many of the strip's stages have been applied by then.

        The engine asks `readAt` at three of these four and does nothing else
        with any of it, which is the point of writing them down here: a wrong
        tap then needs a wrong Moment at one call site rather than a wrong
        reading of a signal chain, and the predicate is exhaustively tested.

        afterInputStage is the one nothing reads. It is listed because it
        exists in the code and leaving it out would make the list a description
        of the positions rather than of the strip, and because it is exactly
        the gap Ardour fills with MeterCustom. */
    enum class Moment
    {
        beforeInputStage = 0,   /**< nothing applied: what the recorders write */
        afterInputStage  = 1,   /**< after the trim and polarity, before the slots */
        afterEffects     = 2,   /**< the pre fader tap, the same instant SendTap takes */
        afterStripGains  = 3    /**< the insert's output, which is what it contributes */
    };

    // A Moment IS the number of stages applied by then, and readAt is one
    // comparison between that and a stage count, so the two numberings have to
    // agree or every position reads at the wrong instant. Worth an assert
    // rather than a comment: a fourth moment inserted in the middle of that
    // list, a tap between the trim and the slots say, renumbers everything
    // after it while stagesCarried does not move, and the symptom is every
    // meter reading one stage early with nothing failing to say so.
    static_assert ((int) Moment::beforeInputStage == 0
                     && (int) Moment::afterInputStage == 1
                     && (int) Moment::afterEffects == 2
                     && (int) Moment::afterStripGains == numStages,
                   "a Moment is named by how many of the strip's stages have run by then, "
                   "which is the only reason readAt can compare one against a stage count");

    /** The three positions.

        output IS FIRST, AND THAT IS NOT A COSMETIC CHOICE. It is the default,
        it stores as zero, and a value initialised atomic lands on it. Those
        three facts have to agree, because the same value is what an .ahp
        written before this existed means by saying nothing, what a fresh
        insert starts at and what a cleared mixer comes out as, and all three
        have to be the behaviour the studio has always had. The static_assert
        in AudioEngine.h is what keeps them from drifting apart, the way
        SendTap's does for its own default.

        So the enumeration order is the stored order and not the order the
        signal meets them in. The chain order is what stagesCarried below
        answers, and the menu reads it from there rather than from this list. */
    enum class Point
    {
        output = 0,   /**< after the fader, the pan, the mute and the ramps */
        preFader,     /**< after the effect slots, before all of those */
        input         /**< before the trim and the polarity: what gets recorded */
    };

    constexpr int   numPoints    = 3;
    constexpr Point defaultPoint = Point::output;

    /** How many of the strip's stages are in this point's reading.

        One number per position, and everything else about placement is derived
        from it: which stages a reading carries, which moment takes it, and the
        order the positions sit in along the strip. Derived rather than written
        out three times, because three hand written tables are three chances
        for one of them to disagree with the other two, and a meter that
        carries the wrong stages is a number that is present and plausible. */
    inline int stagesCarried (Point point) noexcept
    {
        // preFader's 2 is a literal where output's is numStages, and the
        // asymmetry is deliberate rather than an oversight: output means "all
        // of them" and follows a new stage automatically, while pre fader
        // means "after the effects" and a stage added anywhere ahead of the
        // slots has to be counted in here by hand. Whoever adds one: this
        // number and the Stage list are the two places to change, and see the
        // note on the Stage list about the width, which is a stage in
        // processInsert that this list does not carry.
        switch (point)
        {
            case Point::input:    return 0;
            case Point::preFader: return 2;   // the input stage and the effects
            case Point::output:   return numStages;
        }

        return numStages;   // unreachable, and the default's own answer if it were not
    }

    /** Whether a reading at this point has been through this stage. */
    inline bool carries (Point point, Stage stage) noexcept
    {
        return (int) stage < stagesCarried (point);
    }

    /** Whether this point's reading is taken at this moment.

        The whole of the engine's side of this feature is three calls to this,
        one per moment it can take a magnitude at. */
    inline bool readAt (Point point, Moment moment) noexcept
    {
        return (int) moment == stagesCarried (point);
    }

    /** What one strip is doing, as the metering decision needs it.

        A struct rather than four arguments, and the reason is this engine's
        own: monitorViewFor's comment says a ladder was written instead of two
        flags side by side so that "there are no two same typed values here to
        exchange", after an audit found the fault by exchanging them. Two of
        these four are bools and would be exactly that pair, so they are named
        at the call site instead. */
    struct StripState
    {
        /** Insert 0. See resolve. */
        bool isMaster = false;

        /** Whether this strip is armed, capturing, or neither. */
        MonitorRule::Capture capture = MonitorRule::Capture::idle;

        /** Whether the transport is moving. True through a count-in. */
        MonitorRule::Transport transport {};

        /** Whether this strip's live input is what is being heard on it, which
            is MonitorRule::inputAudible's answer and not a second reading of
            the controls. */
        bool inputAudible = false;
    };

    /** Whether the meter should follow what is being captured rather than the
        position that was chosen.

        THE REFERENCES. Three vendors say an armed strip's meter should show
        the capture rather than the fader. Ardour forces the point to
        MeterInput while a track is record prepared and restores it afterwards,
        in Track::update_input_meter (libs/ardour/track.cc:363-413), and it is
        unconditional and not configurable. Harrison document the same in
        words: "When a channel is record-armed, the meter point will
        automatically move to meter the channel's input." Avid say an audio
        track's level meters "indicate the level of the signal being recorded
        or played back from the hard drive", and that on an armed track they
        show "record or input monitoring levels". Steinberg frame their
        Post-Fader position as the one that lets you "check the level of the
        audio being written to a file on your hard disk".

        WHAT THE TRIGGER IS, which the first version of this got wrong and an
        audit caught. Ardour's condition is the ARM, and the shape of it is

            meter_input = _record_prepared
                          && ! (rolling && ! recording && auto_input)

        so the arm is the whole predicate and the clause after it is one
        exception inside it: a track that is armed, rolling, and merely playing
        back under auto input is hearing disk rather than its input, so the
        meter goes back to the normal point.

        The first version of this file made that exception the whole predicate.
        It asked only "is the input what you are hearing", which reads as the
        same idea and is not: MonitorRule::inputAudible returns false
        unconditionally when the project's monitor choice is off, and off is
        this studio's default, so the override could not fire at all in the
        configuration the studio ships in. Somebody recording a guitar with the
        studio's monitoring off, which is what anybody listening through their
        interface's own direct monitor does, got the old post fader reading
        through every take: the exact number the top of this file calls present,
        plausible and wrong. A sentence that reasoned correctly about what you
        hear and concluded about what you capture, which is the shape CLAUDE.md
        records over and over, this time in the argument rather than the signal.

        So the arm is the trigger here too, and auto_input is replaced by this
        studio's own answer to the question auto_input asks. Ardour has one
        session wide flag for "while rolling and not recording, do you hear
        disk"; this studio answers that per insert and per block, through a
        project Rule and a per insert Override, and inputAudible is that whole
        answer in one bool. Using it only inside the exception, where Ardour
        uses auto_input, is what makes the two the same rule rather than two
        rules that agree in the common case.

        What that gives, which is worth checking against by hand:

          - armed and the transport stopped: the input, whatever monitoring is
            doing. This is setting a preamp level, and it is the case the first
            version could not reach.
          - actually recording: the input, whatever monitoring is doing and
            whatever the transport is doing. This is a take, and it is the case
            the whole feature exists for.
          - armed, rolling, not recording, and hearing disk: the chosen
            position, because the input is not what is being heard.
          - armed, rolling, not recording, and hearing the input anyway, which
            is Rule::tapeMachine or Override::always: the input.
          - not armed and not capturing: the chosen position, always. No
            reference pins the meter on a route nobody has armed, and a strip
            left on Override::always to check a microphone is exactly such a
            route. */
    inline bool metersTheCapture (const StripState& strip) noexcept
    {
        if (strip.capture == MonitorRule::Capture::idle)
            return false;

        // Ardour's one exception, and the only place inputAudible is read.
        if (strip.transport.rolling
            && strip.capture != MonitorRule::Capture::recording
            && ! strip.inputAudible)
            return false;

        return true;
    }

    /** The position actually metered, given the chosen one.

        WHY THIS RESOLVES RATHER THAN MOVING THE CHOICE, which is the one place
        the mechanism here deliberately differs from Ardour.

        Ardour's mutates the route's stored point, so it has to remember the
        old one, so the old one has to be written to the session file
        (std::optional<MeterPoint> _saved_meter_point in track.h:205, saved at
        track.cc:211-213 and read back at 289-291). It then needs two
        exemptions so the restore cannot clobber a deliberate choice:
        MeterCustom is left alone, and a user who had already chosen MeterInput
        is left alone. All three of those exist because the mechanism mutates.
        Here the chosen point is never touched and this is a pure function of
        it, so there is nothing to save, nothing to restore and nothing to
        clobber, and the already chose input case is not a special case at all,
        because resolving input to input is the identity. Do not be tempted
        back to the stored copy: it is a second place for the truth to live,
        and the fault it would produce is a meter point that quietly changed
        with nothing on screen to say why.

        INSERT 0 IS ALWAYS THE OUTPUT TAP. The master is what every other
        insert is summed into after each has been lined up, so it has no input
        stage, takes no live input and has no trim, and the other two positions
        would be readings of a strip that does not exist there. Ardour reaches
        the same place from the same reasoning, forcing MeterOutput on routes
        its presentation flags call Singleton, which are the master, the
        monitor and the surround master, in Route::init (route.cc:166-169).

        THE MASTER CLAUSE IS AHEAD OF THE CAPTURE ONE ON PURPOSE, which is the
        only thing the order of these two lines decides. Insert 0 never takes
        an input and is never armed, so the pair should never both be true and
        the order should never be reached. "Should never" is exactly the kind
        of claim this project has watched come apart, so the clause that holds
        whatever happens elsewhere goes first: there is no input stage on the
        master to read, so the input tap there would be a reading of a strip
        that does not exist, while the output tap is always a real answer. */
    inline Point resolve (Point chosen, const StripState& strip) noexcept
    {
        if (strip.isMaster)
            return Point::output;

        if (metersTheCapture (strip))
            return Point::input;

        return chosen;
    }

    // There is no isOverridden here, and that is a decision. The question
    // "is the chosen position being overridden" is resolve's answer compared
    // against the choice, and the only caller that wants it is the mixer
    // strip, which has neither the capture state nor the transport to ask
    // with: the engine publishes both positions already, so the strip
    // compares those two. A helper taking a StripState the strip cannot build
    // would be a function nothing calls with a comment claiming the strip
    // calls it, which is the fault this project keeps meeting one level out.

    // ---- what a project stores ----
    //
    // A stable integer per position with a fallback to the default, which is
    // the discipline PanLaw and SendTap already use for mixer state, rather
    // than the string ids ModMatrix uses for a modulation routing. The two
    // differ for a reason worth keeping: a modulation destination list grows in
    // the middle as modules are built, so an index there would silently
    // redirect every patch anybody had saved, while this list describes the
    // fixed stages of one strip and a new position can only ever be appended.
    //
    // THESE NUMBERS DO NOT MOVE. Renumbering them would not fail to load: it
    // would load every project that had chosen a position and meter somewhere
    // else, which is the fault that looks like nothing is wrong. A fourth
    // position takes 3.

    inline int pointToStored (Point point) noexcept
    {
        switch (point)
        {
            case Point::output:   return 0;
            case Point::preFader: return 1;
            case Point::input:    return 2;
        }

        return 0;   // unreachable, and the default's own number if it were not
    }

    /** An unrecognised number is the default, not the nearest position.

        Losing a choice is a strip metered where it has always been metered;
        redirecting it is a strip metered somewhere nobody asked for, and the
        second is much worse because nothing about it looks broken. The same
        argument ModMatrix.h makes for dropping a routing it cannot resolve. */
    inline Point pointFromStored (int stored) noexcept
    {
        switch (stored)
        {
            case 1:  return Point::preFader;
            case 2:  return Point::input;
            default: return defaultPoint;
        }
    }

    // ---- what the strip says ----
    //
    // The long names say what is in the reading rather than only naming the
    // place, because the whole difficulty in this corner is that "post fader"
    // means two different things in the field. A control that says what it
    // carries cannot be read as the other convention.

    inline const char* displayName (Point point) noexcept
    {
        switch (point)
        {
            case Point::input:    return "input (before trim and polarity)";
            case Point::preFader: return "pre fader (after effects)";
            case Point::output:   return "output (after fader, pan and mute)";
        }

        return "output (after fader, pan and mute)";
    }

    // There is no short form of these names, and that is a decision rather
    // than an omission. Ardour has one, MixerStrip::meter_point_string's "In",
    // "Pre", "Post" and "Out", because it has a button on the strip to print
    // it in. The meter here is ten pixels wide with no room for three
    // characters beside it, so the live position is said in words in the
    // fader's tooltip instead, and a three letter name nothing prints would be
    // dead code with a comment describing a control that was never built.

    /** The positions in the order the signal meets them, for a menu.

        Derived from stagesCarried rather than listed again, so a menu cannot
        offer them in an order that disagrees with where they tap. The stored
        numbers enumerate every position exactly once, which is what makes the
        loop a complete pass over them, and the test asserts that rather than
        trusting it. */
    inline Point pointAt (int indexInChainOrder) noexcept
    {
        const int wanted = std::clamp (indexInChainOrder, 0, numPoints - 1);

        for (int i = 0; i < numPoints; ++i)
        {
            const auto candidate = pointFromStored (i);

            int earlier = 0;

            for (int j = 0; j < numPoints; ++j)
                if (stagesCarried (pointFromStored (j)) < stagesCarried (candidate))
                    ++earlier;

            if (earlier == wanted)
                return candidate;
        }

        return defaultPoint;   // unreachable while the stages carried are distinct
    }
}
