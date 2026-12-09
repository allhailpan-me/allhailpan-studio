// ---------------------------------------------------------------------------
// Checks where a mixer strip's meter reads from: MeterTap.h.
//
// Nothing in this feature can announce that it is wrong. Every function in
// here either returns a number an .ahp carries or decides which of four
// instants in processInsert a magnitude is taken at, and a mistake in any of
// them loads, plays and shows a meter that is present, plausible and wrong,
// which is the exact failure the header exists to fix. So what is asserted
// below is the claims the header makes in prose, not the arithmetic that
// happens to implement them.
//
// IN PARTICULAR, stagesCarried's three numbers are nowhere in this file as
// expected values. They are the one table everything else in the header is
// derived from, so restating them here would be the table asserting itself and
// would pass for any three numbers somebody chose to put in it. What is
// asserted instead is what those numbers are for:
//
//   * Exactly one of the four moments reads each position, and none of them is
//     afterInputStage. That second half is a claim about this engine rather
//     than about the table: there is no tap between the trim and the effect
//     slots here, which is the gap Ardour fills with MeterCustom, and a
//     position that quietly moved into it would meter a strip through its trim
//     and call the reading an input.
//
//   * The stages a reading carries are strictly nested along the chain, which
//     catches a transposition without naming a single number.
//
//   * A simulated strip, driven through processInsert's own control flow: one
//     pass down the strip, each stage applied once, a reading taken at the
//     moment readAt names, and then audible properties of what comes out. The
//     readings must be ordered when every stage is a boost and reversed when
//     every stage is a cut; the input reading must be a function of the source
//     alone; and a muted strip must still read at input and pre fader and read
//     exactly nothing at output. That last one is the assertion that pins down
//     that this studio's output position is post mute, which is what
//     distinguishes it from what Ardour and Cubase both call post fader, and
//     it is the one that would catch a tap mislabelled.
//
//   * Every wrong placement is excluded rather than one wrong placement being
//     refused. All 64 mappings from the three positions to the four moments
//     are tried against the strip and exactly one of them has to reproduce
//     what the header reads, which is only a meaningful count because the
//     stage gains are chosen coprime: a test where two different wrong
//     implementations read the same number cannot say which one was built.
//
// A POLARITY INVERT IS DELIBERATELY USELESS FOR TELLING TAP POSITIONS APART,
// and that is worth saying out loud because it is the first control somebody
// reaches for when building a strip to probe one. A meter reads a magnitude
// and a sign cannot change one, so a strip with its polarity flipped reads
// identically at all three positions however badly placed they are. The trim
// is what discriminates, and is used for it throughout; the sign is checked
// for the opposite reason, that it must change no reading anywhere.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "MeterTap.h"

#include "FaderLaw.h"
#include "PanLaw.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace
{

int failures = 0;

// Capped, because a property swept over tens of thousands of strips can fail
// that many times and only the first few lines are ever read. The count stays
// complete and is what the exit code comes from.
void fail (const std::string& what)
{
    ++failures;

    if (failures <= 20)
        std::printf ("  FAIL  %s\n", what.c_str());
    else if (failures == 21)
        std::printf ("  ... further failures not printed\n");
}

void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

// Every position, written out here rather than read from pointAt, because
// pointAt is one of the things under test and a list that came from it would
// shrink along with it.
const MeterTap::Point allPoints[] =
{
    MeterTap::Point::output,
    MeterTap::Point::preFader,
    MeterTap::Point::input
};

const MeterTap::Moment allMoments[] =
{
    MeterTap::Moment::beforeInputStage,
    MeterTap::Moment::afterInputStage,
    MeterTap::Moment::afterEffects,
    MeterTap::Moment::afterStripGains
};

const MeterTap::Stage allStages[] =
{
    MeterTap::Stage::inputStage,
    MeterTap::Stage::effects,
    MeterTap::Stage::stripGains
};

// Deliberately not displayName: that function is one of the things under test,
// so a failure message built from it would be describing the mutation rather
// than the case.
// The positions and stages THIS FILE knows about, which is what every array
// below is sized by. Deliberately not MeterTap::numPoints: the header's figure
// is one of the things under test, and an array sized by it would turn a wrong
// figure into an out of bounds write in the test rather than a failed check
// with a sentence on it. The two are asserted equal before anything else runs.
constexpr int knownPoints = (int) (sizeof (allPoints) / sizeof (allPoints[0]));
constexpr int knownStages = (int) (sizeof (allStages) / sizeof (allStages[0]));

const char* which (MeterTap::Point point)
{
    switch (point)
    {
        case MeterTap::Point::input:    return "input";
        case MeterTap::Point::preFader: return "preFader";
        case MeterTap::Point::output:   return "output";
    }

    return "?";
}

const char* whichStage (MeterTap::Stage stage)
{
    switch (stage)
    {
        case MeterTap::Stage::inputStage:  return "the input stage";
        case MeterTap::Stage::effects:     return "the effect slots";
        case MeterTap::Stage::stripGains:  return "the strip gains";
    }

    return "?";
}

const char* whichMoment (MeterTap::Moment moment)
{
    switch (moment)
    {
        case MeterTap::Moment::beforeInputStage: return "beforeInputStage";
        case MeterTap::Moment::afterInputStage:  return "afterInputStage";
        case MeterTap::Moment::afterEffects:     return "afterEffects";
        case MeterTap::Moment::afterStripGains:  return "afterStripGains";
    }

    return "?";
}

/** The positions in the order the signal meets them, worked out here from the
    stages they carry rather than taken from pointAt.

    pointAt is supposed to answer exactly this, and it is checked against this
    further down. Deriving it twice is the point: if the strip model below read
    its chain order out of pointAt then a broken pointAt would reorder the
    model's own expectations to match itself, and every ordering property in
    the file would go quiet at once. */
std::vector<MeterTap::Point> chainOrder()
{
    std::vector<MeterTap::Point> order (std::begin (allPoints), std::end (allPoints));

    std::stable_sort (order.begin(), order.end(),
                      [] (MeterTap::Point a, MeterTap::Point b)
                      {
                          return MeterTap::stagesCarried (a) < MeterTap::stagesCarried (b);
                      });

    return order;
}

//==============================================================================
// A STRIP, AS processInsert APPLIES IT.
//
// Two channels, because that is what a strip is throughout this mixer and
// because the pan is the one control that moves the two in opposite
// directions: a one channel model would let a pan move look like a fader move
// and the independence properties below would be weaker than they read.
//
// The three stages are the three the engine actually applies, in the order the
// function applies them: the input stage first and in the same `if (index >= 1)`
// the trim and polarity live in, then the eight effect slots, then the one
// chord of gain ramps. Nothing is modelled that this engine does not have.
//==============================================================================

constexpr int numChannels = 2;
constexpr int numFxSlots  = 8;     // kNumFxSlots in the engine

struct Strip
{
    double trim = 1.0;
    bool   inverted[numChannels] { false, false };

    int    numActiveFx = 0;
    double fxGain[numFxSlots][numChannels] {};

    double       faderPosition = FaderLaw::unityPosition;
    double       panPosition   = 0.0;
    PanLaw::Mode panMode       = PanLaw::Mode::balance;
    PanLaw::Law  panLaw        = PanLaw::defaultLaw;
    bool         muted         = false;
};

double stageGain (const Strip& strip, MeterTap::Stage stage, int channel)
{
    switch (stage)
    {
        case MeterTap::Stage::inputStage:
            // The polarity is folded into the trim's own gain, which is what
            // StripInput.h does and why one multiply covers both.
            return strip.trim * (strip.inverted[channel] ? -1.0 : 1.0);

        case MeterTap::Stage::effects:
        {
            double g = 1.0;

            for (int k = 0; k < strip.numActiveFx; ++k)
                g *= strip.fxGain[k][channel];

            return g;
        }

        case MeterTap::Stage::stripGains:
        {
            const auto pan = PanLaw::gains (strip.panMode, strip.panLaw, strip.panPosition);

            return FaderLaw::positionToGain (strip.faderPosition)
                     * (channel == 0 ? pan.left : pan.right)
                     * (strip.muted ? 0.0 : 1.0);
        }
    }

    return 1.0;
}

struct Readings
{
    // Indexed by (int) Point, which is what the stored numbering makes safe.
    double level[knownPoints][numChannels] {};
    int    captures[knownPoints] {};
};

/** One pass down the strip, which is processInsert's own control flow: at each
    moment ask every position whether this is its moment, then apply the one
    stage that follows that moment.

    WHAT THIS MODELS AND WHAT IT DOES NOT, which an audit was right to ask for
    in writing. This is a strip carrying one signal through three stages, and
    every property below is a property of the table in MeterTap.h read that
    way: which stages a reading has been through, and therefore how the three
    readings are ordered.

    The shipped engine's INPUT reading is not on this path. MeterTap.h says why
    at the input position: by the time processInsert runs, mixMonitorInput has
    already summed the live input into the insert's buffer on top of the
    arrangement, so the engine reads the device's own channels instead, through
    a different function. So the ordering property below, that the three
    readings grow down the strip under boosts, is true of this model and is
    NOT true of a monitored strip in the engine, where the input reading is of
    another signal entirely and the monitor level sits between the two. The
    property the engine's input reading has is that it equals the samples
    Recorder::push writes, which is a claim about two JUCE facing functions and
    cannot be made here. It is in the pull request's list of what no test
    covers, which is where it belongs rather than being quietly implied by a
    check that looks like it covers it.

    A reading that is never taken is left as a quiet NaN rather than as a
    plausible number, because a position no moment reads is a meter that never
    updates and a zero there would look like a silent strip. The capture count
    is kept for the same reason in the other direction: a position read at two
    moments is a meter showing the later of them, and without the count the
    earlier reading would simply be overwritten and nothing would look wrong. */
Readings meter (const Strip& strip, const double source[numChannels])
{
    Readings r;

    for (int p = 0; p < knownPoints; ++p)
    {
        r.captures[p] = 0;

        for (int c = 0; c < numChannels; ++c)
            r.level[p][c] = std::numeric_limits<double>::quiet_NaN();
    }

    double value[numChannels];

    for (int c = 0; c < numChannels; ++c)
        value[c] = source[c];

    for (int m = 0; m <= MeterTap::numStages; ++m)
    {
        const auto moment = allMoments[m];

        for (auto point : allPoints)
        {
            if (! MeterTap::readAt (point, moment))
                continue;

            ++r.captures[(int) point];

            for (int c = 0; c < numChannels; ++c)
                r.level[(int) point][c] = std::fabs (value[c]);
        }

        if (m < MeterTap::numStages)
            for (int c = 0; c < numChannels; ++c)
                value[c] *= stageGain (strip, allStages[m], c);
    }

    return r;
}

/** The same pass, but with the moment for each position handed in rather than
    asked for. Used to try every wrong placement against the right one. */
void meterAtPlacement (const Strip& strip, const double source[numChannels],
                       const int momentOf[knownPoints],
                       double out[knownPoints][numChannels])
{
    double value[numChannels];

    for (int c = 0; c < numChannels; ++c)
        value[c] = source[c];

    for (int m = 0; m <= MeterTap::numStages; ++m)
    {
        for (auto point : allPoints)
            if (momentOf[(int) point] == m)
                for (int c = 0; c < numChannels; ++c)
                    out[(int) point][c] = std::fabs (value[c]);

        if (m < MeterTap::numStages)
            for (int c = 0; c < numChannels; ++c)
                value[c] *= stageGain (strip, allStages[m], c);
    }
}

//==============================================================================

std::uniform_real_distribution<double> unit { 0.0, 1.0 };

void randomiseFx (Strip& strip, std::mt19937& rng, double low, double high)
{
    std::uniform_int_distribution<int> howMany (0, numFxSlots);
    std::uniform_real_distribution<double> gain (low, high);

    strip.numActiveFx = howMany (rng);

    for (int k = 0; k < numFxSlots; ++k)
        for (int c = 0; c < numChannels; ++c)
            strip.fxGain[k][c] = gain (rng);
}

void randomiseGains (Strip& strip, std::mt19937& rng)
{
    strip.faderPosition = unit (rng);
    strip.panPosition   = unit (rng) * 2.0 - 1.0;
    strip.panMode       = unit (rng) < 0.5 ? PanLaw::Mode::balance : PanLaw::Mode::pan;
    strip.panLaw        = PanLaw::lawAt ((int) (unit (rng) * (double) PanLaw::numLaws));
    strip.muted         = unit (rng) < 0.25;
}

Strip randomStrip (std::mt19937& rng)
{
    Strip strip;

    std::uniform_real_distribution<double> trim (0.05, 8.0);

    strip.trim = trim (rng);

    for (int c = 0; c < numChannels; ++c)
        strip.inverted[c] = unit (rng) < 0.3;

    randomiseFx (strip, rng, 0.1, 4.0);
    randomiseGains (strip, rng);

    return strip;
}

/** A strip whose stage gains are built from distinct primes, so that no two
    ways of combining them arrive at the same number.

    What that buys is spelled out where it is used, and it is checked there
    rather than argued: every one of the eight subsets of the three stages has
    to come to a different gain. Powers of two would not do, and the reason is
    the one wrong answer a reading can give that is not a wrong moment: two
    stages of two and one stage of four cannot be told from one stage of four
    and two of two, so a reading built from the wrong SET of stages rather than
    from the wrong number of them would read exactly right.

    The third factor comes out through the fader's own law, which has a +10 dB
    ceiling, so a prime above about three arrives clamped to that ceiling
    rather than as itself. That is why the property is asserted over whatever
    the three gains turn out to be instead of being deduced from the primes. */
Strip coprimeStrip (std::mt19937& rng)
{
    const int primes[] = { 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43 };
    const int count = (int) (sizeof (primes) / sizeof (primes[0]));

    std::uniform_int_distribution<int> pick (0, count - 1);

    int a = pick (rng), b = pick (rng), c = pick (rng);

    while (b == a)             b = pick (rng);
    while (c == a || c == b)   c = pick (rng);

    Strip strip;

    strip.trim = (double) primes[a];

    // One slot, so the effects stage is exactly one prime. The number of slots
    // is swept elsewhere; here the arithmetic has to stay exact.
    strip.numActiveFx = 1;
    strip.fxGain[0][0] = (double) primes[b];
    strip.fxGain[0][1] = (double) primes[b];

    // The strip gains as one number, reached through the fader rather than
    // through the pan so that both channels carry it: a pan sits at or below
    // unity on at least one side, and a factor below one would stop the four
    // magnitudes being an increasing run.
    strip.faderPosition = FaderLaw::dbToPosition (20.0 * std::log10 ((double) primes[c]));
    strip.panPosition   = 0.0;
    strip.panMode       = PanLaw::Mode::balance;
    strip.muted         = false;

    for (int ch = 0; ch < numChannels; ++ch)
        strip.inverted[ch] = unit (rng) < 0.3;

    return strip;
}

//==============================================================================
// 1. Exactly one moment reads each position, and nothing reads the gap.
//==============================================================================

void testOneMomentPerPositionAndNothingInTheGap()
{
    std::printf ("Which moment each position is read at\n");

    // First, because the rest of this file indexes its own arrays by position
    // and by stage. A header that had grown a position without this file
    // hearing about it would otherwise be a silent gap rather than a failure.
    check (MeterTap::numPoints == knownPoints,
           "numPoints is " + std::to_string (MeterTap::numPoints) + " and this file knows about "
             + std::to_string (knownPoints) + " positions");
    check (MeterTap::numStages == knownStages,
           "numStages is " + std::to_string (MeterTap::numStages) + " and this file knows about "
             + std::to_string (knownStages) + " stages");

    if (MeterTap::numPoints != knownPoints || MeterTap::numStages != knownStages)
        return;

    // A Moment is named by how many of the strip's stages have been applied by
    // then, which is what makes readAt's one comparison against a stage count
    // mean anything, and what the strip model below rests on when it applies
    // one stage per moment. Asserted rather than trusted: a fourth tap added
    // in the middle of this list would renumber everything after it, and
    // stagesCarried would then be pointing every position one moment early.
    // MeterTap.h carries a static_assert on this too, so the header would not
    // compile; checked here as well because the assert and this check are
    // about to be the two things a new moment has to get past, and a build
    // failure says nothing about which positions moved.
    check ((int) (sizeof (allMoments) / sizeof (allMoments[0])) == MeterTap::numStages + 1,
           "a strip of " + std::to_string (MeterTap::numStages) + " stages has "
             + std::to_string (MeterTap::numStages + 1) + " moments a reading could be taken at");

    for (int m = 0; m <= MeterTap::numStages; ++m)
        check ((int) allMoments[m] == m,
               std::string (whichMoment (allMoments[m])) + " is numbered "
                 + std::to_string ((int) allMoments[m]) + " and it is the moment "
                 + std::to_string (m) + " stages have been applied");

    for (auto point : allPoints)
    {
        int moments = 0;

        for (auto moment : allMoments)
            if (MeterTap::readAt (point, moment))
                ++moments;

        check (moments == 1, std::string ("the ") + which (point) + " position is read at "
                               + std::to_string (moments) + " of the four moments, and a meter "
                                 "read at none never updates while one read at two shows the "
                                 "later of them");
    }

    // The other direction. Two positions sharing a moment are two controls
    // that cannot be told apart, which is the whole feature gone with nothing
    // on screen to say so.
    for (auto moment : allMoments)
    {
        int positions = 0;

        for (auto point : allPoints)
            if (MeterTap::readAt (point, moment))
                ++positions;

        const bool isTheGap = moment == MeterTap::Moment::afterInputStage;

        check (positions == (isTheGap ? 0 : 1),
               std::string (whichMoment (moment)) + " is read by " + std::to_string (positions)
                 + " positions, and it should be " + (isTheGap ? "none" : "exactly one"));
    }

    // Said separately from the count above, because it is the claim about this
    // engine rather than about the table: there is no tap here between the
    // trim and the effect slots, and a position that moved into that gap would
    // be metering a strip through its trim while calling itself an input.
    for (auto point : allPoints)
        check (! MeterTap::readAt (point, MeterTap::Moment::afterInputStage),
               std::string ("the ") + which (point) + " position reads the moment between the "
                 "trim and the effect slots, which is the one moment this engine has no tap at");

    std::printf ("  three positions, three moments, one each, and nothing between the trim and "
                 "the slots\n");
}

//==============================================================================
// 2. The stages a reading carries are strictly nested along the chain.
//==============================================================================

void testTheStagesCarriedAreStrictlyNested()
{
    std::printf ("\nWhat each position's reading has been through\n");

    const auto order = chainOrder();

    for (std::size_t i = 1; i < order.size(); ++i)
    {
        const auto earlier = order[i - 1];
        const auto later   = order[i];

        int extra = 0;

        for (auto stage : allStages)
        {
            const bool inEarlier = MeterTap::carries (earlier, stage);
            const bool inLater   = MeterTap::carries (later, stage);

            // Nested: a stage a reading further up the strip has already been
            // through cannot be missing from one further down.
            check (! (inEarlier && ! inLater),
                   std::string (whichStage (stage)) + " is in the " + which (earlier)
                     + " reading but not in the " + which (later) + " one, which is a "
                       "transposition however plausible the numbers look");

            if (inLater && ! inEarlier)
                ++extra;
        }

        check (extra > 0, std::string ("the ") + which (later) + " reading carries nothing the "
                            + which (earlier) + " one does not, so two positions on the strip "
                              "are the same position");
    }

    // A reading is a prefix of the strip and not a selection from it. There is
    // no moment at which a later stage has run and an earlier one has not, so
    // a reading that claimed to carry the effects but not the trim would be
    // describing a signal path this engine cannot produce.
    for (auto point : allPoints)
    {
        bool seenMissing = false;

        for (auto stage : allStages)
        {
            if (! MeterTap::carries (point, stage))
                seenMissing = true;
            else
                check (! seenMissing,
                       std::string ("the ") + which (point) + " reading carries "
                         + whichStage (stage) + " while missing something ahead of it");
        }
    }

    // The two ends, which are definitions rather than table entries: the first
    // position is what the recorders write, so nothing on the strip may be in
    // it, and the last is what the insert contributes to the master, so
    // everything must be.
    check (MeterTap::stagesCarried (order.front()) == 0,
           std::string ("the first position on the strip is ") + which (order.front())
             + " and its reading already carries a stage, so it is not what gets recorded");

    for (auto stage : allStages)
    {
        check (! MeterTap::carries (order.front(), stage),
               std::string ("the first position on the strip carries ") + whichStage (stage));
        check (MeterTap::carries (order.back(), stage),
               std::string ("the last position on the strip does not carry ") + whichStage (stage)
                 + ", so it is not what the insert contributes");
    }

    std::printf ("  %s -> %s -> %s, each carrying everything the one before it does and more\n",
                 which (order[0]), which (order[1]), which (order[2]));
}

//==============================================================================
// 3. A simulated strip, driven through processInsert's control flow.
//==============================================================================

void testTheReadingsAreOrderedAlongTheStrip()
{
    std::printf ("\nA strip of boosts and a strip of cuts\n");

    std::mt19937 rng (20261209u);

    const auto order = chainOrder();

    int notIncreasing = 0, notDecreasing = 0, uncaptured = 0, trials = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        const bool boosting = (trial % 2) == 0;

        Strip strip;

        std::uniform_real_distribution<double> boost (1.05, 3.0);
        std::uniform_real_distribution<double> cut   (0.1, 0.95);

        // Every stage strictly one side of unity, which is the only way the
        // readings have to be ordered at all: a strip with a boost and a cut
        // in it says nothing about where the taps are.
        strip.trim = boosting ? boost (rng) : cut (rng);

        randomiseFx (strip, rng, boosting ? 1.05 : 0.1, boosting ? 3.0 : 0.95);

        // The fader reached through its own law, and held strictly one side of
        // unity by the same argument.
        strip.faderPosition = boosting
                                ? FaderLaw::dbToPosition (unit (rng) * 9.0 + 1.0)
                                : FaderLaw::dbToPosition (-(unit (rng) * 30.0 + 1.0));

        // Centred, because a pan is a cut on one side whichever way it is
        // moved and would break the one sided arrangement this check needs.
        // The pan gets its own checks below.
        strip.panPosition = 0.0;
        strip.panMode     = PanLaw::Mode::balance;
        strip.muted       = false;

        for (int c = 0; c < numChannels; ++c)
            strip.inverted[c] = unit (rng) < 0.3;

        const double source[numChannels] = { unit (rng) * 1.8 - 0.9, unit (rng) * 1.8 - 0.9 };

        if (std::fabs (source[0]) < 1.0e-3 || std::fabs (source[1]) < 1.0e-3)
            continue;

        ++trials;

        const auto r = meter (strip, source);

        for (int p = 0; p < knownPoints; ++p)
            if (r.captures[p] != 1)
                ++uncaptured;

        for (int c = 0; c < numChannels; ++c)
        {
            for (std::size_t i = 1; i < order.size(); ++i)
            {
                const double a = r.level[(int) order[i - 1]][c];
                const double b = r.level[(int) order[i]][c];

                if (boosting)
                {
                    if (! (b > a))
                        ++notIncreasing;
                }
                else if (! (b < a))
                {
                    ++notDecreasing;
                }
            }
        }
    }

    check (uncaptured == 0, std::to_string (uncaptured) + " readings were taken at a number of "
                            "moments other than one");
    check (notIncreasing == 0, std::to_string (notIncreasing) + " strips of nothing but boosts "
                               "did not read strictly louder at each position down the chain");
    check (notDecreasing == 0, std::to_string (notDecreasing) + " strips of nothing but cuts "
                               "did not read strictly quieter at each position down the chain");

    std::printf ("  %d strips, %s < %s < %s under boosts and the reverse under cuts\n",
                 trials, which (order[0]), which (order[1]), which (order[2]));
}

void testTheReadingCarriesExactlyTheStagesItClaimsTo()
{
    std::printf ("\nWhat a reading is against what carries() says is in it\n");

    std::mt19937 rng (777333u);

    int disagreed = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        const auto strip = randomStrip (rng);
        const double source[numChannels] = { unit (rng) * 1.8 - 0.9, unit (rng) * 1.8 - 0.9 };

        const auto r = meter (strip, source);

        for (auto point : allPoints)
        {
            for (int c = 0; c < numChannels; ++c)
            {
                // Built from carries() alone, in the order the signal meets
                // the stages, and compared against what the pass driven by
                // readAt() actually captured. The two functions are the same
                // question asked from two ends, and the only thing that can
                // hold them together is a measurement: a reading that carries
                // one stage too many is a plausible number at a plausible
                // position.
                double expected = source[c];

                for (auto stage : allStages)
                    if (MeterTap::carries (point, stage))
                        expected *= stageGain (strip, stage, c);

                if (r.level[(int) point][c] != std::fabs (expected))
                    ++disagreed;
            }
        }
    }

    check (disagreed == 0, std::to_string (disagreed) + " readings were not the source through "
                           "exactly the stages carries() claims are in them");

    std::printf ("  20000 strips, every reading exactly the stages it says it carries\n");
}

void testNoOtherPlacementCanReadTheSameNumbers()
{
    std::printf ("\nEvery other placement of the three taps\n");

    std::mt19937 rng (31337u);

    int wrongMatches = 0, missed = 0, trials = 0, indistinct = 0;

    for (int trial = 0; trial < 4000; ++trial)
    {
        const auto strip = coprimeStrip (rng);

        const double source[numChannels] = { 0.5, -0.375 };

        const auto real = meter (strip, source);

        ++trials;

        // The strip has to be able to tell the answers apart before any of
        // them means anything, so every subset of the three stages is required
        // to come to its own gain. A test where two different wrong
        // implementations read the same number cannot say which one was built,
        // and a mutation score taken on one would be measuring nothing.
        for (int ch = 0; ch < numChannels; ++ch)
        {
            double product[1 << knownStages];

            for (int mask = 0; mask < (1 << knownStages); ++mask)
            {
                product[mask] = 1.0;

                for (int s = 0; s < knownStages; ++s)
                    if ((mask & (1 << s)) != 0)
                        product[mask] *= std::fabs (stageGain (strip, allStages[s], ch));
            }

            for (int a2 = 0; a2 < (1 << knownStages); ++a2)
                for (int b2 = a2 + 1; b2 < (1 << knownStages); ++b2)
                    if (std::fabs (product[a2] - product[b2])
                          <= 1.0e-9 * std::max (product[a2], product[b2]))
                        ++indistinct;
        }

        int matches = 0;

        // All 4^3 mappings from position to moment, the right one among them.
        for (int a = 0; a <= MeterTap::numStages; ++a)
        {
            for (int b = 0; b <= MeterTap::numStages; ++b)
            {
                for (int c = 0; c <= MeterTap::numStages; ++c)
                {
                    int momentOf[knownPoints];

                    momentOf[(int) MeterTap::Point::input]    = a;
                    momentOf[(int) MeterTap::Point::preFader] = b;
                    momentOf[(int) MeterTap::Point::output]   = c;

                    double got[knownPoints][numChannels];

                    for (int p = 0; p < knownPoints; ++p)
                        for (int ch = 0; ch < numChannels; ++ch)
                            got[p][ch] = std::numeric_limits<double>::quiet_NaN();

                    meterAtPlacement (strip, source, momentOf, got);

                    bool same = true;

                    for (int p = 0; p < knownPoints && same; ++p)
                        for (int ch = 0; ch < numChannels && same; ++ch)
                            if (got[p][ch] != real.level[p][ch])
                                same = false;

                    if (same)
                        ++matches;
                }
            }
        }

        // Exactly one, which says two things at once: the placement the header
        // reads is reproducible, and no other placement of the three taps
        // among the four moments reads the same three numbers. The second half
        // is what the coprime stage gains buy.
        if (matches == 0)
            ++missed;
        else if (matches > 1)
            wrongMatches += matches - 1;
    }

    check (indistinct == 0, std::to_string (indistinct) + " pairs of stage subsets came to the "
                            "same gain, so this strip cannot tell one reading from another and "
                            "nothing measured on it counts");
    check (missed == 0, std::to_string (missed) + " strips had no placement at all reproducing "
                        "what the header read, so a position was read at none of the moments or "
                        "at two of them");
    check (wrongMatches == 0, std::to_string (wrongMatches) + " wrong placements of the taps read "
                              "exactly the same numbers as the right one, so the stage gains do "
                              "not discriminate and nothing else in this file does either");

    std::printf ("  %d strips, every subset of the stages at its own gain, 64 placements each "
                 "and exactly one of them the header's\n", trials);
}

void testTheInputReadingIsAFunctionOfTheSourceAlone()
{
    std::printf ("\nWhat the input and pre fader readings are allowed to depend on\n");

    std::mt19937 rng (909090u);

    int inputMoved = 0, preFaderMoved = 0, inputMovedByGains = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        const auto before = randomStrip (rng);

        const double source[numChannels] = { unit (rng) * 1.8 - 0.9, unit (rng) * 1.8 - 0.9 };

        const auto readBefore = meter (before, source);

        // Everything on the strip different: the trim, the polarity, the
        // number of effects and their gains, the fader, the pan and the mute.
        // The input reading is the one the recorders write and nothing on the
        // strip may reach it, which is the whole fault the header was written
        // to fix: a preamp set by a meter that had a fader in it.
        const auto after = randomStrip (rng);
        const auto readAfter = meter (after, source);

        for (int c = 0; c < numChannels; ++c)
            if (readBefore.level[(int) MeterTap::Point::input][c]
                  != readAfter.level[(int) MeterTap::Point::input][c])
                ++inputMoved;

        // And the narrower pair: only the chord of gain ramps moved, so
        // neither of the two taps ahead of it may notice.
        Strip gainsOnly = before;
        randomiseGains (gainsOnly, rng);

        const auto readGainsOnly = meter (gainsOnly, source);

        for (int c = 0; c < numChannels; ++c)
        {
            if (readBefore.level[(int) MeterTap::Point::input][c]
                  != readGainsOnly.level[(int) MeterTap::Point::input][c])
                ++inputMovedByGains;

            if (readBefore.level[(int) MeterTap::Point::preFader][c]
                  != readGainsOnly.level[(int) MeterTap::Point::preFader][c])
                ++preFaderMoved;
        }
    }

    check (inputMoved == 0, std::to_string (inputMoved) + " input readings moved when something "
                            "on the strip changed, and an input reading is a function of the "
                            "source alone");
    check (inputMovedByGains == 0, std::to_string (inputMovedByGains) + " input readings moved "
                                   "when only the fader, the pan or the mute moved");
    check (preFaderMoved == 0, std::to_string (preFaderMoved) + " pre fader readings moved when "
                               "only the fader, the pan or the mute moved, and all three are "
                               "downstream of that tap");

    // AND THE OTHER HALF, WHICH IS THE ONE WORTH HAVING. Every check above is
    // satisfied by a tap that has been moved too far up the strip, and a tap
    // that reads nothing at all satisfies all of them perfectly. So each
    // position is also required to notice the stages it is supposed to be
    // behind: a pre fader meter that did not move when a plugin's gain moved
    // would be an input meter with the wrong label on it, which is the shape
    // of the fault the header is about rather than its opposite.
    int preFaderDeaf = 0, outputDeafToTheFader = 0, inputMovedByAnEffect = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        auto strip = randomStrip (rng);

        // At least one slot doing something, and the gains kept away from
        // zero and unity so that a change in one of them has to show.
        std::uniform_real_distribution<double> gain (0.3, 3.0);
        std::uniform_int_distribution<int> howMany (1, numFxSlots);

        strip.numActiveFx = howMany (rng);

        for (int k = 0; k < numFxSlots; ++k)
            for (int c = 0; c < numChannels; ++c)
                strip.fxGain[k][c] = gain (rng);

        strip.trim          = gain (rng);
        strip.muted         = false;
        strip.panPosition   = 0.0;
        strip.panMode       = PanLaw::Mode::balance;
        strip.faderPosition = FaderLaw::dbToPosition (unit (rng) * 18.0 - 12.0);

        const double source[numChannels] = { 0.5, -0.4 };

        const auto before = meter (strip, source);

        // One effect slot's gain moved, by a factor nothing else on the strip
        // is carrying.
        auto withTheEffect = strip;

        for (int c = 0; c < numChannels; ++c)
            withTheEffect.fxGain[0][c] *= 1.75;

        const auto afterTheEffect = meter (withTheEffect, source);

        // The fader moved on its own.
        auto withTheFader = strip;
        withTheFader.faderPosition = FaderLaw::dbToPosition (
            FaderLaw::positionToDb (strip.faderPosition) - 7.0);

        const auto afterTheFader = meter (withTheFader, source);

        for (int c = 0; c < numChannels; ++c)
        {
            if (afterTheEffect.level[(int) MeterTap::Point::preFader][c]
                  == before.level[(int) MeterTap::Point::preFader][c])
                ++preFaderDeaf;

            if (afterTheEffect.level[(int) MeterTap::Point::input][c]
                  != before.level[(int) MeterTap::Point::input][c])
                ++inputMovedByAnEffect;

            if (afterTheFader.level[(int) MeterTap::Point::output][c]
                  == before.level[(int) MeterTap::Point::output][c])
                ++outputDeafToTheFader;
        }
    }

    check (preFaderDeaf == 0, std::to_string (preFaderDeaf) + " pre fader readings did not move "
                              "when an effect slot's gain did, and that tap is behind the slots");
    check (outputDeafToTheFader == 0, std::to_string (outputDeafToTheFader) + " output readings "
                                      "did not move when the fader did, and that tap is behind "
                                      "the fader");
    check (inputMovedByAnEffect == 0, std::to_string (inputMovedByAnEffect) + " input readings moved "
                                    "when an effect slot's gain did");

    std::printf ("  20000 strips: the input reading untouched by the strip, the pre fader one "
                 "untouched by the gains\n");
    std::printf ("    and 20000 more where the pre fader tap had to hear a plugin and the output "
                 "tap had to hear the fader\n");
}

void testASignFlipChangesNoReadingAnywhere()
{
    std::printf ("\nA polarity invert against the meter\n");

    std::mt19937 rng (5150u);

    int moved = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        auto strip = randomStrip (rng);

        const double source[numChannels] = { unit (rng) * 1.8 - 0.9, unit (rng) * 1.8 - 0.9 };

        const auto before = meter (strip, source);

        for (int c = 0; c < numChannels; ++c)
            strip.inverted[c] = ! strip.inverted[c];

        const auto after = meter (strip, source);

        for (int p = 0; p < knownPoints; ++p)
            for (int c = 0; c < numChannels; ++c)
                if (before.level[p][c] != after.level[p][c])
                    ++moved;
    }

    // Not a property of the tap points at all: it is the reason the trim and
    // not the polarity is what every discriminating check above is built on. A
    // meter reads a magnitude, so a strip with its polarity flipped reads
    // identically at all three positions however badly placed they are, and a
    // test that tried to tell them apart by inverting a channel would pass for
    // any placement whatever.
    check (moved == 0, std::to_string (moved) + " readings were moved by a polarity invert, "
                       "which cannot change a magnitude");

    std::printf ("  20000 strips, no reading at any position moved by a sign\n");
}

void testAMutedStripStillReadsAtInputAndPreFader()
{
    std::printf ("\nA muted strip, which is what tells this studio's output tap from a post "
                 "fader one\n");

    std::mt19937 rng (4242u);

    int outputHeard = 0, inputSilent = 0, preFaderSilent = 0, inputFell = 0, preFaderFell = 0;
    int trials = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        auto strip = randomStrip (rng);

        // Gains held strictly positive so a silent reading can only have come
        // from the mute. A strip with a plugin at nothing in it would read
        // silence at the pre fader tap for an honest reason and say nothing
        // about where the taps are.
        std::uniform_real_distribution<double> gain (0.25, 3.0);

        strip.trim = gain (rng);

        for (int k = 0; k < numFxSlots; ++k)
            for (int c = 0; c < numChannels; ++c)
                strip.fxGain[k][c] = gain (rng);

        // Off centre and away from the ends, so the pan leaves both channels
        // something and the only zero on the strip is the mute.
        strip.panPosition   = unit (rng) * 1.2 - 0.6;
        strip.faderPosition = FaderLaw::dbToPosition (unit (rng) * 20.0 - 12.0);

        const double source[numChannels] = { 0.5, -0.4 };

        strip.muted = false;
        const auto playing = meter (strip, source);

        strip.muted = true;
        const auto silenced = meter (strip, source);

        ++trials;

        for (int c = 0; c < numChannels; ++c)
        {
            // The discriminator. Ardour's and Cubase's post fader taps are
            // ahead of the mute, so a muted strip still reads there; this
            // studio's last position is behind it and must read exactly
            // nothing, which is the behaviour that has always shipped and the
            // reason the position is called output rather than post fader.
            if (silenced.level[(int) MeterTap::Point::output][c] != 0.0)
                ++outputHeard;

            // And the two positions ahead of the mute still have to show the
            // signal, or the meter goes dark on a muted strip and somebody
            // cannot see what is arriving at an armed track.
            if (! (silenced.level[(int) MeterTap::Point::input][c] > 0.0))
                ++inputSilent;

            if (! (silenced.level[(int) MeterTap::Point::preFader][c] > 0.0))
                ++preFaderSilent;

            // Unchanged by the mute, not merely nonzero: a tap that dipped as
            // the mute came in would be carrying some part of it.
            if (silenced.level[(int) MeterTap::Point::input][c]
                  != playing.level[(int) MeterTap::Point::input][c])
                ++inputFell;

            if (silenced.level[(int) MeterTap::Point::preFader][c]
                  != playing.level[(int) MeterTap::Point::preFader][c])
                ++preFaderFell;
        }
    }

    check (outputHeard == 0, std::to_string (outputHeard) + " muted strips read something other "
                             "than exact silence at the output tap, which is behind the mute");
    check (inputSilent == 0, std::to_string (inputSilent) + " muted strips read nothing at the "
                             "input tap, which is ahead of the mute");
    check (preFaderSilent == 0, std::to_string (preFaderSilent) + " muted strips read nothing at "
                                "the pre fader tap, which is ahead of the mute");
    check (inputFell == 0, std::to_string (inputFell) + " input readings were moved by the mute");
    check (preFaderFell == 0, std::to_string (preFaderFell) + " pre fader readings were moved by "
                              "the mute");

    std::printf ("  %d muted strips, silence at the output tap only and the other two unmoved\n",
                 trials);
}

//==============================================================================
// 4. resolve, exhaustively: twelve combinations and there are only twelve.
//==============================================================================

void testWhatIsActuallyMetered()
{
    std::printf ("\nThe position actually metered\n");

    // The whole state space, exhaustively: three choices, master or not, the
    // three capture states, the transport either way and the input either
    // audible or not. Seventy two cases, which is small enough to walk and
    // therefore not worth sampling.
    const MonitorRule::Capture captures[] = { MonitorRule::Capture::idle,
                                              MonitorRule::Capture::armed,
                                              MonitorRule::Capture::recording };

    int cases = 0, meteredTheCapture = 0;

    for (auto chosen : allPoints)
        for (bool master : { false, true })
            for (auto capture : captures)
                for (bool rolling : { false, true })
                    for (bool audible : { false, true })
                    {
                        ++cases;

                        const MeterTap::StripState strip { .isMaster = master,
                                                           .capture = capture,
                                                           .transport = { rolling },
                                                           .inputAudible = audible };

                        const auto got = MeterTap::resolve (chosen, strip);

                        const std::string where
                            = std::string ("chosen ") + which (chosen)
                                + (master ? ", master" : ", ordinary insert")
                                + (capture == MonitorRule::Capture::idle ? ", idle"
                                   : capture == MonitorRule::Capture::armed ? ", armed"
                                                                            : ", recording")
                                + (rolling ? ", rolling" : ", stopped")
                                + (audible ? ", input audible" : ", hearing disk");

                        // ARDOUR'S RULE, WRITTEN OUT INDEPENDENTLY HERE rather
                        // than by calling metersTheCapture, which is the only
                        // way this check says anything: the shape is
                        //     _record_prepared && ! (rolling && ! recording && auto_input)
                        // with auto_input standing for "while rolling and not
                        // recording you hear disk", which is this studio's
                        // input being inaudible.
                        const bool armed    = capture != MonitorRule::Capture::idle;
                        const bool trulyRec = capture == MonitorRule::Capture::recording;
                        const bool wantsInput
                            = armed && ! (rolling && ! trulyRec && ! audible);

                        if (master)
                        {
                            // The master has no input stage, takes no live
                            // input and has no trim, so the other two
                            // positions would be readings of a strip that is
                            // not there. Ardour forces the same on the routes
                            // its presentation flags call Singleton.
                            check (got == MeterTap::Point::output,
                                   where + " must meter the output and metered " + which (got));
                        }
                        else if (wantsInput)
                        {
                            ++meteredTheCapture;

                            check (got == MeterTap::Point::input,
                                   where + " must meter the input and metered " + which (got));
                        }
                        else
                        {
                            check (got == chosen,
                                   where + " must meter what was chosen and metered "
                                     + which (got));
                        }

                        // THE PROPERTY THAT MATTERS MOST, and the one that
                        // makes this a pure function rather than Ardour's
                        // saved-meter-point: the choice is never consumed.
                        // Whatever the override did, asking again with nothing
                        // overriding returns exactly what was picked, so there
                        // is nothing to save, nothing to restore and nothing
                        // to clobber.
                        check (MeterTap::resolve (chosen, {}) == chosen,
                               where + ": the choice did not survive being overridden");

                        // Resolving the resolved position is the identity,
                        // which is the same statement made where the engine
                        // would make it.
                        check (MeterTap::resolve (got, strip) == got,
                               where + ": the resolved position does not resolve to itself");
                    }

    check (cases == MeterTap::numPoints * 2 * 3 * 2 * 2,
           "the sweep over resolve is not exhaustive");

    // A count of agreeing cases would not say which way round they agreed, and
    // one of these is the case the first version of this file could not reach
    // at all, so each one is named.
    const MeterTap::StripState master { .isMaster = true };

    check (MeterTap::resolve (MeterTap::Point::preFader, master) == MeterTap::Point::output,
           "the master insert is always metered at its output");

    // THE CASE AN AUDIT FOUND MISSING. Armed, transport stopped, and the
    // studio's monitoring off, which is its own default and is what anybody
    // listening through their interface's direct monitor has. This is setting
    // a preamp level, and the first version of this header metered the output
    // through all of it because it asked only whether the input was audible.
    check (MeterTap::resolve (MeterTap::Point::output,
                              { .capture = MonitorRule::Capture::armed,
                                .transport = { false },
                                .inputAudible = false }) == MeterTap::Point::input,
           "an armed strip with the transport stopped meters its input, whatever monitoring "
           "is doing: this is how a recording level gets set");

    // And the case the whole feature exists for: a take running, with the
    // studio's monitoring off.
    check (MeterTap::resolve (MeterTap::Point::output,
                              { .capture = MonitorRule::Capture::recording,
                                .transport = { true },
                                .inputAudible = false }) == MeterTap::Point::input,
           "a strip actually recording meters its input, whatever monitoring is doing");

    // Ardour's one exception: armed, rolling, not recording, hearing disk.
    check (MeterTap::resolve (MeterTap::Point::output,
                              { .capture = MonitorRule::Capture::armed,
                                .transport = { true },
                                .inputAudible = false }) == MeterTap::Point::output,
           "an armed strip rolling back the arrangement meters the position that was chosen: "
           "the input is not what is being heard");

    // The same state with the input heard anyway, which is Rule::tapeMachine
    // or Override::always, goes the other way. The pair is what says the
    // exception reads inputAudible rather than ignoring it.
    check (MeterTap::resolve (MeterTap::Point::output,
                              { .capture = MonitorRule::Capture::armed,
                                .transport = { true },
                                .inputAudible = true }) == MeterTap::Point::input,
           "an armed strip rolling while hearing its own input meters that input");

    // Nothing armed is never overridden, however audible its input is. No
    // reference pins the meter on a route nobody has armed, and a strip left
    // on Override::always to check a microphone is exactly such a route.
    for (bool rolling : { false, true })
        check (MeterTap::resolve (MeterTap::Point::output,
                                  { .capture = MonitorRule::Capture::idle,
                                    .transport = { rolling },
                                    .inputAudible = true }) == MeterTap::Point::output,
               "an unarmed strip meters the position that was chosen, even while its input "
               "is being heard");

    // Resolving input to input is the identity, which is why the "already
    // chose the input" case Ardour needs an exemption for is not a special
    // case here at all.
    check (MeterTap::resolve (MeterTap::Point::input,
                              { .capture = MonitorRule::Capture::recording })
             == MeterTap::Point::input,
           "a strip already set to the input position is left exactly there");

    std::printf ("  all %d combinations, %d of them metering the capture, "
                 "and the choice survives every one\n", cases, meteredTheCapture);
}

//==============================================================================
// 5. What a project stores.
//==============================================================================

void testWhatAnAhpCarries()
{
    std::printf ("\nWhat an .ahp carries\n");

    // The stored numbers enumerate every position exactly once. pointAt walks
    // them as a complete pass over the positions, and the header says this is
    // asserted rather than trusted, so it is.
    int seen[knownPoints] = {};

    for (int stored = 0; stored < MeterTap::numPoints; ++stored)
    {
        const auto point = MeterTap::pointFromStored (stored);

        ++seen[(int) point];

        check (MeterTap::pointToStored (point) == stored,
               "stored value " + std::to_string (stored) + " did not survive a round trip");
    }

    for (auto point : allPoints)
        check (seen[(int) point] == 1,
               std::string ("the position ") + which (point) + " is reached by "
                 + std::to_string (seen[(int) point]) + " of the stored numbers below "
                 + std::to_string (MeterTap::numPoints) + ", and it must be exactly one");

    for (auto point : allPoints)
        check (MeterTap::pointFromStored (MeterTap::pointToStored (point)) == point,
               std::string ("a round trip through the stored value must return ") + which (point));

    // Zero is three things at once and all three have to be the behaviour the
    // studio has always had: what a project written before this existed means
    // by saying nothing, what a value initialised atomic lands on, and what a
    // cleared mixer comes out as.
    check (MeterTap::defaultPoint == MeterTap::Point::output,
           "the default position must be the output, which is where every project saved before "
           "the choice existed was metered");
    check (MeterTap::pointToStored (MeterTap::defaultPoint) == 0,
           "the default position must store as zero");
    check (MeterTap::pointFromStored (0) == MeterTap::defaultPoint,
           "zero must read as the default position");
    check (MeterTap::Point{} == MeterTap::defaultPoint,
           "a value initialised Point must be the default position");

    // Every other integer a file could hold, including the one a fourth
    // position would take. An unrecognised number is the default and not the
    // nearest position: losing a choice is a strip metered where it has always
    // been metered, and redirecting it is a strip metered somewhere nobody
    // asked for.
    int wrong = 0, swept = 0;

    const auto sweep = [&] (int stored)
    {
        if (stored >= 0 && stored < MeterTap::numPoints)
            return;

        ++swept;

        if (MeterTap::pointFromStored (stored) != MeterTap::defaultPoint)
            ++wrong;
    };

    for (int stored = -4000; stored <= 4000; ++stored)
        sweep (stored);

    sweep (INT_MIN);
    sweep (INT_MIN + 1);
    sweep (INT_MIN / 2);
    sweep (INT_MAX);
    sweep (INT_MAX - 1);
    sweep (INT_MAX / 2);

    std::mt19937 rng (606060u);
    std::uniform_int_distribution<int> any (INT_MIN, INT_MAX);

    for (int i = 0; i < 200000; ++i)
        sweep (any (rng));

    check (wrong == 0, std::to_string (wrong) + " of " + std::to_string (swept)
                         + " unrecognised stored values did not read as the default");

    check (MeterTap::pointFromStored (3) == MeterTap::defaultPoint,
           "3 is what a fourth position would take and must read as the default until there is "
           "one");
    check (MeterTap::pointFromStored (-1) == MeterTap::defaultPoint,
           "a negative stored value must read as the default and not as the nearest position");

    std::printf ("  every position round trips, and %d other stored values all read as the "
                 "default\n", swept);
}

//==============================================================================
// 6. pointAt, which is the order a menu offers them in.
//==============================================================================

void testTheMenuOrderIsTheChainOrder()
{
    std::printf ("\nThe order a menu offers the positions in\n");

    const auto order = chainOrder();

    int seen[knownPoints] = {};

    for (int i = 0; i < knownPoints; ++i)
    {
        const auto point = MeterTap::pointAt (i);

        ++seen[(int) point];

        // Against the order worked out independently at the top of this file,
        // so that a menu cannot offer the positions in an order that disagrees
        // with where they tap.
        check (point == order[(std::size_t) i],
               "pointAt (" + std::to_string (i) + ") is " + std::string (which (point))
                 + " where the stages carried put " + which (order[(std::size_t) i]));
    }

    for (auto point : allPoints)
        check (seen[(int) point] == 1,
               std::string ("pointAt offers ") + which (point) + " "
                 + std::to_string (seen[(int) point]) + " times across the whole menu, and a "
                   "position offered twice is a position that cannot be chosen");

    // Strictly ordered, which is the same thing the distinctness check below
    // says and is worth saying here as well because this is the function that
    // would read out of bounds if it were not true.
    for (int i = 1; i < knownPoints; ++i)
        check (MeterTap::stagesCarried (MeterTap::pointAt (i))
                 > MeterTap::stagesCarried (MeterTap::pointAt (i - 1)),
               "the menu's position " + std::to_string (i) + " does not carry strictly more than "
               "the one before it");

    // Out of range, deliberately, and with the sanitizers on: a menu built
    // from a loop bound that moved must clamp rather than read off the end of
    // anything. The low end is what catches a missing clamp, because the
    // function's own fallback is the default position and the default is the
    // last position on the strip, so clamping high and falling back arrive at
    // the same answer.
    check (MeterTap::pointAt (-1) == order.front(),
           "pointAt (-1) must clamp to the first position on the strip");
    check (MeterTap::pointAt (INT_MIN) == order.front(),
           "pointAt (INT_MIN) must clamp to the first position on the strip");
    check (MeterTap::pointAt (MeterTap::numPoints) == order.back(),
           "pointAt (numPoints) must clamp to the last position on the strip");
    check (MeterTap::pointAt (INT_MAX) == order.back(),
           "pointAt (INT_MAX) must clamp to the last position on the strip");

    for (int i = -2000; i <= 2000; ++i)
    {
        const int clamped = std::clamp (i, 0, MeterTap::numPoints - 1);

        check (MeterTap::pointAt (i) == MeterTap::pointAt (clamped),
               "pointAt (" + std::to_string (i) + ") did not clamp");
    }

    std::printf ("  %s, %s, %s, and every index outside that clamped\n",
                 which (MeterTap::pointAt (0)), which (MeterTap::pointAt (1)),
                 which (MeterTap::pointAt (2)));
}

//==============================================================================
// 7. The one table everything else is derived from.
//==============================================================================

void testTheStageCountsAreDistinctAndOnTheStrip()
{
    std::printf ("\nThe stage counts themselves\n");

    for (auto point : allPoints)
    {
        const int carried = MeterTap::stagesCarried (point);

        check (carried >= 0 && carried <= MeterTap::numStages,
               std::string ("the ") + which (point) + " position carries "
                 + std::to_string (carried) + " of the strip's " + std::to_string (MeterTap::numStages)
                 + " stages, which is not a place on the strip");

        for (auto other : allPoints)
            if (other != point)
                check (MeterTap::stagesCarried (other) != carried,
                       std::string ("the ") + which (point) + " and " + which (other)
                         + " positions carry the same number of stages, so they are the same "
                           "position and pointAt is not well defined");
    }

    std::printf ("  three positions at three distinct places on a three stage strip\n");
}

//==============================================================================
// 8. What the strip says, against what the tap does.
//==============================================================================

void testTheNamesAndTheBehaviourComeFromOnePlace()
{
    std::printf ("\nWhat the control says against where it reads\n");

    for (auto point : allPoints)
    {
        const char* full = MeterTap::displayName (point);

        check (full != nullptr && std::strlen (full) > 0,
               std::string ("the ") + which (point) + " position needs a name");

        if (full == nullptr)
            continue;

        for (auto other : allPoints)
        {
            if (other == point)
                continue;

            check (std::strcmp (full, MeterTap::displayName (other)) != 0,
                   "two positions share a display name");
        }

        // The long names say what is in the reading rather than only naming
        // the place, because the whole difficulty in this corner is that post
        // fader means two different things in the field. So they are checked
        // against what the position carries rather than against themselves: a
        // control reading "after fader, pan and mute" over a tap ahead of the
        // fader is worse than either mistake on its own, and nothing
        // downstream of it can tell.
        const std::string name = full;

        const bool saysAfterEffects = name.find ("after effects") != std::string::npos;
        const bool saysAfterFader   = name.find ("after fader") != std::string::npos;
        const bool saysBeforeTrim   = name.find ("before trim") != std::string::npos;

        if (saysAfterEffects)
            check (MeterTap::carries (point, MeterTap::Stage::effects),
                   name + " claims to be after the effect slots and does not carry them");

        if (saysAfterFader)
            check (MeterTap::carries (point, MeterTap::Stage::stripGains),
                   name + " claims to be after the fader and does not carry the strip gains");

        if (saysBeforeTrim)
            check (! MeterTap::carries (point, MeterTap::Stage::inputStage),
                   name + " claims to be before the trim and carries the input stage");

        // And every position has to say something about where it is, or the
        // check above is satisfied by a name that makes no claim at all.
        check (saysAfterEffects || saysAfterFader || saysBeforeTrim,
               name + " does not say where on the strip it reads, so nothing can hold it to it");
    }

    std::printf ("  \"%s\", \"%s\", \"%s\", each agreeing with what it carries\n",
                 MeterTap::displayName (MeterTap::pointAt (0)),
                 MeterTap::displayName (MeterTap::pointAt (1)),
                 MeterTap::displayName (MeterTap::pointAt (2)));
}

} // namespace

int main()
{
    std::printf ("MeterTap\n========\n\n");

    testOneMomentPerPositionAndNothingInTheGap();
    testTheStagesCarriedAreStrictlyNested();
    testTheReadingsAreOrderedAlongTheStrip();
    testTheReadingCarriesExactlyTheStagesItClaimsTo();
    testNoOtherPlacementCanReadTheSameNumbers();
    testTheInputReadingIsAFunctionOfTheSourceAlone();
    testASignFlipChangesNoReadingAnywhere();
    testAMutedStripStillReadsAtInputAndPreFader();
    testWhatIsActuallyMetered();
    testWhatAnAhpCarries();
    testTheMenuOrderIsTheChainOrder();
    testTheStageCountsAreDistinctAndOnTheStrip();
    testTheNamesAndTheBehaviourComeFromOnePlace();

    std::printf ("\n");

    if (failures != 0)
    {
        std::printf ("%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("All checks passed.\n");
    return 0;
}
