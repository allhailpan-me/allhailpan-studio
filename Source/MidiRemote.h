#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

//==============================================================================
/** MIDI remote control: a hardware knob, fader or footswitch reaching a mixer
    strip.

    Everything here is arithmetic over integers and doubles with no JUCE in it,
    so the whole of it compiles on its own in a second under the sanitizers.
    The engine keeps only the part that genuinely needs JUCE: pulling the
    controller messages out of the block, reading the control's current value,
    and handing a mute or a solo over to the message thread because neither
    may be applied from the audio thread.

    WHERE THE BEHAVIOUR COMES FROM

    Read out of two reference implementations rather than taken from anybody's
    description of them: Ardour's generic MIDI surface
    (`libs/surfaces/generic_midi`, GPL) and Mixxx's controller layer
    (`src/controllers`, GPL), plus Ableton's Live 12 manual chapter 35 for the
    takeover modes it names. Research/BACKLOG.md's 2026-12-31 entry carries the
    full sourcing, the eight things no reachable primary source would settle,
    and the three features deferred with their specification recorded rather
    than half built: 14 bit Control Change, relative encoder encodings, and
    installation wide device maps.

    THE TAKEOVER PROBLEM, WHICH IS THE WHOLE REASON THIS NEEDED RESEARCH

    A knob sits where the hand left it and a fader sits where the mix left it,
    so the two disagree every time a project is loaded. Applying the knob's
    value on the first message it sends throws the fader across the strip. The
    references answer this five different ways and only three of them publish
    arithmetic:

    - **Jump.** Apply it and accept the throw. Live calls this None. Ardour's
      equivalent is its Motorised checkbox, which assumes "the surface's
      controls are never out of sync with Ardour's state, so we don't have to
      take steps to avoid values jumping around". Ardour's own default is not
      motorised.
    - **Pick-up.** Live 35.1.3: "Moving the physical control has no effect
      until it reaches the value of its destination parameter."
    - **Crossover.** Ardour's non-motorised path. Two conditions, and both of
      them matter: the knob has just crossed the fader, **and** it moved less
      than a threshold since its last message. The second is a speed limit as
      well as a smoothing rule, which is easy to miss and is asserted
      directly in the test.
    - **Soft takeover with a time window.** Mixxx's, the only complete
      published algorithm: a threshold in normalised units plus a rule that
      accepts anything arriving within 50 ms of an accepted value, so a knob
      whipped quickly still works.
    - **Value scaling.** Live documents the behaviour, "This option ensures
      smooth value transitions", and publishes no formula anywhere reachable.

    Three of those ship here: jump, pick-up and crossover, each from a source.
    **Value scaling is deliberately absent.** A convergence formula invented
    here and attributed to Live would be present, plausible and unverifiable,
    which is the exact failure CLAUDE.md's research section is about. Mixxx's
    soft takeover is absent for a different and smaller reason: its 50 ms rule
    needs a clock, and a rule that behaves differently depending on how fast
    the messages arrived is a rule no test can pin down without injecting
    time. Crossover is the default, because it is Ardour's default and because
    a knob and a fader start out disagreeing.
*/
namespace MidiRemote
{
    /** Controller numbers 120 to 127 are Channel Mode messages rather than
        controllers, so a mapping may not be made to one. The MIDI
        Association's own summary of MIDI 1.0 messages states both halves:
        "(ccccccc) is the controller number (0-119)" and "Controller numbers
        120-127 are reserved as 'Channel Mode Messages'". */
    inline constexpr int numControllers = 120;
    inline constexpr int numChannels    = 16;

    inline constexpr int minCc = 0;
    inline constexpr int maxCc = 127;

    /** How many mappings a project may hold.

        Fixed, because the audio thread reads this table and an allocation on
        it is a chance of a dropped block. Sixty four is not every control in
        the studio: seventeen inserts with four controls each, less the
        master's solo, is 67. It is more knobs than any controller this studio
        is likely to be driven from has, and a surface with more of them can
        map 64 of the 67. Said as a number rather than as "four times the
        inserts", which is what this read until an audit did the arithmetic. */
    inline constexpr int maxMappings = 64;

    /** What a mapping points at.

        Saved by name and not by number, which is the discipline
        `Synth/ModMatrix.h` states and for the same reason: an enumerator
        inserted in the middle would leave every mapping anybody had saved
        pointing at the control next door. A knob that moved a pan would move
        a mute. The mapping would still load and still work, which is what
        makes it the worse failure. */
    enum class Target
    {
        fader = 0,
        pan,
        mute,
        solo
    };

    inline constexpr int numTargets = 4;

    inline Target targetAt (int i) noexcept
    {
        switch (i)
        {
            case 1:  return Target::pan;
            case 2:  return Target::mute;
            case 3:  return Target::solo;
            default: return Target::fader;
        }
    }

    inline const char* targetToStored (Target t) noexcept
    {
        switch (t)
        {
            case Target::pan:  return "pan";
            case Target::mute: return "mute";
            case Target::solo: return "solo";
            case Target::fader:
            default:           return "fader";
        }
    }

    /** The name a stored mapping carries, resolved, or nothing.

        An id nobody recognises resolves to nothing and the mapping is
        **dropped**, which is `ModMatrix`'s rule and the argument for it is
        the same: losing a mapping is a controller that has stopped working,
        which is obvious and recoverable in one gesture, while resolving it to
        whatever happens to be first is a knob that silently moves the wrong
        control. */
    inline bool targetFromStored (const char* id, Target& out) noexcept
    {
        if (id == nullptr)
            return false;

        for (int i = 0; i < numTargets; ++i)
            if (std::strcmp (id, targetToStored (targetAt (i))) == 0)
            {
                out = targetAt (i);
                return true;
            }

        return false;
    }

    /** Whether a target is continuous, which decides whether takeover applies
        to it at all: there is nothing to take over on a button. */
    inline constexpr bool isContinuous (Target t) noexcept
    {
        return t == Target::fader || t == Target::pan;
    }

    /** Whether this control exists on this insert.

        Insert 0 is the master. It has a fader, a pan and a mute, and it has
        no solo of its own: `AudioEngine::setSolo` refuses insert 0, because
        the master is what every other insert is summed into, and the button
        on the master strip clears everybody else's solos instead. A mapping
        to it would be a knob wired to nothing. */
    inline constexpr bool isValidTarget (Target t, int insert, int numInserts) noexcept
    {
        if (insert < 0 || insert >= numInserts)
            return false;

        return ! (insert == 0 && t == Target::solo);
    }

    //==========================================================================
    // ---- the 7 bit value, and the centre it has not got --------------------
    //
    // Mixxx says the problem out loud in its own comment: "7-bit MIDI has 128
    // values [0, 127]. This means there is no such thing as center. The
    // industry convention is that 64 is center." Both readable references fake
    // a centre at 64 and they do it differently. Mixxx uses two linear
    // segments, so every value is live and the upper half is 1.6 per cent
    // coarser than the lower. Ardour sacrifices one value instead, with its
    // own comment saying this gives "an odd number of integer steps and can
    // thus represent 'middle' precisely as 0.5".
    //
    // Ardour's rule is the one here, for a pan: symmetry is worth more than a
    // 128th step. CC 1 is hard left, CC 64 is exactly centre, CC 127 is hard
    // right, 63 steps each side, and CC 0 is folded onto CC 1 because a
    // controller sending 0 means the bottom of its travel.
    //
    // What this is not, and what it would have been written as from
    // intuition, is `cc / 127 * 2 - 1`. That puts the centre at 63.5, so no
    // value lands on it, and a pan knob can then never be returned to the
    // middle. The test asserts exactly 0.0 at CC 64 with no epsilon, which is
    // the assertion that catches it.
    //
    // Unlike Ardour's pair these two are exact inverses on the usable domain,
    // which matters here and did not there: the takeover rules below compare
    // in CC units, so they need the control's own position expressed as the
    // CC that would produce it. Ardour deliberately sends 126 for full scale
    // and 63 for centre, and carries a `+ 1` through all of its encoder
    // arithmetic to compensate.

    inline constexpr int clampCc (int cc) noexcept
    {
        return std::clamp (cc, minCc, maxCc);
    }

    /** CC to a position over 0..1: the fader's own travel. */
    inline double ccToUnipolar (int cc) noexcept
    {
        return (double) clampCc (cc) / (double) maxCc;
    }

    inline int unipolarToCc (double v) noexcept
    {
        if (! std::isfinite (v))
            return minCc;

        return clampCc ((int) std::lround (std::clamp (v, 0.0, 1.0) * (double) maxCc));
    }

    /** CC to a position over -1..+1, with an exact centre. */
    inline double ccToBipolar (int cc) noexcept
    {
        // The fold. Written as a maximum rather than as a branch on zero so
        // that a value below the range, which clampCc has already handled,
        // cannot slip past it.
        const double v = (double) std::max (1, clampCc (cc));

        // Written about the centre rather than about the bottom, which is one
        // fewer rounding and is the difference between symmetric and nearly
        // symmetric. `(v - 1) / 63 - 1` is the same number algebraically and
        // rounds at a different exponent on each side of the centre: 24 of
        // the 63 pairs then disagree by up to half an ulp of one, so the
        // symmetry this whole convention is the argument for would have been
        // a property the comment claimed and the code missed. Found by the
        // test before it shipped. The three exact endpoints survive: CC 1
        // gives -63/63, CC 64 gives 0, CC 127 gives 63/63.
        return (v - 64.0) / 63.0;
    }

    inline int bipolarToCc (double v) noexcept
    {
        if (! std::isfinite (v))
            return 64;

        return clampCc ((int) std::lround ((std::clamp (v, -1.0, 1.0) + 1.0) * 63.0) + 1);
    }

    /** The control value a CC means, in the target's own units. */
    inline double toControl (Target t, int cc) noexcept
    {
        return t == Target::pan ? ccToBipolar (cc) : ccToUnipolar (cc);
    }

    /** The CC that would produce this control value: the inverse of the
        above, and what the takeover rules compare against. */
    inline int toCc (Target t, double value) noexcept
    {
        return t == Target::pan ? bipolarToCc (value) : unipolarToCc (value);
    }

    //==========================================================================
    // ---- takeover ----------------------------------------------------------

    /** The three rules, ordered so that a value initialised `Takeover` is the
        default. That has to be the default and not merely the first
        enumerator, because it is also what a project written before this
        existed means by saying nothing, and what a fresh project starts at.
        The static_assert below is what keeps those facts from drifting. */
    enum class Takeover
    {
        crossover = 0,
        pickUp,
        jump
    };

    inline constexpr int numTakeovers = 3;

    inline Takeover takeoverAt (int i) noexcept
    {
        switch (i)
        {
            case 1:  return Takeover::pickUp;
            case 2:  return Takeover::jump;
            default: return Takeover::crossover;
        }
    }

    inline const char* takeoverToStored (Takeover t) noexcept
    {
        switch (t)
        {
            case Takeover::pickUp: return "pickup";
            case Takeover::jump:   return "jump";
            case Takeover::crossover:
            default:               return "crossover";
        }
    }

    /** Unlike a target, an unrecognised takeover id resolves to the default
        rather than being dropped, and the difference is deliberate: dropping
        a mapping loses one knob, while dropping the takeover rule would leave
        the project with no rule at all. The safe fallback is the first
        entry, which is the discipline `PanOneParams.h` states for every
        choice list it carries. */
    inline Takeover takeoverFromStored (const char* id) noexcept
    {
        if (id != nullptr)
            for (int i = 0; i < numTakeovers; ++i)
                if (std::strcmp (id, takeoverToStored (takeoverAt (i))) == 0)
                    return takeoverAt (i);

        return Takeover{};
    }

    static_assert (Takeover{} == Takeover::crossover,
                   "a value initialised Takeover must be the crossover rule: it is what a "
                   "project written before this existed means by saying nothing and what a "
                   "fresh project starts at, and it is the rule that cannot throw a fader");

    /** How far a knob may move between two messages and still be taken as a
        hand turning it rather than a jump.

        Ten of 127, which is Ardour's own constant: `_threshold (10)` in its
        constructor, restored to 10 whenever its saved state does not carry
        one, and exposed in its own interface as "Smoothing:" with the tooltip
        "Controls how Ardour behaves if the MIDI controller sends
        discontinuous values". */
    inline constexpr int defaultThreshold = 10;
    inline constexpr int minThreshold     = 1;

    /** 128 and not 127, because the comparison below is strict and the largest
        step a 7 bit controller can take is exactly 127. At a ceiling of 127
        the one jump from either end stop to the other would still be refused
        at maximum smoothing, so the top of the range would not mean what it
        says, which is no speed limit at all. */
    inline constexpr int maxThreshold     = 128;

    /** Whether this message may move the control.

        `lastCc` is the previous incoming value for this mapping, whether or
        not it was applied: that is Ardour's `last_controllable_value`, which
        it updates on every message precisely so the crossing test keeps
        working while the knob is being refused. `softwareCc` is where the
        control actually sits now, expressed as the CC that would produce it.

        A mapping is seeded with the value of the message that created it, so
        `lastCc` is only ever below zero on a mapping loaded from a project
        before its first message arrives. An unseeded mapping is treated as
        though it had just been seeded from the control itself, which is what
        Ardour does at bind time: under crossover the threshold then still
        bites, so only a knob already sitting near the fader gets through, and
        a knob left at the other end of its travel is refused until it is
        turned back across.

        **Pick-up is the exception, and it has to be.** Seeding from the
        control satisfies a crossing test trivially, since the knob's
        imaginary previous position is the control's own, so every mapping
        read out of a project would hand its first message straight through:
        fader at CC 100, knob left at CC 10, and the fader jumps to 10. That
        is the precise failure this whole rule exists to prevent, under the
        one rule whose published definition is unconditional. Live 35.1.3 says
        "no effect until it reaches the value of its destination parameter",
        and a value that has reached it is one that equals it, so an unseeded
        pick-up accepts an exact match and nothing else. Caught by the test
        before it shipped.
    */
    inline bool accepts (Takeover mode, int lastCc, int softwareCc, int incoming,
                         int threshold = defaultThreshold) noexcept
    {
        if (mode == Takeover::jump)
            return true;

        if (lastCc < 0 && mode == Takeover::pickUp)
            return clampCc (incoming) == clampCc (softwareCc);

        const int from = lastCc < 0 ? clampCc (softwareCc) : clampCc (lastCc);
        const int to   = clampCc (incoming);
        const int here = clampCc (softwareCc);

        // Has the knob just crossed the control, or landed exactly on it.
        const bool crossed = here >= std::min (from, to) && here <= std::max (from, to);

        if (mode == Takeover::pickUp)
            return crossed;

        // Crossover is Ardour's, and the second condition is the half that is
        // easy to leave out. It is a speed limit: a sweep that straddles the
        // control is refused as well, because a controller that has sent
        // nothing for a while and then one distant value has not been
        // followed across anything, it has been put down and picked up
        // somewhere else.
        return crossed && std::abs (to - from) < std::clamp (threshold, minThreshold, maxThreshold);
    }

    /** Whether this message is the press of a button.

        An edge rather than a level, which is what makes a mapping usable from
        either kind of hardware. A footswitch sends a value on the press and
        zero on the release, so a toggle on every value above the midpoint
        would toggle twice per press and end up back where it started. A knob
        pushed through its travel would toggle at every message above the
        midpoint, which is a mute that buzzes.

        Taking the midpoint as the boundary is a decision rather than a
        citation, and it is the symmetric one: Ardour represents a toggle's
        own state as 127 above the control's midpoint and 0 below it, and
        Mixxx's button option is documented as "Button Down (!=00) and Button
        Up (00) events happen together". Neither states what an incoming
        continuous value means for a switch. 64 is the first value of the
        upper half under this header's own centre convention, where CC 64 is
        exactly the middle. */
    inline constexpr int pressThreshold = 64;

    inline bool isPress (int lastCc, int incoming) noexcept
    {
        return clampCc (incoming) >= pressThreshold
            && (lastCc < 0 || clampCc (lastCc) < pressThreshold);
    }

    //==========================================================================
    /** One mapping: what a controller on a channel moves.

        The channel is part of it and there is no omni mode, which is what
        both readable references do. Ardour makes the channel mandatory in a
        binding file and refuses a binding without one; Mixxx keys a mapping
        by the status byte, which carries the channel nibble. Omni would
        silently merge two controllers sending CC 7 on different channels,
        which is the ordinary case for a multi port surface. */
    struct Mapping
    {
        int    channel    = 0;              // 0..15, as the status byte carries it
        int    controller = 0;              // 0..119
        Target target     = Target::fader;
        int    insert     = 0;

        /** The last incoming value, whether or not it moved anything. Takeover
            state and not project state: it describes where a hand left a knob
            in this session, so it is not saved and a loaded mapping starts
            below zero. */
        int    lastCc     = -1;
    };

    /** What the engine should do about a message. */
    struct Action
    {
        enum class Kind
        {
            nothing = 0,    // unmapped, or refused by the takeover rule
            setValue,       // a continuous control, in its own units
            toggle          // a mute or a solo
        };

        Kind   kind   = Kind::nothing;
        Target target = Target::fader;
        int    insert = 0;
        double value  = 0.0;
    };

    /** The table of mappings, with no allocation anywhere in it. */
    struct Table
    {
        std::array<Mapping, maxMappings> mappings {};
        int      count    = 0;
        Takeover takeover = Takeover{};
        int      threshold = defaultThreshold;

        void clear() noexcept
        {
            mappings = {};
            count = 0;
            takeover = Takeover{};
            threshold = defaultThreshold;
        }

        /** Which mapping answers to this controller on this channel, or -1.

            Linear, because the table is small and the audio thread reads it:
            sixty four integer comparisons cost nothing beside a lock or an
            allocation, which is what any faster structure here would need. */
        int find (int channel, int controller) const noexcept
        {
            for (int i = 0; i < count; ++i)
                if (mappings[(size_t) i].channel == channel
                      && mappings[(size_t) i].controller == controller)
                    return i;

            return -1;
        }

        int findTarget (Target t, int insert) const noexcept
        {
            for (int i = 0; i < count; ++i)
                if (mappings[(size_t) i].target == t && mappings[(size_t) i].insert == insert)
                    return i;

            return -1;
        }

        /** Learn, or relearn: point a controller at a control.

            One mapping per controller per channel, so learning a controller
            that is already mapped **replaces** it rather than adding a second
            entry, which is Ardour's rule and its duplicate detection compares
            the channel too. A control may be reached from more than one
            controller, which is the other direction and is deliberately
            allowed.

            `ccValue` is the value of the message that did the learning, and
            it becomes the mapping's seed rather than being applied. Learning
            happens by moving the knob, so that message says where the hand
            is, which is exactly what a takeover rule needs to know and is not
            something the player asked to have applied. Ardour seeds from the
            control instead, because there a binding is made by selecting and
            then moving.

            Returns false, changing nothing, when the arguments do not
            describe a control that exists or the table is full. */
        bool learn (int channel, int controller, Target t, int insert,
                    int numInserts, int ccValue) noexcept
        {
            if (channel < 0 || channel >= numChannels)
                return false;
            if (controller < 0 || controller >= numControllers)
                return false;
            if (! isValidTarget (t, insert, numInserts))
                return false;

            const int existing = find (channel, controller);
            const int slot = existing >= 0 ? existing : count;

            if (slot >= maxMappings)
                return false;

            mappings[(size_t) slot] = { channel, controller, t, insert, clampCc (ccValue) };

            if (existing < 0)
                ++count;

            return true;
        }

        /** Add a mapping read out of a project file, with no seed.

            Separate from `learn` because the two differ in exactly one way
            that matters: a loaded mapping has no idea where the hand is, so
            its takeover state starts unseeded and `accepts` judges its first
            message against the control itself. */
        bool add (int channel, int controller, Target t, int insert, int numInserts) noexcept
        {
            if (! learn (channel, controller, t, insert, numInserts, 0))
                return false;

            mappings[(size_t) find (channel, controller)].lastCc = -1;
            return true;
        }

        /** Forget the mapping at an index, keeping the rest. */
        void forget (int index) noexcept
        {
            if (index < 0 || index >= count)
                return;

            for (int i = index; i + 1 < count; ++i)
                mappings[(size_t) i] = mappings[(size_t) (i + 1)];

            mappings[(size_t) (count - 1)] = {};
            --count;
        }

        /** Forget every mapping pointing at one control, not merely the
            first: a control may be reached from more than one controller, so
            clearing one and leaving the others would be a control the strip
            says is clear and a knob that still moves it. */
        void forgetTarget (Target t, int insert) noexcept
        {
            for (int index = findTarget (t, insert); index >= 0; index = findTarget (t, insert))
                forget (index);
        }

        /** What to do about a message, and the takeover state moved on.

            `currentValue` is what the control reads now, in its own units.
            The caller reads it rather than this table holding a copy, because
            a copy is a second source of truth that goes stale the moment
            somebody touches the fader with the mouse, and a takeover rule
            working from a stale copy is a rule that lets the knob through at
            the wrong moment.

            The state is moved on whether or not the message was applied. That
            is Ardour's behaviour and the reason is the crossing test: a
            mapping refused for a whole sweep has to remember where the sweep
            got to, or it can never tell that the next message crossed. */
        Action receive (int index, int ccValue, double currentValue) noexcept
        {
            Action action;

            if (index < 0 || index >= count)
                return action;

            auto& m = mappings[(size_t) index];
            const int cc = clampCc (ccValue);

            action.target = m.target;
            action.insert = m.insert;

            if (isContinuous (m.target))
            {
                if (accepts (takeover, m.lastCc, toCc (m.target, currentValue), cc, threshold))
                {
                    action.kind  = Action::Kind::setValue;
                    action.value = toControl (m.target, cc);
                }
            }
            else if (isPress (m.lastCc, cc))
            {
                action.kind = Action::Kind::toggle;
            }

            m.lastCc = cc;
            return action;
        }
    };
}
