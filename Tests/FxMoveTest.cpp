// ---------------------------------------------------------------------------
// Checks what happens when an effect is moved from one slot to another, and
// what happens when it is duplicated instead: FxMove.h.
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
// A COPY IS THE SAME GESTURE WITH ONE THING TAKEN OUT OF THE ARITHMETIC, AND
// EVERY DIFFERENCE BELOW FOLLOWS FROM IT. Nothing is lifted. A copy is applied
// in two steps, the shifts and then a brand new identity into the slot it was
// dropped on, where a move has three. Two consequences, and the file asserts
// both rather than taking the header's word for them:
//
//   * THE ROOM HAS TO BE REAL. A reorder inside one rack can never be refused,
//     because the slot being vacated is the room. A copy vacates nothing, so a
//     full rack is full even when it is the rack the copy came from, and the
//     slot being copied from is not room however much it looks like it: the
//     original stays in it. Allowing that drop would write the duplicate over
//     the original. The pair that says this is the same drag, on the same full
//     rack, allowed as a move and refused as a copy, and it is pinned as well
//     as swept because a plan carrying the wrong kind satisfies every property
//     about counts and order.
//   * THE SOURCE ADDRESS FORKS RATHER THAN TRAVELS. A move takes its
//     automation with it, so the dragged plugin's address becomes the
//     destination. A copy leaves the original in the chain and still playing,
//     so that address has to stay on the original, which may itself have been
//     pushed aside to make room, and the slot the duplicate took is named by
//     no address that existed before. Answer the move's question for a copy
//     and every lane on the original jumps onto the duplicate the moment it is
//     made: the plugin still in the chain has none and the new one drives
//     curves nobody aimed at it. Nothing errors and the project still loads,
//     which is this file's whole subject.
//
//     So the remap of the source address is checked against where the ORIGINAL
//     ended up, read out of the applied rack rather than predicted from the
//     plan, and separately checked never to name the duplicate's slot. It is
//     asserted for a copy inside one rack as well as across two, because the
//     one rack case is where the original really does move and so the one
//     where a move's answer looks most plausible.
//
// `checkAddresses` is reused for both gestures unchanged. It asks only whether
// every address that resolved to a plugin still resolves to the same plugin,
// which is a question about identities rather than about which gesture moved
// them, so it assumes nothing about the dragged plugin having relocated.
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
// DUPLICATING AN EFFECT. The two steps the header specifies for a copy, in its
// order: the shifts, and then a brand new identity into the slot it was
// dropped on. There is no lift, which is the whole difference.
//
// Returns the identity that was duplicated, read before the shifts run,
// because a copy into its own rack can carry the original along with
// everything else the duplicate displaced. `source` and `dest` are the same
// object in that case, and that aliasing is what the refusal exists for: there
// is no lift to make a hole in the rack first.
// ---------------------------------------------------------------------------
int applyCopyPlan (const FxMove::Plan& plan, Ids& source, Ids& dest, int newId,
                   const std::string& what)
{
    check (plan.movesAnything(), what + ": an allowed copy had nothing to do");
    if (! plan.movesAnything())
        return 0;

    const int original = source[(size_t) plan.fromSlot];
    check (original != 0, what + ": the plan duplicated a slot that holds nothing");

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
           what + ": the destination slot was not clear by the time the duplicate arrived");
    dest[(size_t) plan.toSlot] = newId;
    return original;
}

// Everything one copy has to satisfy, for one before state and one drag.
// Called from both sweeps, so that a copy inside one rack and a copy between
// two are held to exactly the same claims: the header says a copy is `across`
// shaped whichever it is, and that is itself one of the claims.
//
// `oneRack` true means `sourceBefore` and `destBefore` are two names for the
// same rack and `fromInsert` and `toInsert` are the same insert, which is how
// the caller knows and the header does not.
void checkCopy (const Ids& sourceBefore, const Ids& destBefore,
                int sourceSlots, int destSlots, int from, int to, bool oneRack,
                int fromInsert, int toInsert, const std::string& what)
{
    const auto sourceRack = occupancyOf (sourceBefore, sourceSlots);
    const auto destRack   = occupancyOf (destBefore, destSlots);

    const auto plan = FxMove::copyTo (sourceRack, from, destRack, to, oneRack);

    check (plan.kind == FxMove::Kind::copy, what + ": a copy was not planned as a copy");
    check (plan.sameRack == oneRack,
           what + ": the plan disagreed with the caller about whether the racks are one");

    if (sourceBefore[(size_t) from] == 0)
    {
        // Nothing to duplicate. Refused rather than read as a request to put
        // something empty into the destination, which would displace a plugin
        // to make room for nothing.
        check (! plan.allowed, what + ": copying an empty slot was allowed");
        return;
    }

    // Refused when and only when the destination rack has no free slot in it,
    // asserted both ways round because refusing is this project's own decision
    // rather than anybody's documented rule. A full rack is full even when it
    // is the rack the copy came from: the original stays in its slot, so that
    // slot is not room.
    const bool hasRoom = destRack.freeCount() > 0;
    check (plan.allowed == hasRoom,
           what + (hasRoom ? ": a copy into a rack with room was refused"
                           : ": a copy into a full rack was allowed"));

    if (! plan.allowed)
    {
        // A refused copy is inert: no work described, no slots named, and
        // every address in either rack comes back exactly as it went in.
        check (plan.numShifts == 0, what + ": a refused copy carried shifts");
        check (plan.fromSlot == -1 && plan.toSlot == -1,
               what + ": a refused copy named slots to act on");
        check (! plan.movesAnything(), what + ": a refused copy claimed to do something");

        for (int insert : { fromInsert, toInsert })
            for (int slot = 0; slot < maxSlots; ++slot)
                check (FxMove::remap (plan, fromInsert, toInsert, { insert, slot })
                           == FxMove::Address { insert, slot },
                       what + ": a refused copy moved an address");
        return;
    }

    // Every allowed copy does something, including one dropped on the slot it
    // came from: the duplicate takes that slot and the original is carried out
    // of it by the shifts. WHICH SIDE of the duplicate the original lands on is
    // not fixed, and this comment used to say it was: a rack with a gap below
    // slides the run down and the original ends up later in the chain, and a
    // rack whose only room is above slides it up and the duplicate is the later
    // of the two. `FxMove.h` records the measurement, and the case that shows
    // it is pinned in `checkDocumentedCopyShapes`. Which of the two is the
    // automated one does not move either way: the lanes stay on the original.
    check (plan.movesAnything(), what + ": an allowed copy claimed to do nothing");
    check (plan.fromSlot == from && plan.toSlot == to,
           what + ": the plan named slots nobody asked for");

    // Every shift is one step, inside the destination rack. One step is
    // Steinberg's sentence for both gestures: "the existing effect is moved
    // down one slot".
    for (int i = 0; i < plan.numShifts; ++i)
    {
        const auto shift = plan.shifts[i];
        check (shift.from >= 0 && shift.from < destSlots
                   && shift.to >= 0 && shift.to < destSlots,
               what + ": a shift reached outside the destination rack");
        check (shift.to - shift.from == 1 || shift.from - shift.to == 1,
               what + ": a shift moved a plugin more than one slot");
    }

    // Making room is one rule for both gestures, which is what lets the header
    // say a copy is `across` shaped whichever rack it lands in. Asserted
    // against `across` itself rather than restated here, so a copy that grew
    // its own idea of which way to push, or of when there is room, fails even
    // where the direction is invisible to every other property.
    const auto asAcross = FxMove::across (sourceRack, from, destRack, to);
    check (asAcross.allowed == plan.allowed
               && asAcross.toSlot == plan.toSlot
               && asAcross.numShifts == plan.numShifts,
           what + ": the copy did not make room the way a move between racks does");
    for (int i = 0; i < plan.numShifts && i < asAcross.numShifts; ++i)
        check (asAcross.shifts[i] == plan.shifts[i],
               what + ": the copy shifted a different run from the move");

    // Apply it. The duplicate arrives as an identity nothing in either rack
    // has, which is what lets the conservation check below say that one
    // plugin appeared and nothing else did.
    constexpr int newId = 90;

    Ids sourceAfter = sourceBefore, destOwn = destBefore;
    Ids& destAfter = oneRack ? sourceAfter : destOwn;

    const int original = applyCopyPlan (plan, sourceAfter, destAfter, newId, what);

    check (destAfter[(size_t) to] == newId,
           what + ": the duplicate did not land on the slot it was dropped on");

    check (inOrder (destAfter, destSlots).size() == inOrder (destBefore, destSlots).size() + 1,
           what + ": the destination rack did not gain exactly one plugin");

    auto beforeAll = inOrder (sourceBefore, sourceSlots);
    auto afterAll  = inOrder (sourceAfter,  sourceSlots);
    if (! oneRack)
    {
        for (int id : inOrder (destBefore, destSlots))
            beforeAll.push_back (id);
        for (int id : inOrder (destAfter, destSlots))
            afterAll.push_back (id);
    }
    beforeAll.push_back (newId);
    check (sorted (afterAll) == sorted (beforeAll),
           what + ": a plugin was created or destroyed");

    // A COPY IS NOT A LINK. Every identity sits in exactly one slot afterwards,
    // so the duplicate is an instance of its own rather than a second reference
    // to the original, and the original is still in a slot of its own. A plan
    // that asked for the duplicate to be put where the original still sits
    // reads as one identity in two places here.
    {
        const auto all = sorted (afterAll);
        for (size_t i = 1; i < all.size(); ++i)
            check (all[i] != all[i - 1], what + ": one plugin ended up in two slots");
    }

    // The duplicate aside, the plugins come out in the order they went in, and
    // between two racks the source rack is not touched at all, because a copy
    // takes nothing out of it.
    check (withoutId (inOrder (destAfter, destSlots), newId) == inOrder (destBefore, destSlots),
           what + ": the order of the destination rack changed");
    if (! oneRack)
        check (sourceAfter == sourceBefore,
               what + ": a copy changed the rack it was taken from");

    checkAddresses (plan, fromInsert, toInsert, sourceBefore, destBefore,
                    sourceAfter, destAfter, sourceSlots, destSlots, what);

    // THE FORK. The address of the plugin that was dragged names the ORIGINAL
    // afterwards, wherever the shifts left it, and never the slot the
    // duplicate took. Where the original ended up is read out of the applied
    // rack rather than predicted, so a plan and a remap that agree with each
    // other and disagree with the rack cannot both pass.
    int originalSlot = -1;
    for (int slot = 0; slot < sourceSlots; ++slot)
        if (sourceAfter[(size_t) slot] == original)
            originalSlot = slot;

    if (originalSlot < 0)
    {
        fail (what + ": the original is no longer in the rack it was copied from");
    }
    else
    {
        const auto forked = FxMove::remap (plan, fromInsert, toInsert,
                                           { fromInsert, plan.fromSlot });
        check (forked == FxMove::Address { fromInsert, originalSlot },
               what + ": the source address stopped naming the original");
        check (! (forked == FxMove::Address { toInsert, plan.toSlot }),
               what + ": the source address was handed to the duplicate");
    }
}

// `Kind` is not cosmetic, swept rather than only pinned: wherever a copy is
// allowed, the dragged plugin's address must NOT come out where the same drag
// as a move would have sent it. A move takes its lanes to the destination; a
// copy leaves them on the original, which is still in the chain. Equal answers
// here mean the duplicate has been handed the original's automation, which is
// the one fault this header exists to prevent and the one that looks like
// nothing at all.
void checkGesturesDiffer (const FxMove::Plan& asCopy, const FxMove::Plan& asMove,
                          int fromInsert, int toInsert, int from, const std::string& what)
{
    if (! asCopy.allowed)
        return;

    const FxMove::Address dragged { fromInsert, from };
    check (! (FxMove::remap (asCopy, fromInsert, toInsert, dragged)
                  == FxMove::remap (asMove, fromInsert, toInsert, dragged)),
           what + ": a copy sent the dragged plugin's lanes where a move would have");
}

// ---------------------------------------------------------------------------
// A copy inside one rack. Swept exhaustively: every rack size, every occupancy
// pattern, every source and every destination. No part of this space is safe
// to sample, because the refusal lives in here as much as in the two rack
// case, which is the thing that is not true of a move, and because the shapes
// that tell the directions and the fork apart are the ones with gaps in
// particular places.
// ---------------------------------------------------------------------------
void sweepCopyWithin()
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
                    const std::string what = "copy " + std::to_string (from) + " to "
                                           + std::to_string (to) + " in pattern "
                                           + std::to_string (pattern) + " of "
                                           + std::to_string (slots);

                    checkCopy (before, before, slots, slots, from, to, true, 3, 3, what);

                    if (before[(size_t) from] == 0)
                        continue;

                    const auto asCopy = FxMove::copyTo (rack, from, rack, to, true);
                    const auto asMove = FxMove::within (rack, from, to);

                    // The pair that tells the two gestures apart, over the whole
                    // space rather than at one pinned shape: a reorder can always
                    // be made room for and a copy only when the rack really has
                    // some. The difference is the lift and nothing else.
                    check (asMove.allowed, what + ": a reorder was refused");
                    check (asCopy.allowed == (rack.freeCount() > 0),
                           what + ": a copy was not refused exactly when the rack is full");

                    // Dropping a plugin on its own slot is nothing for a move
                    // and a real edit for a copy. It is the drop a user is most
                    // likely to try, so treating it as a no-op would make it the
                    // one drop that silently does nothing.
                    if (from == to)
                    {
                        check (! asMove.movesAnything(),
                               what + ": a move onto its own slot was not a no-op");
                        if (asCopy.allowed)
                            check (asCopy.movesAnything(),
                                   what + ": a copy onto its own slot did nothing");
                    }

                    checkGesturesDiffer (asCopy, asMove, 3, 3, from, what);
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// A copy from one insert's rack to another's. The destination side is swept
// exhaustively, because that is where the refusal and the direction live; the
// source side is sampled, because all a copy asks of the source rack is that
// the slot holds something and 256 by 256 by 64 is a lot of iterations to
// prove that nothing in it moves.
// ---------------------------------------------------------------------------
void sweepCopyAcross()
{
    std::mt19937 rng (20261227u);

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
                    const std::string what = "copy " + std::to_string (from) + " to "
                                           + std::to_string (to) + ", racks "
                                           + std::to_string (sourcePattern) + " and "
                                           + std::to_string (destPattern);

                    checkCopy (source, dest, maxSlots, maxSlots, from, to, false, 1, 2, what);

                    if (source[(size_t) from] == 0)
                        continue;

                    checkGesturesDiffer (FxMove::copyTo (sourceRack, from, destRack, to, false),
                                         FxMove::across (sourceRack, from, destRack, to),
                                         1, 2, from, what);
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// What a copy says when it is asked for something that makes no sense, and the
// one refusal that is a decision rather than a guard.
// ---------------------------------------------------------------------------
void checkCopyRefusals()
{
    Ids ids {};
    ids[0] = 1;
    ids[3] = 2;
    const auto rack = occupancyOf (ids, maxSlots);

    check (! FxMove::copyTo (rack, -1, rack, 2, true).allowed,
           "copying a negative source was allowed");
    check (! FxMove::copyTo (rack, 99, rack, 2, true).allowed,
           "copying a source past the end was allowed");
    check (! FxMove::copyTo (rack, 0, rack, -1, true).allowed,
           "a copy to a negative destination was allowed");
    check (! FxMove::copyTo (rack, 0, rack, 99, true).allowed,
           "a copy to a destination past the end was allowed");
    check (! FxMove::copyTo (rack, 1, rack, 2, true).allowed,
           "copying an empty source slot was allowed");

    FxMove::Rack tooBig;
    tooBig.slots = FxMove::maxSlots + 1;
    for (int i = 0; i < FxMove::maxSlots; ++i)
        tooBig.occupied[i] = true;
    check (! FxMove::copyTo (tooBig, 0, rack, 1, false).allowed,
           "a source rack longer than a plan was allowed to be copied from");
    check (! FxMove::copyTo (rack, 0, tooBig, 1, false).allowed,
           "a destination rack longer than a plan was allowed to be copied into");

    FxMove::Rack empty;
    empty.slots = 0;
    check (! FxMove::copyTo (empty, 0, rack, 0, false).allowed,
           "a source rack with no slots was allowed");
    check (! FxMove::copyTo (rack, 0, empty, 0, false).allowed,
           "a destination rack with no slots was allowed");

    // Two racks of different lengths. Nothing in the studio has a pair like
    // this today, because every insert holds the same eight slots, and that is
    // exactly why it is pinned: a destination slot checked against the SOURCE
    // rack's length is invisible everywhere else in this file, and it lets a
    // copy name a slot the destination does not have.
    FxMove::Rack shortRack;
    shortRack.slots = 4;
    shortRack.occupied[0] = true;
    check (! FxMove::copyTo (rack, 0, shortRack, 6, false).allowed,
           "a copy past the end of a shorter destination rack was allowed");
    check (FxMove::copyTo (rack, 0, shortRack, 2, false).allowed,
           "a copy into a shorter destination rack that has room was refused");
    check (! FxMove::copyTo (shortRack, 6, rack, 2, false).allowed,
           "a copy from past the end of a shorter source rack was allowed");

    // THE ONE THE WHOLE DISTINCTION RESTS ON. A full rack has no room for a
    // duplicate, and the slot being copied from is not room however much it
    // looks like it: a reorder borrows that slot because the plugin is lifted
    // out of it first, and a copy leaves the original sitting in it. Allowing
    // this drop would put the duplicate on top of the original, which is the
    // one outcome a positional rack must never produce.
    Ids full {};
    for (int i = 0; i < maxSlots; ++i)
        full[(size_t) i] = i + 1;
    const auto fullRack = occupancyOf (full, maxSlots);

    check (FxMove::within (fullRack, 0, 3).allowed,
           "a reorder inside a full rack was refused");
    check (! FxMove::copyTo (fullRack, 0, fullRack, 3, true).allowed,
           "a copy inside a full rack was allowed");
    check (! FxMove::copyTo (fullRack, 0, fullRack, 0, true).allowed,
           "a copy onto its own slot in a full rack was allowed");
    check (! FxMove::copyTo (rack, 0, fullRack, 3, false).allowed,
           "a copy into another insert's full rack was allowed");

    // And a refused copy is inert, which is the point of refusing rather than
    // displacing: there is nothing for a caller to apply and no address moves.
    const auto refused = FxMove::copyTo (fullRack, 0, fullRack, 3, true);
    check (refused.numShifts == 0,      "a refused copy carried shifts");
    check (refused.fromSlot == -1 && refused.toSlot == -1,
           "a refused copy named slots to act on");
    check (! refused.movesAnything(),   "a refused copy claimed to do something");
    for (int slot = 0; slot < maxSlots; ++slot)
        check (FxMove::remap (refused, 1, 1, { 1, slot }) == FxMove::Address { 1, slot },
               "a refused copy moved an address");
}

// ---------------------------------------------------------------------------
// The shapes from the manuals for a copy, pinned as the examples they are, so
// that a later change which still satisfies every property above but no longer
// does what Steinberg describes fails here with the citation in front of it.
// ---------------------------------------------------------------------------
void checkDocumentedCopyShapes()
{
    constexpr int dup = 90;         // the duplicate, as a fresh identity

    // "If the destination slot already contains an insert effect, the existing
    // effect is moved down one slot" (Steinberg, Nuendo and Cubase Operation
    // Manual v12, Copying Insert Effects). The v8 wording of that same page
    // says it is replaced instead, and is deliberately not followed: see the
    // header.
    {
        const Ids ids { 1, 2, 3, 0, 0, 0, 0, 0 };
        const auto rack = occupancyOf (ids, maxSlots);
        Ids after = ids;
        applyCopyPlan (FxMove::copyTo (rack, 0, rack, 1, true), after, after, dup,
                       "copy onto an occupied slot");
        const Ids want { 1, dup, 2, 3, 0, 0, 0, 0 };
        check (after == want,
               "a copy onto an occupied slot did not push the occupant down one");
    }

    // A copy dropped on the slot it came from, on a rack with room below it.
    // Steinberg's sentence does not exempt the source slot, so the original is
    // the occupant that moves down one and the duplicate takes its place. This
    // is the drop a user is most likely to try, and the lanes on the original
    // have to follow the original.
    //
    // "On a rack with room below it" is the whole of what this case pins and is
    // why the one after it exists. Read as the general rule it is wrong, which
    // `FxMove.h` records at length.
    {
        const Ids ids { 1, 2, 0, 0, 0, 0, 0, 0 };
        const auto rack = occupancyOf (ids, maxSlots);
        const auto plan = FxMove::copyTo (rack, 0, rack, 0, true);
        check (plan.movesAnything(), "a copy onto its own slot was a no-op");

        Ids after = ids;
        applyCopyPlan (plan, after, after, dup, "copy onto its own slot");
        const Ids want { dup, 1, 2, 0, 0, 0, 0, 0 };
        check (after == want,
               "a copy onto its own slot did not put the original one slot later");
        check (FxMove::remap (plan, 4, 4, { 4, 0 }) == FxMove::Address { 4, 1 },
               "a copy onto its own slot left the original's lanes on the duplicate");
    }

    // THE SAME DROP ON A RACK WHOSE ONLY ROOM IS ABOVE, which is the case that
    // proves the rule the one above is not. `FxMove.h` states it as a
    // measurement: "a rack full except slot 0 with the original in slot 3: the
    // run slides up, the original lands in slot 2, and it is the duplicate that
    // is later in the chain". Pinned here so that claim comes from something
    // that still runs, rather than from a sentence nothing reproduces.
    //
    // The automation is the half that does not move with the gap pattern. The
    // lanes follow the original to slot 2, so they are on the EARLIER of the
    // two instances here and on the later one in the case above, and in both
    // they are on the plugin that was already playing.
    {
        const Ids ids { 0, 1, 2, 3, 4, 5, 6, 7 };
        const auto rack = occupancyOf (ids, maxSlots);
        const auto plan = FxMove::copyTo (rack, 3, rack, 3, true);

        Ids after = ids;
        const int original = applyCopyPlan (plan, after, after, dup, "copy onto its own slot, no room below");

        const Ids want { 1, 2, 3, dup, 4, 5, 6, 7 };
        check (after == want,
               "a copy onto its own slot with no room below did not slide the run up");
        check (original == 3, "the wrong plugin was read as the original");
        check (FxMove::remap (plan, 4, 4, { 4, 3 }) == FxMove::Address { 4, 2 },
               "the original's lanes did not follow it up the rack");
    }

    // A copy into a gap is a plain placement and the rack does not close up
    // behind it, exactly as a move into a gap is.
    {
        const Ids ids { 1, 2, 0, 0, 3, 0, 0, 0 };
        const auto rack = occupancyOf (ids, maxSlots);
        Ids after = ids;
        applyCopyPlan (FxMove::copyTo (rack, 0, rack, 6, true), after, after, dup,
                       "copy into a gap");
        const Ids want { 1, 2, 0, 0, 3, 0, dup, 0 };
        check (after == want, "a copy into a gap did not leave the rack alone");
    }

    // Onto another insert's occupied slot: the occupant goes down, the way the
    // move's pinned shape does, and the source rack keeps its plugin. That
    // last line is the whole of what a copy is, and it is the only thing that
    // separates this shape from the move's.
    //
    // The rack has a gap on BOTH sides of the destination, which is the only
    // shape that can tell the two search directions apart: with a gap only
    // below, a rule that searched upward first finds nothing there and falls
    // back to the same answer.
    {
        const Ids source { 9, 0, 0, 0, 0, 0, 0, 0 };
        const Ids dest   { 0, 1, 2, 0, 3, 0, 0, 0 };
        Ids sourceAfter = source, destAfter = dest;
        applyCopyPlan (FxMove::copyTo (occupancyOf (source, maxSlots), 0,
                                       occupancyOf (dest, maxSlots), 1, false),
                       sourceAfter, destAfter, dup, "copy across");

        const Ids wantDest { 0, dup, 1, 2, 3, 0, 0, 0 };
        check (destAfter == wantDest,
               "a copy onto another insert's occupied slot did not push the occupant down");
        check (sourceAfter == source,
               "a copy took the plugin out of the rack it came from");
    }

    // Upward only when there is no room below at all, for a copy as for a move.
    {
        const Ids source { 9, 0, 0, 0, 0, 0, 0, 0 };
        const Ids dest   { 0, 1, 2, 3, 4, 5, 6, 7 };
        Ids sourceAfter = source, destAfter = dest;
        applyCopyPlan (FxMove::copyTo (occupancyOf (source, maxSlots), 0,
                                       occupancyOf (dest, maxSlots), 2, false),
                       sourceAfter, destAfter, dup, "copy across, full below");

        const Ids wantDest { 1, 2, dup, 3, 4, 5, 6, 7 };
        check (destAfter == wantDest,
               "a copy with no room below did not slide the run up into the only gap");
    }

    // Room is consumed. A rack with one slot free takes one duplicate and then
    // has none, which is what makes the refusal a bound on the rack as it is
    // rather than a statement about the rack the user started with.
    {
        const Ids ids { 1, 2, 3, 4, 5, 6, 7, 0 };
        const auto rack = occupancyOf (ids, maxSlots);
        const auto first = FxMove::copyTo (rack, 0, rack, 2, true);
        check (first.allowed, "a copy into the one free slot of a rack was refused");

        Ids after = ids;
        applyCopyPlan (first, after, after, dup, "room is consumed");
        const Ids want { 1, 2, dup, 3, 4, 5, 6, 7 };
        check (after == want, "a copy into the last free slot slid the wrong run");

        const auto filled = occupancyOf (after, maxSlots);
        check (! FxMove::copyTo (filled, 0, filled, 2, true).allowed,
               "a second copy into a rack the first one filled was allowed");
    }
}

// ---------------------------------------------------------------------------
// `Kind` is not cosmetic. The two gestures share the arithmetic that makes
// room and differ in exactly two places. Pinned as well as swept because a
// plan carrying the wrong kind satisfies every property about counts, order
// and conservation: the two places it shows are whether the room has to be
// real and where the dragged plugin's automation ends up.
// ---------------------------------------------------------------------------
void checkKindIsNotCosmetic()
{
    Ids full {};
    for (int i = 0; i < maxSlots; ++i)
        full[(size_t) i] = i + 1;
    const auto fullRack = occupancyOf (full, maxSlots);

    // The room. A reorder borrows the slot it vacates; a copy vacates nothing.
    check (FxMove::within (fullRack, 0, 5).allowed,
           "a reorder inside a full rack was refused");
    check (! FxMove::copyTo (fullRack, 0, fullRack, 5, true).allowed,
           "a copy inside a full rack was allowed, which would overwrite the original");

    // The address. One occupancy, one drag, two gestures: the move sends the
    // dragged plugin's lanes to the destination and the copy leaves them on the
    // original, which is still in the chain and still playing.
    const Ids source { 7, 0, 0, 0, 0, 0, 0, 0 };
    const Ids dest   { 0, 1, 2, 0, 0, 0, 0, 0 };
    const auto sourceRack = occupancyOf (source, maxSlots);
    const auto destRack   = occupancyOf (dest, maxSlots);

    const auto asMove = FxMove::across (sourceRack, 0, destRack, 1);
    const auto asCopy = FxMove::copyTo (sourceRack, 0, destRack, 1, false);

    check (asMove.kind == FxMove::Kind::move && asCopy.kind == FxMove::Kind::copy,
           "a plan did not say which gesture it is for");
    check (asMove.numShifts == asCopy.numShifts,
           "the two gestures made room differently");

    check (FxMove::remap (asMove, 1, 2, { 1, 0 }) == FxMove::Address { 2, 1 },
           "a move did not take the dragged plugin's lanes to the destination");
    check (FxMove::remap (asCopy, 1, 2, { 1, 0 }) == FxMove::Address { 1, 0 },
           "a copy took the original's lanes to the duplicate");

    // And the no-op. Dropping a plugin on its own slot asks a move for nothing
    // and asks a copy for a duplicate in front of the original.
    const Ids two { 1, 2, 0, 0, 0, 0, 0, 0 };
    const auto twoRack = occupancyOf (two, maxSlots);
    check (! FxMove::within (twoRack, 0, 0).movesAnything(),
           "a move onto its own slot was not a no-op");
    check (FxMove::copyTo (twoRack, 0, twoRack, 0, true).movesAnything(),
           "a copy onto its own slot was a no-op");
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
    check (! FxMove::across (empty, 0, rack, 0).allowed,
           "a source rack with no slots was allowed");
    check (! FxMove::across (rack, 0, empty, 0).allowed,
           "a destination rack with no slots was allowed");

    // Two racks of different lengths, which the copy's refusals pin for
    // `copyTo` and nothing pinned for `across`. Nothing in the studio has a
    // pair like this today, because every insert holds the same eight slots,
    // and that is exactly why it has to be pinned: a destination slot checked
    // against the SOURCE rack's length is invisible everywhere else in this
    // file, and it lets a move name a slot the destination does not have.
    //
    // Added after `Research/fx-duplicate-audit-mutations.py` found that
    // breakage surviving in `across` while the same breakage in `copyTo` was
    // caught. The newer gesture closed the hole and the older one, which more
    // of the studio reaches, was left open.
    FxMove::Rack shortRack;
    shortRack.slots = 4;
    shortRack.occupied[0] = true;
    check (! FxMove::across (rack, 0, shortRack, 6).allowed,
           "a move past the end of a shorter destination rack was allowed");
    check (FxMove::across (rack, 0, shortRack, 2).allowed,
           "a move into a shorter destination rack that has room was refused");
    check (! FxMove::across (shortRack, 6, rack, 2).allowed,
           "a move from past the end of a shorter source rack was allowed");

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

// ---------------------------------------------------------------------------
// THE ENGINE HALF OF A DUPLICATE, WHICH NOTHING ELSE HERE COMPILES.
//
// Everything above this line is about the plan. A plan is only half of the
// gesture: `AudioEngine::applyFxCopy` re-checks it against the rack the engine
// actually holds and then applies it, and `MixerComponent::duplicateFx` puts
// the project's addresses through the same plan. None of that is reachable
// from a test in here, because it needs JUCE, and the last two audits of a
// same day merge both found their faults on exactly that side.
//
// So the two things the engine does that the plan does not are modelled here,
// transcribed from `AudioEngine.cpp` rather than reasoned about, and the
// properties asserted against them are the ones those functions state in prose
// and nothing measures:
//
//   * the re-check can never refuse a plan the mixer legitimately made. The
//     mixer plans over a WIDER view of the rack than the engine holds, because
//     `MixerComponent::rackFor` counts a slot whose plugin is missing from this
//     computer as occupied and the engine only knows about plugins it has. The
//     engine's comment argues the wider view can only ever be more cautious.
//     Argued, not measured, and if it is wrong the duplicate dies with "The
//     rack changed while the plugin was starting" when nothing changed.
//
//   * bypass and blend travel with the effect rather than staying with the
//     slot number. That claim already failed once in this studio: an audit
//     found `setFx` leaving the blend behind while `applyFxMove` carried it,
//     so a saturator blended to a fifth was removed and the equaliser loaded
//     into its slot played at a fifth from its first block. The copy's loop is
//     a third transcription of those lines and nothing checks it.
//
// A MODEL OF THE ENGINE IS NOT THE ENGINE, and this file cannot pretend
// otherwise: if somebody edits `applyFxCopy` and not these two functions, the
// sweep goes on passing. What it does buy is the direction that matters more
// here. The plan is what changes, because it is the part with two mutation
// harnesses pointed at it and the part a later gesture will extend, and a plan
// that the engine would refuse or apply wrongly now fails in here rather than
// on somebody's machine. Both models name the function they came from so the
// pairing can be rechecked.
// ---------------------------------------------------------------------------

// `SlotMix::noDry`, which `SlotMix.h` pins to this value with a static_assert
// of its own, so the literal here cannot drift away from it silently. Not
// included: it reaches GainRamp.h and JUCE, and one constant is not worth the
// stubs.
constexpr float noDry = 0.0f;

// Transcribed from the occupancy walk in `AudioEngine::applyFxCopy`. `present`
// is the engine's own view: a slot holds a plugin or it does not, with no
// notion of one that is missing from this computer.
//
// The one difference from the move's walk is the whole of the gesture and is
// the reason this is a separate function there and here: THERE IS NO LIFT. A
// copy takes nothing out of the source, so no slot is freed before the shifts
// run.
bool engineAcceptsCopy (const FxMove::Plan& plan, const Ids& present, int slots)
{
    if (plan.numShifts > slots)
        return false;                   // `plan.numShifts > kNumFxSlots`

    bool destFull[FxMove::maxSlots] {};
    for (int slot = 0; slot < slots; ++slot)
        destFull[slot] = present[(size_t) slot] != 0;

    for (int i = 0; i < plan.numShifts; ++i)
    {
        const auto shift = plan.shifts[i];
        if (shift.from < 0 || shift.from >= slots
            || shift.to < 0 || shift.to >= slots
            || destFull[shift.to])
            return false;

        destFull[shift.to]   = destFull[shift.from];
        destFull[shift.from] = false;
    }

    return ! destFull[plan.toSlot];
}

// What one slot of the destination insert carries besides its plugin. Both
// live in `AudioEngine::InsertControls` and are addressed by slot number, so
// both have to be carried along when the thing in that slot moves.
struct SlotControls
{
    bool  bypassed = false;
    float dry = noDry;

    bool operator== (const SlotControls&) const = default;
};

using Controls = std::array<SlotControls, maxSlots>;

// Transcribed from the two steps inside the graph lock in
// `AudioEngine::applyFxCopy`: the shifts, then the new instance. `ids` is the
// destination rack as identities, where a missing plugin is an identity too,
// because the engine carries a missing slot's bypass and blend exactly as it
// carries an occupied one's: those live in the controls array whether or not
// this computer has the plugin.
void applyCopyInEngine (const FxMove::Plan& plan, Ids& ids, Controls& controls,
                        int newId, const SlotControls& duplicate)
{
    for (int i = 0; i < plan.numShifts; ++i)
    {
        const auto shift = plan.shifts[i];
        std::swap (ids[(size_t) shift.to], ids[(size_t) shift.from]);

        controls[(size_t) shift.to]   = controls[(size_t) shift.from];
        controls[(size_t) shift.from] = SlotControls {};
    }

    ids[(size_t) plan.toSlot]      = newId;
    controls[(size_t) plan.toSlot] = duplicate;
}

// ---------------------------------------------------------------------------
// No slot is ever the source of two shifts.
//
// This is what makes two pieces of code that read the same shift list agree.
// `FxMove::remap` walks it and returns on the FIRST shift whose `from` matches
// the address; both appliers walk it in order and mutate as they go. Those two
// readings are the same reading only while each slot appears at most once as a
// source, and nothing asserted it. Emit a list where one did appear twice and
// the remap answers for the first step while the rack ends up at the last,
// which is a lane left addressing a slot its plugin passed through.
//
// Asserted for every plan the three builders produce rather than only for the
// copy, because it is the shift list's property and all three fill it in
// through `emitShifts`.
// ---------------------------------------------------------------------------
void checkNoSlotShiftsTwice (const FxMove::Plan& plan, const std::string& what)
{
    for (int i = 0; i < plan.numShifts; ++i)
        for (int j = i + 1; j < plan.numShifts; ++j)
        {
            check (! (plan.shifts[i].from == plan.shifts[j].from),
                   what + ": one slot was the source of two shifts");
            check (! (plan.shifts[i].to == plan.shifts[j].to),
                   what + ": two shifts landed on the same slot");
        }
}

// ---------------------------------------------------------------------------
// The re-check never refuses a plan the mixer made, over every way a rack can
// be divided into plugins this computer has, plugins it does not, and gaps.
//
// Swept over three states per slot rather than two, because the whole point is
// the disagreement between the two views and a two state sweep cannot express
// it: `rackFor` returns `occupied` for a missing plugin and `fxRack` returns
// empty for the same slot, so a shift the plan emits may well read a slot the
// engine finds empty. Only the destination rack is walked by the engine, so
// only the destination rack needs the full sweep, and the source rack only has
// to hold the plugin being copied.
// ---------------------------------------------------------------------------
void sweepEngineAcceptsEveryPlan()
{
    for (int slots = 1; slots <= maxSlots; ++slots)
    {
        // Three states per slot, counted in base three: 0 empty, 1 a plugin
        // this computer has, 2 a plugin recorded as missing from it.
        int states = 1;
        for (int i = 0; i < slots; ++i)
            states *= 3;

        for (int pattern = 0; pattern < states; ++pattern)
        {
            Ids present {};             // what the engine holds
            FxMove::Rack wide;          // what `rackFor` reports
            wide.slots = slots;

            int nextId = 1;
            int digits = pattern;
            for (int i = 0; i < slots; ++i, digits /= 3)
            {
                const int state = digits % 3;
                wide.occupied[i] = state != 0;
                if (state == 1)
                    present[(size_t) i] = nextId++;
            }

            for (int from = 0; from < slots; ++from)
            {
                // A missing plugin cannot be duplicated at all: there is
                // nothing to take a description or a state from, and
                // `duplicateFx` returns before it asks for an instance. So the
                // only sources worth sweeping are the ones the engine holds.
                if (present[(size_t) from] == 0)
                    continue;

                for (int to = 0; to < slots; ++to)
                {
                    const std::string what = "engine, racks " + std::to_string (pattern)
                                           + ", " + std::to_string (from) + " to " + std::to_string (to);

                    // Inside one rack, which is the case where the two views
                    // differ on the slot the original sits in as well.
                    const auto inside = FxMove::copyTo (wide, from, wide, to, true);
                    if (inside.allowed)
                        check (engineAcceptsCopy (inside, present, slots),
                               what + ": the engine refused a copy plan inside one rack");

                    // And between two, where the source rack is some other
                    // insert and only this one is walked. A source holding one
                    // plugin in `from` is enough: `copyTo` reads the source for
                    // nothing else.
                    FxMove::Rack lone;
                    lone.slots = slots;
                    lone.occupied[from] = true;

                    const auto between = FxMove::copyTo (lone, from, wide, to, false);
                    if (between.allowed)
                        check (engineAcceptsCopy (between, present, slots),
                               what + ": the engine refused a copy plan between two racks");

                    // All four shapes a plan comes in, because the shift list
                    // is filled in by one function for all of them and both
                    // readings of it are shared.
                    checkNoSlotShiftsTwice (inside,  what + " (copy inside one rack)");
                    checkNoSlotShiftsTwice (between, what + " (copy between two racks)");
                    checkNoSlotShiftsTwice (FxMove::within (wide, from, to),
                                            what + " (reorder)");
                    checkNoSlotShiftsTwice (FxMove::across (lone, from, wide, to),
                                            what + " (move between two racks)");
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Bypass and blend travel with the effect, and the project agrees with the
// engine about where a missing plugin's pair went.
//
// Two claims in one sweep because they are the same arithmetic read by two
// different pieces of code. The engine carries the pair with its own loop over
// the shifts; `MixerComponent::remapAddresses` moves a missing plugin's record
// in `project.missingFx` with `FxMove::remap`. If those disagree, a plugin that
// is missing from this computer comes back from a save carrying somebody else's
// bypass, and it is somebody else's bypass on an effect nobody can see to check.
// ---------------------------------------------------------------------------
void sweepControlsTravelWithTheEffect()
{
    constexpr int newId = 90;
    const SlotControls duplicateControls { true, 0.375f };

    for (int slots = 1; slots <= maxSlots; ++slots)
    {
        int states = 1;
        for (int i = 0; i < slots; ++i)
            states *= 3;

        for (int pattern = 0; pattern < states; ++pattern)
        {
            Ids before {};
            Controls controlsBefore {};
            FxMove::Rack wide;
            wide.slots = slots;

            int nextId = 1;
            int digits = pattern;
            for (int i = 0; i < slots; ++i, digits /= 3)
            {
                const int state = digits % 3;
                wide.occupied[i] = state != 0;
                if (state == 0)
                    continue;

                // Every identity gets a bypass and a blend nothing else has,
                // so a pair that ended up on the wrong effect is visible as
                // the wrong pair rather than as a plausible one. A blend of
                // zero is the default, so no identity is given one: a slot at
                // the default is indistinguishable from a slot nothing carried
                // a value into, which is the one thing this is looking for.
                before[(size_t) i] = nextId;
                controlsBefore[(size_t) i] = { (nextId % 2) == 0, (float) nextId / 32.0f };
                ++nextId;
            }

            for (int from = 0; from < slots; ++from)
            {
                if (! wide.occupied[from])
                    continue;

                for (int to = 0; to < slots; ++to)
                {
                    const auto plan = FxMove::copyTo (wide, from, wide, to, true);
                    if (! plan.allowed)
                        continue;

                    const std::string what = "controls, rack " + std::to_string (pattern)
                                           + ", " + std::to_string (from) + " to " + std::to_string (to);

                    checkNoSlotShiftsTwice (plan, what);

                    Ids after = before;
                    Controls controlsAfter = controlsBefore;
                    applyCopyInEngine (plan, after, controlsAfter, newId, duplicateControls);

                    // Every identity still in the rack carries the pair it
                    // went in with, wherever the shifts left it.
                    for (int slot = 0; slot < slots; ++slot)
                    {
                        const int id = before[(size_t) slot];
                        if (id == 0)
                            continue;

                        int landed = -1;
                        for (int k = 0; k < slots; ++k)
                            if (after[(size_t) k] == id)
                                landed = k;

                        if (landed < 0)
                        {
                            fail (what + ": an effect left the rack during a duplicate");
                            continue;
                        }

                        check (controlsAfter[(size_t) landed] == controlsBefore[(size_t) slot],
                               what + ": an effect did not take its bypass and blend with it");

                        // And the project moved its address to the same slot
                        // the engine moved its pair to. `remapAddresses` runs
                        // `remap` over `project.missingFx` exactly like this.
                        const auto to2 = FxMove::remap (plan, 0, 0, { 0, slot });
                        check (to2 == FxMove::Address { 0, landed },
                               what + ": the project and the engine disagreed about where an effect went");
                    }

                    // The duplicate arrives with the pair read off the
                    // original, which is what makes it a duplicate of what was
                    // heard rather than of what was loaded.
                    check (controlsAfter[(size_t) plan.toSlot] == duplicateControls,
                           what + ": the duplicate did not arrive with the original's bypass and blend");

                    // And nothing is left behind in a slot that ended up
                    // empty. This is the fault an audit already found in
                    // `setFx`: a blend left in a vacated slot is applied to
                    // whatever arrives there next, from its first block, with
                    // the control having read the old value all along.
                    for (int slot = 0; slot < slots; ++slot)
                        if (after[(size_t) slot] == 0)
                            check (controlsAfter[(size_t) slot] == SlotControls {},
                                   what + ": a vacated slot kept the bypass or blend of what left it");
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// A RACK IS SIXTEEN SLOTS LONG AND EVERY RACK IN THIS STUDIO IS EIGHT, SO HALF
// OF EVERY RACK IS A REGION NOTHING MAY READ.
//
// `Rack::occupied` is a fixed array of `FxMove::maxSlots`, which is more slots
// than any rack here has, and `Rack::slots` says how much of it means anything.
// Every rack the studio builds leaves the rest zeroed, so a bound taken against
// the array rather than against the rack gives the same answer everywhere and
// nothing can tell the two apart. It is not even an out of bounds read:
// `occupied` is a member, so a stale entry lands inside the object, which is
// the half of that mistake CLAUDE.md records as invisible to the sanitizers.
//
// So the racks here are dirtied on purpose. Every slot past `slots` is set
// occupied, which no real rack does, and every builder has to answer exactly as
// it does on a rack whose tail is clean. A plan is a function of the first
// `slots` entries and of nothing else.
//
// Found by Research/fx-duplicate-audit-mutations.py, where bounding
// `Rack::isOccupied` against `maxSlots` instead of `slots` survived the whole
// suite. The guard as shipped is the right one and that mutation is still a
// no-op on every rack the studio builds; what was missing was anything able to
// say so.
// ---------------------------------------------------------------------------
bool samePlan (const FxMove::Plan& a, const FxMove::Plan& b)
{
    if (a.allowed != b.allowed || a.kind != b.kind || a.sameRack != b.sameRack
        || a.fromSlot != b.fromSlot || a.toSlot != b.toSlot
        || a.numShifts != b.numShifts)
        return false;

    for (int i = 0; i < a.numShifts; ++i)
        if (! (a.shifts[i] == b.shifts[i]))
            return false;

    return true;
}

void checkRackLengthIsRespected()
{
    for (int slots = 1; slots <= maxSlots; ++slots)
    {
        for (int pattern = 0; pattern < (1 << slots); ++pattern)
        {
            FxMove::Rack clean, dirty;
            clean.slots = slots;
            dirty.slots = slots;

            for (int i = 0; i < slots; ++i)
            {
                const bool held = ((pattern >> i) & 1) != 0;
                clean.occupied[i] = held;
                dirty.occupied[i] = held;
            }

            for (int i = slots; i < FxMove::maxSlots; ++i)
                dirty.occupied[i] = true;

            check (clean.freeCount() == dirty.freeCount(),
                   "rack length: freeCount counted past the end of the rack");

            // Deliberately past the end as well as inside it, because the slot
            // the guard has to refuse is the one the array still has an entry
            // for.
            for (int slot = 0; slot < FxMove::maxSlots; ++slot)
                check (clean.isOccupied (slot) == dirty.isOccupied (slot),
                       "rack length: isOccupied read past the end of the rack");

            for (int from = 0; from < FxMove::maxSlots; ++from)
            {
                for (int to = 0; to < FxMove::maxSlots; ++to)
                {
                    const std::string what = "rack length, " + std::to_string (slots)
                                           + " slots, pattern " + std::to_string (pattern)
                                           + ", " + std::to_string (from) + " to " + std::to_string (to);

                    check (samePlan (FxMove::within (clean, from, to),
                                     FxMove::within (dirty, from, to)),
                           what + ": a reorder read past the end of the rack");

                    check (samePlan (FxMove::across (clean, from, clean, to),
                                     FxMove::across (dirty, from, dirty, to)),
                           what + ": a move between racks read past the end of one");

                    check (samePlan (FxMove::copyTo (clean, from, clean, to, true),
                                     FxMove::copyTo (dirty, from, dirty, to, true)),
                           what + ": a copy inside one rack read past the end of it");

                    check (samePlan (FxMove::copyTo (clean, from, clean, to, false),
                                     FxMove::copyTo (dirty, from, dirty, to, false)),
                           what + ": a copy between two racks read past the end of one");
                }
            }
        }
    }
}

int main()
{
    std::printf ("FxMove\n");
    sweepReorder();
    sweepAcross();
    sweepThereAndBack();
    checkRefusals();
    checkDocumentedShapes();
    sweepCopyWithin();
    sweepCopyAcross();
    checkCopyRefusals();
    checkDocumentedCopyShapes();
    checkKindIsNotCosmetic();
    sweepEngineAcceptsEveryPlan();
    sweepControlsTravelWithTheEffect();
    checkRackLengthIsRespected();

    if (failures > 0)
    {
        std::printf ("%d failure(s)\n", failures);
        return 1;
    }

    std::printf ("  all properties hold\n");
    return 0;
}
