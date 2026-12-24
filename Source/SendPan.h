#pragma once

#include <algorithm>
#include <cmath>

#include "PanLaw.h"
#include "SendTap.h"

/**
    WHERE A SEND SITS IN THE STEREO FIELD

    An aux send is a copy of a strip, and until this header existed the copy
    went wherever the strip's own pan control had put it. A guitar panned hard
    left reached the reverb hard left, and there was no way to place the wet
    return anywhere else. This is the control that separates the two, and the
    link that keeps them together by default.

    WHAT THE REFERENCES SHIP

    Four studios were read for this and they agree on the feature and disagree
    on nearly everything about it. Ardour was read from its source at `master`
    `1d4d45a0`, which is exact. The other three could not be reached from the
    sandbox this was written in and were read through a tool that reports a
    manual's wording rather than transcribing it, so their wordings below are
    reported rather than verified character by character. `Research/BACKLOG.md`
    carries that limitation at length.

    - **Ardour ships the link on**, and is the only sourced default anywhere:
      `CONFIG_VARIABLE (bool, link_send_and_route_panner,
      "link-send-and-route-panner", true)`, in
      `libs/ardour/ardour/rc_configuration_vars.inc.h:152`. The preference's
      label says "by default", and it means it: the global is read once in the
      `PannerShell` constructor and the state is per send and saved per send
      afterwards.
    - **What Ardour links is the control object**, not the panner and not the
      output. A send role `PannerShell` holds two `Pannable`s and hands out one
      of them, `_panlinked ? _pannable_route : _pannable_internal`
      (`panner_shell.h:71`), where the route's own `Pannable` was passed in at
      construction (`route.cc:3655`). So a linked send has its own panner
      computing its own gains from the strip's position.
    - **Ardour's link is therefore bidirectional, and it is alone in that.**
      Moving the send's knob moves the strip's pan, and the widget stays live:
      `stereo_panner.cc:298` consults `is_linked_to_route()` to choose a fill
      colour and nothing else. Pro Tools' FMP button is a one way follow that
      disables the send's own controls, Logic's Independent Pan is a one way
      follow with a separate "Copy Pan to Send" command for a snapshot, and
      Cubase's Link Panners makes "the send panners follow the channel's pan".
      Three of four follow rather than share, which is the direction taken
      here: a knob that silently moves another knob is a surprise.
    - **Reaper has no link at all.** A send carries volume and pan faders and
      nothing in the routing or grouping chapters relates the one to the other.
      So an unconditionally independent send pan is shipped behaviour in a
      major studio rather than an omission, which is worth knowing before
      treating the link as something a mixer must have.

    WHAT A STEREO SEND IS: A BALANCE CONTROL, NOT A CONSTANT POWER PANNER

    Every reference that can be read on it agrees. Ardour picks a panner from
    the path's own channel counts and takes the highest priority exact match
    (`panner_manager.cc:169-203`): for two in and two out that is "Stereo
    Balance" at priority 25, ahead of "Equal Power Stereo" at 20
    (`panner_balance.cc:59-66`, `panner_2in2out.cc:61-68`). Cubase documents
    its Stereo Balance Panner as activated by default, and Reaper's default pan
    mode is "Stereo balance/mono pan". Constant power is for the mono to stereo
    case alone.

    Which is a question `PanLaw.h` already answers for this studio, per insert,
    with the sources for both modes and for every law. So this header asks it
    rather than answering it again, and **the mode and the law are the strip's**:
    a send is a copy of the same source material, and what that material is, a
    mono signal to place or a stereo recording to balance, cannot differ
    between the strip and a copy of it. Only the position is the send's own.
    Logic links "pan type and position" together for the same reason; this
    links the type always and the position by choice.

    THE DECISION THIS ENGINE HAD TO TAKE FOR ITSELF

    In Ardour, Pro Tools, Cubase and Reaper the strip's pan sits at the END of
    the strip and a send is tapped BEFORE it, so a send's panner is the only
    panner in its path. In Ardour that is structural: the route's pan lives
    inside the `_main_outs` `Delivery`, which `route.cc:876` keeps last in the
    processor list.

    This engine is the other way round. `processInsert` applies solo, the fader
    and the pan as one pair of gains per sample, and `routeSends` copies out of
    the result, which is exactly why `SendTap.h` can say this studio's post
    fader send is Reaper's "Post-Fader (Post Pan)" in its own sense. A panner
    applied on top of that copy would apply a law TWICE, and for a balance
    control that is `(1 + 2 p_strip)` times `(1 + 2 p_send)` on a leg, which is
    not what any of the four products does.

    So the pan became a stage of the send's own, and every send now reads a
    copy that has no pan in it: the pre fader copy at the pre fader tap, and a
    new post fader, pre pan copy at the post fader tap. What the link decides is
    only which position that stage uses.

    - **Following the strip** means the stage reproduces what the send carried
      before this control existed. At the post fader tap that is the strip's own
      pan pair, so a linked send tracks the strip sample for sample: both ramps
      start together, share a target and travel at one step. At the pre fader
      tap it is unity, because a pre fader send here has never carried the pan
      and `SendTap.h` names that asymmetry as deliberate.
    - **Its own position** means the stage uses the send's position under the
      strip's mode and law.

    **The property the whole design rests on**, and the one the test pins: an
    unlinked send whose position equals the strip's comes out identical to a
    linked one, bit for bit. That is what says the law is applied once rather
    than twice, and it is the check a double application cannot pass.

    UNITY IS NOT CENTRE, AND THAT IS WHY THIS RETURNS GAINS

    A linked pre fader send wants the pair it had before, which is unity. It
    does NOT want the pair a centred position gives, because those are only the
    same thing under some of the laws `PanLaw.h` offers: a compensated law
    divides by its own centre gain and so is unity at centre, and an
    uncompensated one is 3 dB down on both legs there. Resolving to a position
    and panning it would therefore have dropped every linked pre fader send by
    3 dB the moment somebody chose an uncompensated law, on a strip whose own
    output was untouched. So this returns the gain pair and never a position.

    NO LATENCY, AND IT MUST NOT REACH THE COMPENSATION GRAPH

    A pair of gains is instantaneous. Confirmed negatively from the one source
    that can be read: nothing in Ardour's `libs/panners` or `panner_shell.cc`
    mentions latency at all, and `Send::signal_latency` depends only on the
    send's own delay line figures. One subtlety worth carrying if a send pan is
    ever automated: `InternalSend::run` reads the panner's automation at
    `start_sample + latency`, where that latency is the send's thru delay. The
    gains are instantaneous; the position they are computed from is not.
*/
namespace SendPan
{
    /** Centre, in the same -1 to 1 the rest of this studio's pans use. */
    inline constexpr double centre = 0.0;

    /** One send's pan.

        Value initialised IS the default, which is the discipline the sends'
        tap already follows in the engine: a default constructed `Control` is a
        send that follows the strip from centre, which is what every send in
        every saved project did before this existed. That is why the flag is
        stored as "has its own panner" rather than as "linked": a `bool` array
        in the engine value initialises to false, and false has to mean the old
        behaviour. */
    struct Control
    {
        double position  = centre;
        bool   ownPanner = false;
    };

    /** Whether this send takes its position from the strip. Written out rather
        than spelled `! ownPanner` at each site, because it is the sentence the
        references are about. */
    inline bool followsStrip (const Control& c) noexcept  { return ! c.ownPanner; }

    /** The pair that changes nothing: what a send with no panner at all
        applies, and what a linked pre fader send applies. */
    inline PanLaw::Gains unity() noexcept  { return { 1.0, 1.0 }; }

    /** A position fit to compute gains from.

        A project file is text somebody can type into, and `Preferences.h` sets
        out this studio's rule for one: a stored number has to pass a bound
        before it reaches arithmetic. A NaN is the case that matters, because it
        survives every comparison in a clamp and then multiplies a buffer to
        silence with nothing to say where it came from. It resolves to centre,
        which is the null value for a pan: see the open question in
        `Research/BACKLOG.md` about the loader's other numeric attributes, which
        this one deliberately does not wait for.

        `PanLaw::gains` guards its own argument the same way. This is here so
        that what a send stores can be checked without going through a pan law,
        and so that the engine can store something already sound. */
    inline double sanitise (double position) noexcept
    {
        if (std::isnan (position))
            return centre;

        return std::clamp (position, -1.0, 1.0);
    }

    /** Whether a pan stage does nothing at all, so the mixing loop can leave
        it out.

        Two cases reach it, and an audit corrected the first version of this
        paragraph for claiming more: a linked PRE fader send, which is exactly
        unity under every mode and law, and a linked send on a strip whose pan
        is centred, which is unity under a balance control and under a
        compensated panner law. A linked POST fader send on an off centre strip
        is not transparent, and the post fader tap is the default, so the skip
        is not "every send in every project saved before this existed": it is
        every send whose strip is centred, plus every pre fader one.

        Compared against one rather than against a tolerance, because the
        question is whether the multiply can be skipped and only an exact one
        can. A gain a rounding step away from unity is a multiply that has to
        happen, which is the same discipline `StereoWidth::isUnity` applies next
        door.

        It is asked of the gains rather than of the `Control`, because a send
        that follows a panned strip has a `Control` at centre and a stage that
        is doing something, and asking the control would have skipped it. */
    inline bool isTransparent (PanLaw::Gains g) noexcept
    {
        return g.left == 1.0 && g.right == 1.0;
    }

    /** Whether a position is usable as it stands, which is what the loader asks
        before deciding whether it had to correct anything. */
    inline bool isSound (double position) noexcept
    {
        return ! std::isnan (position) && position >= -1.0 && position <= 1.0;
    }

    /** THE PAIR OF GAINS A SEND'S PAN STAGE APPLIES, on top of its level, to a
        copy that has no pan in it.

        `stripPan` is the pair the strip's own pan control is applying this
        block, which the engine already works out once per insert for its own
        gains. It is passed in rather than recomputed from a position so that a
        linked post fader send is identical to the strip down to the last bit
        rather than merely equal to it in exact arithmetic: one `PanLaw::gains`
        call per insert per block, and both users read its answer.

        The tap is asked only through `SendTap::carriesPan`, which is the one
        question that decides what following the strip means, and asking it
        there rather than here is what keeps the two headers from disagreeing
        about which tap the pan belongs to. */
    inline PanLaw::Gains target (const Control& c, SendTap::Tap tap,
                                 PanLaw::Gains stripPan,
                                 PanLaw::Mode mode, PanLaw::Law law) noexcept
    {
        if (c.ownPanner)
            return PanLaw::gains (mode, law, sanitise (c.position));

        // Following the strip means reproducing what this tap carried before
        // the stage existed, and the two taps carried different things. See
        // SendTap.h, which names the asymmetry as deliberate and says why:
        // the post fader copy came out of the panned buffer and the pre fader
        // copy came out of the one before it.
        return SendTap::carriesPan (tap) ? stripPan : unity();
    }

    /** Whether the post fader, pre pan copy has to be taken this block.

        The mirror of `SendTap::preFaderCopyWantedBeforeRouting`, and it is
        written as its own function for the same reason that one is: the engine
        asks it in two places, which are not asking the same question, and
        neither of them can be compiled where this is being written.

        The three terms are the three taps a send can be reading inside one
        block: the one it is on, the one `routeSends` still has latched, and the
        one a crossfade is still mixing away from. A send reads the pre pan copy
        at every tap that is not the pre fader one, whether it is linked or not,
        because the pan became a stage rather than something a buffer carries. */
    inline bool prePanCopyWanted (SendTap::Tap tap, SendTap::Tap activeTap,
                                  double fade, SendTap::Tap fadeFrom) noexcept
    {
        return ! SendTap::sourceIsPreFader (tap)
            || ! SendTap::sourceIsPreFader (activeTap)
            || (fade > 0.0 && ! SendTap::sourceIsPreFader (fadeFrom));
    }

    //==========================================================================
    /** What a send's pan stage does to one sample on one side.

        Trivial on its own, and here so that the test can state the chain it is
        asserting about rather than reimplementing it: a send's output is its
        source, which carries no pan, times its level, times this pair. The
        order is the order the mixing loop multiplies in. */
    inline double sample (double source, double level, double panGain) noexcept
    {
        return source * level * panGain;
    }
}
