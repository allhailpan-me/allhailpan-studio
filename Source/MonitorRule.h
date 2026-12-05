#pragma once

//==============================================================================
/** Whether a player hears their own input, and what the transport has to do
    with it.

    The studio had one setting here and nothing else: monitoring off, on for
    the armed strips, or on for every strip with an input. All three answers
    are the same answer whatever the transport is doing, which is the part
    that was missing. A strip left armed is heard live over the whole of
    playback, so listening back to a take means hearing yourself over it, and
    practising a part along with the arrangement and then listening to what is
    already there are the same thing to this studio.

    Every studio looked at has a rule for this, and two of them arrived at the
    same three cases under the same name. Reaper's User Guide 7.26 has
    "Monitor Input (Tape Auto Style)", which "monitors input only when the
    transport has stopped or when you are recording", and "During playback you
    will hear only the timeline audio, not the input." Steinberg's Preferences
    > VST > Auto Monitoring has "Tapemachine Style", which "Activates input
    monitoring in stop mode and during recording, but not during playback."
    And Avid name the machine too, which makes it three and not the two this
    file used to claim: the Pro Tools Menus Guide 10.0, pp. 30-31, closes its
    definition of Auto Input Monitoring with "This is similar to the
    auto-switching logic found on digital and analog multitrack tape
    machines." Three manufacturers, the same rule, the same machine in the
    name. That is why this is implemented as the published behaviour rather
    than as something invented here: a musician who has used any of the three
    already knows what it does.

    The three rules are Cubase's three arm dependent modes, in Steinberg's own
    words, from the shared Cubase and Nuendo preferences topic
    `preferences_vst_r.html`:

    - "While Record-Enabled": "Connects the audio source to the channel input
      when you click Record Enable."
    - "While Record Running": "Switches to input monitoring during recording
      only."
    - "Tapemachine Style": as quoted above.

    Steinberg's fourth mode, "Manual", "Turns input monitoring on or off when
    you click Monitor", has no equivalent here and `Choice::always` is not it:
    Manual follows a button on each channel, and this studio has one answer
    for every strip rather than one per strip. What `always` borrows from it is
    only the part that settles where the rule stops. Both are somebody stating
    an answer rather than asking for one, and a rule that overrode a stated
    answer would be answering a question nobody asked. Ardour draws the same
    line in the same place, by returning from `Route::monitoring_state()`
    before the transport is ever read when the route's own choice is not
    `MonitorAuto`.

    Every Ardour citation in this file is against commit `b38ef9be` of
    `github.com/Ardour/ardour`, and names the function as well as the line.
    Ardour moves these every release: three of the numbers here were stale by
    a handful of lines within a fortnight, and two sessions running have had
    to re-find the same ones. A wrong line number in a comment is how the next
    reader concludes the comment is wrong about everything, so the durable half
    of a citation is the function and the commit rather than the line.

    Kept free of JUCE so the whole table can be tested, which is worth doing
    for the reason `LatencyGraph.h` is: nothing in here can announce that it
    is wrong. A monitoring rule with one cell transposed does not error, does
    not crackle and looks right in the menu. It is heard once, as "I cannot
    hear myself", by somebody holding a guitar who then has to work out
    whether to blame the studio, the interface or the cable.

    ## What this decides, and what it deliberately does not

    This decides whether the **live input** is added to an insert. It does not
    touch what the arrangement is playing back on that insert, and that
    boundary is a real one rather than a convenience, so it is worth being
    exact about where it lies.

    In Ardour, monitoring is not a boolean about the input at all. It is one
    three valued decision over the input and the playback together:
    `MonitorState` is `MonitoringSilence`, `MonitoringInput`, `MonitoringDisk`
    or `MonitoringCue`, where the last is the first two together
    (`types.h:537`), and `disk_reader.cc` applies it by construction rather
    than by a rule: the disk gain goes to zero unless the `MonitoringDisk` bit
    is set (`:330`), the disk is read into a scratch buffer instead of the
    output when `MonitoringInput` is set (`:435`), and it is mixed back in
    only for the state that asks for both (`:502`). So in Ardour, monitoring
    your input means you are not hearing that track's existing material, and
    hearing both at once is a state with a name.

    **There are four routes to that state, not the two this said at first, and
    the one a user actually meets was the one missing.** What stood here was
    "reached only through `RecSoundOnSound` record mode or inside the record
    pre-roll window", which is true of the **automatic** path and did not say
    so. The other two are the explicit choices, and they come first:
    `RouteUI::monitor_release` (`route_ui.cc:923-942`) XORs one bit per button,
    so pressing In and then Disk on one track leaves
    `monitoring_choice() == MonitorCue`, which `route.cc:6629-6641` returns
    directly, and the session wide `MonitorChoice` holds the same value with
    the same meaning at `route.cc:6657`. **Ardour therefore already ships a per
    track "hear both" control, two clicks away, as two latching buttons rather
    than as a mode.** Corrected after reading those bytes again for the sake of
    `Media` below, which is that control.

    Hearing both at once is what this studio does today, for the whole time a
    strip is armed. This rule does not create that state and cannot remove it:
    what it does is shrink it from "the entire time a strip is armed" to "only
    while a take is actually being recorded", under the rule somebody chose.

    **It is removable now, and `Media` below is the control that removes it.**
    What stood here was that doing so is Ardour's `RecordMode { RecLayered,
    RecNonLayered, RecSoundOnSound }` and a night of its own. The second half
    was right and the first half was wrong, and the correction is kept because
    it is the whole reason the control below is named after a different
    studio.

    `AudioTrack::get_input_monitoring_state` (`audio_track.cc:190-203`; the
    line this file used to give for the function, `:197`, is the
    `get_record_mode()` read inside it) tests `rmode == RecSoundOnSound` **and
    nothing else**. `RecLayered` and `RecNonLayered` give byte identical
    monitoring on an audio track, in every branch, at every monitoring model.
    What the layering axis decides instead is how regions are laid down:
    `track.cc:1331` hands `RecNonLayered == rmode` to `Playlist::add_region`
    as its `auto_partition` argument, which trims whatever already occupies
    the span, while sound on sound instead leaves `Properties::opaque` false
    (`track.cc:1114`) so the layers underneath are still read. Ardour's own
    tooltip says it (`application_bar.cc:430`): "**SoundOnSound**: Behaves
    like *Layered*, except underlying regions will be audible."

    So `RecordMode` is one enum doing two unrelated jobs, only one of which is
    this one, and a control that gates playback and says nothing about how
    clips are laid down is not it. `Media` below is Reaper's control instead,
    which is two valued, per track, and orthogonal to the monitoring rule. It
    is deliberately not a `disk` or `both` value added to `Override`: these
    are two axes rather than four points on one, which is the shape Ardour's
    two latching buttons already assert.

    ## What a punch still does, and why no rule in here can reach it

    This was claimed as fixed in the first version of this header and it is
    not fixed, which an audit caught before it merged. Worth the space,
    because the reason is a real difference between this engine and the ones
    the rules come from, and because the next person to reach for this will
    reach for it with a punch in mind.

    `Capture::recording` is this insert's recorder being active, and the
    recorder is deliberately begun before the transport rolls and ended after
    it stops: this studio captures the whole pass and trims it afterwards,
    which is what makes a punch's pre-crossfade and its lead in possible at
    all. So "recording" here means "a record pass is running", for its whole
    length, including the bar rolled in before the punch and everything after
    the punch out.

    In Cubase and Reaper the same word means something narrower, because there
    the transport switches into record at the punch in. "During recording"
    therefore closes the input outside the punch in those studios and does not
    here, and under every rule in this file a player punching in hears
    themselves across the whole pass exactly as they did before. **The rule
    fixes the strip left armed during playback. It does not fix the punch.**

    **And the size of the gap can now be quoted rather than regretted.** Avid
    publish the whole of Auto Input Monitoring in four phases, in the Pro Tools
    Menus Guide 10.0, pp. 30-31: "when session playback is stopped, Pro Tools
    monitors audio input", "When playback is started for a punch-in, Pro Tools
    monitors existing track material up until the punch point", "While punched
    in, the input signal is monitored", "On punch-out, monitoring switches back
    to the existing track material."

    Set that beside `Rule::tapeMachine`, which has the first phase and the
    third and cannot see the punch at all, and the two middle phases are
    exactly what is missing. That is the published behaviour this file is one
    input short of, named precisely, so nobody has to infer the shortfall from
    the paragraph above.

    What it would take is one more input: whether the transport is inside the
    punch range this pass. The engine does not know. The range is latched in
    the window at the top of a take (`MainComponent::startRecording`, with
    `Punch::isUsable`) and read again only when the take is cut up, which is
    the discipline that stops a punch moving under a performance. Pushing the
    latched range into the engine is the unlock, and it is one field and one
    comparison once something puts it there.

    An override of `Override::always` or `Override::never` does settle the
    punch for one strip, and it is the honest workaround rather than the fix:
    it answers the question for the whole pass instead of answering it per
    phase, which is what the four sentences above are about.

    ## Latency: the override moves the graph, and the rules still do not

    An insert carrying a live input is exempt from delay compensation, and
    that exemption is deliberately not conditioned on whether the input is
    being heard right now: `updateLatency` is driven by the monitoring choice
    and the input assignment, both of which change on the message thread,
    while the arm and the recorder change without a graph update. So an insert
    can be exempt while a rule in here is saying nothing is audible, exactly as
    one could already be exempt while unarmed, and the trade is the one
    documented at that line: being exempt when it did not have to be costs the
    alignment of other material on that insert, and being compensated when it
    should not be is latency the player feels.

    **A rule is still not something `updateLatency` has to be called for**, and
    the reason is unchanged: every `Rule` in here is a function of the transport
    and the arm, which the graph already refuses to depend on.

    **`Override` is not like that, and this paragraph used to say the opposite
    of what is now true.** What stood here was "a monitoring rule is not
    something `updateLatency` has to be called for", stated as a general
    finding about this header. It was true of everything the header held at the
    time and it is false of the override, which is per insert state that
    changes on the message thread and changes whether a live input can be
    heard: that makes it exactly like `Choice`, which `setMonitorMode` already
    calls `updateLatency` for, and nothing like the arm. `CLAUDE.md` names
    forgetting `updateLatency` as the compensation fault least able to announce
    itself, and a comment telling the next person that no graph update is
    needed is a better way to cause it than forgetting. So the override's
    setter takes the graph lock and recomputes, and this section is rewritten
    rather than left with a sentence that aged into a false claim.

    Both directions matter and only one of them is an optimisation.

    **Forcing a strip on must make it exempt even when the gate says off.** If
    the override opens an input while `Choice::off` is set, and the exemption
    is still gated on that same choice, the player hears themselves through the
    whole compensation delay, which is precisely the state the exemption exists
    to prevent. That is not a trade, it is the bug, and it is why `mayBeAudible`
    below exists: the graph and the audio path have to answer from the same
    arithmetic rather than from two expressions that happen to agree.

    **Forcing a strip never should give it its compensation back**, and this is
    the optimisation. The references support the scoping rather than the rule:
    every one of them that reduces compensation for monitoring scopes the
    reduction to tracks that are **record enabled** (Pro Tools' Low Latency
    Monitoring, which bypasses plugins and sends on armed tracks routed to the
    monitor outputs, and Cubase's Constrain Delay Compensation) or does not
    reduce it at all (Ardour, Reaper and Logic). **Nobody scopes it to "has an
    input assigned", which is what this engine does.** A strip whose owner has
    said no player will ever hear themselves through it is paying that
    exemption for nothing, so the override takes it back. No reference states
    that, and this comment is not claiming one does: what it follows is the
    scoping they all use, which is explicit intent or the arm rather than mere
    wiring.

    Worth knowing what Ardour does here, because it was asked as a leading
    question and came back no. Every caller of `monitoring_state()` and
    `monitoring_choice()` was enumerated at commit `b38ef9be`: the disk gain and
    buffer routing, the declick, the MIDI fallback and the GUI's button state.
    None is in a latency path, and `Session::update_latency_compensation()`,
    `Session::update_latency()`, `Route::set_private_port_latencies()` and
    `Route::update_port_latencies()` mention monitoring nowhere. Changing the
    per route choice recomputes nothing latency related at all: it reaches
    `Track::monitoring_changed`, which forwards to each processor, and
    `Plugin::monitoring_changed` sets `_resolve_midi = true`, which flushes
    hanging notes. Ardour's answer to monitoring latency is `MonitorModel
    { HardwareMonitoring, SoftwareMonitoring, ExternalMonitoring }`, which hands
    the job to the interface instead of exempting a route. Reaper goes the other
    way again: it lets compensation delay the monitor path and then offers
    "Preserve PDC Delayed Monitoring in Recorded Items" so that what you heard
    is what you get.

    So the exemption is this studio's own decision, documented at
    `updateLatency` rather than borrowed, and the override narrows it rather
    than widening it.

    ## The ramp was already there

    A monitoring change is a gain discontinuity. Ardour spends `route.cc:491`
    to `:494` and `disk_reader.cc:331` to `:368` on declicking one, with a
    preference distinct from its transport fades (`use_monitor_fades`, which
    ships true). This engine's monitor path already ramps, at
    `GainRamp::levelSeconds`, which is the five milliseconds every other level
    in the mixer travels at.

    **Nobody publishes a figure for this and `GainRamp.h` is where that is
    settled**, so no number is quoted here. That header says in its own words
    that five milliseconds is this project's own choice, names the range the
    references span, and is the one place the argument lives.

    Two corrections sit in this paragraph's history, and both are recorded
    rather than quietly made, because each is the shape this project keeps
    meeting: a number that is present, plausible and wrong.

    The first version cited a four millisecond Pro Tools figure as "a monitor
    only crossfade as a floor it always applies". That overstated the source.
    The figure is real and is in the Pro Tools Reference Guide v6, but it is a
    **punch boundary** crossfade: with the written crossfade set to zero, Pro
    Tools still executes a 4 ms monitor only crossfade that is not written to
    disk. `Punch.h` and the 11-07 backlog entry have it in its own context.

    The second version replaced it with Ardour's declick figure and claimed
    five milliseconds was "the same quantity rather than a comparison". An
    audit caught that, and it is the worse of the two because it was made in
    the sentence correcting the first. Ardour's `DiskReader::DeclickAmp`
    (`disk_reader.cc:1675-1684`) is a one pole with `a = 800 / sample_rate`
    applied once every four samples, which is a **time constant** of `4 / 800`,
    five milliseconds: 63 per cent of the way there at 5 ms and about 23 ms
    from done. `GainRamp` is a **linear slew that arrives**, so a full travel
    completes in exactly 5 ms. The same digits, different quantities, and the
    engine's transition is roughly five times the faster of them. A time
    constant and a full travel time cannot be set equal, and `GainRamp.h`
    already said nobody publishes one, so this file was quietly contradicting
    it and borrowing an authority that header explicitly denies.

    That matters here because a transport aware rule switches monitoring at
    moments nothing used to switch it: the first beat of playback, the stop at
    the end, and the start of a record pass. Those switches are clickless
    because the ramp in `mixMonitorInput` was already there, not because this
    header does anything about it.
*/
namespace MonitorRule
{
    //==========================================================================
    /** What the studio has been asked to monitor. The transport bar's own
        control, and the outer gate on everything below.

        The values are fixed and must stay so: the toolbar stores the combo
        box id and casts the id minus one to this, so moving them would make
        every existing settings file mean something else. `Prefs::monitorMode`
        is the matching list.

        `armed` is the only one the rule below applies to. `off` is nothing and
        `always` is everything with an input, and both are somebody stating an
        answer rather than asking for one.

        **Both of those are now true only of the inserts that are not
        overriding**, and this said `off` was nothing for a while after that
        stopped being so. `Override::always` is read before this enum is, so an
        insert set to it is heard with the gate off. That is the reference
        behaviour and it is deliberate; the correction is recorded here because
        the section headed "Latency" below was rewritten for exactly this
        reason and this sentence two hundred lines above it was missed. A
        comment that ages into a false claim is this project's commonest
        defect.
    */
    enum class Choice
    {
        off    = 0,
        armed  = 1,
        always = 2
    };

    //==========================================================================
    /** What "armed" means while the transport is moving.

        Ordered so that the first entry is the one that is safe to fall back
        to, which is the discipline every other choice list in this project
        follows: it is what the studio did before this header existed, so a
        stored value nobody recognises leaves monitoring behaving exactly as
        it always has rather than silently taking a player's input away.
    */
    enum class Rule
    {
        /** Cubase's "While Record-Enabled": "Connects the audio source to the
            channel input when you click Record Enable". Transport independent,
            and what this studio has always done. */
        whileArmed = 0,

        /** Cubase's "While Record Running": "Switches to input monitoring
            during recording only". An armed strip is silent until a take is
            running, including while the transport is stopped. */
        whileRecording = 1,

        /** Cubase's "Tapemachine Style" and Reaper's "Tape Auto Style":
            input when stopped and while recording, the arrangement alone
            during playback.

            The one case that separates this from `whileRecording` is the
            transport being stopped, which is a single cell of the table.
            Steinberg's two sentences differ in nothing else, so a table that
            collapses that cell has silently built two identical rules, and
            the test asserts that they differ there. */
        tapeMachine = 2
    };

    inline constexpr int numRules = 3;

    /** What a project that has never been told starts on.

        Deliberately not Ardour's answer. Ardour ships `auto_input = true`
        (`session_configuration_vars.inc.h:38`), so out of the box an armed
        Ardour track hears the disk during playback rather than its input.
        Two reasons for not following it, and the first is the stronger.

        Changing what comes out of a musician's headphones is the last thing
        to do without being asked, and this default is the one that changes
        nothing: every project made before this header, and every project
        made by somebody who never opens the menu, monitors exactly as it did.

        And playing along to the arrangement before pressing record is a real
        use, which is the one the tape machine rule takes away. It is why
        Cubase offers "While Record-Enabled" at all, and Reaper's own default
        is plain input monitoring rather than its Tape Auto Style: "By
        default, Input Monitoring should be on."

        The rule worth recommending is the tape machine one, to anybody who
        leaves a strip armed and then listens back, which is most people most
        of the time. Recommending is a release note's job, not a default's.
    */
    inline constexpr Rule defaultRule = Rule::whileArmed;

    //==========================================================================
    /** One insert's own answer, which outranks the gate, the rule, the
        transport and the arm.

        `Choice` and `Rule` above are one answer for all sixteen inserts, and
        until this existed there was no way to say anything about one strip.
        The two things it buys are the two ordinary ones, and both of them are
        daily rather than exotic for somebody recording a band or one person
        two ways.

        `always` is hearing yourself on a strip you have not armed, which Apple
        state as the whole purpose of their own control: "You can turn on input
        monitoring to monitor audio tracks that are not enabled for
        recording." Checking a microphone, setting a preamp level, or playing a
        part along with the arrangement before committing to a take. Without
        it, the only route is arming the strip, which also arms it to record.

        `never` is the strip that should not be in the room: a reamp return, a
        talkback microphone, a second room microphone left plugged in. Under
        `Choice::armed` it is live the moment it is armed, and under
        `Choice::always` it is live whether it is armed or not, and there is
        nothing to say otherwise.

        ## This exact control is nobody's, and that is said rather than hidden

        `CLAUDE.md` asks that where a standard genuinely does not exist, the
        comment says so plainly instead of implying an authority that is not
        there. This is one of those places, and the count is worth writing down
        because the shape of it is not obvious.

        Five references were read for this. **Two-state is the majority shape,
        by three independent manufacturers**: Pro Tools' TrackInput button
        (unlit is Auto Input, lit is Input Only), Logic's Input Monitoring
        button, and Cubase's Monitor button. **And all three of those can only
        force monitoring on**: their off state means "defer", not "silence".
        Avid's own help says the TrackInput button toggles "between Auto Input
        and Input Only monitoring modes at any time", and Auto Input still
        opens the input when the transport is stopped, so there is no per track
        way in either Pro Tools or Logic to say "never".

        The two references that can force one track silent are the two that are
        not plain two-state buttons. Reaper's `I_RECMON` has three values, "0=off,
        1=normal, 2=not when playing (tape style)", and none of them defers,
        because Reaper has no project wide rule to defer to: its value 2 **is**
        the rule, held per track. Ardour's `MonitorChoice` is two bits rather
        than a tri-state, `MonitorAuto = 0`, `MonitorInput = 0x1`,
        `MonitorDisk = 0x2`, `MonitorCue = 0x3` (`types.h:524-529`), driven by
        two independent latching buttons that each XOR one bit
        (`route_ui.cc:923-942`). So in Ardour force on and force off are not
        opposite ends of one control, and `MonitoringSilence` is **unreachable**
        from the per route control: the explicit block ORs in only the bits that
        are set and is entered only when at least one is, so Ardour's "off" for
        the input is spelled "hear the playback instead".

        **So nobody ships a single off, automatic, on control.** This one is a
        synthesis: Logic's "force on and defeat everything" joined to Reaper's
        off value, and three values rather than two because this studio does
        have a project wide rule, which makes a deferring value necessary. A
        plain two-state button with no deferring value is the one shape none of
        the five has.

        Three values is also what Ardour's own control turns into when the disk
        side is taken away, which is the better argument of the two. Its two
        bits exist because its monitoring decision covers the input **and** the
        playback together, which the section above documents at length as a
        thing this studio does not do. With nothing to say about the playback,
        two bits collapse to one axis, and Ardour declares that axis itself as
        a three point enumeration, Auto, Input and Disk
        (`parameter_descriptor.cc:211-220`). That is a derivation from a
        reference rather than a borrowing of one, which is the distinction this
        comment exists to keep.

        ## The precedence, which is Ardour's

        The override is read before the gate, before the rule, before the
        transport and before the arm. That is `Route::monitoring_state()`'s own
        order at commit `b38ef9be`: a null guard, then the per route explicit
        request, whose branch is at `route.cc:6629` and whose **return** is at
        `:6641`, then a session wide `MonitorChoice`, which also returns, and only at `:6667-6673` are the
        session's record state, the transport, `auto_input` and the arm read at
        all.

        Two things follow from reading it rather than assuming it. An explicit
        choice of Disk in Ardour silences the input **while the track is
        actively recording**, reachable by one click, which settles the cell
        most likely to be got wrong here: `never` means never, including under
        a running take. And Ardour's layering is three deep rather than two,
        with the per route choice and the session choice being the **same type
        with the same four values**, differing only in which wins. That is the
        argument for this enum having a deferring value and the same vocabulary
        as the gate, and it is a stronger precedent than a guess would have
        produced.

        ## What it deliberately does not outrank

        `Insert::hasInput`. Nothing in here may make a socket audible that the
        device does not have, and the override is not an exception, which is
        why that test stays in front of everything in both predicates below.

        Ardour makes the opposite choice and it looks like an oversight rather
        than a design: its explicit path skips `get_input_monitoring_state()`
        altogether, so an explicit `MonitorInput` yields software monitoring
        even under `HardwareMonitoring` or `ExternalMonitoring`, where the
        automatic path yields silence (`audio_track.cc:191-203`). The lesson
        taken from it is concrete rather than critical: an override that
        defeats a gate also defeats whatever sanity check lives behind that
        gate, so the check that must survive has to sit in front of the
        override and not behind it.

        ## Numbered, and the first entry is the safe one

        Ordered so that the first entry is what is safe to fall back to, which
        every other choice list in this project does: `automatic` is both the
        default and the answer that changes nothing, so a project saved before
        this existed, or one whose stored value is unreadable, monitors exactly
        as it always has. Ardour reaches the same place from the other
        direction, with `MonitorAuto = 0` as the shipped default of a new route
        twice over: the constructor's member init (`monitor_control.cc:33`) and
        the fallback in `set_state` when the property is absent (`:59-61`).
        Twice and not the three times this claimed at first. The third citation
        was `parameter_descriptor.cc:214`, which is `lower = MonitorAuto`, the
        bottom of the automation range rather than a default. An audit found
        it.

        **Deliberately not given bit semantics, and Ardour has a comment in its
        own loader explaining why.** It writes both a name and a number for the
        per route choice and reads the number, because `MonitorCue` is the OR of
        the other two bits, so its bitfield name serialiser collapses every
        nonzero value to `MonitorCue` (`route.cc:3394-3400`, with that comment,
        and `enums.cc:366-370`). The moment one value of an enum is the OR of
        two others, a named form stops round-tripping. These three are plain
        ordinals and nothing here ORs them.

        **And not named `off`**, which is the obvious word for it and is taken:
        `Choice::off` is the gate. Two `off`s in one feature, one global and one
        per insert, is the same hazard as two adjacent interchangeable `bool`
        members, in the vocabulary rather than in the struct, and this header
        already carries an audit finding of that shape at `Capture` below.
        `never` against `off` at least differs in the word.
    */
    enum class Override
    {
        /** Follow the gate and the rule, which is what every insert did
            before this existed. */
        automatic = 0,

        /** Hear this input, whatever the gate, the rule, the transport and the
            arm say. Still subject to there being an input.

            Two references, and each covers a different half of that, which is
            worth separating because the first version cited one of them for
            both. Logic's wording is about the arm and the automatic rule: "the
            Record Enable button and the auto input monitoring feature do not
            affect software monitoring", and "This works when Logic Pro is
            stopped or playing." It says nothing about a studio wide monitoring
            switch, and an audit was right that it was being stretched to cover
            one.

            What covers the gate is Ardour, read as bytes rather than from a
            manual. It has a **session wide** `MonitorChoice` of the same type
            and the same four values as the per route one
            (`session_configuration_vars.inc.h:44`), and
            `Route::monitoring_state()` reads the per route choice first and
            returns, so the session wide one at `route.cc:6649` is never
            reached. A per strip answer beating the project wide one is
            therefore the published behaviour of the one reference that
            publishes a model of this at all. */
        always = 1,

        /** Never hear this input, whatever anything says, including under a
            running take. Reaper's `I_RECMON = 0`, and Ardour's Disk button for
            the input half of it. */
        never = 2
    };

    inline constexpr int numOverrides = 3;

    /** What an insert that has never been told starts on, and what an
        unreadable stored value falls back to. The answer that changes
        nothing. */
    inline constexpr Override defaultOverride = Override::automatic;

    //==========================================================================
    /** Whether this insert's own arrangement is heard underneath a live input
        that is being monitored.

        Every enum above this one is about the input. This one is about the
        other half, and until it existed the studio had no answer at all: a
        monitored input is **added** to its insert and the insert's own clips
        go on playing, so punching in on a guitar part means hearing the
        previous take and the guitar at once, for the whole record pass, since
        this studio begins the recorder before the transport rolls and ends it
        after it stops.

        ## The five references disagree, and that is why this is a choice

        This is the one question in this header where reading the primary
        sources did not produce a majority to follow. It produced a split, and
        the split is on the central question rather than at an edge.

        | Reference | The track's own playback under a monitored input |
        |---|---|
        | Ardour | **Switched off.** `MonitorState` is one decision over the input and the disk together, and the disk gain goes to zero unless the `MonitoringDisk` bit is set (`disk_reader.cc:330`) |
        | Pro Tools | **Switched off**, in four phases around the punch, quoted in full in the punch section above |
        | Cubase / Nuendo | **Summed**, stated flatly: "If you use monitoring via Nuendo, the input signal is mixed with the audio playback." Its four Auto Monitoring modes gate the input only |
        | Logic Pro | **Summed**: "When Auto Input Monitoring is off, you hear the track's regions and its input signal during playback." The control gates the input and never the regions |
        | Reaper | **Switched off, with a per track option to sum**, which is this control. Whether that option ships on or off is not published: see the note on defaults below, which an audit asked for after this row asserted a default the later paragraph disclaims |

        **So what this studio did before this enum existed is not a fault by
        every reference's standard: it is exactly what Cubase documents and
        exactly what Logic documents.** It is wrong by two of five. That is why
        this is a choice rather than a fix, and why `heard` is the default: a
        two to two split with the fifth reference shipping a switch is not a
        mandate, and the honest resolution of a genuine disagreement is to
        offer both and change nothing for anybody who does not ask.

        ## This one is borrowed rather than synthesised, and the name is the
        ## reference's own

        `Override` above had to be invented because no reference ships that
        shape. This is the opposite case. Reaper ships precisely this control:
        per track, two valued, and orthogonal to the monitoring rule, which is
        the shape this engine already has for the override against the project
        rule. User Guide 7.26 section 3.16 names it and gives the whole table
        in one sentence:

            "The record button context menu includes the option **Monitor
            track media when recording**. If you enable this when punching in,
            say, a guitar or vocals, regular Monitor Input will cause you to
            hear both the existing and the new material right up to the punch,
            and during the punch. Monitor Input (tape auto style) will monitor
            only the existing materials up to the punch, but both existing and
            new during the punch."

        And the ReaScript API reference gives the machine readable form, which
        is the half that settles the shape: `I_RECMONITEMS : int * : monitor
        items while recording, 0=off, 1=on`, a per track integer sitting beside
        `I_RECMON`, which is the monitoring rule. Two separate per track
        integers, neither folded into the other.

        Named `Media` after Reaper's own word for the thing being gated, which
        is also the one word that is not already taken on this strip. "Disk" is
        Ardour's and is a lie here, because nothing in this engine reads a
        clip off a disk during playback. "Playback" collides with the
        transport. "Track" collides with the playlist's own tracks, which are
        not inserts.

        ## What is gated, exactly, and what is not

        The playlist's audio clips on that insert, and nothing else.

        An instrument channel folded into the same insert is **not** gated, and
        that is a decision rather than an oversight. The arrangement's audio on
        a strip is what a player is recording over, which is the thing in the
        way; an instrument that happens to fold into the same insert is a
        different source, and silencing somebody's synth because a microphone
        on the same strip went live would be a surprise nobody asked for.
        Ardour draws the line in the same place by construction, since what it
        gates is the disk reader rather than the route.

        ## It is a switch, so nothing goes silent

        Under `silenced` the input and the arrangement are exactly
        complementary: whenever one is audible the other is not, and whenever
        the input is not audible the arrangement is. That is the property the
        test asserts over the whole state space, and it is what makes this safe
        to hand somebody. A strip with nothing plugged in plays back; a strip
        whose override says `never` plays back; under `Rule::tapeMachine` the
        arrangement is heard during playback and gated once the pass starts,
        which is Avid's four phases as far as this engine can see them.

        **The one way to silence an insert with these two controls is to ask
        for it**, by setting the override to `never` on a strip you are
        recording while the rest of the mixer plays: then the input is refused
        and the arrangement is heard, which is still not silence.

        That is a property of this table and the engine has one window it does
        not cover, which is said here rather than left as an absolute an audit
        can take apart. `mixMonitorInput` fades its monitor out, swaps the
        channels at silence and fades back in whenever the chosen input
        changes, and this gate follows the decision rather than that level, on
        purpose: following the level would bring the arrangement back for those
        few milliseconds and take it away again, which is a flutter rather than
        a fade. So for about ten milliseconds after somebody changes a strip's
        input while monitoring it, that strip is quiet on both counts. The
        alternative is worse and the window is a tenth of the time it takes to
        notice.

        ## No ramp lives in here, and no reference publishes one

        The gate has to fade rather than switch, and the figure is the studio's
        own rather than borrowed, which is said plainly because `CLAUDE.md`
        asks for exactly that where no standard exists. Nobody publishes a
        length for gating a track's own playback. Ardour has three different
        constants for three neighbouring jobs, none of them this one: its disk
        declick is a one pole with a 5.0 ms time constant held in four sample
        steps and snapped at -100 dB after about 58 ms
        (`disk_reader.cc:1679-1684`), its main outs mute for
        `MonitoringSilence` is a per sample one pole at 25 Hz, about 73 ms
        (`amp.cc:204`), and its loop boundary fade is linear over 31.3 ms
        (`disk_reader.cc:2001`).

        So the engine uses `GainRamp::levelSeconds`, which is what every other
        gain in this mixer travels at. **The near coincidence with Ardour's
        5 ms is a trap and not a confirmation**: one is a linear slew that
        arrives in 5 ms and the other is a time constant that is 63 per cent of
        the way there at 5 ms. This header already makes that distinction
        elsewhere and it is the same distinction.

        One consequence worth recording so that nobody later removes it
        thinking it is sloppy. The arrangement falls over the same 5 ms that
        the monitor ramp rises, so for those 5 ms both are audible. **That
        overlap is the right behaviour and Ardour goes out of its way to get
        it**: at `disk_reader.cc:386-394` it ORs the `MonitoringDisk` bit back
        in for the length of its fade, through a deliberately non committing
        ringbuffer read (`:475-491`), so that a punch in plays the input with
        the old take falling away underneath rather than cutting between them.
        Here it falls out of two independent ramps and costs nothing.

        ## Numbered, and the first entry is the safe one

        `heard` is first, is the default, and is what every project saved
        before this existed was doing, so no saved mix moves and an unreadable
        value changes nothing. That is the same argument `SendTap::defaultTap`
        makes, and it is the stronger form of it: there the default merely
        agreed with every reference, and here the default is also the only
        value that cannot take something away from somebody who never opened
        the menu.

        Reaper's own default for this is **not published**: it is absent from
        the User Guide 7.26 and from Cockos' wiki page on the audio recording
        preferences, which is a stub. So the default here is argued from this
        studio rather than claimed from Reaper, which is said rather than
        papered over.

        ## No graph update, and this time for a reason that cannot age

        `Override` needed `updateLatency` called for it, and the "Latency"
        section above carries the correction of a sentence that had claimed
        otherwise. This one does not, and the reason is structural rather than
        a property of the current table: **the compensation exemption is about
        the input, and this enum cannot change whether an input is audible.**
        `playbackAudible` reads `inputAudible` and never the other way round,
        so `mayBeAudible` cannot depend on a `Media` it is not passed. A
        version of this that did change the input's audibility would have to
        take the graph lock, which is why it is written this way round.
    */
    enum class Media
    {
        /** The arrangement plays underneath a monitored input. Cubase's and
            Logic's documented behaviour, Reaper's `I_RECMONITEMS = 1`, and
            what this studio has always done. */
        heard = 0,

        /** The arrangement is silent on this insert while its input is
            audible. Ardour's and Pro Tools' behaviour, and Reaper's
            `I_RECMONITEMS = 0`. */
        silenced = 1
    };

    inline constexpr int numMedia = 2;

    /** What an insert that has never been told starts on. The value that
        changes nothing. */
    inline constexpr Media defaultMedia = Media::heard;

    //==========================================================================
    /** What the transport is doing, latched once per block.

        Its own type rather than a loose bool so that it cannot be swapped
        with the insert's own state at a call site. That is not a
        hypothetical: the flags handed to `setSoloSettings` were documented in
        the wrong order for a while, and an audit is what found it.

        There is no `recording` member, and that is the divergence from Ardour
        worth knowing about. Ardour's rolling and not recording row is decided
        by `session_rec`, the session's own record state (`route.cc:6715`),
        while here the question is asked of the insert's own recorder instead.
        The engines differ in the underlying fact rather than in the intent:
        arming a track mid pass in Ardour starts capturing it, and arming a
        strip mid pass here does not, because the recorders are all begun once
        in `startAudioRecording`. So "is this strip being recorded" is
        answered here by the thing that knows, which is the recorder, and
        `mixMonitorInput` had already chosen that discipline for the same
        reason: "This insert's own recorder, not the instrument one."

        It also disposes of the count-in without a special case. The recorders
        begin before the transport rolls, so an armed strip is monitored
        through the count, which is also Ardour's answer inside its record
        pre-roll window (`route.cc:6727`): the player needs to hear themselves
        coming in.

        One consequence of asking the recorder, worth knowing before it is
        reported as a fault. A record pass that captures no audio input, which
        is the MIDI record modes and the one that bounces an instrument's own
        output, begins no input recorder at all. So under either transport
        aware rule a wired, armed strip is silent for the whole of such a
        pass, because nothing is recording that strip and the rules say the
        arrangement alone in that case. It is the rules being consistent
        rather than an exception, and `Choice::always` is the answer for
        somebody who wants to play along to a MIDI take.
    */
    struct Transport
    {
        /** The transport is moving, whether or not anything is being
            recorded. True through a count-in. */
        bool rolling = false;
    };

    //==========================================================================
    /** What one insert is doing about recording.

        One value rather than the two flags this started as, armed and
        capturing, and the reason is a mutation an audit found rather than
        tidiness. Two adjacent `bool` members, filled from two adjacent arrays
        of atomics in one aggregate initialiser, can be exchanged at the call
        site without changing a type, and exchanging them turns both new rules
        back into the old behaviour: the gate is symmetric, `whileArmed`
        ignores both, and the other two then answer on the arm. The menu would
        still offer three rules, nothing would error, and the whole table
        could still be tested cell by cell and pass, because the swap is in
        the engine and not in here.

        One value cannot be swapped with itself. Deliberately carrying no
        numbers of its own, unlike `Rule` below: nothing stores a capture
        state or compares one for order, because it is worked out again from
        the arm and the recorder on every block, so a number here would be a
        number nothing depends on and a reader would have to find that out
        for themselves.

        It also says something the pair could not: these are three states
        rather than four,
        because being armed and being recorded are not independent. A recorder
        is begun only for a strip that was armed, and an arm cleared under a
        running take leaves `recording` without `armed`, which is a state the
        engine deliberately keeps monitoring.
    */
    enum class Capture
    {
        /** Not armed, and nothing capturing it. */
        idle,

        /** Armed to record, with no take running. */
        armed,

        /** This insert's recorder is running, which is this engine's answer
            to "is this strip being recorded". Note what it does not mean:
            see the punch section above. */
        recording
    };

    /** One insert's own state, as the monitoring decision needs it. */
    struct Insert
    {
        /** This insert has an input that resolves to channels the device
            really has. Nothing else in here can make an input audible
            without it, which is why it is first: the question "is this
            audible" has to be answerable as no for a strip with nothing
            plugged into it, under every rule. */
        bool hasInput = false;

        /** What it is doing about recording. */
        Capture capture = Capture::idle;

        /** This insert's own answer, which outranks the gate, the rule, the
            transport and this struct's own `capture`. Last because it is read
            first: the fields are in the order somebody filling one in thinks
            about them, not in the order the decision uses them.

            Its own type, like `capture` and unlike the two `bool`s this struct
            started as, so there is nothing here a call site can exchange.
            `hasInput` is the only `bool` left and nothing else in the struct
            is one. */
        Override overrideChoice = Override::automatic;
    };

    //==========================================================================
    /** Whether this insert's live input should be heard.

        The whole decision in one place, so that the engine asks rather than
        decides and the table can be tested without a device, a project or a
        transport.
    */
    inline constexpr bool inputAudible (Choice choice, Rule rule,
                                       Transport transport, Insert insert) noexcept
    {
        // Nothing plugged in, or an assignment the device cannot satisfy.
        // Before everything else, and before the override in particular,
        // because no rule, no choice and no override may make a socket that is
        // not there audible. See the note on Ardour's explicit path skipping
        // its own monitoring model check: a check that must survive an
        // override goes in front of it.
        if (! insert.hasInput)
            return false;

        // The insert's own answer, ahead of the gate and the transport, which
        // is Ardour's order in Route::monitoring_state(): the explicit request
        // returns before the session choice, the transport, auto_input or the
        // arm is read. `never` therefore means never, including under a
        // running take, which is the cell this was most likely to get wrong
        // and the one Ardour reaches by one click on a recording track.
        switch (insert.overrideChoice)
        {
            case Override::never:  return false;
            case Override::always: return true;
            case Override::automatic: break;
        }

        // A value this header does not define, which only a bad cast can
        // produce, falls off that switch and lands here, which is the
        // `automatic` path. That is deliberate and it is the opposite of the
        // choice made for an unknown `Rule` below. An unknown rule cannot be
        // resolved into anything, so silence is the safe answer; an unknown
        // override has an obvious safe answer, which is the one that changes
        // nothing, and taking a player's input away over an integer nobody
        // recognises would be the guard defeating the feature it guards.
        switch (choice)
        {
            case Choice::off:    return false;
            case Choice::always: return true;
            case Choice::armed:  break;
        }

        // Idle covers both halves of "not asked to record": never armed, and
        // armed with nothing capturing. A take already running on a strip
        // whose arm was cleared under it is `recording` rather than idle, so
        // clearing an arm mid take does not deafen the player who is still
        // playing.
        if (insert.capture == Capture::idle)
            return false;

        const bool beingRecorded = insert.capture == Capture::recording;

        switch (rule)
        {
            case Rule::whileArmed:     return true;
            case Rule::whileRecording: return beingRecorded;

            // Stopped or recording, and silent during playback. The two terms
            // are the two halves of Steinberg's sentence and of Reaper's.
            case Rule::tapeMachine:    return beingRecorded || ! transport.rolling;
        }

        // A value this header does not define, which only a bad cast can
        // produce. Silence rather than the first rule's answer: an input the
        // studio cannot name the rule for should not be opened into whatever
        // the player is monitoring through, and `ruleFromStored` means a
        // loaded project never arrives here.
        return false;
    }

    //==========================================================================
    /** Whether this insert's own arrangement should be heard.

        Written in terms of `inputAudible` rather than beside it, and that is
        the whole design rather than a saving. Every input this decision has to
        answer to, the gate, the rule, the transport, the arm, the recorder and
        the per insert override, is already read by that function and read in
        an order three paragraphs of this header argue for. A second expression
        over the same six inputs would be a second place for them to be read in
        a different order, and the two would then disagree in exactly the cells
        nobody checks by hand. `mayBeAudible` is the precedent: it exists
        because the graph and the audio path answering the same question from
        two expressions is the fault this header was written to prevent.

        What falls out of it for free is worth naming, because it would have
        been real work to implement twice. Under `Rule::tapeMachine` the input
        is not audible while the transport rolls and nothing is recording, so
        the arrangement is heard; it becomes audible when the pass starts, so
        the arrangement is gated; and it closes again when the pass ends. That
        is Avid's four phase Auto Input Monitoring as closely as this engine
        can see it, and the gap is the one the punch section above describes in
        full: a pass here is the whole pass rather than the punch window, so
        the switch happens at the top of the take rather than at the punch
        point.

        And the override reaches this for the same free: a strip set to `never`
        is not monitored, so it plays back, under a running take and everything
        else. Ardour reaches the same cell by the same route, by returning from
        the per route choice before the record state is read.
    */
    inline constexpr bool playbackAudible (Choice choice, Rule rule,
                                           Transport transport, Insert insert,
                                           Media media) noexcept
    {
        // Tested for the value that gates rather than for the value that does
        // not, so that anything this header does not define, which only a bad
        // cast can produce, lands on `heard`. That is the opposite of the
        // choice `inputAudible` makes for an unknown `Rule` and the same one
        // it makes for an unknown `Override`, and the rule behind both is the
        // same: silence is the safe answer only where there is no obviously
        // safe answer. Here there is. `heard` is what every project did before
        // this enum existed, so an unreadable value leaves the arrangement
        // playing, and the alternative would be a strip that has gone quiet
        // under a microphone with nothing on screen to say why.
        if (media != Media::silenced)
            return true;

        // Exactly complementary, which is the property that makes this safe:
        // whenever the input is not audible the arrangement is, so nothing in
        // these two controls can produce a strip that is silent on both
        // counts. Enumerated over the whole state space in the test rather
        // than argued for here.
        return ! inputAudible (choice, rule, transport, insert);
    }

    //==========================================================================
    /** Whether this insert's live input could be heard at all, over only the
        things that change on the message thread.

        This is the compensation graph's question, and it is a different
        question from `inputAudible` above. The exemption of a monitored insert
        from delay compensation is recomputed by `updateLatency`, which runs
        under the graph lock on the message thread, and it must not depend on
        the arm, the recorder or the transport: those change without a graph
        update, so a graph that depended on them would be stale for most of its
        life. The section headed "Latency" at the top of this file has the
        trade in full.

        So this is `inputAudible` with the transport and the capture state
        assumed to be whatever would make the input audible: an
        over-approximation, true whenever `inputAudible` could become true
        later without anything telling the graph. **That relationship is the
        property this header exists to guarantee**, and it is what the test
        asserts over the whole state space:

            inputAudible (c, r, t, i)  implies  mayBeAudible (c, i.overrideChoice,
                                                              i.hasInput)

        An engine that opened an input on an insert the graph had not exempted
        would be the fault with no symptom. Nothing errors, nothing crackles,
        no meter moves: a player hears themselves through the full compensation
        delay of whatever plugins happen to be loaded elsewhere, which is the
        exact state the exemption exists to prevent, and the only clue is that
        the studio feels further away than it did yesterday. It is now one line
        of arithmetic in a header, over a state space small enough to enumerate
        whole, rather than two expressions in two files that have to be kept
        agreeing by hand.

        Taking three loose arguments rather than an `Insert`, on purpose. The
        two fields it would read are the two that `updateLatency` can honestly
        fill, and `capture` is not one of them: handed a whole `Insert`, that
        caller would have to put something in a field this function must never
        read, and a declared field nothing reaches is the failure this project
        keeps meeting. The three types are all different, so there is nothing
        to exchange.

        One asymmetry between the callers is deliberate and is worth stating
        here rather than only in the engine. `mixMonitorInput` passes
        `hasInput` as "this assignment resolved against the open device", while
        `updateLatency` passes it as "an assignment exists at all", which is
        the weaker test.

        How much weaker is smaller than the first version of this claimed, and
        the claim was wrong rather than loose. It said an assignment to input 7
        on a two input device is assigned and does not resolve. It does
        resolve: `InputSource::resolve` **clamps** to the channels the device
        has, so that strip is monitored from input 2, and `valid` comes back
        false for one reason only, which is a device with no input channels at
        all. An audit found it. The example mattered because it is the one a
        reader would use to judge how far apart the two readings are, and it
        pointed at a gap that does not exist.

        The direction is what the implication needs and it holds: resolving
        implies assigned, because `resolve` is only reached for an assigned
        choice at all, so the graph exempts a superset of what can be heard.
        That superset is the trade already documented at `updateLatency`.
        Narrowing it would make the graph depend on whether a device with
        inputs is open, which changes without a graph update.
    */
    inline constexpr bool mayBeAudible (Choice choice, Override overrideChoice,
                                        bool hasInput) noexcept
    {
        // In front of everything, for the same reason as above.
        if (! hasInput)
            return false;

        // The same order and the same fall-through-to-automatic as
        // `inputAudible`. It has to be the same: if these two disagreed about
        // what an unrecognised override means, the implication the whole
        // header rests on would fail for exactly the values nobody tests by
        // hand.
        switch (overrideChoice)
        {
            case Override::never:  return false;
            case Override::always: return true;
            case Override::automatic: break;
        }

        // Under `automatic`, every remaining path to audibility runs through
        // the gate, so the gate is the whole answer. `armed` is true here even
        // when nothing is armed: that is the over-approximation this function
        // is for, and it is also exactly what the engine did before the
        // override existed, so an insert on `automatic` keeps the compensation
        // behaviour it has always had.
        return choice != Choice::off;
    }

    //==========================================================================
    /** The number a project stores for a rule.

        Numbered rather than named, which is the choice `SendTap.h` made and
        for the same reason: the mixer settings saved in the same element are
        already small integers, and what protects a saved choice is the
        mapping being explicit rather than it being a string. The numbers are
        fixed for ever. A fourth rule takes 3.
    */
    inline constexpr int ruleToStored (Rule rule) noexcept
    {
        switch (rule)
        {
            case Rule::whileArmed:     return 0;
            case Rule::whileRecording: return 1;
            case Rule::tapeMachine:    return 2;
        }

        // The default's own number, written out rather than reached by
        // calling back into this function: a recursive fallback is one
        // changed default away from not terminating.
        return 0;
    }

    /** The rule a stored number means, falling back to the default for
        anything that is not one of them.

        Dropping an unreadable setting onto the rule that changes nothing is
        the same discipline the modulation matrix uses for an id nobody knows:
        a setting that is less than it was beats a setting that is wrong,
        because the second does not look broken.
    */
    inline constexpr Rule ruleFromStored (int stored) noexcept
    {
        switch (stored)
        {
            case 0:  return Rule::whileArmed;
            case 1:  return Rule::whileRecording;
            case 2:  return Rule::tapeMachine;
            default: return defaultRule;
        }
    }

    /** The rules in menu order, which is the order they are declared in. */
    inline constexpr Rule ruleAt (int index) noexcept
    {
        return ruleFromStored (index);
    }

    //==========================================================================
    /** The number a project stores for one insert's override.

        A separate mapping from the rule's, rather than one shared helper over
        two enums, because they are saved in different places and will grow
        apart: the rule is one attribute on the mixer element and this is one
        attribute per `INSERT`. The numbers are fixed for ever. A fourth value
        takes 3.
    */
    inline constexpr int overrideToStored (Override o) noexcept
    {
        switch (o)
        {
            case Override::automatic: return 0;
            case Override::always:    return 1;
            case Override::never:     return 2;
        }

        // The default's own number, written out rather than reached by calling
        // back into this function, for the reason `ruleToStored` gives: a
        // recursive fallback is one changed default away from not terminating.
        return 0;
    }

    /** The override a stored number means, falling back to the default for
        anything that is not one of them.

        The fallback matters more here than it does for the rule, because this
        one is per insert and a project has sixteen of them. An unreadable
        value becoming `never` would be a strip that has gone silent with
        nothing on screen to say why, and becoming `always` would be a live
        microphone in somebody's headphones that they did not ask for.
        `automatic` is neither: it is the behaviour every insert had before
        this existed.
    */
    inline constexpr Override overrideFromStored (int stored) noexcept
    {
        switch (stored)
        {
            case 0:  return Override::automatic;
            case 1:  return Override::always;
            case 2:  return Override::never;
            default: return defaultOverride;
        }
    }

    /** The overrides in menu order, which is the order they are declared in. */
    inline constexpr Override overrideAt (int index) noexcept
    {
        return overrideFromStored (index);
    }

    /** What the menu calls each override.

        Here rather than in the mixer, for the same reason the rule's names
        are: the words somebody reads and the behaviour they get both come out
        of this file and cannot drift apart.

        `automatic` is named after what it defers to rather than after itself,
        which is the one decision in these three strings. "Automatic" is the
        word three of the five references use, and it is the word that tells
        somebody nothing: the support question this control will generate is "I
        set the strip to always and it still does not work", and the answer to
        it is the project rule, so the label points at it. Naming a setting
        after the other setting that governs it is worth the extra words.
    */
    inline constexpr const char* overrideName (Override o) noexcept
    {
        switch (o)
        {
            case Override::automatic: return "Follow the project rule";
            case Override::always:    return "Always monitor this input";
            case Override::never:     return "Never monitor this input";
        }

        return "Follow the project rule";
    }

    /** The three or four characters a strip has room for, which is a different
        problem from the menu's.

        A strip is 66 pixels wide and this control sits in a 16 pixel row, so
        the menu's own words do not fit and an abbreviation of them would be
        read as a different control. These are deliberately all four characters
        so that the three states occupy the same space and none of them draws
        wider than the row: an audit on this strip has already measured a 12
        pixel font smeared into 13 pixels of text, and the width of the longest
        state is the thing that decides it.

        Two words are avoided and the second was nearly used. "off", because
        `Choice::off` is the gate, and somebody reading "off" on a strip has no
        way to tell which of the two settings it belongs to. And "mute",
        because this strip already has a mute button eight rows down: a second
        control reading "mute" would be understood as the first one, and the
        two do completely different things. "none" says no monitoring and
        collides with nothing on the strip.
    */
    inline constexpr const char* overrideShortName (Override o) noexcept
    {
        switch (o)
        {
            case Override::automatic: return "auto";
            case Override::always:    return "live";
            case Override::never:     return "none";
        }

        return "auto";
    }

    //==========================================================================
    /** The number a project stores for one insert's media setting.

        Its own mapping rather than a shared helper over three enums, for the
        reason `overrideToStored` gives: they are saved in different places and
        will grow apart. The numbers are fixed for ever and a third value takes
        2.

        They are also Reaper's own numbers, which is a coincidence worth not
        relying on: `I_RECMONITEMS` is 0 off and 1 on, where off is the gate,
        so Reaper's 0 is this enum's 1. Nothing here reads a Reaper project and
        nothing should be tempted to by a number that looks familiar.
    */
    inline constexpr int mediaToStored (Media media) noexcept
    {
        switch (media)
        {
            case Media::heard:    return 0;
            case Media::silenced: return 1;
        }

        // The default's own number, written out rather than reached by
        // calling back into this function, for the reason `ruleToStored`
        // gives: a recursive fallback is one changed default away from not
        // terminating.
        return 0;
    }

    /** The media setting a stored number means, falling back to the default
        for anything that is not one of them.

        Falling back to `heard` is the same discipline as everywhere else in
        this header and the consequence is the mildest of the three: an
        unreadable value leaves the arrangement playing under a monitored
        input, which is what every project did before this existed. Falling
        back the other way would silence a strip's playback over an integer
        nobody recognises.
    */
    inline constexpr Media mediaFromStored (int stored) noexcept
    {
        switch (stored)
        {
            case 0:  return Media::heard;
            case 1:  return Media::silenced;
            default: return defaultMedia;
        }
    }

    /** The media settings in menu order, which is the order they are declared
        in. */
    inline constexpr Media mediaAt (int index) noexcept
    {
        return mediaFromStored (index);
    }

    /** What the menu calls each media setting.

        Here rather than in the mixer, for the reason the other two name
        functions give: the words somebody reads and the behaviour they get
        both come out of this file and cannot drift apart.

        Named after what is heard rather than after the control, which is the
        one decision in these two strings. Reaper's own label, "Monitor track
        media when recording", is a checkbox and reads as a single thing that
        is on or off; these are two menu items that have to be readable side by
        side, and "track media" is Reaper's vocabulary rather than this
        studio's, which calls the thing on a strip the arrangement.

        **Both say the word "monitor", and the first version of this comment
        claimed neither did.** The hazard it named is real: the sibling items
        in the same menu are "Always monitor this input" and "Never monitor
        this input", so a third item using that word loosely would be read as
        a fourth override. What actually keeps these two apart is not avoiding
        the word, it is that in both of them the **arrangement** is the subject
        and the input is what it happens under, where in the override items the
        input is the subject. "Monitor" appears only as a modifier of the
        input, never as the verb the item is about.

        That is the rule, and it is what `theMediaNames` asserts: every one of
        these strings names the arrangement, and none of them begins with the
        word. The first version of that check asserted something weaker which
        both strings happened to satisfy, which is a test written to the code
        rather than to the claim. An audit found the comment and the check
        disagreeing with each other and with the strings.
    */
    inline constexpr const char* mediaName (Media media) noexcept
    {
        switch (media)
        {
            case Media::heard:    return "Play the arrangement under a monitored input";
            case Media::silenced: return "Silence the arrangement while monitoring this input";
        }

        return "Play the arrangement under a monitored input";
    }

    /** What the menu calls each rule.

        Here rather than in the mixer so that the words somebody reads and the
        behaviour they get cannot drift apart: both come out of this file.

        Named after what they do rather than after any product. "Tape machine"
        is the exception and it is not a product name: it is what the machines
        these rules come from actually were, and Steinberg and Reaper both
        reached for the same word independently.
    */
    inline constexpr const char* name (Rule rule) noexcept
    {
        switch (rule)
        {
            case Rule::whileArmed:     return "Monitor whenever a strip is armed";
            case Rule::whileRecording: return "Monitor only while recording";
            case Rule::tapeMachine:    return "Monitor like a tape machine: stopped and recording, not during playback";
        }

        return "Monitor whenever a strip is armed";
    }
}
