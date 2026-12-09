#pragma once

#include <algorithm>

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
        // number and the Stage list are the two places to change.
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

    /** The position actually metered, given the chosen one.

        WHY THIS RESOLVES RATHER THAN MOVING THE CHOICE, which is the one place
        the mechanism here deliberately differs from the reference whose
        behaviour it copies.

        The behaviour is not in doubt. Three vendors say an armed strip's meter
        should show the capture rather than the fader, by two different
        mechanisms. Ardour forces the point to MeterInput while a track is
        record prepared and restores it afterwards, in
        Track::update_input_meter (libs/ardour/track.cc:363-413), and it is
        unconditional and not configurable. Harrison document the same in
        words: "When a channel is record-armed, the meter point will
        automatically move to meter the channel's input." Avid say an audio
        track's level meters "indicate the level of the signal being recorded
        or played back from the hard drive", and that on an armed track they
        show "record or input monitoring levels". Steinberg frame their
        Post-Fader position as the one that lets you "check the level of the
        audio being written to a file on your hard disk".

        Ardour's rule is sharper than "armed", and the sharpening is the useful
        part: when the transport is rolling and the session is not actually
        recording and auto input is on, the meter goes back to the normal
        point, because in that state the track is hearing disk rather than its
        input. So the rule is "meter the input when the input is what you are
        hearing", which is a question this studio already answers per insert
        and per block through MonitorRule.h. That answer is what the engine
        passes as hearingLiveInput, so this follows the monitoring decision
        instead of reimplementing it, and the two cannot disagree.

        The mechanism is where this departs. Ardour's mutates the route's
        stored point, so it has to remember the old one, so the old one has to
        be written to the session file (std::optional<MeterPoint>
        _saved_meter_point in track.h:205, saved at track.cc:211-213 and read
        back at 289-291). It then needs two exemptions so the restore cannot
        clobber a deliberate choice: MeterCustom is left alone, and a user who
        had already chosen MeterInput is left alone. All three of those exist
        because the mechanism mutates. Here the chosen point is never touched
        and this is a pure function of it, so there is nothing to save, nothing
        to restore and nothing to clobber, and the already chose input case is
        not a special case at all, because resolving input to input is the
        identity. Do not be tempted back to the stored copy: it is a second
        place for the truth to live, and the fault it would produce is a meter
        point that quietly changed and nothing on screen to say why.

        INSERT 0 IS ALWAYS THE OUTPUT TAP. The master is what every other
        insert is summed into after each has been lined up, so it has no input
        stage, takes no live input and has no trim, and the other two positions
        would be readings of a strip that does not exist there. Ardour reaches
        the same place from the same reasoning, forcing MeterOutput on the
        master and monitor busses in Route::init (route.cc:166-169).

        THE MASTER CLAUSE IS AHEAD OF THE LIVE INPUT ONE ON PURPOSE, which is
        the only thing the order of these two lines decides. Insert 0 never
        takes a live input, so the pair should never both be true and the order
        should never be reached. "Should never" is exactly the kind of claim
        this project has watched come apart, so the clause that holds whatever
        happens elsewhere goes first: there is no input stage on the master to
        read, so the input tap there would be a reading of a strip that does
        not exist, while the output tap is always a real answer. */
    inline Point resolve (Point chosen, bool isMasterInsert, bool hearingLiveInput) noexcept
    {
        if (isMasterInsert)
            return Point::output;

        if (hearingLiveInput)
            return Point::input;

        return chosen;
    }

    /** Whether the chosen point is being overridden right now, which is only
        ever worth knowing so the strip can say so.

        A meter reading a different place from the one the control says is a
        meter somebody will mistrust, so the strip shows which position is live
        rather than only which was picked. */
    inline bool isOverridden (Point chosen, bool isMasterInsert, bool hearingLiveInput) noexcept
    {
        return resolve (chosen, isMasterInsert, hearingLiveInput) != chosen;
    }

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

    /** For the strip, which has about three characters to say it in. Ardour's
        own narrow strip labels, from MixerStrip::meter_point_string. */
    inline const char* shortName (Point point) noexcept
    {
        switch (point)
        {
            case Point::input:    return "in";
            case Point::preFader: return "pre";
            case Point::output:   return "out";
        }

        return "out";
    }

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
