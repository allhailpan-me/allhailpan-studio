#pragma once

//==============================================================================
/** Moving an effect from one slot to another, and what that does to everything
    that addresses a slot by its number.

    A mixer insert here holds eight fixed effect slots and a slot may be empty,
    so the rack is positional like Pro Tools' lettered inserts, Cubase's
    numbered insert slots and FL Studio's mixer slots, rather than a gapless
    list like Reaper's FX chain or Live's device chain. Effects process in slot
    order, so the order is most of what a chain is, and until this header there
    was no way to change it: a slot offered add, open, replace and remove, so
    putting one effect in front of another that was already loaded meant
    removing that one and loading it again, losing every setting it had.

    Everything in here is arithmetic over which slot holds what, which is why it
    carries no JUCE and can be swept exhaustively by a test. `AudioEngine` keeps
    only the part that genuinely needs JUCE, which is handing the prepared slots
    over under the graph lock and recomputing the delay compensation.

    WHAT THE RULES ARE, AND WHERE THEY COME FROM

    Researched from the manufacturers' own manuals rather than from intuition,
    because a drop that behaves differently from every other studio is the kind
    of wrong that looks plausible. The full per host table is in
    `Research/BACKLOG.md`; the sources for each rule are here.

    - **A drop on an occupied slot shifts, it does not swap and it does not
      replace.** Seven of the eight studios read describe a drop as landing
      between items with the rest shifting. Steinberg states it for a rack
      shaped like this one, in the Nuendo and Cubase Operation Manual under
      "Rearranging Insert Effects": "The insert effect is removed from the
      source slot and placed on the destination slot", and "If the destination
      slot already contains an insert effect, this effect is moved to the next
      insert slot". Apple says the same for the within strip case in the Logic
      Pro 9.1.6 manual: "The effects below the drop position (new slot) are
      shifted down by one".

      Swapping the two is the obvious thing to write for a positional rack and
      it is what nobody does. The only manual sentence containing the word is
      Logic 9's, and it is about a move to an unused slot; the same manual rules
      it out for its other case, "replaced, not swapped". Replacing is Pro
      Tools' rule and only Pro Tools': "Dragging an insert on top of an existing
      insert will replace it and any automation". Not followed here, because
      with no way to duplicate a plugin instance in this build a mouse slip
      would destroy a plugin and its automation outright.

    - **A drop on an empty slot is a plain move and the rack does not close the
      gap behind it.** Steinberg's sentence says only that the effect is removed
      from the one and placed in the other. Image-Line's FL Studio manual
      confirms that gaps are the user's to manage, with separate "Insert
      slot..." and "Delete slot..." commands for the slots themselves.

    - **Room is made by shifting the shortest run of occupied slots into the
      nearest free slot, and for a move inside one rack the slot being vacated
      counts as free.** This is the one decision no manual reaches. Cubase's
      sentence is a single step downward, and it is silent about which way to
      push when the drag goes down the rack, about a cascade that meets a second
      occupied slot, and about a rack with no room below at all, which an eight
      slot rack meets far sooner than its sixteen.

      Shifting toward the slot the plugin is leaving agrees with Cubase for
      every upward drag, agrees with the five list shaped studios for both
      directions, and can never fail inside one rack, because that slot is
      itself the room.

      **It does not move the fewest plugins, and an earlier version of this
      paragraph claimed it did.** Looking for the nearest gap in either
      direction moves fewer: measured over every reorder of an eight slot rack
      that does anything, 7168 of them, this rule emits more shifts in 334 and
      the worst case is six against one. Every extra shift is another
      automation lane to remap, so the rule chosen is the more expensive one on
      the measure that matters most here. It is still the right one, for the
      reason below, and the comment said otherwise until an audit measured it:
      a justification that is present, plausible and wrong, sitting where the
      next person would read it as the reason not to change the code.

    - **A move to another insert is refused when the destination rack is full**,
      rather than displacing a plugin out of it. Nothing documents the full rack
      case. Displacing would destroy an instance and its automation on a mouse
      slip, which is the one outcome no manual describes and nobody expects.

    WHAT A COPY IS, AND WHERE ITS RULES COME FROM

    Duplicating the effect instead of relocating it, which is the thing this
    header said in its own words could not be done: "with no way to duplicate a
    plugin instance in this build a mouse slip would destroy a plugin and its
    automation outright".

    - **One operation serves both destinations, and it is not a drag here.**
      Avid, Pro Tools First Help 12.0, "Plug-In Inserts : Moving and
      Duplicating Plug-In Inserts": "You can move or duplicate an insert by
      dragging it to a different position on the same track or a different
      track", by "Option-drag (Mac) or Alt-drag (Windows)". Steinberg agrees in
      the Nuendo and Cubase Operation Manual, "Copying Insert Effects": "Hold
      down Alt/Opt, and drag the insert effect on an insert slot".

      **Both of those are modifier drags and this studio has neither, for the
      copy or for the move.** A rack slot here opens a menu, so what those
      sentences settle is the shape rather than the input: one operation, whose
      destination may be any slot in any rack, rather than a separate "duplicate
      here" with a placement rule of its own. A drag would be the right gesture
      to add and is not this.

      The menu does invent one placement rule, and `MixerComponent` says which:
      "Duplicate to slot" names the slot, which is what the manuals describe,
      and "Duplicate to insert" cannot, because a menu has no drop position, so
      it lands after everything already in that rack, exactly as "Move to
      insert" does. That is this project's own and is recorded as such.

    - **A copy onto an occupied slot shifts, exactly as a move does.**
      Steinberg, same page, v12: "If the destination slot already contains an
      insert effect, the existing effect is moved down one slot." That is the
      only positional rack host that documents the occupied case for a copy,
      and its answer is the move rule above, so one rule covers both gestures.

      **The v8 wording of that page is a trap.** It says "If the destination
      slot already contains an insert effect, it is replaced", while the v8
      rearranging page on the same site says a move shifts. Steinberg
      documented the two gestures differently and then stopped: v11 and v12 both
      shift. Quoting v8 would put a replace in here and contradict the move.

    - **Nothing is lifted, so the room has to be real.** This is the whole
      difference in the arithmetic. A reorder inside one rack can never be
      refused, because the slot being vacated is itself the room; a copy vacates
      nothing, so a copy inside one rack is refused on a full rack exactly as a
      move to another rack is. A copy is therefore `across` shaped even when it
      lands in the rack it came from.

    - **A copy into a full rack is refused**, which is this project's own
      decision rather than anybody's rule: no manual in any of the ten studios
      read describes it. Apple comes nearest by documenting the copy only as
      landing on "an unused slot", in both the Logic Pro User Guide and the
      Logic Pro 9.1.6 manual. Refusing is consistent with the move, and for the
      same reason: displacing a plugin out of the far end would destroy an
      instance and its automation on a mouse slip.

    WHY A COPY FORKS AN ADDRESS WHERE A MOVE RELOCATES IT

    `remap` is asked a different question by the two gestures and answering the
    move's question for a copy is the fault this whole header exists to prevent.

    A move takes its automation with it, so the address of the plugin being
    dragged becomes the destination. A copy leaves the original where it is, so
    that address must stay on the original, which may itself have been shifted
    to make room. Reuse the move's answer and every lane on the original jumps
    onto the duplicate the moment it is made, leaving the plugin that is still
    playing with no automation and the new one driving curves nobody aimed at
    it. Nothing errors and the project still loads.

    So `remap` tests the dragged plugin only for a move, and for a copy an
    address is carried by the shifts or not at all.

    **The duplicate itself arrives with no automation**, which is a departure
    from Avid and is recorded as one rather than implied. Avid states the
    opposite twice on the page quoted above, and the second of the two is the
    one that cannot be read as being only about the move, because it sits
    inside the "To duplicate an insert:" procedure: "Inserts that are moved or
    duplicated retain their original settings and automation", and
    "Duplicated plug-in inserts retain their original settings and automation."
    Both are quoted verbatim and they are different sentences, which is worth
    saying because this header now carries each of them in a different
    section. Cockos documents the other default and makes carrying the
    curves a second gesture, in the REAPER User Guide v7.26 section 2.12: "To
    copy automation envelopes with the FX, use Shift Ctrl drag."

    Cockos' default is the one followed here, and the reason is this studio's
    own shape rather than a preference. Automation here is not a property of a
    plugin: a curve is an `AutoCurve` on a clip in the arrangement, with a
    target naming the parameter. Forking it would mean adding clips to the
    playlist, at a position and on a track nobody chose, every time somebody
    duplicates an effect to try a variant of it. That is a change to the song,
    and no manual describes a duplicate that writes to the arrangement.

    WHY A PLAN RATHER THAN A FUNCTION THAT MOVES THINGS

    The shifts have to be applied in an order where each destination is already
    empty when its step runs, or a step overwrites a plugin that has not moved
    yet. Working that order out is the arithmetic; carrying a `unique_ptr` from
    one slot to another is not. So this header answers with a plan, the engine
    applies it under the graph lock, and the test applies the same plan to a
    rack of integers and checks what came out.

    WHY THE REMAP IS IN HERE TOO

    An automation curve addresses an effect parameter by
    `(insert, fxSlot, paramIndex)`. A plugin that changes slot therefore leaves
    every lane aimed at it pointing at whatever now sits in the old slot, which
    is the fault `Synth/ModMatrix.h` exists to prevent, in its own words: losing
    a routing is a patch that is less than it was, redirecting it is a patch
    that is wrong, and the second is much worse because nothing about it looks
    broken. A modulator routing carries the same fields and nothing in the
    studio points one at an effect slot today, so the remap covers it as
    defence rather than as a fix: `MixerComponent::remapAddresses` says which is
    which. The only studio that documents what happens to automation says it
    travels, in Avid's Plug-In Inserts help: "Inserts that are moved or
    duplicated retain their original settings and automation", for a move "to a
    different position on the same track or a different track". Apple agrees for
    the one shift case it describes, where inserting a Channel EQ pushes
    everything down and Logic will "redirect their automation data accordingly".

    So the same plan that says where the plugins went says where the addresses
    went, and `remap` is the one place that knows. Two places would be two
    chances to disagree, and a disagreement here is silent.
*/
//==============================================================================
namespace FxMove
{
    /** More slots than any rack this studio has, so a plan can be a value with
        no allocation in it. `AudioEngine` asserts its own `kNumFxSlots` fits. */
    inline constexpr int maxSlots = 16;

    /** One displaced plugin, inside the destination rack. */
    struct Shift
    {
        int from = -1, to = -1;

        bool operator== (const Shift&) const = default;
    };

    /** A rack's occupancy, which is all the arithmetic needs to know about it.
        Not the plugins themselves: this header never sees one. */
    struct Rack
    {
        bool occupied[maxSlots] {};
        int  slots = 0;

        bool isOccupied (int slot) const noexcept
        {
            return slot >= 0 && slot < slots && occupied[slot];
        }

        int freeCount() const noexcept
        {
            int n = 0;
            for (int i = 0; i < slots; ++i)
                if (! occupied[i])
                    ++n;
            return n;
        }
    };

    /** Which gesture the plan is for.

        Not cosmetic. It decides three things, and the first of them is the one
        that destroys a plugin if it is got wrong:

          * whether the plan is applied with a lift or without one. A move
            lifts the plugin out of `fromSlot` first; a copy must not, because
            `fromSlot` still holds the original.
          * whether the room has to be real, which follows from the same thing:
            a move inside one rack can borrow the slot it vacates and a copy has
            nothing to borrow.
          * what `remap` does with the source address: relocate it, or leave it
            on the original.

        See the header comment for all three. */
    enum class Kind { move, copy };

    /** What a move or a duplicate comes to.

        **HOW IT IS APPLIED DEPENDS ON `kind`, AND GETTING THAT WRONG DESTROYS
        A PLUGIN.** Both orders are load bearing and neither is the other.

        A MOVE, IN THREE STEPS, IN THIS ORDER:

          1. lift the plugin out of `fromSlot`, leaving it empty,
          2. apply `shifts` in the order they appear, each one moving a slot's
             contents into a slot that is empty by the time it runs,
          3. put the lifted plugin into `toSlot`.

        The lift has to come first because a reorder inside one rack shifts the
        displaced run **into the slot being vacated**, so the first shift's
        destination is `fromSlot` itself. Apply the shifts before the lift and
        that shift overwrites the plugin being dragged, which is a plugin
        destroyed by a reorder.

        A COPY, IN TWO STEPS, IN THIS ORDER:

          1. apply `shifts` in the order they appear, exactly as above,
          2. put a NEW instance into `toSlot`.

        **There is no step for `fromSlot`, and a lift there is the original
        deleted by a duplicate.** For a copy inside one rack the shifts may well
        carry the original, which is correct and is why the shifts come first:
        `toSlot` is only clear once they have run. `AudioEngine::applyFxCopy`
        and `Tests/FxMoveTest.cpp`'s `applyCopyPlan` are the two appliers, and
        a third should be read against this paragraph rather than against
        either of them.

        Each shift's destination being empty when its step runs is the whole
        reason the order is computed in here rather than left to the caller.

        `allowed` false means nothing is to be done: the operation was asked for
        with a slot that holds nothing or is out of range, or the destination
        rack is full, which for a copy includes a full rack it is copying inside
        of. A refused plan changes nothing at all, which is the point of
        refusing rather than displacing. */
    struct Plan
    {
        bool allowed = false;
        Kind kind = Kind::move;
        bool sameRack = true;
        int  fromSlot = -1, toSlot = -1;
        int  numShifts = 0;
        Shift shifts[maxSlots] {};

        /** True when the plan has anything to do: a move that is not a request
            to put a plugin back where it already is, or any allowed copy. A
            no-op is allowed and does nothing, so a caller can treat it as
            success without checking first.

            **Every allowed copy does something, including one onto the slot it
            came from.** That is not a no-op the way the same move is: the
            duplicate takes the slot and the original is carried out of it by
            the shifts. Treating it as a no-op would make the one thing a user
            is most likely to try, duplicating an effect where it already sits,
            the one thing that silently does nothing.

            **Which side of the duplicate the original ends up on is not fixed,
            and an earlier version of this paragraph said it was.** It claimed
            the original "moves one slot later in the chain", on the strength of
            Steinberg's "moved down one slot". That is what happens when the
            rack has a gap below, and `freeBelowThenAbove` goes upward when it
            has none, which is the same choice no manual reaches that the move
            section records at length. Measured on a rack full except slot 0
            with the original in slot 3: the run slides up, the original lands
            in slot 2, and it is the duplicate that is later in the chain. The
            automation stays on the original either way, so what moves with the
            gap pattern is which of the two instances is the automated one. */
        bool movesAnything() const noexcept
        {
            return allowed && (kind == Kind::copy || ! sameRack || fromSlot != toSlot);
        }
    };

    /** An automation or modulator address: which insert, and which slot in it.
        The parameter index is not here because a move never changes it: the
        plugin keeps its own parameters wherever it is put. */
    struct Address
    {
        int insert = -1, slot = -1;

        bool operator== (const Address&) const = default;
    };

    namespace detail
    {
        /** The first free slot from `to` in the direction of `target`, with
            `target` itself counted as free whatever the rack says, because for
            a reorder it is the slot the dragged plugin is being lifted out of.

            Searching toward the vacated slot rather than for the nearest free
            slot in either direction is what makes a downward drag actually move
            a plugin later in the chain. Dropping A, in slot 0, onto slot 1
            where B sits has to come out as B then A. Slide the run the other
            way instead, into a gap below B, and the rack comes out as A then B:
            A is in the slot it was dropped on, every property about counts and
            conservation holds, and the drag did nothing to the order, which is
            the one thing it was for. That is how this was first written and
            what `Tests/FxMoveTest.cpp`'s there and back sweep caught.

            `target` is always reachable, so this never fails for a reorder. */
        inline int freeTowards (const Rack& rack, int to, int target) noexcept
        {
            const int step = target > to ? 1 : -1;

            for (int slot = to + step; ; slot += step)
            {
                if (slot < 0 || slot >= rack.slots)
                    return -1;                  // unreachable: target stops the walk
                if (slot == target || ! rack.occupied[slot])
                    return slot;
            }
        }

        /** The first free slot below `to`, and above it only if there is none
            below. For a move between racks there is no vacated slot in the
            destination to aim at, so the direction is Steinberg's documented
            one: "this effect is moved to the next insert slot".

            Going upward when the rack has room but none of it is below is a
            choice no manual reaches. The alternative is refusing a drop into a
            rack that has a free slot in it, which reads as the studio being
            broken rather than as the studio being careful.

            Returns -1 only when the rack is full, which is the one case that is
            refused outright. */
        inline int freeBelowThenAbove (const Rack& rack, int to) noexcept
        {
            for (int slot = to + 1; slot < rack.slots; ++slot)
                if (! rack.occupied[slot])
                    return slot;

            for (int slot = to - 1; slot >= 0; --slot)
                if (! rack.occupied[slot])
                    return slot;

            return -1;
        }

        /** Fills in the shifts that clear `to` by sliding the contiguous run of
            occupied slots between `to` and the free slot one step into it.

            Every slot strictly between the two is occupied, because the free
            slot is the nearest one, so this is one pass with no search in it.
            The steps are emitted from the free end inward, which is what makes
            each destination empty when its step runs. */
        inline void emitShifts (Plan& plan, int to, int freeSlot) noexcept
        {
            if (freeSlot > to)
                for (int slot = freeSlot - 1; slot >= to; --slot)
                    plan.shifts[plan.numShifts++] = { slot, slot + 1 };
            else
                for (int slot = freeSlot + 1; slot <= to; ++slot)
                    plan.shifts[plan.numShifts++] = { slot, slot - 1 };
        }
    }

    /** A move inside one insert's rack: a reorder.

        Always allowed when `from` holds a plugin and both slots are in range,
        because the slot being vacated is itself the room the shift needs. */
    inline Plan within (const Rack& rack, int from, int to) noexcept
    {
        Plan plan;
        plan.sameRack = true;

        if (rack.slots <= 0 || rack.slots > maxSlots
            || ! rack.isOccupied (from)
            || to < 0 || to >= rack.slots)
            return plan;

        plan.allowed  = true;
        plan.fromSlot = from;
        plan.toSlot   = to;

        if (from == to || ! rack.occupied[to])
            return plan;                    // lands in a gap, nothing displaced

        // `from` is free by the time anything else moves, because the dragged
        // plugin is lifted out first. That is what guarantees a free slot
        // exists in that direction, so this cannot return -1 here.
        const int freeSlot = detail::freeTowards (rack, to, from);
        detail::emitShifts (plan, to, freeSlot);
        return plan;
    }

    /** A move from one insert's rack to another's.

        The source rack simply loses its plugin: nothing in it shifts, because
        a gap left behind is a gap, exactly as it is when an effect is removed.
        The destination rack follows the same rules as a reorder, except that
        the vacated slot is in another rack and so is no help, which is why this
        is the one that can be refused. */
    inline Plan across (const Rack& source, int from, const Rack& dest, int to) noexcept
    {
        Plan plan;
        plan.sameRack = false;

        if (source.slots <= 0 || source.slots > maxSlots
            || dest.slots <= 0 || dest.slots > maxSlots
            || ! source.isOccupied (from)
            || to < 0 || to >= dest.slots)
            return plan;

        if (! dest.occupied[to])
        {
            plan.allowed  = true;
            plan.fromSlot = from;
            plan.toSlot   = to;
            return plan;
        }

        // -1 means the destination rack is full. Refused rather than displacing
        // whatever is at the far end out of the rack: see the header comment.
        const int freeSlot = detail::freeBelowThenAbove (dest, to);
        if (freeSlot < 0)
            return plan;

        plan.allowed  = true;
        plan.fromSlot = from;
        plan.toSlot   = to;
        detail::emitShifts (plan, to, freeSlot);
        return plan;
    }

    /** A duplicate of the effect in `source`'s slot `from`, placed in `dest`'s
        slot `to`. The two racks may be the same rack, and `sameRack` has to say
        which, because the caller applies the shifts to the destination.

        Shaped like `across` rather than like `within` whichever it is, because
        nothing is lifted: see the header comment. The source rack is not read
        at all beyond checking that the slot being copied holds something, since
        a copy takes nothing out of it.

        Refused when the destination rack has no free slot. For a copy into its
        own rack that includes a rack whose every slot is taken, where the same
        drag as a move could never be refused: the move borrows the slot it
        vacates and the copy vacates nothing.

        **That rests on the caller passing the same value twice and is not
        something the arithmetic in here maintains.** `from` is never excluded
        from the search: it does not have to be, because in one rack it reads as
        occupied. Hand this function a stale copy of the source rack as `dest`
        and it could plan a shift onto the original. `AudioEngine::applyFxCopy`
        checks every plan against the rack it actually holds for exactly this
        class of disagreement, and refuses rather than applying half of it.

        @param sourceAndDestAreOneRack  true when `source` and `dest` are the
               same insert's rack, in which case they must be the same value.
               The caller knows which; this header cannot tell from two
               occupancies that happen to match. */
    inline Plan copyTo (const Rack& source, int from, const Rack& dest, int to,
                        bool sourceAndDestAreOneRack) noexcept
    {
        Plan plan;
        plan.kind     = Kind::copy;
        plan.sameRack = sourceAndDestAreOneRack;

        if (source.slots <= 0 || source.slots > maxSlots
            || dest.slots <= 0 || dest.slots > maxSlots
            || ! source.isOccupied (from)
            || to < 0 || to >= dest.slots)
            return plan;

        if (! dest.occupied[to])
        {
            plan.allowed  = true;
            plan.fromSlot = from;
            plan.toSlot   = to;
            return plan;
        }

        // -1 means the destination rack is full, and for a copy that is the
        // only way to be refused. Refused rather than displacing whatever is at
        // the far end out of the rack: see the header comment.
        const int freeSlot = detail::freeBelowThenAbove (dest, to);
        if (freeSlot < 0)
            return plan;

        plan.allowed  = true;
        plan.fromSlot = from;
        plan.toSlot   = to;
        detail::emitShifts (plan, to, freeSlot);
        return plan;
    }

    /** Where an address ends up once the plan has been applied.

        Addresses that name neither the plugin being moved nor one the shift
        displaced come back unchanged, which is most of them: the least
        disturbance rule above exists to keep it that way.

        For a move the dragged plugin is tested first, and testing the shifts
        first would answer identically: no shift ever reads the slot being
        vacated, because that slot is what the shifts slide into, and for a move
        between racks the two tests are about different inserts anyway. **That
        argument is about a move and does not carry to a copy**, where the
        shifts do read `fromSlot`, because nothing is vacated; the conclusion
        still holds only because the first test is gated on the kind. So the order is a
        statement of which case is the clearer one to read, not a correctness
        requirement, and `Research/fx-move-mutations.py` records a deliberate
        swap of the two as a survivor for exactly that reason. What the order
        does rest on is asserted directly instead, by the reorder sweep in
        `Tests/FxMoveTest.cpp`: no shift may name the dragged slot. */
    inline Address remap (const Plan& plan, int fromInsert, int toInsert, Address address) noexcept
    {
        if (! plan.movesAnything())
            return address;

        // Only a move relocates the plugin being dragged. For a copy the
        // original stays where it is, or is carried by the shifts below like
        // anything else the duplicate displaced, and `toSlot` belongs to the
        // new instance, which no existing address names. The header comment
        // says what answering this question the move's way would do.
        if (plan.kind == Kind::move
            && address.insert == fromInsert && address.slot == plan.fromSlot)
            return { toInsert, plan.toSlot };

        if (address.insert == toInsert)
            for (int i = 0; i < plan.numShifts; ++i)
                if (plan.shifts[i].from == address.slot)
                    return { toInsert, plan.shifts[i].to };

        return address;
    }
}
