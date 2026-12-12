// ---------------------------------------------------------------------------
// Checks what happens when an effect is moved from one slot to another:
// FxMove.h.
//
// Nothing in here can announce that it is wrong. A plan that slides the wrong
// run of slots still produces a rack full of plugins that all still process
// audio, and a remap that is off by one still produces automation lanes that
// all still move a parameter. Both of those load, play and sound plausible,
// and the second one is the worse of the two: a lane that has been redirected
// onto a different plugin is the fault Synth/ModMatrix.h exists to prevent,
// and nothing about it looks broken.
//
// So the properties below are the claims the header makes in prose, asserted
// against a rack of integers rather than against the arithmetic that happens
// to implement them. Four are worth more than the rest:
//
//   * NO LANE IS EVER REDIRECTED. Every address that resolved to a plugin
//     before the move resolves to the same plugin after it, and no two
//     addresses land on the same slot. This is the one the whole header is
//     for. It is checked over every reachable rack rather than over a few
//     shapes, because the interesting case is a rack with gaps in it and the
//     gaps are where an off by one hides.
//   * NO PLUGIN IS CREATED OR DESTROYED. The multiset of plugins across both
//     racks is identical before and after. This is what catches a replace
//     creeping in where the manuals say to shift, and it is also what catches
//     the shift order being wrong: a shift that runs onto an occupied slot
//     overwrites a plugin, and overwriting is exactly how the first version of
//     this would have gone wrong.
//   * RELATIVE ORDER IS PRESERVED. Two plugins nobody dragged come out in the
//     order they went in. A chain is an order, so an operation that quietly
//     reorders something else has changed the sound of a strip the user was
//     not editing.
//   * THE SHIFTED RUN STAYS BETWEEN THE TWO SLOTS. For a reorder, no shift
//     may name a slot outside the span from the dragged plugin's slot to the
//     one it was dropped on, and there may be no more shifts than there are
//     slots between them. That is what distinguishes the rule the header
//     cites, which slides a run into the gap being vacated, from a list
//     reorder that closes every gap behind it, and every extra slot it moves
//     is another automation lane to remap.
//
//     Its first version was a check that every slot outside the span kept its
//     occupant, which reads like the same thing and cannot fail: the applier
//     below only ever writes the slots the plan names, and the loop skipped
//     exactly those. An audit measured it against all 23 mutations in
//     Research/fx-move-mutations.py and it caught none of them. A property
//     that restates what the code it is checking already did is the kind of
//     test this project warns about, so it is bounded against the request
//     rather than against the plan now.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "FxMove.h"

#include <array>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace
{

int failures = 0;

// Capped, because a property swept over tens of thousands of racks can fail
// that many times and only the first few lines are ever read. The count stays
// complete and is what the exit code comes from.
void fail (const std::string& what)
{
    ++failures;
    if (failures <= 20)
        std::printf ("  FAIL: %s\n", what.c_str());
    else if (failures == 21)
        std::printf ("  ... further failures not printed\n");
}

void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

constexpr int maxSlots = 8;          // what kNumFxSlots is today

// A rack of plugins, as the identities of what is in each slot. Zero is empty
// and every other number is a distinct plugin instance, which is the only
// thing the properties here need to know about one.
using Ids = std::array<int, maxSlots>;

FxMove::Rack occupancyOf (const Ids& ids, int slots)
{
    FxMove::Rack rack;
    rack.slots = slots;
    for (int i = 0; i < slots; ++i)
        rack.occupied[i] = ids[(size_t) i] != 0;
    return rack;
}

// The three steps the header specifies, in its order, with the invariant each
// one rests on checked rather than assumed. `source` and `dest` are the same
// object for a reorder, which is deliberate: the aliasing is the case that
// made the lift have to come first.
void applyPlan (const FxMove::Plan& plan, Ids& source, Ids& dest, const std::string& what)
{
    if (! plan.movesAnything())
        return;

    const int moved = source[(size_t) plan.fromSlot];
    check (moved != 0, what + ": the plan moved a slot that holds nothing");
    source[(size_t) plan.fromSlot] = 0;

    for (int i = 0; i < plan.numShifts; ++i)
    {
        const auto shift = plan.shifts[i];
        check (dest[(size_t) shift.to] == 0,
               what + ": a shift ran onto a slot that was still occupied");
        check (dest[(size_t) shift.from] != 0,
               what + ": a shift moved a slot that holds nothing");
        dest[(size_t) shift.to]   = dest[(size_t) shift.from];
        dest[(size_t) shift.from] = 0;
    }

    check (dest[(size_t) plan.toSlot] == 0,
           what + ": the destination slot was not clear by the time the plugin arrived");
    dest[(size_t) plan.toSlot] = moved;
}

std::vector<int> inOrder (const Ids& ids, int slots)
{
    std::vector<int> out;
    for (int i = 0; i < slots; ++i)
        if (ids[(size_t) i] != 0)
            out.push_back (ids[(size_t) i]);
    return out;
}

std::vector<int> withoutId (std::vector<int> ids, int id)
{
    for (size_t i = 0; i < ids.size(); ++i)
        if (ids[i] == id)
        {
            ids.erase (ids.begin() + (long) i);
            break;
        }
    return ids;
}

std::vector<int> sorted (std::vector<int> ids)
{
    for (size_t i = 1; i < ids.size(); ++i)
        for (size_t j = i; j > 0 && ids[j - 1] > ids[j]; --j)
            std::swap (ids[j - 1], ids[j]);
    return ids;
}

// Every address that pointed at a plugin before the move must point at the
// same plugin after it, and no two of them may land on top of each other.
// Addresses are checked for both racks whether the move crossed them or not,
// because a remap that touches an insert it should not is as wrong as one that
// fails to touch the insert it should.
void checkAddresses (const FxMove::Plan& plan, int fromInsert, int toInsert,
                     const Ids& sourceBefore, const Ids& destBefore,
                     const Ids& sourceAfter,  const Ids& destAfter,
                     int sourceSlots, int destSlots, const std::string& what)
{
    const auto idAt = [&] (const Ids& source, const Ids& dest, int insert, int slot) -> int
    {
        const Ids& rack = (insert == fromInsert) ? source : dest;
        const int slots = (insert == fromInsert) ? sourceSlots : destSlots;
        if (slot < 0 || slot >= slots)
            return -1;                      // off the end of the rack: never valid
        return rack[(size_t) slot];
    };

    std::vector<FxMove::Address> landed;

    for (int insert : { fromInsert, toInsert })
    {
        const int slots = (insert == fromInsert) ? sourceSlots : destSlots;
        for (int slot = 0; slot < slots; ++slot)
        {
            const int before = idAt (sourceBefore, destBefore, insert, slot);
            if (before == 0)
                continue;                   // nothing was addressable here

            const auto to    = FxMove::remap (plan, fromInsert, toInsert, { insert, slot });
            const int  after = idAt (sourceAfter, destAfter, to.insert, to.slot);

            if (after != before)
                fail (what + ": a lane that addressed plugin " + std::to_string (before)
                      + " now addresses " + std::to_string (after));

            for (const auto& other : landed)
                if (other == to)
                    fail (what + ": two plugins ended up addressed by the same slot");
            landed.push_back (to);
        }

        if (insert == toInsert)
            break;                          // a reorder: the two are one rack
    }
}

// ---------------------------------------------------------------------------
// A reorder inside one rack. Swept exhaustively: every rack size, every
// occupancy pattern, every source and every destination. That is the whole
// space and it runs in a moment, which is worth far more than a sample of it
// here, because the decision the header had to make for itself (which way to
// push, and what counts as free) is only visible in the patterns with gaps in
// particular places.
// ---------------------------------------------------------------------------
void sweepReorder()
{
    for (int slots = 1; slots <= maxSlots; ++slots)
    {
        for (int pattern = 0; pattern < (1 << slots); ++pattern)
        {
            Ids before {};
            int nextId = 1;
            for (int i = 0; i < slots; ++i)
                if ((pattern >> i) & 1)
                    before[(size_t) i] = nextId++;

            const auto rack = occupancyOf (before, slots);

            for (int from = 0; from < slots; ++from)
            {
                for (int to = 0; to < slots; ++to)
                {
                    const auto plan = FxMove::within (rack, from, to);
                    const std::string what = "reorder " + std::to_string (from) + " to "
                                           + std::to_string (to) + " in pattern "
                                           + std::to_string (pattern) + " of " + std::to_string (slots);

                    if (before[(size_t) from] == 0)
                    {
                        // Nothing to drag. Refused rather than treated as a
                        // request to empty the destination, which is the one
                        // reading of it that would destroy a plugin.
                        check (! plan.allowed, what + ": moving an empty slot was allowed");
                        continue;
                    }

                    // A reorder can always be made room for, because the slot
                    // the plugin is leaving is the room. Nothing about this one
                    // may ever be refused.
                    if (! plan.allowed)
                    {
                        fail (what + ": a reorder was refused");
                        continue;
                    }

                    // No shift may read the slot being vacated. The header
                    // rests on this: it is what lets the shifts slide into
                    // that slot at all.
                    for (int i = 0; i < plan.numShifts; ++i)
                        check (plan.shifts[i].from != from,
                               what + ": a shift moved the plugin being dragged");

                    Ids after = before;
                    applyPlan (plan, after, after, what);

                    const int dragged = before[(size_t) from];

                    check (after[(size_t) to] == dragged,
                           what + ": the dragged plugin did not land on the destination slot");

                    check (sorted (inOrder (after, slots)) == sorted (inOrder (before, slots)),
                           what + ": a plugin was created or destroyed");

                    check (withoutId (inOrder (after, slots), dragged)
                               == withoutId (inOrder (before, slots), dragged),
                           what + ": the order of the plugins nobody dragged changed");

                    // The run that moves lives between the two slots the user
                    // named, and is no longer than the gap between them. Bounded
                    // against what was ASKED FOR rather than against the plan,
                    // which is what makes it a property rather than a restatement
                    // of the plan: a rule that slid a run away from the vacated
                    // slot, or one slot too far, breaks it here.
                    const int low  = from < to ? from : to;
                    const int high = from < to ? to : from;

                    check (plan.numShifts <= high - low,
                           what + ": more slots were shifted than lie between the two");

                    for (int i = 0; i < plan.numShifts; ++i)
                    {
                        const auto shift = plan.shifts[i];
                        check (shift.from >= low && shift.from <= high
                                   && shift.to >= low && shift.to <= high,
                               what + ": a shift reached outside the two slots named");
                    }

                    checkAddresses (plan, 3, 3, before, before, after, after,
                                    slots, slots, what);

                    // The one thing a reorder must never do is fill a gap it
                    // was not asked to fill: the count of occupied slots is
                    // what the rack had before.
                    check (inOrder (after, slots).size() == inOrder (before, slots).size(),
                           what + ": the number of occupied slots changed");
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// A move from one insert's rack to another's. The destination side is swept
// exhaustively, because that is where the refusal lives; the source side is
// sampled, because all the source does is lose a plugin and 256 by 256 by 64
// is a lot of iterations to prove that.
// ---------------------------------------------------------------------------
void sweepAcross()
{
    std::mt19937 rng (20261212u);

    for (int destPattern = 0; destPattern < (1 << maxSlots); ++destPattern)
    {
        for (int sample = 0; sample < 8; ++sample)
        {
            const int sourcePattern = (int) (rng() & 0xff);

            Ids source {}, dest {};
            int nextId = 1;
            for (int i = 0; i < maxSlots; ++i)
                if ((sourcePattern >> i) & 1)
                    source[(size_t) i] = nextId++;
            for (int i = 0; i < maxSlots; ++i)
                if ((destPattern >> i) & 1)
                    dest[(size_t) i] = nextId++;

            const auto sourceRack = occupancyOf (source, maxSlots);
            const auto destRack   = occupancyOf (dest, maxSlots);

            for (int from = 0; from < maxSlots; ++from)
            {
                for (int to = 0; to < maxSlots; ++to)
                {
                    const auto plan = FxMove::across (sourceRack, from, destRack, to);
                    const std::string what = "move " + std::to_string (from) + " to "
                                           + std::to_string (to) + ", racks "
                                           + std::to_string (sourcePattern) + " and "
                                           + std::to_string (destPattern);

                    if (source[(size_t) from] == 0)
                    {
                        check (! plan.allowed, what + ": moving an empty slot was allowed");
                        continue;
                    }

                    // Refused when and only when the destination rack is full.
                    // Refusing rather than displacing whatever sits at the far
                    // end is the decision the manuals do not reach, so it is
                    // asserted both ways round here.
                    const bool hasRoom = destRack.freeCount() > 0;
                    check (plan.allowed == hasRoom,
                           what + (hasRoom ? ": a move into a rack with room was refused"
                                           : ": a move into a full rack was allowed"));
                    if (! plan.allowed)
                    {
                        // A refused move must be inert. Nothing in the plan may
                        // describe work to do.
                        check (plan.numShifts == 0, what + ": a refused move carried shifts");
                        continue;
                    }

                    Ids sourceAfter = source, destAfter = dest;
                    applyPlan (plan, sourceAfter, destAfter, what);

                    const int dragged = source[(size_t) from];

                    check (destAfter[(size_t) to] == dragged,
                           what + ": the plugin did not land on the destination slot");
                    check (sourceAfter[(size_t) from] == 0,
                           what + ": the source slot still holds the plugin");

                    auto beforeAll = inOrder (source, maxSlots);
                    for (int id : inOrder (dest, maxSlots))
                        beforeAll.push_back (id);
                    auto afterAll = inOrder (sourceAfter, maxSlots);
                    for (int id : inOrder (destAfter, maxSlots))
                        afterAll.push_back (id);
                    check (sorted (afterAll) == sorted (beforeAll),
                           what + ": a plugin was created or destroyed");

                    // The source rack keeps a gap where the plugin was, the way
                    // it does when an effect is removed, and nothing else in it
                    // moves at all.
                    for (int slot = 0; slot < maxSlots; ++slot)
                        if (slot != from)
                            check (sourceAfter[(size_t) slot] == source[(size_t) slot],
                                   what + ": the source rack moved something other than the plugin");

                    check (withoutId (inOrder (destAfter, maxSlots), dragged)
                               == inOrder (dest, maxSlots),
                           what + ": the order of the destination rack changed");

                    checkAddresses (plan, 1, 2, source, dest, sourceAfter, destAfter,
                                    maxSlots, maxSlots, what);
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Dragging a plugin away and dragging it back.
//
// It does NOT put the rack back as it was, and that is the behaviour rather
// than a fault: a push is permanent in a positional rack, so a plugin the
// first drag displaced stays displaced. Cubase's rack behaves the same way.
// What must come back is the ORDER and the dragged plugin's own slot, so that
// is what is asserted. Written down because the obvious property to assert
// here is identity, and asserting identity would have forced the wrong
// implementation: a rack that closes its gaps round trips perfectly and
// renumbers slots nobody touched.
// ---------------------------------------------------------------------------
void sweepThereAndBack()
{
    for (int pattern = 0; pattern < (1 << maxSlots); ++pattern)
    {
        Ids before {};
        int nextId = 1;
        for (int i = 0; i < maxSlots; ++i)
            if ((pattern >> i) & 1)
                before[(size_t) i] = nextId++;

        for (int from = 0; from < maxSlots; ++from)
        {
            if (before[(size_t) from] == 0)
                continue;

            for (int to = 0; to < maxSlots; ++to)
            {
                const std::string what = "there and back " + std::to_string (from) + "/"
                                       + std::to_string (to) + " in pattern "
                                       + std::to_string (pattern);

                Ids middle = before;
                applyPlan (FxMove::within (occupancyOf (before, maxSlots), from, to),
                           middle, middle, what);

                Ids after = middle;
                applyPlan (FxMove::within (occupancyOf (middle, maxSlots), to, from),
                           after, after, what);

                check (after[(size_t) from] == before[(size_t) from],
                       what + ": the plugin did not come back to its own slot");
                check (inOrder (after, maxSlots) == inOrder (before, maxSlots),
                       what + ": the order did not come back");
            }
        }
    }
}

// ---------------------------------------------------------------------------
// What a plan says when it is asked for something that makes no sense. Every
// one of these has to be refused rather than clamped: a slot number that came
// from somewhere unexpected is a bug upstream, and the cheapest way to turn it
// into a destroyed plugin is to round it to the nearest slot that exists.
// ---------------------------------------------------------------------------
void checkRefusals()
{
    Ids ids {};
    ids[0] = 1;
    ids[3] = 2;
    const auto rack = occupancyOf (ids, maxSlots);

    check (! FxMove::within (rack, -1, 2).allowed,   "a negative source was allowed");
    check (! FxMove::within (rack, 99, 2).allowed,   "a source past the end was allowed");
    check (! FxMove::within (rack, 0, -1).allowed,   "a negative destination was allowed");
    check (! FxMove::within (rack, 0, 99).allowed,   "a destination past the end was allowed");
    check (! FxMove::within (rack, 1, 2).allowed,    "an empty source slot was allowed");

    // A rack that claims more slots than a plan can hold, which is the shape a
    // later version of this studio with a longer rack would arrive in. Refused
    // rather than written past the end of the plan.
    FxMove::Rack tooBig;
    tooBig.slots = FxMove::maxSlots + 1;
    for (int i = 0; i < FxMove::maxSlots; ++i)
        tooBig.occupied[i] = true;
    check (! FxMove::within (tooBig, 0, 1).allowed,  "a rack longer than a plan was allowed");
    check (! FxMove::across (tooBig, 0, rack, 1).allowed,
           "a source rack longer than a plan was allowed");
    check (! FxMove::across (rack, 0, tooBig, 1).allowed,
           "a destination rack longer than a plan was allowed");

    FxMove::Rack empty;
    empty.slots = 0;
    check (! FxMove::within (empty, 0, 0).allowed,   "a rack with no slots was allowed");

    // Putting a plugin back where it already is. Allowed, because a user who
    // drops a plugin on its own slot has not asked for anything to go wrong,
    // and it must do nothing at all: a no-op that emitted a shift would move
    // the rack under an address that was not remapped.
    const auto same = FxMove::within (rack, 3, 3);
    check (same.allowed,            "dropping a plugin on its own slot was refused");
    check (! same.movesAnything(),  "dropping a plugin on its own slot was not a no-op");
    check (same.numShifts == 0,     "dropping a plugin on its own slot emitted a shift");
    check (FxMove::remap (same, 1, 1, { 1, 3 }) == FxMove::Address { 1, 3 },
           "a no-op move moved an address");
}

// ---------------------------------------------------------------------------
// The two shapes from the manuals, pinned as the examples they are, so that a
// later change which still satisfies every property above but no longer does
// what Steinberg and Apple describe fails here with the citation in front of
// it.
// ---------------------------------------------------------------------------
void checkDocumentedShapes()
{
    // "If the destination slot already contains an insert effect, this effect
    // is moved to the next insert slot" (Steinberg, Rearranging Insert
    // Effects). Dragging slot 5 onto slot 2 of a full top half pushes the run
    // down, and the plugin that was at 2 ends up at 3.
    {
        Ids ids { 1, 2, 3, 4, 5, 6, 0, 0 };
        Ids after = ids;
        applyPlan (FxMove::within (occupancyOf (ids, maxSlots), 5, 2), after, after, "steinberg");
        const Ids want { 1, 2, 6, 3, 4, 5, 0, 0 };
        check (after == want, "an upward drag did not push the destination occupant down one slot");
    }

    // The same shape the other way up. Nothing documents which way to push
    // when the drag goes down the rack, and the answer here is that the run
    // slides into the slot being vacated, so the plugin that was at 5 ends up
    // at 4 and the gap left behind is at 2. A rule that pushed downward
    // instead would have had to refuse this drop once the rack filled up.
    {
        Ids ids { 1, 2, 3, 4, 5, 6, 0, 0 };
        Ids after = ids;
        applyPlan (FxMove::within (occupancyOf (ids, maxSlots), 2, 5), after, after, "downward");
        const Ids want { 1, 2, 4, 5, 6, 3, 0, 0 };
        check (after == want, "a downward drag did not slide the run into the vacated slot");
    }

    // A drop into a gap is a plain move and the rack does not close up behind
    // it: "The insert effect is removed from the source slot and placed on the
    // destination slot" (Steinberg).
    {
        Ids ids { 1, 2, 0, 0, 3, 0, 0, 0 };
        Ids after = ids;
        applyPlan (FxMove::within (occupancyOf (ids, maxSlots), 0, 6), after, after, "gap");
        const Ids want { 0, 2, 0, 0, 3, 0, 1, 0 };
        check (after == want, "a drop into a gap did not leave the rack alone");
    }

    // A move to another insert has no vacated slot in the destination to slide
    // toward, so the direction there is Steinberg's documented one and the
    // occupant goes DOWN: "this effect is moved to the next insert slot".
    //
    // Pinned because nothing else can see it. Sliding the destination's run
    // upward instead satisfies every property in this file: the order is
    // preserved either way, nothing is created or destroyed, and the addresses
    // follow. The direction is a citation rather than a consequence, so it is
    // checked against the citation. A mutation that reversed it survived the
    // whole of the rest of this file.
    //
    // The rack here has a gap on BOTH sides of the destination, which is the
    // only shape that can tell the directions apart: with a gap only below,
    // the rule that searches upward first finds nothing there and falls back
    // to the same answer. A pinned case without a gap above proves nothing,
    // which is how the first version of this check let a reversed search pass.
    {
        const Ids source { 9, 0, 0, 0, 0, 0, 0, 0 };
        const Ids dest   { 0, 1, 2, 0, 3, 0, 0, 0 };
        Ids sourceAfter = source, destAfter = dest;
        applyPlan (FxMove::across (occupancyOf (source, maxSlots), 0,
                                   occupancyOf (dest, maxSlots), 1),
                   sourceAfter, destAfter, "across");

        const Ids wantDest { 0, 9, 1, 2, 3, 0, 0, 0 };
        check (destAfter == wantDest,
               "a drop on another insert's occupied slot did not push the occupant down");
        check (sourceAfter == Ids { 0, 0, 0, 0, 0, 0, 0, 0 },
               "the source rack did not simply lose the plugin");
    }

    // Upward only when there is no room below at all, which no manual reaches
    // and which is the alternative to refusing a drop into a rack that plainly
    // has a slot free in it.
    {
        const Ids source { 9, 0, 0, 0, 0, 0, 0, 0 };
        const Ids dest   { 0, 1, 2, 3, 4, 5, 6, 7 };
        Ids sourceAfter = source, destAfter = dest;
        applyPlan (FxMove::across (occupancyOf (source, maxSlots), 0,
                                   occupancyOf (dest, maxSlots), 2),
                   sourceAfter, destAfter, "across, full below");

        const Ids wantDest { 1, 2, 9, 3, 4, 5, 6, 7 };
        check (destAfter == wantDest,
               "a drop with no room below did not slide the run up into the only gap");
    }
}

} // namespace

int main()
{
    std::printf ("FxMove\n");
    sweepReorder();
    sweepAcross();
    sweepThereAndBack();
    checkRefusals();
    checkDocumentedShapes();

    if (failures > 0)
    {
        std::printf ("%d failure(s)\n", failures);
        return 1;
    }

    std::printf ("  all properties hold\n");
    return 0;
}
