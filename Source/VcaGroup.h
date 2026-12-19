#pragma once
#include "FaderLaw.h"
#include <algorithm>
#include <cmath>

//==============================================================================
/** A VCA master: one fader that scales several strips without moving theirs.

    Pull the guitars down three decibels with one control and the balance set
    inside them is untouched, because nothing inside them was written. That
    sentence is the whole feature, and the reason it is a VCA rather than a
    route group is that it is the only model in which that sentence is true.

    ## What a VCA is, and what it is not

    A **route group** makes the members' own controls move. After a group move
    each member's stored gain is a different number than it was, and the group
    is only a gesture that writes several of them at once.

    A **VCA** adds a second, independent gain stage that multiplies what the
    member's own fader is already doing. The member's own control is never
    written at all.

    Avid state the structural half of it plainly: a VCA master "does not have
    inputs, outputs, inserts or sends". Ardour's `VCA` class returns null for
    every one of them. So **a VCA adds nothing whatever to the signal graph**:
    no node in the mixer pass, no routing, nothing for `updateLatency` to
    recompute, and no interaction with the rule that a send may only feed a
    higher numbered insert. In a studio whose own notes say the compensation
    graph is the calculation least able to announce that it is wrong, a feature
    that cannot reach it is worth a great deal.

    ## Why not a route group, which is what was going to be built

    This is a rejection with evidence behind it, kept here because the next
    person to want grouping will want to know why they are looking at this.

    **No manufacturer documents what a group move does when it pushes a member
    past the end of its travel.** Avid's, Steinberg's, PreSonus', Apple's,
    Harrison's and Lawo's own documentation are all silent on it, which was
    checked page by page rather than assumed.

    Ardour is the only readable reference implementation, and it gets it wrong.
    `GainControlGroup::set_group_value`, `libs/ardour/control_group.cc` at tag
    9.11, clamps the followers to the group's remaining headroom and then hands
    the dragged control the full unclamped request, two lines apart: line 361
    sets the primary to `val`, line 373 moves everything else by the clamped
    `factor`. Reproduced numerically while researching this: three members at
    0, +3 and +5 dB, drag the first to +4, and they land on +4.000, +4.021 and
    +6.021. Offsets of 0, +3 and +5 have become 0, +0.02 and +2.02, and
    dragging back to 0 gives 0.000, +0.021 and +2.021. **The offsets are gone
    for good.** That is the exact invariant Ardour's own manual states in words:
    "the difference of the gains remains the same".

    There is a second and inconsistent behaviour for a member already sitting
    on the rail, where the entire move including the dragged fader is refused,
    and `GainControl::inc_gain` resurrects a member sitting at silence to
    -120 dB under a comment its own author wrote as
    `// really?! what's the idea here?`.

    So a route group would have meant inventing this project's load bearing
    rule and shipping it as though it were established. A VCA has no rail to
    hit and no offset to lose, because it writes nothing. A route group is a
    user interface gesture over the same gains and can be built on top of this
    later.

    ## What the references agree on, and where they do not

    **Unanimous: a VCA sums in decibels, never in fader travel.** Cockos state
    it in words for REAPER, "VCA follow tracks will have their volume dBs added
    to that of the VCA lead track" (User Guide 7.26c, 5.16). PreSonus state it
    for Studio One, "maintaining the correct dB value relationships among the
    faders". Ardour says it in its own type system: `is_linear()` returns false
    for `GainAutomation`, so `ParameterDescriptor::compute_delta` returns a
    ratio rather than a difference, and the fader law appears nowhere in the
    group arithmetic at all.

    That is the fault this header exists to not commit. **This studio's fader
    has unity at three quarters of its travel and a +10 dB ceiling, so equal
    travel is emphatically not equal decibels.** An implementation written in
    travel would move everything together, print plausible numbers, and quietly
    drift the relationships somebody had set up every time the VCA was touched.
    Summing decibels is the same thing as multiplying gains, which is what
    `composite` does, and the test asserts the decibel differences rather than
    the travel differences for exactly this reason.

    Three places the references genuinely disagree, resolved here and recorded
    rather than papered over:

    - **Whether the VCA's position applies on assignment, or only its movement
      after it.** Cockos and Avid add the VCA's decibels, so a VCA sitting at
      -6 dB pulls a newly assigned strip down by 6 dB at once. Ardour instead
      snapshots the master's value at the moment of assignment, `_val_master`
      in `add_master`, and contributes only the ratio by which it has moved
      since, so assigning any Ardour VCA is inaudible wherever it sits.

      **This takes Cockos' and Avid's reading.** Ardour's makes the meaning of
      the control depend on when each member happened to join, which is a
      number a project file would have to store per member and a thing nobody
      could read off the front panel. A VCA here starts at unity, which is the
      position where the two models agree, so the common case of assigning a
      strip to a fresh VCA is inaudible under both.

    - **Whether the member faders move.** Cockos say explicitly that they do
      not; Avid say explicitly that they do, "to show the composite level", and
      Ardour's widget agrees with Avid while its stored value agrees with
      Cockos. The model is identical in all three and only the drawing differs.
      Here the strip fader shows the strip's own position, which is Cockos'
      answer, and the reason is that it is the one a reader can act on: a fader
      that shows a composite cannot be dragged to a figure, because the figure
      it shows is not the one it stores.

    - **Whether unassigning preserves what you hear.** Ardour bakes the
      master's contribution into the member's own gain and clamps the result to
      the fader ceiling, so anything above it is quietly lost. Avid state that
      coalesced tracks "play back exactly as they did", which cannot be true if
      a composite ever exceeded the ceiling, and do not say how it resolves.
      `bakeIn` below does bake in, and **reports what the ceiling cost** rather
      than losing it silently, which is the part neither reference does.

    ## What is deliberately not here

    - **No clamp on the composite.** A strip at +6 dB under a VCA at +6 dB
      really is at +12 dB. A VCA is a second gain stage, not a remote control
      for the first one, and Ardour does not clamp its running composite
      either: `get_value_locked` multiplies with nothing in front of it. The
      ceiling is a property of a fader's travel, and the composite is not on
      any fader's travel.
    - **No mute or solo on the VCA.** Avid's VCA master has both, and both
      would have to go through `SoloGraph`, whose answer depends on every other
      insert's solo and on the send matrix. Gain is the whole of this header.
    - **No nesting.** Ardour multiplies several masters together. One VCA per
      insert is what Avid document and is enough to be worth having.
    - **No pan.** Ardour does not link pan in a group at all and has no
      property for it; Avid and PreSonus make it an opt-in attribute. A VCA is
      a gain stage, so there is nothing here to decide.

    ## Why this multiplies gains where a route group would have added decibels

    The research recommended doing the arithmetic in decibels rather than in
    linear gain, because Ardour's repeated `g * (1 + factor)` accumulates
    floating point error over successive moves and keeps having to trip over
    substitutions near silence to stay defined. That recommendation is about a
    route group and does not transfer, which is worth saying so that nobody
    reads the two as contradicting each other.

    **Nothing here accumulates.** A route group's error accumulates because
    each move rewrites the members' stored gains, so the next move starts from
    the last one's rounding. A VCA rewrites nothing: the composite is computed
    fresh from two stored positions every block, so there is exactly one
    multiplication between the file and the audio however many times the fader
    has been moved.

    Multiplying is also the only form that is exact at silence. Position 0 is
    exact silence in `FaderLaw`, by its own branch rather than by arithmetic,
    while `positionToDb` returns `floorDb`, which is -90 and not minus
    infinity. So a decibel sum would put a strip at the bottom of its travel
    under a VCA at the bottom of its at -180 dB, which is a number, while the
    product is 0, which is silence. A VCA at the bottom of its travel must
    silence what it is scaling, and `own * 0` is how that happens without a
    special case. Ardour reaches the same place from the same direction:
    `GainControl::post_add_master` notes that a master at -inf "forces this ctrl
    to -inf on assignment".
*/
namespace Vca
{
    /** How many VCA masters there are.

        Four, which is a choice and not a standard, so it is named here rather
        than written at the call sites. It is enough for the groupings a
        sixteen insert mixer actually wants, which are drums, guitars, vocals
        and everything else, and it is few enough that the strips fit beside
        the mixer without a scroll.
    */
    inline constexpr int numVcas = 4;

    /** The assignment an insert has when it is under no VCA.

        Minus one rather than a separate flag, because an assignment is read on
        the audio thread out of one atomic and a flag beside it would be a
        second thing to read that could disagree with the first.
    */
    inline constexpr int none = -1;

    /** Unity: the position at which a VCA multiplies by exactly one.

        Three quarters of the travel, which is `FaderLaw::unityPosition` and
        is not restated as a literal. It matters that this is exact rather
        than close: an insert assigned to a VCA nobody has touched must be bit
        identical to one assigned to nothing, or assigning a strip to a group
        would change the mix by a fraction of a decibel and the person who did
        it would be left wondering what they had heard. The test asserts it.
    */
    inline constexpr double unityPosition = FaderLaw::unityPosition;

    /** Whether `vca` names a VCA at all. */
    inline constexpr bool isVca (int vca) noexcept
    {
        return vca >= 0 && vca < numVcas;
    }

    /** Whether an insert is allowed under a VCA.

        **Insert 0 is never allowed**, and it is the same argument this studio
        has already made twice. The master is what every other insert is summed
        into, so there is no group of strips there to scale: a VCA on it would
        move the level of the whole mix, which is what its own fader already
        is. It is the argument behind the monitoring exemption never applying
        to insert 0 and behind insert 0 always being a balance control rather
        than a panner.

        Ardour refuses the same thing in the same place for the same reason.
        `RouteGroup::add` opens with `if (r->is_master()) { return 0; }`, and
        the refusal is silent there, as it is here.

        `numInserts` is passed rather than taken from `Project.h`, because that
        header carries JUCE and this one does not. The caller has the figure.
    */
    inline constexpr bool canBeAssigned (int insert, int numInserts) noexcept
    {
        return insert > 0 && insert < numInserts;
    }

    /** What a stored assignment resolves to, which is `none` unless everything
        about it is valid.

        Every path into the engine comes through here, the project loader
        included, so a file naming a VCA this build does not have, or putting
        the master under one, loads as unassigned rather than reaching the
        audio thread. That is the same discipline `AudioEngine::setSend` uses
        for a send's destination and `SendLevel::clampGain` for its level: the
        loader is not trusted, because a file written by a later build or
        edited by hand is an ordinary thing to meet.

        Unassigned rather than clamped to a neighbouring VCA, because losing a
        grouping is a mix that is less than it was, while putting a strip under
        the wrong master is a mix that is wrong, and nothing about the second
        looks broken. `Synth/ModMatrix.h` makes the same call for the same
        reason, where an id nobody knows drops the routing rather than
        redirecting it.
    */
    inline constexpr int resolveAssignment (int insert, int vca, int numInserts) noexcept
    {
        if (! canBeAssigned (insert, numInserts))  return none;
        if (! isVca (vca))                         return none;

        return vca;
    }

    /** The number an assignment is saved as, and what a saved number means.

        **One based, so that nothing is zero and zero is none**, and that is
        the whole reason these two functions exist rather than the index being
        written straight out.

        `juce::XmlElement::getIntAttribute` is `String::getIntValue`, which
        returns **0** for text that is not a number. So a hand edited or
        corrupted file carrying `vca="none"`, `vca=""` or `vca="drums"` hands
        the loader a 0, and if 0 were a VCA that strip would open **under the
        first master** rather than unassigned. That is the exact failure the
        loader is supposed to prevent, and it is the rule CLAUDE.md already
        records for `PanOne::setStateInformation`: "getIntValue gives zero for
        text that is not one. Zero is the first entry."

        The remedy there is to order every choice list so its first entry is
        the one that is safe to fall back to. That is not available here,
        because `none` is deliberately -1 rather than 0 so that an assignment
        is one atomic with no flag beside it. So the file's numbering is
        shifted instead, which puts the safe fallback where the parser's
        failure lands. An audit found the unshifted version doing exactly what
        the comment above it said it prevented.

        Fixed for ever, like `MonitorRule::mediaToStored`'s numbers: these are
        what is in the file, so changing one would move every assignment in
        every project already saved.
    */
    inline constexpr int toStored (int vca) noexcept
    {
        return isVca (vca) ? vca + 1 : 0;
    }

    inline constexpr int fromStored (int stored) noexcept
    {
        return isVca (stored - 1) ? stored - 1 : none;
    }

    /** What a VCA at this position multiplies its members by.

        Exactly `FaderLaw::positionToGain`, and it has a name of its own for
        one reason: so the engine's line reads as a factor rather than as a
        second fader, and so that there is somewhere to say that an unassigned
        insert is multiplied by exactly `1.0` and not by something near it.

        The law is shared with the channel fader deliberately. A mixer with one
        gain law is the point, and it is the same argument `setSend` makes for
        taking a send's ceiling out of the fader's law rather than writing a
        number: the figure a reader sets a VCA to has to mean what the same
        figure means on the fader beside it. Ardour shares the law between a
        send and a fader structurally, through `BusSendLevel` falling into
        `GainAutomation` in `ParameterDescriptor`'s constructor, and this is
        the same relationship.
    */
    inline double factor (double vcaPosition) noexcept
    {
        return FaderLaw::positionToGain (vcaPosition);
    }

    /** What a strip is multiplied by in total: its own fader and its VCA.

        The two positions go in and one gain comes out, which is the whole of
        the arithmetic. Note what is not here: no clamp, for the reason in the
        header comment, and no branch for silence, because a product with a
        zero in it is already zero and `FaderLaw::positionToGain` makes
        position 0 exactly zero by its own branch.

        For an unassigned insert the caller passes `unityPosition`, which gives
        back the strip's own gain exactly. The engine chooses that position
        rather than branching around the multiply, so the assigned and
        unassigned paths are one line of arithmetic and cannot drift apart. It
        costs an unassigned strip one extra `std::pow` a block, which next to a
        block of audio is nothing.
    */
    inline double composite (double ownPosition, double vcaPosition) noexcept
    {
        return FaderLaw::positionToGain (ownPosition) * factor (vcaPosition);
    }

    /** What unassigning does to the strip's own fader, and what it cost.

        The question is what a strip should sound like the instant its VCA is
        taken away. Leaving its own fader alone means the level jumps by
        whatever the VCA was contributing, which for a VCA pulled 6 dB down is
        a 6 dB jump in the middle of a mix. So the VCA's contribution is baked
        into the strip's own position instead, and what you hear does not
        change. Ardour does the same in `remove_master`: "when un-assigning we
        apply the master-value permanently".

        **The ceiling is the honest part.** A strip at +6 dB under a VCA at
        +6 dB is at +12 dB, which no fader here can reach, so baking it in
        cannot preserve it. Ardour clamps and says nothing. Avid state that
        coalesced tracks "play back exactly as they did", which cannot hold in
        that case, and do not say what happens instead. This clamps, like
        Ardour, and returns `lostDb` so that the caller can say so, which is
        the thing neither of them does. A number that is present, plausible and
        wrong is this project's recurring fault, and a bake in that silently
        drops 2 dB is exactly that shape.

        `lostDb` is zero whenever nothing was lost, and positive by however
        many decibels the composite sat above the ceiling. It is reported
        rather than left for the caller to recompute: a second copy of this
        subtraction at the call site is a second chance to disagree with the
        position actually written.

        The floor end is not reported, and that is a decision rather than an
        oversight. Below `FaderLaw::floorDb` the law has already decided that
        the answer is silence, by its own statement that asking for -120 dB on
        a scale that stops at -90 is asking for nothing. A composite of -95 dB
        becomes exact silence here, and the difference is inaudible by any
        measure and unreachable on the control. Saying a strip "lost 5 dB" at
        -95 dB would be a warning about nothing.
    */
    struct BakedIn
    {
        double position = 0.0;   ///< the strip's new own position
        double lostDb   = 0.0;   ///< what the ceiling cost, zero if nothing
    };

    inline BakedIn bakeIn (double ownPosition, double vcaPosition) noexcept
    {
        // Silence at either end is silence, and it is taken first so that the
        // decibel arithmetic below never has to represent it. A strip at the
        // bottom of its travel stays there, and a strip under a VCA at the
        // bottom of its goes there, which is what that VCA was already doing
        // to it: `composite` returns exactly zero in both cases, so this is
        // the branch that keeps the bake in equal to what was being heard.
        if (FaderLaw::positionToGain (ownPosition) <= 0.0
            || factor (vcaPosition) <= 0.0)
            return { FaderLaw::minPosition, 0.0 };

        // Decibels add, which is the same statement as gains multiplying, and
        // this is the one place the sum is preferable: a position has to come
        // back out of it, and `dbToPosition` is the inverse that exists.
        const double wanted = FaderLaw::positionToDb (ownPosition)
                            + FaderLaw::positionToDb (vcaPosition);

        // Over the ceiling the position saturates, by `dbToPosition`'s own
        // rule, so the loss is read off the figure rather than off the
        // position: the position cannot tell you how far past the top it was
        // asked to go.
        const double lost = std::max (0.0, wanted - FaderLaw::ceilingDb);

        return { FaderLaw::dbToPosition (wanted), lost };
    }
}
