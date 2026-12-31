// ---------------------------------------------------------------------------
// MIDI remote control: a hardware knob, fader or footswitch reaching a strip.
//
// WHAT THIS IS FOR
//
// Every fault this header can have is silent. A knob that moves the wrong
// control still moves something, a pan that cannot reach the middle still
// pans, a footswitch that toggles twice per press still toggles, and a
// takeover rule that lets the first message through still looks like it is
// working right up until the moment somebody loads a project with the fader
// down and the knob up. Nothing here crackles and nothing errors, which is
// the shape of fault CLAUDE.md's research section is about, so the checks
// below are on the properties the header's comments claim rather than on the
// arithmetic they are written in.
//
// TWO THINGS THIS FILE FOUND IN THE HEADER, BOTH FIXED BEFORE IT MERGED
//
// Written down because the checks that found them are the reason to keep
// them, and because both are the shape of fault this project keeps meeting: a
// property a comment claims and the code very nearly delivers.
//
// **The symmetry was not exact.** `ccToBipolar` sacrifices a whole value of
// travel to get symmetry, on the argument that "symmetry is worth more than a
// 128th step", and was first written as
//
//     (v - 1.0) / 63.0 - 1.0
//
// which is algebraically symmetric about CC 64 and not symmetric in floating
// point: `(63 + k) / 63 - 1` and `(63 - k) / 63 - 1` round at different
// exponents, so 24 of the 63 pairs differed by up to 1.110e-16, half an ulp of
// one. Nothing could hear it, and the check below that the asymmetry never
// survives the trip back through `bipolarToCc` passed throughout, so no pan
// position ever differed. It was still a stated property the code missed. The
// header now reads
//
//     (v - 64.0) / 63.0
//
// which is the same expression with one fewer rounding in it, is exactly
// symmetric on all 63 pairs because k and -k are exact and IEEE division is
// correctly rounded and sign symmetric, and keeps all three exact endpoints:
// -1.0 at CC 1, exactly 0.0 at CC 64, +1.0 at CC 127. The pair check below is
// therefore exact, and tightening it is what makes it worth having.
//
// **Pick-up's first message after a project load was a free throw across the
// strip**, which is the one thing the whole takeover apparatus exists to
// prevent, under the one rule whose published definition is unconditional.
// `accepts` judges a mapping that has not seen a message as though its state
// had been seeded from the control, so `from` and `here` are the same number
// and a crossing test is satisfied by anything. Under crossover the threshold
// still bites and only a knob already near the fader gets through, which is
// what Ardour does at bind time and is the behaviour asserted below. Under
// pick-up nothing bit: fader at CC 100, knob left at CC 10, and the first
// message after the project opened threw the fader to 10. Live 35.1.3 is
// unconditional, "no effect until it reaches the value of its destination
// parameter", so an unseeded pick-up now accepts an exact match and nothing
// else.
//
// That fix costs one property this file used to assert globally and now
// asserts for seeded mappings only: the three rules are no longer nested on
// an unseeded mapping, because there crossover asks "is the knob near the
// fader" and pick-up asks "is it on it", and neither question contains the
// other. `theRulesAreOrderedByStrictness` carries both halves.
//
// THE ONES THAT MATTER MOST
//
// `theCentreIsExact`. `cc / 127.0 * 2.0 - 1.0` is what this gets written as
// from intuition, it is wrong by 0.00787 at CC 64, and the only visible
// symptom is a pan knob that can be put either side of the middle and never
// on it. Asserted with no epsilon, because an epsilon is exactly what lets it
// through. `aPanReturnsToTheMiddle` is the same property end to end: a pan
// driven up its travel through `Table::receive` has to land on exactly 0.0.
//
// `crossoverRefusesAJumpThatStraddlesTheControl` and
// `crossoverRefusesAStepThatDoesNotStraddleTheControl`. Crossover is two
// conditions and a plausible implementation of it keeps one. Each of those
// two checks is refused by the real rule and accepted by one of the two
// half-implementations, so both halves have to be asserted separately or the
// pair cannot be told apart. The first check also asserts that pick-up
// ACCEPTS the same message, which is what proves the threshold belongs to
// crossover and is not simply a constant nobody reads.
//
// `aRefusedSweepRemembersWhereItGotTo`. The header says the takeover state is
// moved on whether or not the message was applied, and that the crossing test
// depends on it. Nothing else in the file sees that: a mapping that forgets a
// refused message can still be driven, it just never accepts anything again
// after one distant value, which is a controller that works until it does
// not.
//
// `aButtonIsAnEdgeAndNotALevel`. A footswitch, which sends 127 and then 0,
// cannot distinguish an edge test from a level test on its own: both give one
// toggle per press. A knob swept through its travel is what separates them,
// and that is the mapping somebody makes by accident when they learn a mute
// from the wrong control.
//
// WHAT IS DELIBERATELY NOT MEASURED HERE
//
// Nothing in this file recomputes the header's own expressions and compares
// the two. Where a check needs to know what the right answer is it is stated
// as the property: the knob has passed the control, the value is within the
// target's own range, the two conversions are inverses, the rules are ordered
// by strictness. The one place the test knows a constant is the threshold,
// which is asserted at 9 accepted and 10 refused because 10 is Ardour's
// published figure and the header cites it.
//
// Figures this prints, for the record:
//
//   the naive map's centre error          +0.00787402 at CC 64, which is 1/127
//   distinct bipolar positions            127 of 128 inputs, CC 0 folded
//   distinct unipolar positions           128
//   pick-up, first accepted message       exactly the control's own CC, 128 of 128
//   crossover threshold boundary          a step of 9 accepted, a step of 10 refused
//   footswitch 127, 0, 127                2 presses
//   a knob swept 0 to 127                 1 press
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "MidiRemote.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <vector>

using MidiRemote::Action;
using MidiRemote::Mapping;
using MidiRemote::Table;
using MidiRemote::Takeover;
using MidiRemote::Target;

static int failures = 0;

static void fail (const std::string& what)
{
    std::printf ("  FAIL  %s\n", what.c_str());
    ++failures;
}

static void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

/** Hands a value back as something the optimiser cannot see through.

    Every number that reaches the header goes through this. Partly because a
    conversion from a double to an int is undefined outside the range of an
    int and GCC is free to evaluate it at compile time and saturate, which has
    already let a deliberate breakage of `SpectralEdit.h` walk through the
    test written to catch it. And partly because all of the arithmetic here is
    inline and over literals, so a whole check can otherwise be folded to a
    constant and stop exercising the code at all. */
static double runtime (double value)
{
    volatile double held = value;
    return held;
}

static int runtime (int value)
{
    volatile int held = value;
    return held;
}

static std::string text (int v)        { return std::to_string (v); }
static std::string text (double v)     { char b[64]; std::snprintf (b, sizeof b, "%.9g", v); return b; }

static const char* nameOf (Takeover t)
{
    return MidiRemote::takeoverToStored (t);
}

static const char* nameOf (Target t)
{
    return MidiRemote::targetToStored (t);
}

//==============================================================================
// ---- one mapping, driven the way the engine drives it ----------------------
//
// The control's own value follows every accepted message, because the engine
// reads the control rather than this table holding a copy. A test that held a
// stale copy here would be testing a different rule from the one that ships.

struct Strip
{
    Table  table;
    Target target = Target::fader;
    double value  = 0.0;

    /** `seedCc` below zero means the mapping was loaded from a project rather
        than learned, which is the one case where the takeover state starts
        not knowing where the hand is. */
    Strip (Takeover mode, Target t, int seedCc, int insert = 1)
    {
        table.takeover = mode;
        target = t;

        const bool ok = seedCc < 0 ? table.add (0, 7, t, insert, 16)
                                   : table.learn (0, 7, t, insert, 16, seedCc);

        check (ok, "the test could not make the mapping it needs");
    }

    void sitAt (int cc)
    {
        value = MidiRemote::toControl (target, runtime (cc));
    }

    Action send (int cc)
    {
        const Action a = table.receive (runtime (0), runtime (cc), runtime (value));

        if (a.kind == Action::Kind::setValue)
            value = a.value;

        return a;
    }

    bool accepted (int cc)    { return send (cc).kind == Action::Kind::setValue; }
    int  lastCc() const       { return table.mappings[0].lastCc; }
};

static bool same (const Table& a, const Table& b)
{
    if (a.count != b.count || a.takeover != b.takeover || a.threshold != b.threshold)
        return false;

    for (size_t i = 0; i < a.mappings.size(); ++i)
    {
        const auto& x = a.mappings[i];
        const auto& y = b.mappings[i];

        if (x.channel != y.channel || x.controller != y.controller
              || x.target != y.target || x.insert != y.insert || x.lastCc != y.lastCc)
            return false;
    }

    return true;
}

//==============================================================================
// ---- 1. the centre, with no epsilon ---------------------------------------

static void theCentreIsExact()
{
    check (MidiRemote::ccToBipolar (runtime (64)) == 0.0,
           "CC 64 is not exactly the centre of the bipolar map, so a pan can never be centred");
    check (MidiRemote::ccToBipolar (runtime (1)) == -1.0,
           "CC 1 is not exactly hard left");
    check (MidiRemote::ccToBipolar (runtime (127)) == 1.0,
           "CC 127 is not exactly hard right");
    check (MidiRemote::ccToBipolar (runtime (0)) == -1.0,
           "CC 0 is not folded onto CC 1");

    check (MidiRemote::ccToUnipolar (runtime (0)) == 0.0,
           "CC 0 is not exactly the bottom of a fader's travel");
    check (MidiRemote::ccToUnipolar (runtime (127)) == 1.0,
           "CC 127 is not exactly the top of a fader's travel");

    // Out of range inputs are clamped rather than extrapolated, so nothing
    // downstream can be handed a position outside the control's own travel.
    for (int cc : { -1000, -128, -1, 128, 200, 100000 })
    {
        const double b = MidiRemote::ccToBipolar (runtime (cc));
        const double u = MidiRemote::ccToUnipolar (runtime (cc));

        check (b >= -1.0 && b <= 1.0, "a CC outside 0..127 left the bipolar range: " + text (b));
        check (u >= 0.0 && u <= 1.0, "a CC outside 0..127 left the unipolar range: " + text (u));
    }

    const double naive = (double) runtime (64) / 127.0 * 2.0 - 1.0;
    std::printf ("  the naive map cc/127*2-1 reads %.8f at CC 64\n", naive);
    check (naive != 0.0, "the naive map is no longer wrong, so this check has stopped meaning anything");
}

//==============================================================================
// ---- 2. symmetry -----------------------------------------------------------

static void theBipolarMapIsSymmetric()
{
    // Exact, with no tolerance at all, which is what the shipped expression
    // delivers and what the note at the top of this file is about: it was
    // written once in a form that was symmetric to within half an ulp, and
    // half an ulp of slack here is slack that nobody would ever look at
    // again. A map divided by 64, or one centred on 63.5, is asymmetric by
    // whole steps and would fail this however loose it were; the point of
    // asserting equality is to hold the better expression in place.
    const double ulp = 0.0;

    int exact = 0;
    double worst = 0.0;
    int worstK = 0;

    for (int k = 1; k <= 63; ++k)
    {
        const double above = MidiRemote::ccToBipolar (runtime (64 + k));
        const double below = MidiRemote::ccToBipolar (runtime (64 - k));
        const double error = std::abs (above + below);

        if (above == -below)
            ++exact;

        if (error > worst)
        {
            worst = error;
            worstK = k;
        }

        check (error <= ulp,
               "CC 64 plus " + text (k) + " is not the mirror of CC 64 minus " + text (k)
                   + ": " + text (above) + " against " + text (below));

        // Whatever the rounding does, it must not survive the trip back. This
        // is what says no pan position and no takeover comparison can differ
        // between the two sides of the strip.
        check (MidiRemote::bipolarToCc (runtime (-below)) == 64 + k,
               "the mirror of CC 64 minus " + text (k) + " does not come back as CC "
                   + text (64 + k));
        check (MidiRemote::bipolarToCc (runtime (-above)) == 64 - k,
               "the mirror of CC 64 plus " + text (k) + " does not come back as CC "
                   + text (64 - k));
    }

    std::printf ("  symmetry about CC 64: %d of 63 pairs exact, worst %.4g at k = %d\n",
                 exact, worst, worstK);

    check (exact == 63, "the bipolar map is not exactly symmetric: only " + text (exact)
                            + " of 63 pairs mirror each other");
}

//==============================================================================
// ---- 3. monotonic, and how many positions there are ------------------------

static void theMapsAreMonotonicAndCountTheirSteps()
{
    std::vector<double> bipolar, unipolar;

    for (int cc = 0; cc <= 127; ++cc)
    {
        bipolar.push_back (MidiRemote::ccToBipolar (runtime (cc)));
        unipolar.push_back (MidiRemote::ccToUnipolar (runtime (cc)));
    }

    for (int cc = 1; cc <= 127; ++cc)
    {
        check (bipolar[(size_t) cc] >= bipolar[(size_t) cc - 1],
               "the bipolar map goes backwards at CC " + text (cc));
        check (unipolar[(size_t) cc] > unipolar[(size_t) cc - 1],
               "the unipolar map does not rise at CC " + text (cc));
    }

    // Strictly increasing everywhere above the fold, which is what makes the
    // round trip below possible at all.
    for (int cc = 2; cc <= 127; ++cc)
        check (bipolar[(size_t) cc] > bipolar[(size_t) cc - 1],
               "the bipolar map has a second flat step, at CC " + text (cc));

    auto distinct = [] (std::vector<double> v)
    {
        std::sort (v.begin(), v.end());
        return (int) (std::unique (v.begin(), v.end()) - v.begin());
    };

    const int b = distinct (bipolar);
    const int u = distinct (unipolar);

    std::printf ("  distinct positions: bipolar %d, unipolar %d, of 128 inputs\n", b, u);

    check (b == 127, "the bipolar map has " + text (b)
                         + " distinct positions where it should have 127: CC 0 is folded onto CC 1");
    check (u == 128, "the unipolar map has " + text (u) + " distinct positions where it should have 128");
}

//==============================================================================
// ---- 4. the two conversions are exact inverses -----------------------------

static void theConversionsAreExactInverses()
{
    for (int i = 0; i < MidiRemote::numTargets; ++i)
    {
        const Target t = MidiRemote::targetAt (i);

        // CC 0 is folded for a pan, so it is outside the usable domain there
        // and nowhere else.
        const int lowest = t == Target::pan ? 1 : 0;

        for (int cc = lowest; cc <= 127; ++cc)
        {
            const double value = MidiRemote::toControl (t, runtime (cc));
            const int back = MidiRemote::toCc (t, runtime (value));

            check (back == cc, std::string ("the ") + nameOf (t) + " conversions are not inverses at CC "
                                   + text (cc) + ": came back as " + text (back));
        }

        if (t == Target::pan)
            check (MidiRemote::toCc (t, MidiRemote::toControl (t, runtime (0))) == 1,
                   "the folded CC 0 does not come back as CC 1");
    }

    // The other direction, over values that did not come from a CC: the
    // nearest representable position, never outside the range, and never
    // further away than half a step.
    std::mt19937 rng (7331);
    std::uniform_real_distribution<double> wide (-3.0, 3.0);

    for (int trial = 0; trial < 20000; ++trial)
    {
        const Target t = MidiRemote::targetAt ((int) (rng() % 4));
        const double v = wide (rng);
        const int cc = MidiRemote::toCc (t, runtime (v));

        check (cc >= MidiRemote::minCc && cc <= MidiRemote::maxCc,
               "a control value produced a CC outside 0..127: " + text (cc));

        const double clamped = t == Target::pan ? std::clamp (v, -1.0, 1.0)
                                                : std::clamp (v, 0.0, 1.0);
        const double back = MidiRemote::toControl (t, runtime (cc));
        const double halfStep = t == Target::pan ? 1.0 / 126.0 : 1.0 / 254.0;

        check (std::abs (back - clamped) <= halfStep + 1e-12,
               std::string ("a ") + nameOf (t) + " value came back " + text (back)
                   + " from " + text (clamped) + ", further than half a step");
    }

    // A control value that is not a number has to resolve to something inside
    // the travel rather than to whatever the conversion happens to yield.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    for (double bad : { nan, inf, -inf, 1e300, -1e300 })
        for (int i = 0; i < MidiRemote::numTargets; ++i)
        {
            const Target t = MidiRemote::targetAt (i);
            const int cc = MidiRemote::toCc (t, runtime (bad));

            check (cc >= MidiRemote::minCc && cc <= MidiRemote::maxCc,
                   std::string ("a non-finite or huge ") + nameOf (t)
                       + " value produced CC " + text (cc));
        }

    check (MidiRemote::toCc (Target::pan, runtime (nan)) == 64,
           "a pan that is not a number does not resolve to the centre");
    check (MidiRemote::toCc (Target::fader, runtime (nan)) == MidiRemote::minCc,
           "a fader that is not a number does not resolve to the bottom of its travel");
    check (MidiRemote::toCc (Target::fader, runtime (1e300)) == MidiRemote::maxCc,
           "a huge fader value does not resolve to the top of its travel");
    check (MidiRemote::toCc (Target::pan, runtime (-1e300)) == 1,
           "a huge negative pan value does not resolve to hard left");
}

//==============================================================================
// ---- 5. takeover, each rule told apart from the others ---------------------

static void pickUpWaitsForTheKnobToReachTheControl()
{
    int worstFirstAccepted = -1;

    for (int softwareCc = 0; softwareCc <= 127; ++softwareCc)
    {
        Strip strip (Takeover::pickUp, Target::fader, 0);
        strip.sitAt (softwareCc);

        int firstAccepted = -1;

        for (int k = 0; k <= 127 && firstAccepted < 0; ++k)
            if (strip.accepted (k))
                firstAccepted = k;

        check (firstAccepted == softwareCc,
               "pick-up with the control at CC " + text (softwareCc) + " first accepted at "
                   + text (firstAccepted) + ", where it should accept exactly where the sweep "
                     "reaches the control");

        worstFirstAccepted = std::max (worstFirstAccepted, std::abs (firstAccepted - softwareCc));
    }

    std::printf ("  pick-up: the first accepted message is the control's own CC, worst error %d\n",
                 worstFirstAccepted);

    // A knob does not send every value. One that steps over the control has
    // passed it, and pick-up has to accept the step that did: a rule written
    // as an equality instead passes the sweep above and strands every knob
    // whose steps do not happen to land on the control.
    for (int step = 2; step <= 9; ++step)
        for (int softwareCc = 0; softwareCc <= 127; ++softwareCc)
        {
            Strip strip (Takeover::pickUp, Target::fader, 0);
            strip.sitAt (softwareCc);

            int firstAccepted = -1;
            int expected = -1;
            int previous = 0;   // the seed the mapping was learned with

            for (int k = 0; k <= 127; k += step)
            {
                if (expected < 0 && softwareCc >= std::min (previous, k)
                      && softwareCc <= std::max (previous, k))
                    expected = k;

                if (firstAccepted < 0 && strip.accepted (k))
                    firstAccepted = k;

                previous = k;
            }

            check (firstAccepted == expected,
                   "pick-up in steps of " + text (step) + " with the control at CC "
                       + text (softwareCc) + " accepted at " + text (firstAccepted)
                       + " where the knob passed the control at " + text (expected));
        }
}

static void crossoverRefusesAJumpThatStraddlesTheControl()
{
    // The knob was left at 10, the fader is at 64, and the next thing the
    // surface says is 120. It has crossed, and it has not been followed
    // across: it was put down and picked up somewhere else.
    Strip crossover (Takeover::crossover, Target::fader, 10);
    crossover.sitAt (64);

    check (crossover.send (120).kind == Action::Kind::nothing,
           "crossover applied a jump of 110 that straddled the control, so its threshold "
           "condition is not being read");

    // The same message under pick-up is accepted, which is what says the
    // threshold belongs to crossover rather than being a constant nobody
    // reads. Without this the check above is also passed by a rule that
    // refuses everything.
    Strip pickUp (Takeover::pickUp, Target::fader, 10);
    pickUp.sitAt (64);

    check (pickUp.accepted (120),
           "pick-up refused a sweep that crossed the control, so the two rules cannot be told apart");
}

static void crossoverRefusesAStepThatDoesNotStraddleTheControl()
{
    // Two away from where it was, nowhere near the fader. An implementation
    // that keeps only the threshold accepts this and throws the fader to the
    // bottom of its travel.
    Strip strip (Takeover::crossover, Target::fader, 10);
    strip.sitAt (64);

    check (strip.send (12).kind == Action::Kind::nothing,
           "crossover applied a small step that was nowhere near the control, so its crossing "
           "condition is not being read");

    check (strip.value == MidiRemote::ccToUnipolar (64),
           "a refused message moved the control anyway");
}

static void theCrossoverThresholdIsAtTen()
{
    // Both of these straddle the control, so only the size of the step can
    // separate them. Ten is Ardour's own constant and the header cites it.
    {
        Strip strip (Takeover::crossover, Target::fader, 60);
        strip.sitAt (65);
        check (strip.accepted (69), "crossover refused a step of 9, which is inside its threshold");
    }
    {
        Strip strip (Takeover::crossover, Target::fader, 60);
        strip.sitAt (65);
        check (! strip.accepted (70), "crossover accepted a step of 10, which is its threshold exactly");
    }

    std::printf ("  crossover: a step of 9 across the control accepted, a step of 10 refused\n");

    // The threshold is a setting, so it has to be read and it has to be
    // clamped. At its ceiling crossover becomes pick-up, which is the
    // property that says the figure is really reaching the comparison.
    {
        Strip strip (Takeover::crossover, Target::fader, 60);
        strip.table.threshold = 3;
        strip.sitAt (61);
        check (strip.accepted (62), "a threshold of 3 refused a step of 2");
    }
    {
        Strip strip (Takeover::crossover, Target::fader, 60);
        strip.table.threshold = 3;
        strip.sitAt (61);
        check (! strip.accepted (63), "a threshold of 3 accepted a step of 3");
    }
    {
        Strip strip (Takeover::crossover, Target::fader, 10);
        strip.table.threshold = 10000;
        strip.sitAt (64);
        check (strip.accepted (120), "a threshold clamped at its ceiling did not behave as pick-up");
    }
    {
        Strip strip (Takeover::crossover, Target::fader, 10);
        strip.table.threshold = -5;
        strip.sitAt (64);
        check (! strip.accepted (64),
               "a threshold clamped at its floor accepted a step of 54");
    }
    {
        // A threshold below its floor still has to let a knob that is already
        // sitting on the control move it, or the setting can lock a surface out.
        Strip strip (Takeover::crossover, Target::fader, 64);
        strip.table.threshold = -5;
        strip.sitAt (64);
        check (strip.accepted (64), "a threshold clamped at its floor refused a knob that had not moved");
    }
}

static void crossoverFollowsASlowTurn()
{
    for (int direction : { 1, -1 })
    {
        Strip strip (Takeover::crossover, Target::fader, 64);
        strip.sitAt (64);

        for (int k = 64 + direction; k >= 0 && k <= 127; k += direction)
        {
            const Action a = strip.send (k);

            check (a.kind == Action::Kind::setValue,
                   "a slow turn stopped being accepted at CC " + text (k)
                       + ", so crossover is unusable");
            check (a.value == MidiRemote::ccToUnipolar (k),
                   "a slow turn applied the wrong value at CC " + text (k));
        }

        check (strip.value == (direction > 0 ? 1.0 : 0.0),
               "a slow turn did not reach the end of the travel");
    }
}

static void aRefusedSweepRemembersWhereItGotTo()
{
    // The knob was left at 0 and the fader is at 64, so the first message is
    // refused by the threshold. Every message after it is one step, and the
    // one that crosses the fader has to be accepted. It can only be known to
    // have crossed if the refused ones moved the takeover state on.
    Strip strip (Takeover::crossover, Target::fader, 0);
    strip.sitAt (64);

    int firstAccepted = -1;

    for (int k = 60; k <= 70 && firstAccepted < 0; ++k)
    {
        if (strip.accepted (k))
            firstAccepted = k;
        else
            check (strip.lastCc() == k,
                   "a refused message at CC " + text (k) + " did not move the takeover state on, "
                   "so the crossing test can never fire again");
    }

    check (firstAccepted == 64,
           "a sweep refused at its first message was never picked up again, accepted at "
               + text (firstAccepted) + " rather than 64");

    // The same thing said the other way: the state moves on under every rule,
    // including a message pick-up refused.
    for (int i = 0; i < MidiRemote::numTakeovers; ++i)
    {
        const Takeover mode = MidiRemote::takeoverAt (i);

        Strip s (mode, Target::fader, 0);
        s.sitAt (100);
        s.send (37);

        check (s.lastCc() == 37, std::string ("the ") + nameOf (mode)
                   + " rule did not move its takeover state on");
    }
}

static void aMappingLoadedFromAProjectIsJudgedAgainstTheControl()
{
    // A mapping read out of a project has no idea where the hand is, and the
    // header says its first message is judged as though the state had just
    // been seeded from the control itself rather than by a special case. So a
    // first message close to the control is taken, and the figure it is close
    // to has to be the control: judged from the bottom of the travel instead,
    // a surface that comes up agreeing with a fader near the top is refused
    // for no reason anybody could see.
    {
        Strip strip (Takeover::crossover, Target::fader, -1);
        strip.sitAt (100);

        check (strip.accepted (104),
               "the first message to a loaded mapping, four away from the control, was refused");
        check (strip.value == MidiRemote::ccToUnipolar (104), "it was accepted at the wrong value");
    }
    {
        Strip strip (Takeover::crossover, Target::fader, -1);
        strip.sitAt (100);

        check (! strip.accepted (10),
               "the first message to a loaded mapping threw the fader across the strip");
    }

    // Pick-up has no threshold to refuse anything with, so seeding its state
    // from the control would make the crossing test vacuous and hand the
    // first message after a load straight through. Live's sentence is
    // unconditional, so an unseeded pick-up takes an exact match and nothing
    // else. These three are the whole of that rule: the throw is refused, a
    // near miss is refused too, and landing on the control is what opens it.
    {
        Strip strip (Takeover::pickUp, Target::fader, -1);
        strip.sitAt (100);

        check (! strip.accepted (10),
               "pick-up's first message after a load threw the fader across the strip");
    }
    {
        // A fresh mapping for the near miss, because the refusal above still
        // seeds the state: a knob refused at CC 10 and then turned up to 104
        // has swept across the fader and has picked it up, which is right.
        Strip strip (Takeover::pickUp, Target::fader, -1);
        strip.sitAt (100);

        check (! strip.accepted (104),
               "pick-up's first message after a load was taken four steps away from the control");
    }
    {
        Strip strip (Takeover::pickUp, Target::fader, -1);
        strip.sitAt (100);

        check (strip.accepted (100),
               "pick-up refused a first message that had landed exactly on the control");
    }

    // And once it has been picked up it tracks, which is the half that makes
    // the rule usable rather than merely safe. The second message is one step
    // away from the first, so it is judged against a real previous value.
    {
        Strip strip (Takeover::pickUp, Target::fader, -1);
        strip.sitAt (100);

        check (strip.accepted (100), "pick-up refused the message that reached the control");
        check (strip.accepted (101), "pick-up did not track after it had picked up");
        check (strip.accepted (102), "pick-up did not keep tracking");
    }
}

static void jumpAcceptsEverything()
{
    for (int last : { -1, 0, 1, 63, 64, 65, 126, 127 })
        for (int software = 0; software <= 127; software += 7)
            for (int incoming = 0; incoming <= 127; incoming += 3)
                for (int threshold : { 1, 10, 127 })
                    check (MidiRemote::accepts (Takeover::jump, runtime (last), runtime (software),
                                                runtime (incoming), runtime (threshold)),
                           "jump refused a message, from last " + text (last) + " software "
                               + text (software) + " incoming " + text (incoming));

    // And through the table, which is what the engine calls.
    Strip strip (Takeover::jump, Target::fader, 0);
    strip.sitAt (64);
    check (strip.accepted (127), "jump refused a throw across the strip");
    check (strip.value == 1.0, "jump did not apply the value it accepted");
}

static void aKnobThatAgreesIsFollowed()
{
    // Whatever the rule, once the knob and the control are in the same place a
    // step of one has to move it. This is what makes any of the three usable,
    // and it is the check that catches the threshold comparison inverted.
    for (int i = 0; i < MidiRemote::numTakeovers; ++i)
    {
        const Takeover mode = MidiRemote::takeoverAt (i);

        for (int cc = 0; cc <= 127; ++cc)
            for (int direction : { 1, -1 })
            {
                const int next = cc + direction;

                if (next < 0 || next > 127)
                    continue;

                Strip strip (mode, Target::fader, cc);
                strip.sitAt (cc);

                check (strip.accepted (next),
                       std::string ("the ") + nameOf (mode) + " rule refused a step from CC "
                           + text (cc) + " to " + text (next) + " with the control already there");
            }
    }
}

static void theRulesAreOrderedByStrictness()
{
    // Properties of the three rules against each other, over generated states
    // rather than chosen ones. Anything crossover accepts, pick-up accepts,
    // and anything pick-up accepts, jump accepts: the rules are nested, which
    // is what "jump, then pick-up, then crossover" means as a scale of
    // caution. And the whole thing is symmetric under reflecting the strip,
    // because a knob turning down past a fader is the same event as a knob
    // turning up past one: an off by one in the crossing test shows up as an
    // asymmetry here and nowhere else.
    std::mt19937 rng (424242);
    std::uniform_int_distribution<int> cc (0, 127);
    std::uniform_int_distribution<int> seed (-1, 127);
    std::uniform_int_distribution<int> thr (1, 127);

    int crossoverAccepted = 0, pickUpAccepted = 0;

    for (int trial = 0; trial < 200000; ++trial)
    {
        const int last = seed (rng);
        const int software = cc (rng);
        const int incoming = cc (rng);
        const int threshold = thr (rng);

        const bool byCrossover = MidiRemote::accepts (Takeover::crossover, runtime (last),
                                                      runtime (software), runtime (incoming),
                                                      runtime (threshold));
        const bool byPickUp = MidiRemote::accepts (Takeover::pickUp, runtime (last),
                                                   runtime (software), runtime (incoming),
                                                   runtime (threshold));
        const bool byJump = MidiRemote::accepts (Takeover::jump, runtime (last),
                                                 runtime (software), runtime (incoming),
                                                 runtime (threshold));

        crossoverAccepted += byCrossover ? 1 : 0;
        pickUpAccepted += byPickUp ? 1 : 0;

        // Nested, but only once the mapping has seen a message. On an
        // unseeded one the two rules are asking different questions: with no
        // previous incoming value to cross, crossover asks whether the knob
        // is already near the fader and pick-up asks whether it is exactly on
        // it, and neither answer contains the other. That is a consequence of
        // the fix recorded at the top of this file and it is asserted from
        // the other side a few lines down, rather than left as a hole here.
        if (last >= 0)
            check (! byCrossover || byPickUp,
                   "crossover accepted something pick-up refused, so the rules are not nested");

        check (byJump, "jump refused something");

        const int mirroredLast = last < 0 ? last : 127 - last;
        const bool mirrored = MidiRemote::accepts (Takeover::crossover, runtime (mirroredLast),
                                                   runtime (127 - software), runtime (127 - incoming),
                                                   runtime (threshold));

        check (mirrored == byCrossover,
               "crossover is not symmetric under reflecting the strip, at last " + text (last)
                   + " software " + text (software) + " incoming " + text (incoming));

        const bool mirroredPickUp = MidiRemote::accepts (Takeover::pickUp, runtime (mirroredLast),
                                                         runtime (127 - software),
                                                         runtime (127 - incoming), runtime (threshold));

        check (mirroredPickUp == byPickUp,
               "pick-up is not symmetric under reflecting the strip, at last " + text (last)
                   + " software " + text (software) + " incoming " + text (incoming));
    }

    std::printf ("  of 200000 generated states: pick-up accepted %d, crossover accepted %d\n",
                 pickUpAccepted, crossoverAccepted);

    check (crossoverAccepted < pickUpAccepted,
           "crossover accepted as much as pick-up over 200000 states, so its threshold does nothing");
    check (crossoverAccepted > 0, "crossover accepted nothing at all over 200000 states");

    // The other side of it: on an unseeded mapping the nesting is the other
    // way round, and exactly that way round. Pick-up takes only an exact
    // match, which crossover takes as well since a step of nothing is inside
    // any threshold, so pick-up is contained in crossover there and not the
    // reverse. Asserted over every state rather than at one example, because
    // the claim at the top of this file is that the two rules ask different
    // questions and this is the only place that says what the difference is.
    int looserUnderCrossover = 0;

    for (int software = 0; software <= 127; ++software)
        for (int incoming = 0; incoming <= 127; ++incoming)
        {
            const bool byCrossover = MidiRemote::accepts (Takeover::crossover, runtime (-1),
                                                          runtime (software), runtime (incoming));
            const bool byPickUp = MidiRemote::accepts (Takeover::pickUp, runtime (-1),
                                                       runtime (software), runtime (incoming));

            check (! byPickUp || byCrossover,
                   "an unseeded pick-up accepted something an unseeded crossover refused");
            check (byPickUp == (incoming == software),
                   "an unseeded pick-up is not an exact match, at software " + text (software)
                       + " incoming " + text (incoming));

            looserUnderCrossover += (byCrossover && ! byPickUp) ? 1 : 0;
        }

    check (looserUnderCrossover > 0,
           "an unseeded crossover and an unseeded pick-up never differ, so the fix at the top of "
           "this file is not in the code");
}

static void aPanReturnsToTheMiddle()
{
    // The headline property, through the whole path the engine uses rather
    // than through the conversion on its own: a pan turned from hard left up
    // to CC 64 has to land on exactly 0.0.
    Strip strip (Takeover::crossover, Target::pan, 1);
    strip.sitAt (1);

    for (int k = 2; k <= 64; ++k)
    {
        const Action a = strip.send (k);

        check (a.kind == Action::Kind::setValue, "a slow turn of a pan was refused at CC " + text (k));
        check (a.target == Target::pan, "a pan message came back as another target");
    }

    check (strip.value == 0.0,
           "a pan turned up to CC 64 sits at " + text (strip.value) + " rather than exactly centred");

    // And it can be put either side of the middle by one step, which is what
    // says 64 is really the centre rather than merely a value near it.
    const Action left = strip.send (63);
    check (left.value < 0.0, "CC 63 is not to the left of centre");
    const Action right = strip.send (64);
    check (right.value == 0.0, "CC 64 is not the centre coming back up");
    const Action further = strip.send (65);
    check (further.value > 0.0, "CC 65 is not to the right of centre");

    // One ulp, for the reason set out at the top of this file.
    check (std::abs (further.value + left.value) <= std::numeric_limits<double>::epsilon(),
           "the two steps either side of centre are not the same size: " + text (further.value)
               + " against " + text (left.value));
}

//==============================================================================
// ---- 6. the button edge ----------------------------------------------------

static int togglesFrom (Takeover mode, Target t, int seedCc, const std::vector<int>& stream)
{
    Strip strip (mode, t, seedCc, t == Target::solo ? 1 : 0);
    int count = 0;

    for (int cc : stream)
    {
        const Action a = strip.send (cc);

        if (a.kind == Action::Kind::toggle)
        {
            ++count;
            check (a.target == t, "a toggle came back pointing at another control");
            check (a.value == 0.0, "a toggle carried a value");
        }
        else
        {
            check (a.kind == Action::Kind::nothing, "a button produced a continuous action");
        }
    }

    return count;
}

static void aButtonIsAnEdgeAndNotALevel()
{
    for (Target t : { Target::mute, Target::solo })
    {
        for (int i = 0; i < MidiRemote::numTakeovers; ++i)
        {
            const Takeover mode = MidiRemote::takeoverAt (i);
            const std::string where = std::string (nameOf (t)) + " under " + nameOf (mode);

            // A footswitch: a value on the press and zero on the release.
            check (togglesFrom (mode, t, -1, { 127, 0, 127 }) == 2,
                   where + ": a footswitch pressed twice did not produce exactly two presses");

            check (togglesFrom (mode, t, -1, { 127, 127, 127 }) == 1,
                   where + ": a footswitch held down produced more than one press");

            // A knob swept through its travel. This is the one a level test
            // gets wrong, and the only one.
            std::vector<int> up;
            for (int k = 0; k <= 127; ++k)
                up.push_back (k);

            check (togglesFrom (mode, t, -1, up) == 1,
                   where + ": a knob swept from 0 to 127 did not produce exactly one press");

            for (int sweeps = 1; sweeps <= 5; ++sweeps)
            {
                std::vector<int> back;

                for (int s = 0; s < sweeps; ++s)
                {
                    for (int k = 0; k <= 127; ++k)
                        back.push_back (k);
                    for (int k = 127; k >= 0; --k)
                        back.push_back (k);
                }

                check (togglesFrom (mode, t, -1, back) == sweeps,
                       where + ": a knob swept back and forth " + text (sweeps)
                           + " times did not produce " + text (sweeps) + " presses");
            }

            // Learning by pressing the switch does not apply that press: the
            // message that made the mapping says where the hand is and is not
            // something anybody asked to have acted on.
            check (togglesFrom (mode, t, 127, { 127 }) == 0,
                   where + ": the message that learned the mapping was applied as a press");
            check (togglesFrom (mode, t, 127, { 0, 127 }) == 1,
                   where + ": the first real press after learning was lost");
        }
    }

    std::printf ("  a footswitch sending 127, 0, 127 presses twice; a knob swept 0 to 127 presses once\n");

    // The boundary itself. 64 is the first value of the upper half under this
    // header's own centre convention, which is the whole argument for it.
    check (MidiRemote::isPress (runtime (0), runtime (64)), "CC 64 is not read as a press");
    check (! MidiRemote::isPress (runtime (0), runtime (63)), "CC 63 is read as a press");
    check (! MidiRemote::isPress (runtime (64), runtime (127)),
           "a value above the boundary following another one is read as a second press");
    check (MidiRemote::isPress (runtime (-1), runtime (127)),
           "the first message to a mapping loaded from a project is not read as a press");
    check (! MidiRemote::isPress (runtime (-1), runtime (0)),
           "a release arriving first is read as a press");
}

//==============================================================================
// ---- 7. the table ----------------------------------------------------------

static void learningAControllerTwiceReplacesIt()
{
    Table t;

    check (t.learn (3, 7, Target::fader, 2, 16, 10), "a plain learn was refused");
    check (t.count == 1, "learning one controller did not make one mapping");

    check (t.learn (3, 7, Target::pan, 5, 16, 20), "relearning a controller was refused");
    check (t.count == 1, "relearning a controller added a second mapping rather than replacing it");

    const int index = t.find (3, 7);
    check (index == 0, "the relearned mapping is not where it was");
    check (t.mappings[0].target == Target::pan, "the relearned mapping kept its old target");
    check (t.mappings[0].insert == 5, "the relearned mapping kept its old insert");
    check (t.mappings[0].lastCc == 20, "the relearned mapping kept its old seed");

    // The other direction is deliberately allowed: one control reached from
    // two controllers, and both have to move it.
    Table two;
    check (two.learn (0, 7, Target::fader, 3, 16, 0), "the first of two controllers was refused");
    check (two.learn (0, 8, Target::fader, 3, 16, 0), "the second of two controllers was refused");
    check (two.count == 2, "two controllers on one control did not make two mappings");

    two.takeover = Takeover::jump;

    for (int controller : { 7, 8 })
    {
        const int i = two.find (0, controller);
        check (i >= 0, "a controller mapped to a shared control cannot be found");

        const Action a = two.receive (runtime (i), runtime (100), runtime (0.0));
        check (a.kind == Action::Kind::setValue && a.insert == 3,
               "one of two controllers on the same control does not move it");
    }
}

static void theChannelIsPartOfTheMapping()
{
    // Controller 7 on two channels is two surfaces, or two ports of one, and
    // they have to reach two inserts. A lost channel nibble passes every check
    // that drives one controller.
    Table t;
    t.takeover = Takeover::jump;

    check (t.learn (0, 7, Target::fader, 1, 16, 0), "channel 1 was refused");
    check (t.learn (1, 7, Target::fader, 2, 16, 0), "channel 2 was refused");
    check (t.count == 2, "the same controller on two channels did not make two mappings");

    const int first = t.find (0, 7);
    const int second = t.find (1, 7);

    check (first == 0 && second == 1,
           "the two channels do not resolve to the two mappings: " + text (first) + " and "
               + text (second));

    const Action a = t.receive (runtime (first), runtime (100), runtime (0.0));
    const Action b = t.receive (runtime (second), runtime (100), runtime (0.0));

    check (a.insert == 1 && b.insert == 2,
           "controller 7 on two channels reached inserts " + text (a.insert) + " and "
               + text (b.insert) + " rather than two different ones");

    // Every channel, so nothing about the nibble can be right for some and
    // wrong for others.
    Table all;
    for (int channel = 0; channel < MidiRemote::numChannels; ++channel)
        check (all.learn (channel, 7, Target::fader, channel, 16, 0),
               "channel " + text (channel + 1) + " was refused");

    check (all.count == MidiRemote::numChannels,
           "sixteen channels on one controller made " + text (all.count) + " mappings");

    for (int channel = 0; channel < MidiRemote::numChannels; ++channel)
    {
        const int i = all.find (channel, 7);
        check (i >= 0 && all.mappings[(size_t) i].insert == channel,
               "channel " + text (channel + 1) + " reaches the wrong insert");
        check (all.find (channel, 8) < 0, "an unmapped controller was found");
    }
}

static void forgetKeepsTheRest()
{
    Table t;
    t.learn (0, 10, Target::fader, 1, 16, 1);
    t.learn (0, 11, Target::pan, 2, 16, 2);
    t.learn (0, 12, Target::mute, 3, 16, 3);

    t.forget (1);

    check (t.count == 2, "forgetting one mapping left " + text (t.count) + " of three");
    check (t.find (0, 11) < 0, "the forgotten mapping can still be found");
    check (t.find (0, 10) == 0, "the mapping before the forgotten one moved");
    check (t.find (0, 12) == 1, "the mapping after the forgotten one did not close the gap");
    check (t.mappings[1].target == Target::mute && t.mappings[1].insert == 3
               && t.mappings[1].lastCc == 3,
           "the mapping that closed the gap lost its own state");

    // The slot that was vacated carries nothing, so a later learn cannot
    // inherit half of a forgotten mapping.
    check (t.mappings[2].controller == 0 && t.mappings[2].lastCc == -1
               && t.mappings[2].channel == 0 && t.mappings[2].insert == 0,
           "the vacated slot still holds the forgotten mapping");

    const Table before = t;
    t.forget (-1);
    t.forget (2);
    t.forget (1000);
    check (same (before, t), "forgetting an index outside the table changed it");
}

static void forgetTargetRemovesEveryMappingPointingAtIt()
{
    Table t;
    t.learn (0, 10, Target::fader, 1, 16, 1);
    t.learn (0, 11, Target::fader, 4, 16, 2);   // the same control, another controller
    t.learn (1, 12, Target::fader, 4, 16, 3);   // and another, on another channel
    t.learn (0, 13, Target::pan, 4, 16, 4);     // another control on the same insert
    t.learn (0, 14, Target::fader, 5, 16, 5);

    check (t.count == 5, "the table did not take five mappings");

    t.forgetTarget (Target::fader, 4);

    check (t.count == 3,
           "forgetting a control left " + text (t.count) + " mappings where three should remain: "
           "a control reached from two controllers has to lose both");
    check (t.findTarget (Target::fader, 4) < 0, "the control can still be found after forgetting it");
    check (t.find (0, 11) < 0 && t.find (1, 12) < 0, "a mapping pointing at the control survived");
    check (t.find (0, 10) >= 0 && t.find (0, 13) >= 0 && t.find (0, 14) >= 0,
           "forgetting one control took another one with it");

    t.forgetTarget (Target::mute, 9);
    check (t.count == 3, "forgetting a control nothing points at changed the table");
}

static void clearResetsEverything()
{
    Table t;
    t.takeover = Takeover::jump;
    t.threshold = 42;

    for (int controller = 0; controller < 20; ++controller)
        t.learn (0, controller, Target::fader, 1, 16, 99);

    t.clear();

    check (t.count == 0, "clear left " + text (t.count) + " mappings");
    check (t.takeover == Takeover::crossover,
           "clear left the takeover rule where the last project had it, which is state leaking "
           "between projects");
    check (t.threshold == MidiRemote::defaultThreshold,
           "clear left the threshold at " + text (t.threshold) + " rather than its default");

    for (int controller = 0; controller < 20; ++controller)
        check (t.find (0, controller) < 0, "a cleared mapping can still be found");

    const Table fresh;
    check (same (fresh, t), "a cleared table is not the same as a fresh one");

    // And a cleared table takes a mapping again, in the first slot.
    check (t.learn (0, 7, Target::fader, 1, 16, 0), "a cleared table refused a mapping");
    check (t.count == 1 && t.find (0, 7) == 0, "a cleared table did not learn into its first slot");
}

static void aLoadedMappingDoesNotKnowWhereTheHandIs()
{
    Table loaded;
    check (loaded.add (0, 7, Target::fader, 1, 16), "a mapping read out of a project was refused");
    check (loaded.count == 1, "loading one mapping did not make one mapping");
    check (loaded.mappings[0].lastCc == -1,
           "a mapping read out of a project arrived believing it knew where the hand was");

    Table learned;
    learned.learn (0, 7, Target::fader, 1, 16, 55);
    check (learned.mappings[0].lastCc == 55,
           "a learned mapping did not keep the value that learned it");

    // Loading over an existing mapping replaces it, the same as learning does,
    // and the result is unseeded.
    check (learned.add (0, 7, Target::pan, 2, 16), "loading over a learned mapping was refused");
    check (learned.count == 1, "loading over a learned mapping added a second one");
    check (learned.mappings[0].lastCc == -1, "loading over a learned mapping kept its seed");
    check (learned.mappings[0].target == Target::pan, "loading over a learned mapping kept its target");
}

static void theTableFillsAndStops()
{
    Table t;

    for (int i = 0; i < MidiRemote::maxMappings; ++i)
        check (t.learn (i % MidiRemote::numChannels, i, Target::fader, 1, 16, 0),
               "the table refused mapping " + text (i) + " of " + text (MidiRemote::maxMappings));

    check (t.count == MidiRemote::maxMappings, "the table did not fill to its capacity");

    const Table full = t;

    check (! t.learn (0, 119, Target::fader, 1, 16, 0), "the table took one more than its capacity");
    check (! t.add (0, 119, Target::fader, 1, 16), "the table loaded one more than its capacity");
    check (same (full, t), "a refused learn on a full table changed it");
    check (t.count == MidiRemote::maxMappings, "a refused learn moved the count");

    // A full table can still relearn what it already holds, which is the one
    // thing that must not be refused along with the rest.
    check (t.learn (0, 0, Target::mute, 7, 16, 3), "a full table refused to relearn a mapping it holds");
    check (t.count == MidiRemote::maxMappings, "relearning on a full table changed the count");
    check (t.mappings[0].target == Target::mute && t.mappings[0].insert == 7,
           "relearning on a full table did not take");
}

//==============================================================================
// ---- 8. learn refuses what does not exist ----------------------------------

static void learnRefusesWhatDoesNotExist()
{
    const int numInserts = 16;

    struct Bad { int channel; int controller; Target target; int insert; const char* what; };

    const Bad bad[] =
    {
        { -1,   7, Target::fader,  1, "a channel below the first" },
        { 16,   7, Target::fader,  1, "a channel above the sixteenth" },
        { 1000, 7, Target::fader,  1, "a channel far outside the range" },
        { 0,   -1, Target::fader,  1, "a controller below the first" },
        { 0,  120, Target::fader,  1, "controller 120, which is a Channel Mode message" },
        { 0,  127, Target::fader,  1, "controller 127, which is a Channel Mode message" },
        { 0, 1000, Target::fader,  1, "a controller far outside the range" },
        { 0,    7, Target::fader, -1, "an insert below the first" },
        { 0,    7, Target::fader, 16, "an insert past the last" },
        { 0,    7, Target::pan,   99, "an insert far past the last" },
        { 0,    7, Target::solo,   0, "a solo on insert 0, which has none" },
    };

    for (const auto& b : bad)
    {
        Table t;
        t.learn (2, 3, Target::mute, 4, numInserts, 5);   // something to lose

        const Table before = t;

        check (! t.learn (b.channel, b.controller, b.target, b.insert, numInserts, 64),
               std::string ("learn accepted ") + b.what);
        check (same (before, t), std::string ("a learn refusing ") + b.what + " changed the table");

        check (! t.add (b.channel, b.controller, b.target, b.insert, numInserts),
               std::string ("a project carrying ") + b.what + " was loaded rather than dropped");
        check (same (before, t), std::string ("a load refusing ") + b.what + " changed the table");
    }

    // The boundaries from the other side, so the refusals above are not a
    // function that refuses everything.
    Table t;
    check (t.learn (0, 0, Target::fader, 0, numInserts, 0), "channel 1, controller 0 was refused");
    check (t.learn (15, 119, Target::fader, 15, numInserts, 0),
           "channel 16, controller 119 was refused");
    check (t.learn (0, 1, Target::mute, 0, numInserts, 0),
           "a mute on insert 0 was refused, and the master has one");
    check (t.learn (0, 2, Target::pan, 0, numInserts, 0),
           "a pan on insert 0 was refused, and the master has one");
    check (t.learn (0, 3, Target::solo, 1, numInserts, 0), "a solo on insert 1 was refused");

    // isValidTarget's own statement of the same rule, over every insert.
    for (int insert = -2; insert <= 17; ++insert)
        for (int i = 0; i < MidiRemote::numTargets; ++i)
        {
            const Target target = MidiRemote::targetAt (i);
            const bool valid = MidiRemote::isValidTarget (target, runtime (insert), runtime (16));
            const bool expected = insert >= 0 && insert < 16 && ! (insert == 0 && target == Target::solo);

            check (valid == expected,
                   std::string ("the ") + nameOf (target) + " on insert " + text (insert)
                       + " is reported " + (valid ? "valid" : "invalid"));
        }

    // A studio with one insert still has a master, and it still has no solo.
    check (MidiRemote::isValidTarget (Target::fader, runtime (0), runtime (1)),
           "the master fader does not exist in a one insert studio");
    check (! MidiRemote::isValidTarget (Target::solo, runtime (0), runtime (1)),
           "the master has a solo in a one insert studio");
    check (! MidiRemote::isValidTarget (Target::fader, runtime (1), runtime (1)),
           "insert 1 exists in a one insert studio");
}

//==============================================================================
// ---- 9. stored ids ---------------------------------------------------------

static void everyStoredIdRoundTrips()
{
    for (int i = 0; i < MidiRemote::numTargets; ++i)
    {
        const Target t = MidiRemote::targetAt (i);
        Target back = Target::solo;

        check (MidiRemote::targetFromStored (MidiRemote::targetToStored (t), back),
               std::string ("the stored id for the ") + nameOf (t) + " does not resolve");
        check (back == t, std::string ("the stored id for the ") + nameOf (t)
                   + " resolves to the " + nameOf (back));
    }

    // Distinct, or two controls share an id and one of them is unreachable.
    for (int a = 0; a < MidiRemote::numTargets; ++a)
        for (int b = a + 1; b < MidiRemote::numTargets; ++b)
            check (std::strcmp (MidiRemote::targetToStored (MidiRemote::targetAt (a)),
                                MidiRemote::targetToStored (MidiRemote::targetAt (b))) != 0,
                   "two targets share a stored id");

    for (int i = 0; i < MidiRemote::numTakeovers; ++i)
    {
        const Takeover t = MidiRemote::takeoverAt (i);
        check (MidiRemote::takeoverFromStored (MidiRemote::takeoverToStored (t)) == t,
               std::string ("the stored id for the ") + nameOf (t) + " rule does not round trip");
    }

    for (int a = 0; a < MidiRemote::numTakeovers; ++a)
        for (int b = a + 1; b < MidiRemote::numTakeovers; ++b)
            check (std::strcmp (MidiRemote::takeoverToStored (MidiRemote::takeoverAt (a)),
                                MidiRemote::takeoverToStored (MidiRemote::takeoverAt (b))) != 0,
                   "two takeover rules share a stored id");
}

static void theFirstEntryOfEachListIsTheSafeOne()
{
    // Two properties of the index to enumerator helpers, and neither is about
    // the order the entries are in. An id is what a project stores, so the
    // order is a menu and not a fact. What has to hold is that every entry can
    // be reached exactly once, so no control is unreachable from a saved id
    // and no two indices mean the same thing, and that index 0 is the
    // enumerator a zero initialised value takes, because that is where a
    // fallback lands: `Takeover{}` and the first entry have to be the same
    // thing or the header's static_assert and its own fallback disagree.
    std::vector<Target> targets;
    for (int i = 0; i < MidiRemote::numTargets; ++i)
        targets.push_back (MidiRemote::targetAt (i));

    for (size_t a = 0; a < targets.size(); ++a)
        for (size_t b = a + 1; b < targets.size(); ++b)
            check (targets[a] != targets[b],
                   "two indices resolve to the same target, so one target cannot be reached at all");

    const Target firstTarget {};
    check (MidiRemote::targetAt (runtime (0)) == firstTarget,
           "the first target is not the one a zero initialised Target takes");

    for (int outside : { -1, -100, MidiRemote::numTargets, 99 })
        check (MidiRemote::targetAt (runtime (outside)) == firstTarget,
               "an index outside the target list does not resolve to the first entry");

    std::vector<Takeover> rules;
    for (int i = 0; i < MidiRemote::numTakeovers; ++i)
        rules.push_back (MidiRemote::takeoverAt (i));

    for (size_t a = 0; a < rules.size(); ++a)
        for (size_t b = a + 1; b < rules.size(); ++b)
            check (rules[a] != rules[b],
                   "two indices resolve to the same takeover rule");

    const Takeover firstRule {};
    check (MidiRemote::takeoverAt (runtime (0)) == firstRule,
           "the first takeover rule is not the one a zero initialised Takeover takes, so the "
           "fallback and the default are two different rules");
    check (firstRule == Takeover::crossover, "the fallback rule is not crossover");

    for (int outside : { -1, -100, MidiRemote::numTakeovers, 99 })
        check (MidiRemote::takeoverAt (runtime (outside)) == firstRule,
               "an index outside the takeover list does not resolve to the first entry");
}

static void anUnknownTargetIdIsDropped()
{
    const char* unknown[] = { "", " ", "Fader", "FADER", "fader ", "gain", "volume", "pan2",
                              "0", "1", "-1", "mut", "mutes", "solo\n", "level" };

    for (const char* id : unknown)
    {
        Target out = Target::solo;

        check (! MidiRemote::targetFromStored (id, out),
               std::string ("the unknown id \"") + id + "\" resolved to a control");
        check (out == Target::solo,
               std::string ("the unknown id \"") + id + "\" changed the target it was asked about, "
                   "so a mapping nobody recognises moves the wrong control rather than being dropped");
    }

    Target out = Target::mute;
    check (! MidiRemote::targetFromStored (nullptr, out), "a missing id resolved to a control");
    check (out == Target::mute, "a missing id changed the target it was asked about");
}

static void anUnknownTakeoverIdIsTheDefault()
{
    // The opposite rule to a target's, and deliberately: dropping a mapping
    // loses one knob, while dropping the rule would leave the project with no
    // rule at all.
    for (const char* id : { "", "Crossover", "CROSSOVER", "soft", "scaling", "none", "motorised",
                            "pick-up", "pick up", "0" })
        check (MidiRemote::takeoverFromStored (id) == Takeover::crossover,
               std::string ("the unknown takeover id \"") + id + "\" did not resolve to the default");

    check (MidiRemote::takeoverFromStored (nullptr) == Takeover::crossover,
           "a missing takeover id did not resolve to the default");

    const Takeover initialised {};
    check (initialised == Takeover::crossover,
           "a value initialised Takeover is not the crossover rule, so a project that says nothing "
           "gets a rule that can throw a fader");

    const Table fresh;
    check (fresh.takeover == Takeover::crossover, "a fresh table does not start on crossover");
    check (fresh.threshold == MidiRemote::defaultThreshold,
           "a fresh table does not start on the default threshold");
    check (fresh.count == 0, "a fresh table is not empty");
    check (MidiRemote::defaultThreshold == 10,
           "the threshold is no longer Ardour's published 10, which the header cites");
}

//==============================================================================
// ---- 10. randomised ---------------------------------------------------------

static void randomStreamsKeepTheInvariants()
{
    std::mt19937 rng (987654321);
    const int numInserts = 16;

    long long applied = 0, refusedContinuous = 0, toggled = 0, learns = 0, drops = 0;
    int highWater = 0;

    for (int trial = 0; trial < 6000; ++trial)
    {
        Table t;
        t.takeover = MidiRemote::takeoverAt ((int) (rng() % 3));

        // Deliberately including figures outside the range, because a project
        // file can carry one and the header says the comparison clamps.
        t.threshold = (int) (rng() % 150) - 10;

        // What each control reads now. The engine reads these off the strip
        // rather than out of the table, so the test holds them the same way.
        double current[16][4] = {};

        for (int op = 0; op < 120; ++op)
        {
            const unsigned choice = rng() % 100;

            if (choice < 40)
            {
                // Learn or load, with arguments that are often invalid.
                const int channel = (int) (rng() % 20) - 2;
                const int controller = (int) (rng() % 130) - 2;
                const Target target = MidiRemote::targetAt ((int) (rng() % 4));
                const int insert = (int) (rng() % 20) - 2;
                const int seed = (int) (rng() % 140) - 6;
                const bool load = (rng() % 4) == 0;

                const Table before = t;
                const bool ok = load ? t.add (channel, controller, target, insert, numInserts)
                                     : t.learn (channel, controller, target, insert, numInserts, seed);

                if (! ok)
                {
                    check (same (before, t), "a refused learn changed the table");
                    ++drops;
                }
                else
                {
                    ++learns;

                    const int index = t.find (channel, controller);
                    check (index >= 0 && index < t.count, "a mapping that was learned cannot be found");

                    if (index >= 0 && index < t.count)
                    {
                        const auto& m = t.mappings[(size_t) index];
                        check (m.channel == channel && m.controller == controller
                                   && m.target == target && m.insert == insert,
                               "a mapping does not hold what it was learned with");
                        check (m.lastCc == (load ? -1 : MidiRemote::clampCc (seed)),
                               "a mapping was not seeded the way its maker says");
                    }
                }
            }
            else if (choice < 48)
            {
                t.forget ((int) (rng() % 70) - 3);
            }
            else if (choice < 54)
            {
                t.forgetTarget (MidiRemote::targetAt ((int) (rng() % 4)), (int) (rng() % 18) - 1);
            }
            else if (choice < 55)
            {
                t.clear();
                check (t.count == 0 && t.takeover == Takeover::crossover
                           && t.threshold == MidiRemote::defaultThreshold,
                       "clear did not put everything back to its default");
                t.takeover = MidiRemote::takeoverAt ((int) (rng() % 3));
                t.threshold = (int) (rng() % 150) - 10;
            }
            else
            {
                // A message. The index is sometimes outside the table, which
                // is what an engine reading a stale index would hand over.
                const int index = (rng() % 8) == 0 ? (int) (rng() % 70) - 3
                                                   : (t.count > 0 ? (int) (rng() % (unsigned) t.count) : 0);
                const int cc = (int) (rng() % 140) - 6;

                const bool inside = index >= 0 && index < t.count;
                const Mapping held = inside ? t.mappings[(size_t) index] : Mapping{};

                // Checked against the studio's own size rather than through
                // `isValidTarget`, which is in the header and can be the thing
                // that is wrong. Without this the test walks off its own array
                // and reports a sanitizer fault in itself rather than the
                // mapping that should never have been made.
                const bool onAStrip = held.insert >= 0 && held.insert < numInserts;
                check (! inside || onAStrip,
                       "the table holds a mapping to insert " + text (held.insert)
                           + ", which this studio does not have");

                const double value = inside && onAStrip ? current[held.insert][(int) held.target] : 0.0;
                const Table before = t;

                const Action a = t.receive (runtime (index), runtime (cc), runtime (value));

                if (! inside)
                {
                    check (a.kind == Action::Kind::nothing,
                           "a message to an index outside the table produced an action");
                    check (same (before, t), "a message to an index outside the table changed it");
                    continue;
                }

                // The state moves on whether or not the message was applied,
                // which is what the crossing test depends on.
                check (t.mappings[(size_t) index].lastCc == MidiRemote::clampCc (cc),
                       "a message did not move the takeover state on");

                // And nothing else about the mapping moved.
                const auto& after = t.mappings[(size_t) index];
                check (after.channel == held.channel && after.controller == held.controller
                           && after.target == held.target && after.insert == held.insert,
                       "a message changed what a mapping points at");
                check (t.count == before.count, "a message changed the number of mappings");

                check (a.target == held.target && a.insert == held.insert,
                       "an action points at a different control from the mapping it came from");
                check (MidiRemote::isValidTarget (a.target, a.insert, numInserts),
                       "an action points at a control that does not exist");

                if (a.kind == Action::Kind::setValue)
                {
                    ++applied;

                    check (MidiRemote::isContinuous (a.target),
                           "a button produced a continuous action");

                    const double low = a.target == Target::pan ? -1.0 : 0.0;
                    check (a.value >= low && a.value <= 1.0,
                           "an applied value left the control's own range: " + text (a.value));

                    // What was applied is what the message says, in the
                    // target's own units, and nothing in between.
                    check (MidiRemote::toCc (a.target, runtime (a.value))
                               == std::max (a.target == Target::pan ? 1 : 0, MidiRemote::clampCc (cc)),
                           "an applied value is not the one the message asked for");

                    if (onAStrip)
                        current[held.insert][(int) held.target] = a.value;

                    // Jump never refuses, so an applied message under it is
                    // not evidence of anything. Under the other two it is,
                    // once the mapping has a previous incoming value to have
                    // crossed from: on an unseeded one there is nothing to
                    // cross, and what the two rules do there is asserted
                    // exhaustively in theRulesAreOrderedByStrictness.
                    if (t.takeover != Takeover::jump && held.lastCc >= 0)
                        check (MidiRemote::accepts (Takeover::pickUp, held.lastCc,
                                                    MidiRemote::toCc (held.target, value),
                                                    MidiRemote::clampCc (cc), 127),
                               "a message was applied that had not crossed the control");
                }
                else if (a.kind == Action::Kind::toggle)
                {
                    ++toggled;

                    check (! MidiRemote::isContinuous (a.target),
                           "a continuous control produced a toggle");
                    check (a.value == 0.0, "a toggle carried a value");
                    check (MidiRemote::clampCc (cc) >= MidiRemote::pressThreshold,
                           "a toggle came from a value in the lower half of the travel");
                    check (held.lastCc < MidiRemote::pressThreshold,
                           "a toggle came from a value that was already pressed");
                }
                else
                {
                    if (MidiRemote::isContinuous (held.target))
                    {
                        ++refusedContinuous;
                        check (t.takeover != Takeover::jump,
                               "jump refused a message through the table");
                    }
                }
            }

            check (t.count >= 0 && t.count <= MidiRemote::maxMappings,
                   "the table holds " + text (t.count) + " mappings, outside 0 to "
                       + text (MidiRemote::maxMappings));

            highWater = std::max (highWater, t.count);

            // Nothing above the count is reachable, and nothing below it is a
            // duplicate: one mapping per controller per channel. Swept every
            // few operations rather than after each one, because the sweep is
            // quadratic in the table and the operations are not: at every
            // operation it is most of the run time of this whole file and it
            // finds nothing that it does not find a few operations later.
            for (int i = 0; (op % 8) == 0 && i < t.count; ++i)
            {
                const auto& m = t.mappings[(size_t) i];
                check (t.find (m.channel, m.controller) == i,
                       "a mapping is shadowed by another on the same controller and channel");
                check (m.insert >= 0 && m.insert < numInserts,
                       "the table holds a mapping to insert " + text (m.insert)
                           + ", which this studio does not have");
                check (! (m.insert == 0 && m.target == Target::solo),
                       "the table holds a mapping to the master's solo, which it has not got");
                check (MidiRemote::isValidTarget (m.target, m.insert, numInserts),
                       "the table holds a mapping to a control that does not exist");
                check (m.channel >= 0 && m.channel < MidiRemote::numChannels,
                       "the table holds a mapping on a channel that does not exist");
                check (m.controller >= 0 && m.controller < MidiRemote::numControllers,
                       "the table holds a mapping to a Channel Mode message");
            }
        }
    }

    std::printf ("  6000 random streams: %lld applied, %lld refused, %lld toggled, %lld learned, "
                 "%lld refused at the door, %d mappings at the high water mark\n",
                 applied, refusedContinuous, toggled, learns, drops, highWater);

    check (applied > 10000 && refusedContinuous > 10000 && toggled > 1000 && drops > 1000,
           "the random streams did not reach every outcome, so they are not exercising much");
}

//==============================================================================

int main()
{
    std::printf ("MidiRemote\n");

    theCentreIsExact();
    theBipolarMapIsSymmetric();
    theMapsAreMonotonicAndCountTheirSteps();
    theConversionsAreExactInverses();

    pickUpWaitsForTheKnobToReachTheControl();
    crossoverRefusesAJumpThatStraddlesTheControl();
    crossoverRefusesAStepThatDoesNotStraddleTheControl();
    theCrossoverThresholdIsAtTen();
    crossoverFollowsASlowTurn();
    aRefusedSweepRemembersWhereItGotTo();
    aMappingLoadedFromAProjectIsJudgedAgainstTheControl();
    jumpAcceptsEverything();
    aKnobThatAgreesIsFollowed();
    theRulesAreOrderedByStrictness();
    aPanReturnsToTheMiddle();

    aButtonIsAnEdgeAndNotALevel();

    learningAControllerTwiceReplacesIt();
    theChannelIsPartOfTheMapping();
    forgetKeepsTheRest();
    forgetTargetRemovesEveryMappingPointingAtIt();
    clearResetsEverything();
    aLoadedMappingDoesNotKnowWhereTheHandIs();
    theTableFillsAndStops();

    learnRefusesWhatDoesNotExist();

    everyStoredIdRoundTrips();
    theFirstEntryOfEachListIsTheSafeOne();
    anUnknownTargetIdIsDropped();
    anUnknownTakeoverIdIsTheDefault();

    randomStreamsKeepTheInvariants();

    if (failures == 0)
        std::printf ("  ok\n");
    else
        std::printf ("  %d failure(s)\n", failures);

    return failures == 0 ? 0 : 1;
}
