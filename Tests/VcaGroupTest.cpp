// ---------------------------------------------------------------------------
// Checks what a VCA master does to the strips under it.
//
// A VCA is the quietest kind of thing in a mixer to get wrong. Nothing errors,
// nothing crackles, and a balance that has drifted half a decibel inside a
// group reads as a mix decision rather than as a fault. So these are the
// properties the feature exists to produce, asserted directly, rather than the
// header's formulas typed out again:
//
//   * **A VCA nobody has touched is inaudible.** Unity is exactly one, not
//     nearly one. Assigning a strip to a fresh VCA has to be bit identical to
//     leaving it unassigned, or somebody who groups four strips hears the mix
//     change and cannot say what they heard. Asserted as bit equality over the
//     whole travel rather than as a tolerance.
//   * **Every member moves by the same number of DECIBELS, and therefore by
//     different amounts of TRAVEL.** This is the one that catches the fault
//     most likely to be written. This studio's fader has unity at three
//     quarters of its travel and a +10 dB ceiling, so equal travel is not
//     equal decibels anywhere. An implementation written in travel moves
//     everything together, prints plausible numbers, and quietly drifts the
//     relationships somebody set up. Every other check in this file passes
//     under it. This one asserts the decibel deltas are equal AND that the
//     travel deltas are not, so neither half can be satisfied by accident.
//   * **The balance inside a group survives any VCA move, exactly.** This is
//     the sentence the whole feature means, and it is the property Ardour's
//     route group fails: three members at 0, +3 and +5 dB dragged to +4 come
//     back as 0, +0.02 and +2.02, permanently. Asserted here as a difference
//     that does not change, over randomised memberships and positions, and
//     including positions whose composite is far above the ceiling, which is
//     exactly where a route group loses it.
//   * **A VCA move is reversible.** Moving a VCA away from unity and back
//     restores every composite bit identically. Trivial for a model that
//     stores nothing, and pinned because it is the difference from the model
//     that was rejected: a later night adding "relative linking" on top of
//     this must not break it.
//   * **The composite is not clamped, and the ends are exact.** A strip at the
//     ceiling under a VCA at the ceiling is at +20 dB, because a VCA is a
//     second gain stage and not a remote control for the first. A VCA at the
//     bottom of its travel gives exact silence, not a very small number, and
//     so does a strip at the bottom of its under any VCA at all.
//   * **The loader cannot be talked into a bad assignment.** Insert 0 is never
//     under a VCA, a VCA this build does not have resolves to none rather than
//     to a neighbour, and nothing in between is accepted.
//   * **Unassigning preserves what was heard, and says what the ceiling cost.**
//     Worth knowing where this one is reached from, because an audit found it
//     reached from nowhere: `Vca::bakeIn` was written, documented at length
//     and swept over forty thousand cases while nothing in the studio called
//     it, so this section passed and the behaviour it describes did not
//     happen. `MixerComponent`'s strip menu calls it now, on the one gesture
//     that takes a master away. A property that is true of a function nothing
//     calls is the strongest form of a test that would still pass if the code
//     were wrong, and it cannot be seen from inside the test at all.
//     The bake in is checked against the composite it is meant to reproduce,
//     and where the ceiling truncates it the loss reported is checked to be
//     exactly the amount that did not fit. A bake in that silently drops 2 dB
//     is a number that is present, plausible and wrong, which is this
//     project's recurring fault.
//
// Randomised over thousands of configurations rather than hand picked cases,
// because the interesting states here are combinations: which strips are
// members, where each sits relative to unity, and where the VCA is. The seeds
// are fixed so a failure can be reproduced.
// ---------------------------------------------------------------------------
#include "VcaGroup.h"
#include "FaderLaw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <string>
#include <vector>

static int failures = 0;

static void fail (const std::string& what)
{
    ++failures;

    if (failures <= 20)
        std::printf ("  FAIL: %s\n", what.c_str());
    else if (failures == 21)
        std::printf ("  ... further failures not printed\n");
}

static void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

// The number of inserts the mixer has. Passed to the header rather than taken
// from Project.h, which carries JUCE, so it is restated here as the test's own
// idea of the mixer's size.
static constexpr int kNumInserts = 17;

static double db (double gain) noexcept
{
    return 20.0 * std::log10 (gain);
}

int main()
{
    using namespace Vca;

    // -----------------------------------------------------------------------
    // A VCA nobody has touched is inaudible.
    //
    // Bit equality rather than a tolerance, and over the whole travel rather
    // than at a few points, because the failure this guards against is a unity
    // point written as 0.75 in one place and derived some other way in
    // another. Half a decibel on assignment would be inaudible to a meter and
    // perfectly audible to the person who pressed the button.
    // -----------------------------------------------------------------------
    {
        check (factor (unityPosition) == 1.0,
               "a VCA at unity multiplies by exactly one");

        check (unityPosition == FaderLaw::unityPosition,
               "the VCA's unity is the fader's unity and not a second constant");

        int drifted = 0;

        for (int i = 0; i <= 2000; ++i)
        {
            const double own = (double) i / 2000.0;

            if (composite (own, unityPosition) != FaderLaw::positionToGain (own))
                ++drifted;
        }

        check (drifted == 0,
               "assigning a strip to a fresh VCA changes its gain at no position ("
               + std::to_string (drifted) + " positions drifted)");
    }

    // -----------------------------------------------------------------------
    // Equal decibels, not equal travel.
    //
    // The check that catches a travel implementation, which passes everything
    // else in this file. Two strips either side of unity, where the law's slope
    // differs sharply, and one VCA move.
    //
    // Both halves are asserted. That the decibel changes are equal is what a
    // VCA means; that the travel changes are NOT equal is what proves the
    // arithmetic did not happen in travel, because under a travel
    // implementation the first half holds only by coincidence and the second
    // fails outright.
    // -----------------------------------------------------------------------
    {
        // -40 dB and +8 dB: one in the law's third segment, which runs at 160
        // dB per full travel, and one in the top segment, which runs at 40. So
        // their travel per decibel differs by a factor of four, which the
        // printed figures below come out at exactly.
        //
        // The first version of this comment said twelve, which is the ratio
        // against the bottom segment's 480 and would need the quiet strip
        // below -60 dB. An audit caught it, and the test's own output had been
        // printing 0.01875 against 0.07500 all along, which is four. A number
        // that is present, plausible and wrong, in the direction that flatters
        // the check sitting next to it.
        const double quiet = FaderLaw::dbToPosition (-40.0);
        const double loud  = FaderLaw::dbToPosition (8.0);

        const double vcaDb = -3.0;
        const double vca   = FaderLaw::dbToPosition (vcaDb);

        const double quietBefore = db (composite (quiet, unityPosition));
        const double loudBefore  = db (composite (loud,  unityPosition));
        const double quietAfter  = db (composite (quiet, vca));
        const double loudAfter   = db (composite (loud,  vca));

        const double quietDelta = quietAfter - quietBefore;
        const double loudDelta  = loudAfter  - loudBefore;

        check (std::abs (quietDelta - vcaDb) < 1.0e-9,
               "a strip at -40 dB moves by the VCA's own figure");
        check (std::abs (loudDelta - vcaDb) < 1.0e-9,
               "a strip at +8 dB moves by the VCA's own figure");
        check (std::abs (quietDelta - loudDelta) < 1.0e-9,
               "both strips move by the same number of decibels");

        // And the travel, which must differ. Printed rather than only
        // asserted, so the margin can be rechecked rather than believed.
        const double quietTravel = std::abs (FaderLaw::dbToPosition (quietAfter) - quiet);
        const double loudTravel  = std::abs (FaderLaw::dbToPosition (loudAfter)  - loud);

        std::printf ("  a 3 dB VCA move costs %.5f of travel at -40 dB and %.5f at +8 dB\n",
                     quietTravel, loudTravel);

        check (quietTravel > 0.0 && loudTravel > 0.0,
               "both strips actually moved");
        check (std::abs (quietTravel - loudTravel) > 0.01,
               "the same decibel move is a different amount of travel at the two ends, "
               "which is what says the arithmetic is not in travel");
    }

    // -----------------------------------------------------------------------
    // The balance inside a group survives any VCA move, exactly.
    //
    // This is the property Ardour's route group fails and the whole reason a
    // VCA was built instead. Randomised over memberships, positions and VCA
    // positions, and deliberately including composites far above the ceiling,
    // which is where a route group destroys the offsets permanently.
    // -----------------------------------------------------------------------
    {
        std::mt19937 rng (0x7ca9u);
        std::uniform_real_distribution<double> pos (0.02, 1.0);
        std::uniform_int_distribution<int> count (2, 8);

        double worst = 0.0;
        int    checked = 0;

        for (int trial = 0; trial < 20000; ++trial)
        {
            const int n = count (rng);

            std::vector<double> members;
            members.reserve ((size_t) n);
            for (int i = 0; i < n; ++i)
                members.push_back (pos (rng));

            const double vca = pos (rng);

            // The differences before the VCA moved, in decibels, measured
            // against the first member.
            //
            // Measured off the composite at unity rather than off the stored
            // position, so that this is a statement about what is heard and
            // not about what is stored. An implementation that scaled the
            // stored positions would pass a check written the other way.
            const double refBefore = db (composite (members[0], unityPosition));
            const double refAfter  = db (composite (members[0], vca));

            for (size_t m = 1; m < members.size(); ++m)
            {
                const double before = db (composite (members[m], unityPosition)) - refBefore;
                const double after  = db (composite (members[m], vca))           - refAfter;

                worst = std::max (worst, std::abs (after - before));
                ++checked;
            }
        }

        std::printf ("  balance inside a group: worst drift %.3g dB over %d pairs\n",
                     worst, checked);

        check (worst < 1.0e-9,
               "no VCA move changes the decibel difference between two members");
    }

    // -----------------------------------------------------------------------
    // A VCA move is reversible.
    //
    // Moving away from unity and back has to restore every composite bit
    // identically. A model that stores nothing cannot fail this, which is the
    // point: it is pinned so that a later night adding relative linking on top
    // of it cannot quietly take the reversibility away.
    // -----------------------------------------------------------------------
    {
        std::mt19937 rng (0x5eedu);
        std::uniform_real_distribution<double> pos (0.0, 1.0);

        int moved = 0;

        for (int trial = 0; trial < 20000; ++trial)
        {
            const double own = pos (rng);
            const double before = composite (own, unityPosition);

            // A thousand moves would be the same assertion a thousand times
            // over for a stateless function, so the sweep is over
            // configurations instead and the round trip is one move out and
            // one back.
            (void) composite (own, pos (rng));
            (void) composite (own, pos (rng));

            if (composite (own, unityPosition) != before)
                ++moved;
        }

        check (moved == 0,
               "a VCA returned to unity leaves every strip exactly where it was ("
               + std::to_string (moved) + " drifted)");
    }

    // -----------------------------------------------------------------------
    // The ends: no clamp on the composite, and exact silence.
    // -----------------------------------------------------------------------
    {
        const double top = FaderLaw::maxPosition;

        // A strip at the ceiling under a VCA at the ceiling is at +20 dB. Not
        // clamped, because a VCA is a second gain stage and the ceiling is a
        // property of a fader's travel, which the composite is not on.
        const double both = db (composite (top, top));

        std::printf ("  a +10 dB strip under a +10 dB VCA measures %.4f dB\n", both);

        check (std::abs (both - 2.0 * FaderLaw::ceilingDb) < 1.0e-9,
               "the composite is not clamped to the fader's ceiling");

        check (composite (top, top) > FaderLaw::positionToGain (top),
               "a VCA above unity makes a strip at the ceiling louder still");

        // Silence, at both ends, exactly rather than nearly. A VCA at the
        // bottom of its travel has to silence what it is scaling: Ardour notes
        // the same thing, that a master at -inf forces its member to -inf.
        int notSilent = 0;

        for (int i = 0; i <= 500; ++i)
        {
            const double p = (double) i / 500.0;

            if (composite (p, FaderLaw::minPosition) != 0.0)
                ++notSilent;
            if (composite (FaderLaw::minPosition, p) != 0.0)
                ++notSilent;
        }

        check (notSilent == 0,
               "the bottom of either travel is exact silence ("
               + std::to_string (notSilent) + " cases were not)");
    }

    // -----------------------------------------------------------------------
    // The loader cannot be talked into a bad assignment.
    //
    // Insert 0 is the one that matters: the master is what every other insert
    // is summed into, so a VCA there would move the level of the whole mix,
    // which is what its own fader already is.
    // -----------------------------------------------------------------------
    {
        for (int v = -3; v < numVcas + 3; ++v)
            check (resolveAssignment (0, v, kNumInserts) == none,
                   "insert 0 is never under a VCA (tried VCA " + std::to_string (v) + ")");

        check (! canBeAssigned (0, kNumInserts), "insert 0 cannot be assigned");

        for (int i = 1; i < kNumInserts; ++i)
            check (canBeAssigned (i, kNumInserts),
                   "insert " + std::to_string (i) + " can be assigned");

        check (! canBeAssigned (kNumInserts, kNumInserts),
               "an insert past the end cannot be assigned");
        check (! canBeAssigned (-1, kNumInserts),
               "a negative insert cannot be assigned");

        // A VCA this build does not have drops the grouping rather than
        // landing on a neighbouring one. Losing a grouping is a mix that is
        // less than it was; putting a strip under the wrong master is a mix
        // that is wrong, and nothing about the second looks broken.
        for (int v : { -2, -1, numVcas, numVcas + 1, 99 })
            check (resolveAssignment (5, v, kNumInserts) == none,
                   "VCA " + std::to_string (v) + " is not a VCA this build has");

        for (int v = 0; v < numVcas; ++v)
            check (resolveAssignment (5, v, kNumInserts) == v,
                   "a valid assignment survives the loader");

        check (! isVca (none), "none is not a VCA");
    }

    // -----------------------------------------------------------------------
    // What a saved assignment is, and what an unreadable one becomes.
    //
    // The property that matters is NOT that the numbering round trips, which
    // any shift satisfies. It is that **zero is none**, because zero is what a
    // parser hands back for text that is not a number, and an audit caught the
    // first version of the loader opening `vca="drums"` as VCA 1 while the
    // comment above it said it prevented exactly that. CLAUDE.md records the
    // same rule costing this project a month in PanOne.
    // -----------------------------------------------------------------------
    {
        check (fromStored (0) == none,
               "zero is none, which is where a parser's failure lands");

        for (int v = 0; v < numVcas; ++v)
        {
            check (toStored (v) != 0,
                   "a real master is never stored as zero");
            check (fromStored (toStored (v)) == v,
                   "a stored assignment comes back as itself");
        }

        check (toStored (none) == 0, "none is stored as zero");
        check (fromStored (toStored (none)) == none, "none round trips");

        // Anything the file could carry that is not one of the five valid
        // numbers has to land on none rather than on a master.
        for (int stored : { -5, -1, numVcas + 1, numVcas + 2, 99, 1000 })
            check (fromStored (stored) == none,
                   "a stored " + std::to_string (stored) + " is not a master");

        // And the numbering is fixed for ever, because it is what is in the
        // file. Pinned by value so that changing it has to be a decision
        // somebody takes here rather than a refactor nobody notices.
        check (toStored (0) == 1 && toStored (1) == 2
               && toStored (2) == 3 && toStored (3) == 4,
               "the stored numbers are 1 to 4, one based, and fixed");
    }

    // -----------------------------------------------------------------------
    // Unassigning preserves what was heard, and says what the ceiling cost.
    // -----------------------------------------------------------------------
    {
        std::mt19937 rng (0xba4eu);
        std::uniform_real_distribution<double> pos (0.0, 1.0);
        std::uniform_int_distribution<int> end (0, 15);

        // A uniform draw never lands on either end exactly, and the ends are
        // the interesting part: silence is a branch of its own and the ceiling
        // is where the bake in has to report a loss. So one draw in sixteen is
        // snapped to an end deliberately. The first version of this sweep was
        // uniform only and reached the silent case zero times in forty
        // thousand trials while reporting a clean pass, which is a sweep
        // asserting less than it appears to.
        auto draw = [&]
        {
            switch (end (rng))
            {
                case 0:  return FaderLaw::minPosition;
                case 1:  return FaderLaw::maxPosition;
                default: return pos (rng);
            }
        };

        int    exactCases = 0, clampedCases = 0, silentCases = 0;
        double worstKept = 0.0, worstLoss = 0.0;

        for (int trial = 0; trial < 40000; ++trial)
        {
            const double own = draw();
            const double vca = draw();

            const auto baked  = bakeIn (own, vca);
            const double heard = composite (own, vca);

            check (baked.position >= FaderLaw::minPosition
                   && baked.position <= FaderLaw::maxPosition,
                   "a baked in position is on the fader");
            check (baked.lostDb >= 0.0, "a loss is never negative");

            if (heard <= 0.0)
            {
                // Silence in, silence out, and nothing lost: the VCA was
                // already silencing this strip, so staying silent is what
                // preserves what was heard.
                ++silentCases;
                check (baked.position == FaderLaw::minPosition,
                       "a silenced strip bakes in as silent");
                check (baked.lostDb == 0.0,
                       "silencing a strip costs nothing to bake in");
                continue;
            }

            const double wanted = db (heard);

            if (wanted > FaderLaw::ceilingDb)
            {
                // Over the top of the travel. The position saturates and the
                // loss has to be exactly the amount that did not fit, which is
                // the figure the interface will show. A bake in that silently
                // drops it is the fault this reports instead of committing.
                ++clampedCases;

                check (baked.position == FaderLaw::maxPosition,
                       "a composite above the ceiling bakes in at the top of the travel");

                const double reported = FaderLaw::positionToDb (baked.position) + baked.lostDb;
                worstLoss = std::max (worstLoss, std::abs (reported - wanted));
            }
            else if (wanted <= FaderLaw::floorDb)
            {
                // Below the floor the law has already decided the answer is
                // silence, by its own statement that asking for -120 dB on a
                // scale stopping at -90 is asking for nothing.
                check (baked.position == FaderLaw::minPosition,
                       "a composite below the floor bakes in as silence");
            }
            else
            {
                // The ordinary case, and the one that matters: what you hear
                // does not change when the VCA is taken away.
                ++exactCases;
                check (baked.lostDb == 0.0,
                       "nothing is lost when the composite fits on the fader");

                const double kept = db (FaderLaw::positionToGain (baked.position));
                worstKept = std::max (worstKept, std::abs (kept - wanted));
            }
        }

        std::printf ("  bake in: %d exact, %d clamped at the ceiling, %d silent;"
                     " worst kept %.3g dB, worst reported loss %.3g dB\n",
                     exactCases, clampedCases, silentCases, worstKept, worstLoss);

        check (exactCases > 1000 && clampedCases > 1000 && silentCases > 0,
               "the sweep actually reached all three cases");
        check (worstKept < 1.0e-9,
               "unassigning a VCA does not change what the strip sounds like");
        check (worstLoss < 1.0e-9,
               "the reported loss is exactly what did not fit on the fader");
    }

    // -----------------------------------------------------------------------
    // A worked example from the research, so the numbers in the header and the
    // pull request can be rechecked rather than believed.
    //
    // Three strips at 0, +3 and +5 dB under one VCA, which is the case
    // Ardour's route group destroys: it leaves them at 0, +0.02 and +2.02 and
    // cannot restore them. Under a VCA they keep 0, +3 and +5 at every VCA
    // position, including positions whose composite is above the ceiling.
    // -----------------------------------------------------------------------
    {
        const double a = FaderLaw::dbToPosition (0.0);
        const double b = FaderLaw::dbToPosition (3.0);
        const double c = FaderLaw::dbToPosition (5.0);

        for (const double vcaDb : { -60.0, -12.0, -3.0, 0.0, 4.0, 10.0 })
        {
            const double vca = FaderLaw::dbToPosition (vcaDb);

            const double da = db (composite (a, vca));
            const double dbb = db (composite (b, vca));
            const double dc = db (composite (c, vca));

            check (std::abs ((dbb - da) - 3.0) < 1.0e-9 && std::abs ((dc - da) - 5.0) < 1.0e-9,
                   "0, +3 and +5 stay 3 and 5 apart with the VCA at "
                   + std::to_string ((int) vcaDb) + " dB");
        }

        // And the figure itself, printed, for the one the research reproduced.
        const double vca = FaderLaw::dbToPosition (4.0);
        std::printf ("  0 / +3 / +5 dB under a +4 dB VCA: %.3f / %.3f / %.3f dB\n",
                     db (composite (a, vca)), db (composite (b, vca)), db (composite (c, vca)));
    }

    // -----------------------------------------------------------------------
    // Nothing a position can carry makes the arithmetic misbehave.
    //
    // A position reaching here from a corrupt file is FaderLaw's problem and
    // is tested there, but the composite of two of them is this header's, and
    // a NaN multiplied into a mix is silence everywhere downstream.
    // -----------------------------------------------------------------------
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();

        check (composite (nan, unityPosition) == 0.0,
               "a strip whose position is not a number is silent, not loud");
        check (composite (unityPosition, nan) == 0.0,
               "a VCA whose position is not a number silences rather than amplifies");
        check (std::isfinite (composite (inf, inf)),
               "an infinite position does not make an infinite gain");

        const auto baked = bakeIn (nan, nan);
        check (baked.position == FaderLaw::minPosition && baked.lostDb == 0.0,
               "baking in a position that is not a number gives silence");
    }

    if (failures == 0)
        std::printf ("VcaGroupTest: all checks passed\n");
    else
        std::printf ("VcaGroupTest: %d check(s) failed\n", failures);

    return failures == 0 ? 0 : 1;
}
