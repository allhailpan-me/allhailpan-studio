#pragma once
#include "SendTap.h"

/**
    WHETHER A SEND IS DELIVERING AT ALL

    A send already has a destination, a level, a tap point and a panner. This
    is the fifth control it needs and the only one that is a yes or a no: a
    switch that stops the send delivering while leaving the other four exactly
    where they were put. Pulling the level to nothing does the same thing to
    the bus and loses the level on the way, which is the whole reason the
    switch exists: a reverb set up over several minutes should be switchable
    off for a chorus and back on at the amount it was set to, not re-dialled.

    WHAT THE REFERENCES CALL IT, AND WHAT THEY MAKE IT DO. Three of the four
    that could be read call it an enable or a bypass rather than a mute, and
    all four make it a gain rather than a route removal.

    - Ardour has no "send mute" in it anywhere. The control is the ordinary
      processor LED, `Processor::enable` (`processor.h:115-119`), and what it
      reaches is `Delivery::target_gain` (`delivery.cc:672-679`), whose first
      line is `if (!_pending_active) { return GAIN_COEFF_ZERO; }`. Its manual
      puts the semantic in words, `include/aux-sends.html:107-113`: "When
      disabled, only silence will be delivered to the aux bus by this track."
    - Cubase's vocabulary is activate and bypass, Logic's is bypass, and
      Pro Tools is the one reference that says mute. All three of those were
      read from the vendor's own host but from an older or cut down manual
      than ships today, so they are reported rather than verified character by
      character. Reaper and Studio One could not be read at all from the
      sandbox this was written in, so nothing here rests on either.

    So this studio says off, and it is a gain of zero on the send's own copy.
    The send stays in the graph, keeps its level, its tap, its destination and
    its position, and the line it feeds keeps draining.

    IT SHIPS ON, which is `defaultEnabled` below and is two decisions agreeing.
    Ardour activates a new send (`route.cc:949-951`) and the parameter
    descriptor for its enable carries `normal = 1.f`
    (`parameter_descriptor.cc:69-73`); Cubase is the other way and makes you
    activate a slot by hand. The second decision is this project's own and is
    the stronger of the two: on is the only reading under which every project
    saved before this existed opens and sends identically, because the
    attribute is absent from all of them.

    THE SWITCH BEATS SOLO IN THE GAIN DIRECTION, AND IS NOT OUTSIDE SOLO IN THE
    OTHER. In Ardour the zero return is tested before any mute point, any solo
    and any isolate, so a disabled send is silent on a soloed strip, and there
    is no per send solo safe anywhere in it. The only per send exemption from a
    strip's own cut is the pre fader against post fader mute point, which this
    studio already models as `SoloGraph::Settings::muteAffectsPreFaderSends`
    and which `SendTap` already applies. `levelTarget` is ordered so that
    whatever the solo closure worked out arrives as `preFaderCutGain` and is
    never looked at while the switch is off.

    This heading used to end "it sits outside it", full stop, and an audit
    found that sentence with a real fault behind it. Solo reads a send in the
    OTHER direction, to decide what has to stay audible, and the switch was
    invisible to it. `deliveredLevel` below is where the two directions are
    reconciled, and the lesson is in the heading: a claim to sit outside
    something is worth checking in both directions before it is written down.

    **WHY THIS IS ONE GAIN AND NOT A SECOND RAMP, which is the whole of the
    implementation risk.** `AudioEngine::routeSends` already reduces a send to
    one ramped gain, `SendTap::levelTarget`, which folds the strip's cut into
    the pre fader branch and deliberately not into the post fader one. The
    switch folds into that same figure, exactly as `Delivery::target_gain`
    does: Ardour's comment on the line reads "main gain control: mute and
    bypass/enable", with a star for the multiply
    (`internal_send.cc:226-227`), and the send's level is a separate `Amp`
    afterwards. Quoted without its own comment delimiters on purpose: written
    out in full, the closing one ends this comment forty lines early and the
    opening one is a `-Wcomment` warning on every build. That is not a
    hypothetical. It was written out in full here first, nothing in the
    repository noticed because no file included this header yet, and it was
    found by the agent writing the test rather than by a compiler.

    A second ramp multiplied by the first would be wrong in a way this
    repository has already met once, in `SendTap::fadeSample`: two gains moving
    at once are not monotone and their product is neither trajectory. Going
    down together it is merely quick, half the time constant; the case that is
    not inaudible is opposite motion, a switch coming up while the level comes
    down, where the product departs from both intended paths mid ramp.

    Folding it in also means the switch inherits every piece of declick this
    path already has rather than needing its own, which is why this header is
    as small as it is. `routeSends` keeps mixing a send until its ramp has
    actually reached zero rather than stopping when the target does, and
    quotes Ardour's own statement of that rule, which appears identically on
    three of its classes (`delivery.cc:325-332`, `send.cc:245-253`): "we need
    to continue running until the gain has gone to zero". Then the flush pushes
    the tail of the fade out through the alignment line. So switching a send
    off fades it out at `GainRamp::levelSeconds`, which is a slew rate rather
    than a fade length: the time taken is proportional to the gain the send was
    sitting at, so 5 ms from unity, 15.8 ms from the top of a send's own travel
    and 1.3 ms from an ordinary reverb send at -12 dB. It keeps feeding the
    destination until the fade has drained, and switching it on fades it in
    from silence at the same rate.

    Ardour's own `XXX` is worth knowing here, because it is about the half of
    this that is easy to get wrong. `route.cc:6423-6432` says of the enable
    that "it is not exposed as a controllable. XXX: we should fix this (make it
    click-free, automatable enable-control)", and the one send enable Ardour
    does expose as a control, `SurroundSend`, is the one that clicks: its
    `target_gain` has no zero term and its `run` uses `check_active`
    (`surround_send.cc:89-102`), which is a hard cut on the next block. The LED
    on an aux send is click free and the control is not, so a reading of that
    comment alone would conclude the opposite of what the code does.

    **A SEND SWITCHED OFF IS STILL IN THE LATENCY GRAPH, at the delay it had,
    and this is the one place the studio departs from Ardour on purpose.**
    Ardour's `Send::signal_latency` returns 0 when the send is not active
    (`send.cc:151-161`), an inactive processor is left out of the route's
    latency sum (`route.cc:4849-4852`, with Ardour's own `// XXX` on exactly
    that line), and the toggle is wired straight to
    `Session::queue_latency_recompute` (`route.cc:3612`). What that moves is
    not the destination, which hands each feeding send its own alignment and
    so does not care how many sends feed it or whether they are on
    (`internal_return.cc:72-80`), but the **sending** route's own dry path, by
    the thru delay the send was holding.

    The switch here is a gain, so making it a topology change as well buys
    nothing audible and costs a realignment of the sending insert's dry path
    every time somebody clicks the button. CLAUDE.md names that as the
    calculation least able to announce that it is wrong. So nothing in this
    header produces or touches a destination, `AudioEngine::setSendEnabled`
    does not call `updateLatency`, and `LatencyGraph` is not told about any of
    this. That is a property asserted by the test rather than a convention to
    be trusted, because the symptom of getting it wrong is tracks sitting a few
    milliseconds apart with nothing erroring.
*/
namespace SendEnable
{
    /** What a send with no stored state is: delivering.

        Absent from every project written before format version 20, and on is
        the only value under which those projects open and send identically.
        Ardour agrees for its own reasons, which are in the header comment. */
    inline constexpr bool defaultEnabled = true;

    //==========================================================================
    /** The gain a send's own ramp should be heading for, switch included.

        This is the only composition point: both places that resolve a send's
        target, `AudioEngine::routeSends` and `AudioEngine::latchGainRamps`,
        come through here, and nothing in the engine calls
        `SendTap::levelTarget` directly any more. The second of those two is
        the export path, and a switch honoured in one and not the other is
        exactly the playback against export divergence CLAUDE.md puts first: a
        bounce would open with a switched off send at full level and ramp it
        down across the front of the file, which sounds like nothing in
        particular and is not what was heard.

        Two properties, and they are what the test is about rather than the
        line of arithmetic below.

        **Off is exactly zero, whatever the rest of the state says.** Not
        approximately, and not "the level times something small": the switch is
        tested first and returns a literal zero, so no level, no cut, no tap
        and no unreadable figure in any of them can make a switched off send
        deliver anything. That ordering is what makes the switch beat solo,
        since whatever `SoloGraph` worked out arrives here as `preFaderCutGain`
        and is never looked at.

        **On is bit identical to what this studio computed before the switch
        existed.** The whole of the enabled branch is a delegation, so there is
        no second reading of the level, no clamp and no rounding on the way
        through. That is what makes "every saved project opens and sends
        identically" a provable claim rather than an intention, and it is the
        reason this function delegates rather than reimplementing the two
        branches of `SendTap::levelTarget` with a factor in front. */
    inline double levelTarget (bool enabled, SendTap::Tap tap,
                               double sendLevel, double preFaderCutGain) noexcept
    {
        if (! enabled)
            return 0.0;

        return SendTap::levelTarget (tap, sendLevel, preFaderCutGain);
    }

    //==========================================================================
    /** The amount a send is actually delivering at, for anything that asks
        whether this send is a route rather than what gain to apply to it.

        **This exists because the first version of the switch did not have it,
        and the omission was audible.** `SoloGraph` decides what stays audible
        when something is soloed, and it counts a send as a route when its
        amount is above nothing: `SoloGraph::sendCarriesAudio`, whose own
        comment says it that way because "the amount at nothing is how somebody
        switches it off". That sentence was true when it was written, and this
        switch made it half true, so the studio had two ways to switch a send
        off that behaved oppositely under solo.

        Measured by an audit on the real `SoloGraph::compute`: a vocal on
        insert 3 sending to a reverb on insert 9, switched off at the button,
        then insert 9 soloed, left insert 3 at a gain of 1.0 and
        `soloedByOthers`, so soloing the reverb played the full level dry
        vocal and the vocal's own strip lit its solo indicator to explain why.
        Dragging the amount to nothing instead gave 0.0 and silence, which is
        what the user asked for both times.

        So the two ways are made indistinguishable to anything that asks, here,
        in one function, rather than by teaching every asker about the switch.
        That is the reason this is a function rather than an `enabled ? x : 0`
        at the one call site: the next thing to ask gets the right answer out
        of the field it was already reading.

        **It is deliberately not `levelTarget`.** This one must not fold in the
        strip's cut. `SoloGraph` is what works that cut out, so feeding it back
        in would be circular, and a muted strip's send is still a route: that
        is what the mute point is for, and
        `SoloGraph::Settings::muteAffectsPreFaderSends` is where it is decided.

        What `LatencyGraph` does with the switch is the opposite of this and is
        also deliberate, for the reason the header comment gives: a delay line
        on a copy that carries nothing is inaudible either way, whereas
        audibility is the only thing the solo closure decides. `SoloGraph.h`
        already records that same asymmetry about the amount. */
    inline float deliveredLevel (bool enabled, float sendLevel) noexcept
    {
        return enabled ? sendLevel : 0.0f;
    }

    //==========================================================================
    /** Whether a send has finished and can stop being mixed this block.

        `AudioEngine::routeSends` asks this, and it is here rather than spelled
        out there so that a test can pin the real condition instead of a copy
        of it. An audit found the copy: the test asserted a hand written
        replica of the engine's line, which would have gone on passing while
        describing a condition the engine no longer had. Same discipline and
        same reason as `SendTap::preFaderCopyWantedWhileRouting` and
        `SendPan::prePanCopyWanted`, which are the two predicates next door.

        **All three terms are load bearing, and each one left out is a
        different click, but they are not equally reachable and saying so is
        the point of this paragraph.**

        Skipping on the target alone would cut a send the moment somebody
        switched it off or pulled it down, with its ramp still at whatever it
        had reached. Ardour states that rule as a comment on three of its own
        classes (`delivery.cc:325-332`, `send.cc:245-253`,
        `internal_send.cc:218-219`): "we need to continue running until the
        gain has gone to zero".

        Skipping before the alignment line has drained would truncate whatever
        is still in flight at the far end of the compensation, which on a
        destination carrying a lookahead plugin that reports 4096 samples is 85
        milliseconds of a fade already heard to start.

        **The settled term is the one with a qualification on it, and the test
        found the qualification rather than the header.** Behind an alignment
        line of any length the settled term is redundant, because
        `routeSends` only counts the flush down on a block where the first two
        terms already hold, so a fade still in flight keeps resetting the line
        to its whole delay and the flush term alone holds the send in. Measured
        at a 4096 sample line: dropping the settled term changes nothing. It is
        load bearing exactly where the destination has no compensation at all,
        which is most reverb buses, and there it is the only thing holding the
        send in for the 5 ms of its fade. So it stays, and the first version of
        this paragraph, which implied all three were equally reachable, is
        corrected rather than quietly left.

        `settled` is asked of zero specifically rather than of the target. That
        cannot be told apart in the engine's reachable state, since
        `levelTarget` returns zero or something above it and `-0.0 == 0.0`, and
        the test says so in those words rather than claiming a check it does not
        have. It is written this way because a send travelling toward some
        other level has not finished at all, which is the question being
        asked. */
    inline bool finished (double target, bool rampSettledAtZero, int flush) noexcept
    {
        return target <= 0.0 && rampSettledAtZero && flush <= 0;
    }
}
