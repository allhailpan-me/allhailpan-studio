// ---------------------------------------------------------------------------
// Checks what loading a whole effect chain does to a rack: FxChain.h.
//
// Nothing in here can announce that it is wrong. A chain that lands one slot
// off still produces a rack full of plugins that all process audio, and a chain
// that quietly dropped the one plugin this computer does not have still
// produces a rack that loads, plays and sounds like a chain. The second is the
// worse of the two and is the reason the header exists: every reference that
// documents the case holds the slot, because dropping it shifts everything
// after it and the de-esser ends up where the compressor was.
//
// So the properties below are the claims the header makes in prose, asserted
// against a rack of integers. Five are worth more than the rest:
//
//   * A LANDING IS NEVER SHARED AND NEVER OUTSIDE THE RACK. Two entries landing
//     on one slot is one effect of the chain silently gone, and a landing past
//     the rack is a write past the end of the engine's own array. Swept over
//     every rack shape rather than a few, because the interesting case is a
//     rack with gaps and a gap is where an off by one hides.
//   * WHAT THE RACK HOLDS AFTERWARDS IS THE CHAIN AND WHAT WAS MEANT TO STAY.
//     For a replace that is exactly the chain's own slots and nothing else; for
//     an add it is everything that was there plus the chain, with not one slot
//     of the old rack disturbed. This is the property a caller cares about and
//     it is checked on the applied rack rather than read off the plan.
//   * THE SLOT SURVIVES A PLUGIN THAT WILL NOT START. The apply path is
//     simulated here with an arbitrary subset of the chain's plugins failing to
//     resolve, which is the real situation this feature meets on any machine
//     that does not have all of them. Every plugin that did resolve has to land
//     in the same slot it would have landed in if they all had, and the failed
//     ones have to leave their slots occupied rather than free. The mutation
//     this is for is the one line of C++ everybody writes, `if (! plugin)
//     continue;`, and the simulation is the only place a test can see it,
//     because the plan is made before anything is asked to start.
//   * A CHAIN THAT DOES NOT FIT IS REFUSED WHOLE. Not trimmed to what fits.
//     A refused plan has to land nothing at all and clear nothing at all, so
//     that a caller which ignored `ok()` does nothing rather than half of
//     something.
//   * AN ADDED CHAIN GOES AFTER EVERYTHING, NOT INTO THE FIRST GAP. Effects
//     process in slot order, so a chain dropped into a gap at slot 1 of a rack
//     occupied at 0 and 2 changes how the rack that was already there sounds
//     while leaving every assignment in it untouched. That is the difference
//     between "the existing chain is unaffected" and "the existing slots are
//     unaffected", and only the first is what a person means.
//
// THE SWEEP IS EXHAUSTIVE, NOT RANDOM, AND THAT IS WORTH SAYING. A rack is
// eight booleans and a chain is a subset of eight slots, so the whole cross
// product is 256 * 255 * 2 modes, which is small enough to enumerate in a
// second. Randomised testing is this project's usual answer and it is the
// weaker one here: there is nothing to sample. The random generator is still
// used, for the continuous field (the blend) and for which plugins fail to
// start, where the space genuinely is too large.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "FxChain.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace
{

int failures = 0;

// Capped, because a property swept over a hundred thousand racks can fail that
// many times and only the first few lines are ever read. The count stays
// complete and is what the exit code comes from.
void fail (const std::string& what)
{
    ++failures;
    if (failures <= 20)
        std::printf ("  FAIL: %s\n", what.c_str());
    else if (failures == 21)
        std::printf ("  ... further failures not printed\n");
}

void check (bool condition, const std::string& what)
{
    if (! condition)
        fail (what);
}

constexpr int kSlots = 8;   // what kNumFxSlots is, and what every rack here has

std::string bits (unsigned mask)
{
    std::string out;
    for (int i = 0; i < kSlots; ++i)
        out += ((mask >> i) & 1u) != 0u ? '#' : '.';
    return out;
}

FxChain::Rack rackFromMask (unsigned mask)
{
    FxChain::Rack rack;
    rack.slots = kSlots;
    for (int i = 0; i < kSlots; ++i)
        rack.occupied[i] = ((mask >> i) & 1u) != 0u;
    return rack;
}

// A chain whose entries sit in the slots of `mask`, in ascending slot order,
// which is the order a reader walking the file's children produces.
FxChain::Chain chainFromMask (unsigned mask)
{
    FxChain::Chain chain;
    for (int i = 0; i < kSlots; ++i)
        if (((mask >> i) & 1u) != 0u)
            chain.entries[chain.count++].slot = i;
    return chain;
}

std::string describeCase (unsigned rackMask, unsigned chainMask, FxChain::Mode mode)
{
    return std::string (mode == FxChain::Mode::replace ? "replace" : "add")
         + " rack=" + bits (rackMask) + " chain=" + bits (chainMask);
}

//==============================================================================
/** Carries a plan out the way the mixer does, onto a rack of identities rather
    than of plugins, with `failures` naming the entries whose plugin will not
    start on this machine.

    This is the only place a test can see the fault the whole feature is about,
    because a plan is made before any plugin is asked to start and so cannot
    itself be wrong about one that does not. A held slot is written as a
    negative identity so that the check below can tell "this slot holds the
    state of something that would not start" from both "this slot holds a
    plugin" and "this slot is free", which are three different things and only
    two of them are free. */
struct Applied
{
    // 0 free, positive the entry index plus one, negative minus (entry index
    // plus one) for an entry whose plugin would not start.
    int slot[kSlots] {};
};

Applied apply (const FxChain::Plan& plan, const FxChain::Rack& before,
               const std::vector<bool>& wouldNotStart)
{
    Applied out;

    // Whatever was in the rack, as an identity nothing in the chain can take:
    // 1000 upward, so a slot the plan leaves alone is distinguishable from one
    // an entry landed in.
    for (int slot = 0; slot < kSlots; ++slot)
        if (before.occupied[slot])
            out.slot[slot] = 1000 + slot;

    if (! plan.ok())
        return out;

    for (int slot = 0; slot < kSlots; ++slot)
        if (plan.clear[slot])
            out.slot[slot] = 0;

    for (int i = 0; i < plan.count; ++i)
    {
        const int landing = plan.landing[i];
        if (landing < 0)
            continue;

        // The mutation this exists for would be a `continue` here on the
        // entries that will not start, which is what compacts the chain and
        // moves every effect after the missing one.
        out.slot[landing] = wouldNotStart[(std::size_t) i] ? -(i + 1) : (i + 1);
    }

    return out;
}

//==============================================================================
/** Every rack, every chain, both modes. */
void sweepEveryRackAndChain()
{
    std::mt19937 rng (0x0fc4a1u);

    for (unsigned rackMask = 0; rackMask < (1u << kSlots); ++rackMask)
    {
        const auto rack = rackFromMask (rackMask);

        for (unsigned chainMask = 1; chainMask < (1u << kSlots); ++chainMask)
        {
            const auto chain = chainFromMask (chainMask);

            for (const auto mode : { FxChain::Mode::replace, FxChain::Mode::add })
            {
                const auto plan = FxChain::plan (chain, rack, mode);
                const auto what = describeCase (rackMask, chainMask, mode);

                // ---- a refused plan does nothing at all ----
                if (! plan.ok())
                {
                    // The only refusal a well formed chain can meet here is
                    // room, because every chain built above names slots inside
                    // an eight slot rack exactly once.
                    check (plan.problem == FxChain::Problem::notEnoughRoom,
                           what + ": refused for " + FxChain::describe (plan.problem)
                                + ", which no chain of this shape should meet");

                    for (int i = 0; i < FxChain::kMaxEntries; ++i)
                        check (plan.landing[i] < 0, what + ": a refused plan lands entry "
                                                         + std::to_string (i));

                    for (int slot = 0; slot < kSlots; ++slot)
                        check (! plan.clear[slot], what + ": a refused plan clears slot "
                                                        + std::to_string (slot));

                    // And a replace can never be refused for room: it empties
                    // the rack first, so the room is the rack.
                    check (mode == FxChain::Mode::add,
                           what + ": a replace was refused for want of room");
                    continue;
                }

                check (plan.count == chain.count, what + ": the plan lost an entry");

                // ---- landings are inside the rack, and shared by nobody ----
                bool taken[kSlots] {};
                for (int i = 0; i < plan.count; ++i)
                {
                    const int landing = plan.landing[i];
                    if (landing < 0 || landing >= kSlots)
                    {
                        fail (what + ": entry " + std::to_string (i) + " lands at "
                                   + std::to_string (landing));
                        continue;
                    }

                    check (! taken[landing], what + ": two entries land on slot "
                                                  + std::to_string (landing));
                    taken[landing] = true;
                }

                // ---- and nothing lands outside the chain's own count ----
                for (int i = plan.count; i < FxChain::kMaxEntries; ++i)
                    check (plan.landing[i] < 0,
                           what + ": entry " + std::to_string (i) + " is past the count and lands anyway");

                // ---- what the rack holds afterwards ----
                std::vector<bool> allStart ((std::size_t) plan.count, false);
                const auto applied = apply (plan, rack, allStart);

                if (mode == FxChain::Mode::replace)
                {
                    // Exactly the chain, in exactly the slots the file names,
                    // and nothing of the rack that was there.
                    for (int slot = 0; slot < kSlots; ++slot)
                    {
                        const bool wanted = ((chainMask >> slot) & 1u) != 0u;
                        if (wanted)
                            check (applied.slot[slot] > 0 && applied.slot[slot] < 1000,
                                   what + ": slot " + std::to_string (slot)
                                        + " should hold the chain and holds "
                                        + std::to_string (applied.slot[slot]));
                        else
                            check (applied.slot[slot] == 0,
                                   what + ": slot " + std::to_string (slot)
                                        + " should be empty after a replace and holds "
                                        + std::to_string (applied.slot[slot]));
                    }

                    // The saved slot is the landing, which is what "the rack
                    // becomes the file's rack" means. Checked against the
                    // entry's own slot rather than against the order, because
                    // a replace that compacted would still be in order.
                    for (int i = 0; i < plan.count; ++i)
                        check (plan.landing[i] == chain.entries[i].slot,
                               what + ": a replace moved entry " + std::to_string (i)
                                    + " from slot " + std::to_string (chain.entries[i].slot)
                                    + " to " + std::to_string (plan.landing[i]));
                }
                else
                {
                    // NOT ONE SLOT OF THE OLD RACK DISTURBED.
                    for (int slot = 0; slot < kSlots; ++slot)
                        if (rack.occupied[slot])
                            check (applied.slot[slot] == 1000 + slot,
                                   what + ": an add disturbed slot " + std::to_string (slot));

                    // AND THE CHAIN IS AFTER ALL OF IT. Not in the first gap:
                    // an effect landing in a gap between two that were in
                    // series changes how they sound.
                    const int after = FxChain::firstSlotAfterRack (rack);
                    for (int i = 0; i < plan.count; ++i)
                    {
                        check (plan.landing[i] >= after,
                               what + ": an added entry landed at "
                                    + std::to_string (plan.landing[i]) + ", inside a rack that runs to "
                                    + std::to_string (after - 1));

                        // Contiguous and in order, which is what makes the
                        // chain a chain: the file's order is the signal order.
                        check (plan.landing[i] == after + i,
                               what + ": added entry " + std::to_string (i) + " landed at "
                                    + std::to_string (plan.landing[i]) + " rather than "
                                    + std::to_string (after + i));
                    }
                }

                // ---- the slot survives a plugin that will not start ----
                // Two draws per case rather than one, because the interesting
                // subsets are the ones with a failure in the middle of the
                // chain and a single draw over a short chain often has none.
                for (int draw = 0; draw < 2; ++draw)
                {
                    std::vector<bool> wouldNotStart ((std::size_t) plan.count, false);
                    std::bernoulli_distribution coin (0.4);
                    for (int i = 0; i < plan.count; ++i)
                        wouldNotStart[(std::size_t) i] = coin (rng);

                    const auto partial = apply (plan, rack, wouldNotStart);

                    for (int i = 0; i < plan.count; ++i)
                    {
                        const int landing = plan.landing[i];
                        const int want = wouldNotStart[(std::size_t) i] ? -(i + 1) : (i + 1);

                        check (partial.slot[landing] == want,
                               what + ": entry " + std::to_string (i)
                                    + " did not keep slot " + std::to_string (landing)
                                    + " when some of the chain would not start");
                    }

                    // AND A HELD SLOT IS NOT A FREE SLOT. The whole point: the
                    // rack afterwards is occupied in the same slots whether or
                    // not the plugins started.
                    for (int slot = 0; slot < kSlots; ++slot)
                        check ((partial.slot[slot] != 0) == (applied.slot[slot] != 0),
                               what + ": slot " + std::to_string (slot)
                                    + " is free only because a plugin would not start");
                }
            }
        }
    }
}

//==============================================================================
/** The room arithmetic, stated as the cases a person would meet. */
void checkRoom()
{
    const auto full   = rackFromMask (0xffu);
    const auto empty  = rackFromMask (0x00u);
    const auto fourUp = rackFromMask (0x0fu);   // slots 0..3

    const auto four = chainFromMask (0x0fu);    // four effects
    const auto five = chainFromMask (0x1fu);    // five

    check (FxChain::plan (four, empty, FxChain::Mode::add).ok(),
           "four effects do not fit an empty rack");

    check (FxChain::plan (four, fourUp, FxChain::Mode::add).ok(),
           "four effects do not fit beside four");

    check (FxChain::plan (five, fourUp, FxChain::Mode::add).problem
               == FxChain::Problem::notEnoughRoom,
           "five effects fitted beside four in an eight slot rack");

    check (FxChain::plan (four, full, FxChain::Mode::add).problem
               == FxChain::Problem::notEnoughRoom,
           "a full rack accepted an added chain");

    // A replace is never refused for room, whatever is in the rack, because
    // the rack is what it replaces.
    check (FxChain::plan (five, full, FxChain::Mode::replace).ok(),
           "a replace onto a full rack was refused");

    // THE GAP IS NOT ROOM FOR AN ADD. A rack holding one effect at slot 7 has
    // seven free slots and no room after it at all, which is the case that
    // separates "free slots" from "room".
    const auto lastOnly = rackFromMask (0x80u);
    check (FxChain::plan (chainFromMask (0x01u), lastOnly, FxChain::Mode::add).problem
               == FxChain::Problem::notEnoughRoom,
           "an add used a gap in front of the rack");

    check (FxChain::firstSlotAfterRack (lastOnly) == 8,
           "the slot after a rack ending at 7 is not 8");
    check (FxChain::firstSlotAfterRack (empty) == 0,
           "the slot after an empty rack is not 0");
    check (FxChain::firstSlotAfterRack (rackFromMask (0x05u)) == 3,
           "the slot after a rack occupied at 0 and 2 is not 3");
}

//==============================================================================
/** A file that is not a file, or was written by hand. */
void checkValidation()
{
    using P = FxChain::Problem;

    FxChain::Chain none;
    check (FxChain::validate (none, kSlots) == P::noSlots,
           "a chain of nothing was accepted");

    FxChain::Chain tooMany;
    tooMany.count = FxChain::kMaxEntries + 1;
    check (FxChain::validate (tooMany, kSlots) == P::tooManySlots,
           "a chain claiming more entries than a rack has slots was accepted");

    FxChain::Chain negative;
    negative.count = 1;
    negative.entries[0].slot = -1;
    check (FxChain::validate (negative, kSlots) == P::slotOutOfRange,
           "a negative slot was accepted");

    FxChain::Chain past;
    past.count = 1;
    past.entries[0].slot = FxMove::maxSlots;
    check (FxChain::validate (past, kSlots) == P::slotOutOfRange,
           "a slot past every rack was accepted");

    FxChain::Chain twice;
    twice.count = 2;
    twice.entries[0].slot = 3;
    twice.entries[1].slot = 3;
    check (FxChain::validate (twice, kSlots) == P::duplicateSlot,
           "two entries claiming one slot were accepted");

    // SLOTS THAT DO NOT ASCEND. `Mode::add` lays a chain down in the order the
    // entries are in, so a file whose slots run backwards would have its signal
    // path reversed with every other property about it holding. The sweep
    // cannot see this at all: `chainFromMask` walks a bit mask upward, so every
    // chain it builds is already in order, which is how this came to look
    // tested when an audit found it was not.
    FxChain::Chain backwards;
    backwards.count = 3;
    backwards.entries[0].slot = 5;
    backwards.entries[1].slot = 2;
    backwards.entries[2].slot = 0;
    check (FxChain::validate (backwards, kSlots) == P::unsortedSlots,
           "a chain whose slots run backwards was accepted");

    // And one pair out of order in the middle of an otherwise ascending file,
    // which is what a hand edit actually looks like.
    FxChain::Chain swapped;
    swapped.count = 4;
    swapped.entries[0].slot = 0;
    swapped.entries[1].slot = 3;
    swapped.entries[2].slot = 1;
    swapped.entries[3].slot = 5;
    check (FxChain::validate (swapped, kSlots) == P::unsortedSlots,
           "a chain with one pair out of order was accepted");

    // AND A FILE WHOSE ONLY OUT OF ORDER PAIR IS ITS FIRST ONE. Both cases
    // above are violated somewhere in the middle as well, so a rule that
    // started comparing at the second pair instead of the first passed them
    // both: a mutation of exactly that survived until this case was added.
    FxChain::Chain firstPair;
    firstPair.count = 3;
    firstPair.entries[0].slot = 3;
    firstPair.entries[1].slot = 1;
    firstPair.entries[2].slot = 5;
    check (FxChain::validate (firstPair, kSlots) == P::unsortedSlots,
           "a chain out of order only in its first pair was accepted");

    // The ascending rule must not refuse an ordinary chain, including one that
    // runs over every slot and one of a single entry.
    check (FxChain::validate (chainFromMask (0xffu), kSlots) == P::none,
           "a full ascending chain was refused");
    check (FxChain::validate (chainFromMask (0x20u), kSlots) == P::none,
           "a chain of one effect was refused");

    // A chain saved from a deeper rack than this one. Not nonsense, and not the
    // same answer as a slot no rack has: a bigger rack would take it.
    FxChain::Chain deeper;
    deeper.count = 1;
    deeper.entries[0].slot = 9;
    check (FxChain::validate (deeper, kSlots) == P::slotPastRack,
           "a chain from a twelve slot rack was read as fitting an eight slot one");
    check (FxChain::validate (deeper, 12) == P::none,
           "a chain from a twelve slot rack was refused by a twelve slot rack");

    // AND THE SLOT EXACTLY ONE PAST THE RACK, which is the case that separates
    // the comparison from the one next to it. The first version of this file
    // checked slot 9 against an eight slot rack and nothing else, and a
    // mutation turning `slot >= rackSlots` into `slot > rackSlots` survived it:
    // 9 is past 8 either way. Slot 8 of an eight slot rack is the only value
    // that tells the two apart, and it is the one a chain saved from the next
    // rack size up would actually carry.
    FxChain::Chain oneOver;
    oneOver.count = 1;
    oneOver.entries[0].slot = kSlots;
    check (FxChain::validate (oneOver, kSlots) == P::slotPastRack,
           "slot 8 was accepted by an eight slot rack");
    check (FxChain::validate (oneOver, kSlots + 1) == P::none,
           "slot 8 was refused by a nine slot rack");

    // The nonsense is reported as nonsense even when a rack mismatch is also
    // true of it, because only one of the two is worth telling somebody about.
    FxChain::Chain both;
    both.count = 2;
    both.entries[0].slot = 99;
    both.entries[1].slot = 99;
    check (FxChain::validate (both, kSlots) == P::slotOutOfRange,
           "a slot of 99 was reported as a rack mismatch");

    // A rack that can hold nothing is a room problem, not a fault in the file.
    FxChain::Chain one = chainFromMask (0x01u);
    FxChain::Rack noRack;
    noRack.slots = 0;
    check (FxChain::validate (one, 0) == P::notEnoughRoom,
           "a rack of no slots was reported as a damaged file");
    check (! FxChain::plan (one, noRack, FxChain::Mode::replace).ok(),
           "a rack of no slots accepted a chain");

    // Every problem says something, and none of them says the same thing.
    const P all[] { P::none, P::notAChain, P::unknownVersion, P::noSlots,
                    P::tooManySlots, P::slotOutOfRange, P::duplicateSlot,
                    P::unsortedSlots, P::slotPastRack, P::notEnoughRoom };

    for (const auto a : all)
    {
        check (FxChain::describe (a) != nullptr && *FxChain::describe (a) != 0,
               "a problem with no words for it");

        for (const auto b : all)
            if (a != b)
                check (std::string (FxChain::describe (a)) != FxChain::describe (b),
                       std::string ("two problems share the words \"") + FxChain::describe (a) + "\"");
    }
}

//==============================================================================
/** What a blend figure out of a file turns into.

    The default is the one a reference already got people wrong: REAPER leaves
    its `WET` token out at unity, so a reader defaulting the mix to nothing
    recalls a chain with every effect inaudible. Here the stored figure is the
    dry proportion and its absent value is no dry at all, which is the whole of
    the processed signal. */
void checkBlend()
{
    check (FxChain::defaultDry() == SlotMix::noDry,
           "the absent blend is not the one ProjectIO reads an absent attribute as");

    // The whole of the processed signal, which is what every project written
    // before the blend control existed means.
    check (FxChain::sanitiseDry ((double) SlotMix::noDry) == SlotMix::noDry,
           "no dry did not survive being read");

    // Laundered through volatile, because a conversion the compiler folds is
    // not the conversion that runs: see run.sh on float-cast-overflow.
    const auto runtime = [] (double v) { volatile double x = v; return (double) x; };

    check (FxChain::sanitiseDry (runtime (17.0)) <= 1.0f,
           "a blend of seventeen reached the engine");
    check (FxChain::sanitiseDry (runtime (-4.0)) >= 0.0f,
           "a negative blend reached the engine");
    check (FxChain::sanitiseDry (runtime (std::nan (""))) == SlotMix::noDry,
           "a NaN blend was not read as none");

    for (int i = 0; i <= 100; ++i)
    {
        const double want = (double) i / 100.0;
        const float got = FxChain::sanitiseDry (runtime (want));
        check (got >= 0.0f && got <= 1.0f, "an ordinary blend left the range");
        check (std::abs ((double) got - want) < 1.0e-6,
               "an ordinary blend was changed on the way through");
    }
}

//==============================================================================
/** The shapes a person would describe, pinned rather than swept.

    A sweep says a property holds everywhere and cannot say that the property
    is the one somebody wanted. These are the two sentences the menu items
    promise, written out as the cases they are about. */
void checkDocumentedShapes()
{
    // "Load effect chain" onto a rack that already holds three: the rack
    // becomes the file's rack. Saved at 0, 2 and 5, so the gaps are part of it.
    {
        const auto rack  = rackFromMask (0x07u);          // 0, 1, 2 occupied
        const auto chain = chainFromMask (0x25u);         // 0, 2, 5
        const auto plan  = FxChain::plan (chain, rack, FxChain::Mode::replace);

        check (plan.ok(), "the documented replace was refused");
        check (plan.landing[0] == 0 && plan.landing[1] == 2 && plan.landing[2] == 5,
               "a replace did not reproduce the saved slots");
        check (plan.clear[0] && plan.clear[1] && plan.clear[2],
               "a replace left something of the old rack in place");
        check (! plan.clear[3] && ! plan.clear[5],
               "a replace asked for a free slot to be emptied");

        // Read off the applied rack rather than predicted, because a prediction
        // made by the same arithmetic the plan came from would agree with it
        // whatever either of them said.
        const auto applied = apply (plan, rack, std::vector<bool> (3, false));
        check (applied.slot[0] > 0 && applied.slot[1] == 0 && applied.slot[2] > 0
                   && applied.slot[3] == 0 && applied.slot[4] == 0 && applied.slot[5] > 0
                   && applied.slot[6] == 0 && applied.slot[7] == 0,
               "the rack after a replace is not the file's rack");
    }

    // "Add effect chain" onto the same rack: the three effects already there
    // are untouched and the chain goes after them, compacted, because a gap
    // carried in would be a slot of eight spent on nothing audible.
    {
        const auto rack  = rackFromMask (0x07u);
        const auto chain = chainFromMask (0x25u);         // 0, 2, 5
        const auto plan  = FxChain::plan (chain, rack, FxChain::Mode::add);

        check (plan.ok(), "the documented add was refused");
        check (plan.landing[0] == 3 && plan.landing[1] == 4 && plan.landing[2] == 5,
               "an added chain was not laid down after the rack, in order");

        for (int slot = 0; slot < kSlots; ++slot)
            check (! plan.clear[slot], "an add cleared slot " + std::to_string (slot));
    }
}

} // namespace

int main()
{
    std::printf ("FxChain\n");
    sweepEveryRackAndChain();
    checkRoom();
    checkValidation();
    checkBlend();
    checkDocumentedShapes();

    if (failures > 0)
    {
        std::printf ("%d failure(s)\n", failures);
        return 1;
    }

    std::printf ("  all properties hold\n");
    return 0;
}
