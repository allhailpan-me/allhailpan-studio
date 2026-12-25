// ---------------------------------------------------------------------------
// Checks the per send on/off switch: SendEnable.h.
//
// The header is four lines long and none of its claims is about those four
// lines. They are about ORDER, about IDENTITY, and about what the one ramp
// underneath does while the switch is being thrown, so this file asserts the
// prose rather than the arithmetic.
//
// Five properties, in descending order of what going wrong would cost:
//
//   * OFF IS EXACTLY ZERO, IN EVERY STATE. Not approximately, not "the level
//     times something small", and not a negative zero either. Swept over
//     every level a file or a float atomic can hold, including the whole of
//     the control's travel, `SendLevel::storedCeiling`, numbers above it, and
//     a NaN or an infinity in either argument. A switched off send that
//     delivers anything at all is a send the user has turned off and can
//     still hear, and the only thing on screen saying otherwise is the button
//     they pressed.
//
//   * ON IS BIT IDENTICAL to what this studio computed before the switch
//     existed. `==` would accept a `-0.0` where a `0.0` was computed, so the
//     comparison here is on the bit patterns. This is the whole of "every
//     saved project opens and sends identically": the attribute is absent
//     from every project written before this, `defaultEnabled` is what an
//     absent attribute reads as, and under it this function has to be
//     `SendTap::levelTarget` and nothing else.
//
//   * THE SWITCH BEATS SOLO, which is the ordering claim and the reason the
//     header says `levelTarget` "is ordered so that it cannot do anything
//     else". The cut is composed the way the engine composes it, out of a
//     real `SoloGraph::compute` over every solo, mute, isolate and settings
//     configuration a five insert mixer can be put in, and a switched off
//     send has to be silent in all of them while a switched on one is
//     unchanged by the switch existing.
//
//   * THE TOGGLE IS AN EXACT IDENTITY. Off and back on returns the identical
//     double, which is the feature's whole purpose reduced to one assertion:
//     the reverb set up over several minutes comes back at the amount it was
//     set to rather than re-dialled.
//
//   * THE DECLICK, THROUGH THE REAL `GainRamp`. The engine ramps this target
//     at `GainRamp::levelSeconds` and keeps mixing the send until the ramp
//     has reached zero rather than stopping when the target does. So the
//     trajectory is driven here through the shipped `GainRamp::Ramp` rather
//     than through a reimplementation of it, and the engine's own skip
//     condition, `target <= 0.0 && ramp.settled (0.0)`, is evaluated on every
//     sample of every fade and required to be false while the fade is still
//     in flight. That one is the click: a send dropped mid fade is a step to
//     silence that then travels through the alignment line and arrives
//     somewhere nothing connects it to the button that caused it.
//
// Every sweep that rejects something is pointed at implementations known to be
// wrong first, and required to reject those too. A sweep that catches nothing
// is indistinguishable from code with no bugs.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "SendEnable.h"
#include "SendTap.h"
#include "SendLevel.h"
#include "SoloGraph.h"
#include "GainRamp.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

// ---------------------------------------------------------------------------
// A SWITCHED OFF SEND IS STILL IN THE LATENCY GRAPH, asserted at compile time
// because there is nothing at runtime to ask.
//
// The header's last paragraph says that nothing in it produces or touches a
// destination and that `LatencyGraph` is not told about any of this, and names
// the reason: CLAUDE.md calls the compensation graph the calculation least
// able to announce that it is wrong, so a switch that quietly became a
// topology change would realign the sending insert's dry path on every click
// with nothing erroring.
//
// If `SendEnable.h` ever reached `LatencyGraph.h`, directly or through
// `SendTap.h`, this would be a redefinition of `LatencyGraph::Setup` and the
// file would not compile. It is deliberately placed above nothing: the
// includes are already done, so this names the state of the world after them.
// ---------------------------------------------------------------------------
namespace LatencyGraph
{
    struct Setup
    {
        int thisIsTheTestsCanaryAndNotTheRealOne;
    };
}

namespace
{

// The signature is part of the claim: four arguments, none of them a
// destination, an insert index or a latency, so there is no spelling of this
// function that could reach the compensation graph even by accident.
static_assert (std::is_same_v<decltype (&SendEnable::levelTarget),
                              double (*) (bool, SendTap::Tap, double, double) noexcept>,
               "SendEnable::levelTarget has grown an argument: if it is a destination or a "
               "latency, read the last paragraph of the header before going further");

// It ships on, and the header gives two independent reasons. The one that is
// this project's own is the stronger: the attribute is absent from every
// project written before format version 20, so on is the only reading under
// which those open and send identically.
static_assert (SendEnable::defaultEnabled,
               "a send with no stored state has to be delivering, or every project saved "
               "before this existed opens with its sends off");

int failures = 0;

// Capped, because a property swept over tens of thousands of values can fail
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

const SendTap::Tap bothTaps[] = { SendTap::Tap::postFader, SendTap::Tap::preFader };

std::string str (double v)
{
    char buffer[64];
    std::snprintf (buffer, sizeof (buffer), "%.17g", v);
    return std::string (buffer);
}

// ---------------------------------------------------------------------------
// Bit patterns, not values.
//
// `==` is the wrong comparison in both directions here. It says a `-0.0` is a
// `0.0`, which is the difference between "returns a literal zero" and
// "returns something that compares equal to zero", and the header claims the
// first. And it says two NaNs are different when they are the same bits,
// which would make the identity property unprovable on the one argument most
// likely to arrive out of a file somebody else wrote.
//
// Worth saying plainly, because this file would otherwise imply more than it
// has measured: a `-0.0` returned when the switch is off is INAUDIBLE. It
// multiplies exactly as `0.0` does, `-0.0 == 0.0` is true so `GainRamp`'s
// `settled` cannot tell them apart, and `target <= 0.0` is true of both, so
// the engine's skip condition is unmoved. It is pinned because the header
// says literal zero and a claim nothing checks is a claim that drifts, not
// because anybody could hear it.
// ---------------------------------------------------------------------------
std::uint64_t bits (double v)
{
    std::uint64_t b = 0;
    std::memcpy (&b, &v, sizeof (b));
    return b;
}

bool identical (double a, double b)
{
    return bits (a) == bits (b);
}

bool isLiteralZero (double v)
{
    return bits (v) == 0u;
}

// ---------------------------------------------------------------------------
// The values a level and a cut can arrive as.
//
// The level's list is the send control's whole travel and then the things a
// file, a float atomic or a half written state can hold on either side of it.
// `storedCeiling` is in it twice over, as itself and as the float the engine
// actually stores, because `SendTap.h` records an audit finding that the top
// quarter of the travel was being read as a number that means nothing.
//
// The cut's list keeps the 0 to 1 bound: a cut is a mute or a solo gain and
// has no travel above unity to reach.
// ---------------------------------------------------------------------------
const double levels[] =
{
    std::numeric_limits<double>::quiet_NaN(),
    -std::numeric_limits<double>::quiet_NaN(),
    std::numeric_limits<double>::infinity(),
    -std::numeric_limits<double>::infinity(),
    -1.0e30, -1.5, -1.0, -0.5, -1.0e-300, -0.0,
    0.0, std::numeric_limits<double>::denorm_min(), 1.0e-300, 1.0e-6,
    0.125, 0.25, 0.5, 0.7071067811865476, 0.9999999, 1.0,
    1.0 + 1.0e-12, 1.0000001, 1.5, 2.0, 3.0,
    (double) (float) SendLevel::maxGain(),
    SendLevel::maxGain(),
    SendLevel::storedCeiling,
    std::nextafter (SendLevel::storedCeiling, 1.0e30),
    3.2, 4.0, 1.0e9
};

const double cuts[] =
{
    std::numeric_limits<double>::quiet_NaN(),
    -std::numeric_limits<double>::quiet_NaN(),
    std::numeric_limits<double>::infinity(),
    -std::numeric_limits<double>::infinity(),
    -1.0e30, -1.0, -0.5, -1.0e-300, -0.0,
    0.0, std::numeric_limits<double>::denorm_min(), 1.0e-300, 1.0e-6,
    0.125, 0.25, 0.5, 0.7071067811865476, 0.9999999, 1.0,
    std::nextafter (1.0, 2.0), 1.0 + 1.0e-12, 1.0000001, 1.5, 2.0, 1.0e9
};

// ---------------------------------------------------------------------------
// Wrong twins, kept so the sweeps below can be shown to tell them from the
// shipped one. Every one of these is something a reader tidying the header up
// could plausibly write, and each is pointed at every sweep.
// ---------------------------------------------------------------------------
using Target = double (*) (bool, SendTap::Tap, double, double);

double shipped (bool enabled, SendTap::Tap tap, double level, double cut)
{
    return SendEnable::levelTarget (enabled, tap, level, cut);
}

/** The switch inverted: off delivers and on is silent. */
double invertedSwitch (bool enabled, SendTap::Tap tap, double level, double cut)
{
    if (enabled)
        return 0.0;

    return SendTap::levelTarget (tap, level, cut);
}

/** Off returns the level it was holding, which is the shape of a send whose
    switch was wired to the wrong branch of its own `if`. */
double levelWhenOff (bool enabled, SendTap::Tap tap, double level, double cut)
{
    if (! enabled)
        return level;

    return SendTap::levelTarget (tap, level, cut);
}

/** Off returns a negative zero. Inaudible, as the note above says, and pinned
    anyway because the header's word is "literal". */
double negativeZeroWhenOff (bool enabled, SendTap::Tap tap, double level, double cut)
{
    if (! enabled)
        return -0.0;

    return SendTap::levelTarget (tap, level, cut);
}

/** Off returns something very small instead of nothing, which is what a
    "fade to silence" written as an epsilon looks like. The engine's skip
    condition is `target <= 0.0`, so this one never lets a switched off send
    stop being mixed. */
double epsilonWhenOff (bool enabled, SendTap::Tap tap, double level, double cut)
{
    if (! enabled)
        return 1.0e-12;

    return SendTap::levelTarget (tap, level, cut);
}

/** The early return dropped, so off falls through to the delegation and the
    switch does nothing at all. */
double noEarlyReturn (bool enabled, SendTap::Tap tap, double level, double cut)
{
    return SendTap::levelTarget (tap, level, cut);
}

/** The level and the cut swapped on the way through, which compiles silently
    because both are doubles. */
double swappedArguments (bool enabled, SendTap::Tap tap, double level, double cut)
{
    if (! enabled)
        return 0.0;

    return SendTap::levelTarget (tap, cut, level);
}

/** The tap flipped on the way through. */
double swappedTap (bool enabled, SendTap::Tap tap, double level, double cut)
{
    if (! enabled)
        return 0.0;

    return SendTap::levelTarget (tap == SendTap::Tap::preFader ? SendTap::Tap::postFader
                                                               : SendTap::Tap::preFader,
                                 level, cut);
}

/** The cut validated before the switch is tested, which is the one reordering
    that looks like a tidy up and is the whole of what the header's ordering
    claim is about. Note what it does NOT change: a switched off send is still
    silent. What it changes is a switched ON post fader send, which must not be
    able to see the cut argument at all. */
double cutValidatedFirst (bool enabled, SendTap::Tap tap, double level, double cut)
{
    if (! (cut >= 0.0 && cut <= 1.0))
        return 0.0;

    if (! enabled)
        return 0.0;

    return SendTap::levelTarget (tap, level, cut);
}

// ---------------------------------------------------------------------------
// The sweeps, written against a function pointer so each can be pointed at
// something known to be wrong and required to notice.
// ---------------------------------------------------------------------------

/** How many configurations the sweep visits, so the figures printed are the
    figures swept rather than a number in a comment. */
long sweptConfigurations = 0;

/** Off is exactly zero, bit for bit, whatever the rest of the state says. */
long offViolations (Target f)
{
    long bad = 0;

    for (auto tap : bothTaps)
        for (double level : levels)
            for (double cut : cuts)
                if (! isLiteralZero (f (false, tap, level, cut)))
                    ++bad;

    return bad;
}

/** On is bit identical to what the studio computed before the switch. */
long onViolations (Target f)
{
    long bad = 0;

    for (auto tap : bothTaps)
        for (double level : levels)
            for (double cut : cuts)
                if (! identical (f (true, tap, level, cut),
                                 SendTap::levelTarget (tap, level, cut)))
                    ++bad;

    return bad;
}

/** Off and back on is an exact identity on the target. */
long toggleViolations (Target f)
{
    long bad = 0;

    for (auto tap : bothTaps)
    {
        for (double level : levels)
        {
            for (double cut : cuts)
            {
                const double before = f (true, tap, level, cut);
                const double off    = f (false, tap, level, cut);
                const double after  = f (true, tap, level, cut);

                if (! identical (before, after) || ! isLiteralZero (off))
                    ++bad;
            }
        }
    }

    return bad;
}

long allViolations (Target f)
{
    return offViolations (f) + onViolations (f) + toggleViolations (f);
}

// ---------------------------------------------------------------------------
// The randomised half of the same three properties.
//
// The lists above are the awkward values somebody thought of. These are the
// ones nobody would write down: a level a hair under the ceiling, a cut a hair
// over unity, a denormal, and the ordinary middle of both ranges in quantity.
// ---------------------------------------------------------------------------
double drawLevel (std::mt19937_64& rng)
{
    std::uniform_int_distribution<int> kind (0, 11);
    std::uniform_real_distribution<double> ordinary (0.0, SendLevel::storedCeiling);
    std::uniform_real_distribution<double> wide (-2.0, 8.0);

    switch (kind (rng))
    {
        case 0:  return std::numeric_limits<double>::quiet_NaN();
        case 1:  return std::numeric_limits<double>::infinity();
        case 2:  return -std::numeric_limits<double>::infinity();
        case 3:  return wide (rng);
        case 4:  return std::nextafter (SendLevel::storedCeiling, 0.0);
        case 5:  return std::nextafter (SendLevel::storedCeiling, 1.0e30);
        case 6:  return SendLevel::storedCeiling;
        case 7:  return std::nextafter (0.0, 1.0);
        case 8:  return -std::nextafter (0.0, 1.0);
        default: return ordinary (rng);
    }
}

double drawCut (std::mt19937_64& rng)
{
    std::uniform_int_distribution<int> kind (0, 11);
    std::uniform_real_distribution<double> ordinary (0.0, 1.0);
    std::uniform_real_distribution<double> wide (-1.0, 2.0);

    switch (kind (rng))
    {
        case 0:  return std::numeric_limits<double>::quiet_NaN();
        case 1:  return std::numeric_limits<double>::infinity();
        case 2:  return -std::numeric_limits<double>::infinity();
        case 3:  return wide (rng);
        case 4:  return std::nextafter (1.0, 2.0);
        case 5:  return 1.0;
        case 6:  return 0.0;
        case 7:  return -0.0;
        case 8:  return std::nextafter (0.0, -1.0);
        default: return ordinary (rng);
    }
}

long randomisedViolations (Target f, int howMany, std::uint64_t seed)
{
    std::mt19937_64 rng (seed);
    long bad = 0;

    for (int n = 0; n < howMany; ++n)
    {
        const auto tap   = (rng() & 1u) != 0 ? SendTap::Tap::preFader : SendTap::Tap::postFader;
        const double lvl = drawLevel (rng);
        const double cut = drawCut (rng);

        const double on   = f (true,  tap, lvl, cut);
        const double off  = f (false, tap, lvl, cut);
        const double back = f (true,  tap, lvl, cut);

        if (! isLiteralZero (off))                                      ++bad;
        if (! identical (on, SendTap::levelTarget (tap, lvl, cut)))      ++bad;
        if (! identical (on, back))                                      ++bad;
    }

    return bad;
}

// ---------------------------------------------------------------------------
// 1, 2 and 4: the swept properties, and the twins that have to fail them.
// ---------------------------------------------------------------------------
void testOffIsExactlyZeroAndOnIsBitIdentical()
{
    std::printf ("\nOff is exactly zero, on is bit identical, and the toggle is an identity\n");

    const std::size_t numLevels = sizeof (levels) / sizeof (levels[0]);
    const std::size_t numCuts   = sizeof (cuts)   / sizeof (cuts[0]);
    const long listed = (long) (2 * numLevels * numCuts);

    check (offViolations (shipped) == 0,
           std::to_string (offViolations (shipped)) + " of " + std::to_string (listed)
             + " switched off configurations did not return a literal zero");

    check (onViolations (shipped) == 0,
           std::to_string (onViolations (shipped)) + " of " + std::to_string (listed)
             + " switched on configurations differed from SendTap::levelTarget");

    check (toggleViolations (shipped) == 0,
           std::to_string (toggleViolations (shipped)) + " of " + std::to_string (listed)
             + " configurations did not come back to the identical double");

    const int randomised = 40000;

    check (randomisedViolations (shipped, randomised, 20261225u) == 0,
           "the randomised sweep found a configuration where off was not zero, on was not "
           "SendTap::levelTarget, or the toggle moved the target");

    sweptConfigurations += listed + randomised;

    // ---- and the sweeps have to be able to fail.
    struct Twin { const char* name; Target f; };

    const Twin twins[] =
    {
        { "the switch inverted",                invertedSwitch },
        { "off returning the level",            levelWhenOff },
        { "off returning a negative zero",      negativeZeroWhenOff },
        { "off returning an epsilon",           epsilonWhenOff },
        { "the early return dropped",           noEarlyReturn },
        { "the level and the cut swapped",      swappedArguments },
        { "the tap flipped",                    swappedTap },
        { "the cut validated before the switch", cutValidatedFirst }
    };

    for (const auto& t : twins)
    {
        const long listedBad = allViolations (t.f);
        const long randomBad = randomisedViolations (t.f, 4000, 7777u);

        check (listedBad + randomBad > 0,
               std::string ("the sweeps accept ") + t.name + ", so they are not rejecting "
               "anything and the two properties above mean nothing");
    }

    std::printf ("  %ld listed and %d randomised configurations, and %zu wrong twins rejected\n",
                 listed, randomised, sizeof (twins) / sizeof (twins[0]));
}

// ---------------------------------------------------------------------------
// 3: the switch beats solo and mute.
//
// Composed the way `AudioEngine::routeSends` composes it and the way
// `SoloGraphTest` already composes a send: `SoloGraph::compute` is run over a
// real mixer and `State::preFaderSendGain` is handed straight to
// `SendEnable::levelTarget` as the cut. Nothing here restates what the cut
// ought to be, which is the point: whatever the solo system decides, including
// the figures it decides for configurations nobody thought about, a switched
// off send has to be silent and a switched on one has to be exactly what it
// was before the switch existed.
//
// Exhaustive over the state a five insert mixer can be in: four inserts, each
// of which can be soloed, muted and isolated independently, against three
// solo mute gains and both of the two settings, over three routing
// topologies. The exhaustiveness is worth more than a larger random sweep here
// because the interesting configurations are the contradictory ones, a strip
// both soloed and muted, an isolated strip that is also muted, and those are
// exactly the ones nobody writes down by hand.
// ---------------------------------------------------------------------------
struct Coverage
{
    long soloedAlone = 0, muted = 0, cutByOthersSoloing = 0, isolatedWhileSoloing = 0,
         soloedByOthers = 0, cutIsUnity = 0, cutIsZero = 0, cutIsPartial = 0;
};

void testTheSwitchBeatsSoloAndMute()
{
    std::printf ("\nThe switch beats solo, mute, isolate and the settings\n");

    const int n = 5;

    // Three topologies: nothing routed, one send into a bus, and a chain so
    // that solo propagation and the taken over rule both get exercised.
    const std::vector<std::vector<std::pair<int, int>>> topologies =
    {
        { },
        { { 1, 4 } },
        { { 1, 3 }, { 2, 3 }, { 3, 4 } }
    };

    const float soloMuteGains[] = { 0.0f, 0.25f, 1.0f };

    const double levelsHere[] =
    {
        0.0, 1.0e-6, 0.25, 0.5, 1.0, 2.0, SendLevel::storedCeiling,
        std::numeric_limits<double>::quiet_NaN()
    };

    SoloGraph::Result result;
    Coverage cov;

    long configurations = 0, offBad = 0, onBad = 0, toggleBad = 0, cutReadWhenOff = 0;

    for (const auto& topology : topologies)
    {
        for (float soloMute : soloMuteGains)
        {
            for (bool overridesMute : { false, true })
            {
                for (bool affectsPreFader : { false, true })
                {
                    SoloGraph::Setup setup;
                    setup.settings.soloMuteGain = soloMute;
                    setup.settings.soloOverridesMute = overridesMute;
                    setup.settings.muteAffectsPreFaderSends = affectsPreFader;
                    setup.inserts.resize ((std::size_t) n);

                    // 3 bits of state on each of the four non master inserts.
                    for (int state = 0; state < (1 << 12); ++state)
                    {
                        for (int i = 0; i < n; ++i)
                        {
                            auto& in = setup.inserts[(std::size_t) i];
                            in.sendTo.clear();
                            in.sendLevel.clear();
                            in.selfSoloed = in.muted = in.isolated = false;
                        }

                        for (int i = 1; i < n; ++i)
                        {
                            const int b = (state >> (3 * (i - 1))) & 7;
                            auto& in = setup.inserts[(std::size_t) i];
                            in.selfSoloed = (b & 1) != 0;
                            in.muted      = (b & 2) != 0;
                            in.isolated   = (b & 4) != 0;
                        }

                        for (const auto& route : topology)
                        {
                            auto& in = setup.inserts[(std::size_t) route.first];
                            in.sendTo.push_back (route.second);
                            in.sendLevel.push_back (0.5f);
                        }

                        SoloGraph::compute (setup, result);

                        for (int i = 1; i < n; ++i)
                        {
                            const auto& st = result.inserts[(std::size_t) i];
                            const double cut = (double) st.preFaderSendGain;

                            if (st.preFaderSendGain == 1.0f)       ++cov.cutIsUnity;
                            else if (st.preFaderSendGain == 0.0f)  ++cov.cutIsZero;
                            else                                   ++cov.cutIsPartial;

                            if (setup.inserts[(std::size_t) i].selfSoloed) ++cov.soloedAlone;
                            if (setup.inserts[(std::size_t) i].muted)      ++cov.muted;
                            if (st.mutedByOthersSoloing)                   ++cov.cutByOthersSoloing;
                            if (st.soloedByOthers)                         ++cov.soloedByOthers;

                            if (setup.inserts[(std::size_t) i].isolated && result.anySoloed)
                                ++cov.isolatedWhileSoloing;

                            for (auto tap : bothTaps)
                            {
                                for (double level : levelsHere)
                                {
                                    ++configurations;

                                    const double before = SendEnable::levelTarget (true, tap,
                                                                                   level, cut);
                                    const double off    = SendEnable::levelTarget (false, tap,
                                                                                   level, cut);
                                    const double after  = SendEnable::levelTarget (true, tap,
                                                                                   level, cut);

                                    // Off is silent whatever the solo system decided.
                                    if (! isLiteralZero (off))
                                        ++offBad;

                                    // On is exactly what it was before the switch existed.
                                    if (! identical (before, SendTap::levelTarget (tap, level, cut)))
                                        ++onBad;

                                    if (! identical (before, after))
                                        ++toggleBad;

                                    // THE ORDERING CLAIM, stated directly: the cut this
                                    // configuration produced cannot reach a switched off
                                    // send, so swapping it for the most hostile figure
                                    // there is cannot move the answer.
                                    const double hostile
                                        = std::numeric_limits<double>::quiet_NaN();

                                    if (! identical (off, SendEnable::levelTarget (false, tap,
                                                                                   level, hostile)))
                                        ++cutReadWhenOff;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    check (offBad == 0, std::to_string (offBad) + " solo configurations left a switched off "
                        "send delivering");
    check (onBad == 0,  std::to_string (onBad) + " solo configurations moved a switched on send "
                        "away from SendTap::levelTarget");
    check (toggleBad == 0, std::to_string (toggleBad) + " solo configurations lost the level "
                           "across a toggle");
    check (cutReadWhenOff == 0, std::to_string (cutReadWhenOff) + " configurations had the cut "
                                "reaching a switched off send, so the ordering is wrong");

    // ---- and the sweep has to have visited the configurations it claims to.
    // Each of these is a sentence in the header: a strip soloed by itself, a
    // strip muted, a strip implicitly cut because something else is soloed,
    // solo isolated, and the partial cut a solo mute gain between the two ends
    // produces.
    check (cov.soloedAlone > 0, "no configuration had a strip soloed by itself");
    check (cov.muted > 0, "no configuration had a strip muted");
    check (cov.cutByOthersSoloing > 0, "no configuration had a strip cut by somebody else's solo");
    check (cov.isolatedWhileSoloing > 0, "no configuration had an isolated strip while something "
                                         "was soloed");
    check (cov.soloedByOthers > 0, "no configuration had a strip kept audible by another's solo, "
                                   "so the routing topologies are not reaching anything");
    check (cov.cutIsUnity > 0 && cov.cutIsZero > 0 && cov.cutIsPartial > 0,
           "the cut handed to the switch never took all three of its shapes: unity, silence and "
           "a partial attenuation");

    sweptConfigurations += configurations;

    std::printf ("  %ld send targets over a five insert mixer in every solo, mute and isolate\n",
                 configurations);
    std::printf ("    state, at three solo mute gains, both settings and three topologies\n");
    std::printf ("  cuts seen: %ld unity, %ld silent, %ld partial\n",
                 cov.cutIsUnity, cov.cutIsZero, cov.cutIsPartial);
}

// ---------------------------------------------------------------------------
// 5 and 6: the declick, through the real GainRamp.
// ---------------------------------------------------------------------------

/** The engine's own condition for dropping a send, copied as the one line it
    is: `AudioEngine::routeSends`, "Zero level and a ramp already at zero is
    the only case that can be skipped". It is evaluated at the top of the
    block, off the value the ramp is holding from the block before, and only
    then is the send mixed. */
bool engineWouldSkipTheSend (double target, const GainRamp::Ramp& ramp)
{
    return target <= 0.0 && ramp.settled (0.0);
}

struct Sample
{
    double before;   /**< what the ramp held when the engine asked its question */
    bool skip;       /**< and what it answered */
    double value;    /**< the gain this sample got */
};

/** Drives the shipped ramp, one sample at a time, from a settled start to a
    target, and keeps going for a few samples past arrival so that what happens
    after it has arrived is on the record too. */
std::vector<Sample> drive (double from, double target, double step, int limit)
{
    GainRamp::Ramp ramp;
    ramp.latch (from);

    std::vector<Sample> out;
    out.reserve (256);

    int extra = 0;

    for (int n = 0; n < limit; ++n)
    {
        Sample s;
        s.before = ramp.value;
        s.skip   = engineWouldSkipTheSend (target, ramp);
        s.value  = ramp.next (target, step);
        out.push_back (s);

        if (ramp.settled (target) && ++extra >= 4)
            break;
    }

    return out;
}

struct FadeReport
{
    int arrival = -1;        /**< first sample that is exactly at the target */
    double worst = 0.0;      /**< furthest outside the two endpoints it ever got */
    bool monotone = true;
    bool droppedInFlight = false;
    bool settledEarly = false;
};

FadeReport examine (const std::vector<Sample>& trace, double from, double target)
{
    FadeReport r;

    const double lo = std::min (from, target);
    const double hi = std::max (from, target);
    const bool falling = target < from;

    double previous = from;

    for (std::size_t n = 0; n < trace.size(); ++n)
    {
        const double v = trace[n].value;

        if (falling ? v > previous : v < previous)
            r.monotone = false;

        r.worst = std::max (r.worst, std::max (lo - v, v - hi));

        if (r.arrival < 0 && v == target)
            r.arrival = (int) n;

        // The one that would be a click: the engine dropping the send while
        // its ramp is still carrying audio. Asked exactly where the engine
        // asks it, off the value held before this sample was taken.
        if (trace[n].skip && trace[n].before != 0.0)
            r.droppedInFlight = true;

        // And `settled (0.0)` may not become true before the ramp is at zero.
        if (trace[n].skip && r.arrival < 0 && target == 0.0)
            r.settledEarly = true;

        previous = v;
    }

    return r;
}

void testTheFadeOutAndBackInThroughTheRealRamp()
{
    std::printf ("\nSwitching off and on, through the shipped GainRamp at levelSeconds\n");

    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };

    std::mt19937_64 rng (99221u);
    std::uniform_real_distribution<double> levelDraw (1.0e-4, SendLevel::storedCeiling);

    int fades = 0, badMonotone = 0, badOvershoot = 0, badArrival = 0, badDropped = 0,
        badSettledEarly = 0, badSkipOnTheWayUp = 0, badDuration = 0, badTrajectory = 0;

    double worstOvershoot = 0.0, worstDurationError = 0.0, worstTrajectoryError = 0.0;

    for (double rate : rates)
    {
        const double step = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);

        for (int trial = 0; trial < 60; ++trial)
        {
            // The target a switched on send had settled at, which is any
            // figure `SendEnable::levelTarget` can produce.
            const auto tap = (rng() & 1u) != 0 ? SendTap::Tap::preFader : SendTap::Tap::postFader;
            const double level = levelDraw (rng);
            const double cut = std::uniform_real_distribution<double> (0.0, 1.0) (rng);
            const double on = SendEnable::levelTarget (true, tap, level, cut);

            if (! (on > 0.0))
                continue;

            const double off = SendEnable::levelTarget (false, tap, level, cut);
            ++fades;

            // ---- switched off: the target becomes a literal zero and the
            // ramp has to walk the whole way there before the send may be
            // dropped.
            {
                const auto trace = drive (on, off, step, 200000);
                const auto r = examine (trace, on, off);

                if (! r.monotone)        ++badMonotone;
                if (r.worst > 0.0)     { ++badOvershoot; }
                if (r.arrival < 0)       ++badArrival;
                if (r.droppedInFlight)   ++badDropped;
                if (r.settledEarly)      ++badSettledEarly;

                worstOvershoot = std::max (worstOvershoot, r.worst);

                if (r.arrival >= 0)
                {
                    // Reaches exactly zero, not nearly.
                    if (! isLiteralZero (std::abs (trace[(std::size_t) r.arrival].value)))
                        ++badArrival;

                    // SAMPLE RATE INDEPENDENCE. The span is a slew rate, so
                    // the fade takes `on * levelSeconds` seconds whatever the
                    // device is running at, to within the one sample the rate
                    // quantises it to.
                    const double seconds = (double) (r.arrival + 1) / rate;
                    const double expected = on * GainRamp::levelSeconds;
                    const double err = std::abs (seconds - expected);

                    worstDurationError = std::max (worstDurationError, err * rate);

                    if (err > 1.5 / rate)
                        ++badDuration;

                    // And the trajectory is the same function of TIME at every
                    // rate, which is the claim one step beyond the duration:
                    // a fade that arrived on time having taken a different
                    // path on the way would be a different gesture.
                    for (int k = 0; k <= r.arrival; ++k)
                    {
                        const double t = (double) (k + 1) / rate;
                        const double want = std::max (0.0, on - t / GainRamp::levelSeconds);
                        const double got = trace[(std::size_t) k].value;

                        worstTrajectoryError = std::max (worstTrajectoryError,
                                                         std::abs (got - want) / step);

                        if (std::abs (got - want) > 1.0e-9 + 1.0e-9 * on)
                            ++badTrajectory;
                    }
                }
            }

            // ---- and switched back on from silence, which is the same move
            // in reverse and must never be skipped at all, since its target is
            // above zero from the first sample.
            {
                const auto trace = drive (0.0, on, step, 200000);
                const auto r = examine (trace, 0.0, on);

                if (! r.monotone)      ++badMonotone;
                if (r.worst > 0.0)     ++badOvershoot;
                if (r.arrival < 0)     ++badArrival;

                worstOvershoot = std::max (worstOvershoot, r.worst);

                for (const auto& s : trace)
                    if (s.skip)
                        ++badSkipOnTheWayUp;

                if (r.arrival >= 0 && ! identical (trace[(std::size_t) r.arrival].value, on))
                    ++badArrival;

                const double seconds = (double) (r.arrival + 1) / rate;

                if (std::abs (seconds - on * GainRamp::levelSeconds) > 1.5 / rate)
                    ++badDuration;
            }
        }
    }

    check (fades > 0, "no fade was driven at all");
    check (badMonotone == 0, std::to_string (badMonotone) + " fades were not monotone");
    check (badOvershoot == 0, std::to_string (badOvershoot) + " fades left the band between "
                              "their two endpoints, which one gain rather than two multiplied "
                              "ramps is supposed to make impossible");
    check (badArrival == 0, std::to_string (badArrival) + " fades did not arrive exactly at "
                            "their target");
    check (badDropped == 0, std::to_string (badDropped) + " fades were dropped by the engine's "
                            "skip condition while the ramp was still carrying audio, which is "
                            "the click this whole path exists to avoid");
    check (badSettledEarly == 0, std::to_string (badSettledEarly) + " fades reported settled "
                                 "(0.0) before reaching zero");
    check (badSkipOnTheWayUp == 0, std::to_string (badSkipOnTheWayUp) + " samples of a fade IN "
                                   "were skippable, with a target above zero");
    check (badDuration == 0, std::to_string (badDuration) + " fades took a time that depended on "
                             "the sample rate");
    check (badTrajectory == 0, std::to_string (badTrajectory) + " fade samples departed from the "
                               "straight line in TIME that every rate has to follow");

    // ---- THE SPAN IS THE LEVEL'S AND NOT THE PAN'S, with the figure written
    // out rather than read off the constant.
    //
    // Everything above compares the measured duration against
    // `GainRamp::levelSeconds` itself, which is the right way round for the
    // rate independence claim and says nothing at all about the figure: a
    // span changed in the header would move the measurement and the
    // expectation together. The engine has two spans to choose between and
    // the pan's is three times shorter, so one literal is what stops a send
    // quietly taking the wrong one.
    {
        const double rate = 48000.0;
        const double step = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
        const double on = SendEnable::levelTarget (true, SendTap::Tap::postFader, 1.0, 1.0);

        const auto trace = drive (on, 0.0, step, 10000);
        const auto r = examine (trace, on, 0.0);
        const double ms = 1000.0 * (double) (r.arrival + 1) / rate;

        check (std::abs (ms - 5.0) < 1000.0 * 1.5 / rate,
               "switching a send off at unity took " + str (ms) + " ms rather than the 5 ms "
               "GainRamp::levelSeconds is, which is what a send taking the pan's 1.5 ms span "
               "instead would look like");

        std::printf ("  a send switched off from unity fades over %.3f ms\n", ms);
    }

    std::printf ("  %d fades at 44.1, 48, 88.2, 96 and 192 kHz\n", fades);
    std::printf ("    worst excursion outside the endpoints: %s\n", str (worstOvershoot).c_str());
    std::printf ("    worst arrival error: %.3f samples, worst departure from the straight\n",
                 worstDurationError);
    std::printf ("    line in time: %.3e of one step\n", worstTrajectoryError);
}

/** At no sample rate there is no ramp to be had, which `GainRamp` says in
    words at `stepPerSample` and is the one place the rate independence above
    does not apply. Driven anyway, because the device callback can be asked for
    a block before a device has reported a rate, and a send dropped mid fade
    there would be just as audible once one has. */
void testADeviceThatHasNotOpenedYet()
{
    std::printf ("\nA send switched off before the device has reported a rate\n");

    const double step = GainRamp::stepPerSample (0.0, GainRamp::levelSeconds);
    const double on = SendEnable::levelTarget (true, SendTap::Tap::postFader, 1.0, 1.0);

    const auto trace = drive (on, 0.0, step, 1000);
    const auto r = examine (trace, on, 0.0);

    check (r.arrival == 0, "a ramp with no rate behind it has to arrive at once, and this one "
                           "took " + std::to_string (r.arrival + 1) + " samples");
    check (! r.droppedInFlight, "the send was dropped while still carrying audio");
    check (r.monotone && r.worst == 0.0, "the arrival was not monotone");
    check (isLiteralZero (trace[0].value), "it did not arrive at exactly zero");

    std::printf ("  arrives in one sample, at exactly zero, without being dropped first\n");
}

// ---------------------------------------------------------------------------
// WHY THE SWITCH IS FOLDED INTO THE ONE GAIN, measured rather than asserted.
//
// This is the header's stated implementation risk: "A second ramp multiplied
// by the first would be wrong ... two gains moving at once are not monotone
// and their product is neither trajectory", and it names the case that is not
// inaudible, "a switch coming up while the level comes down".
//
// So both designs are driven through the same shipped `Ramp` over that case,
// and the measurement is required to tell them apart. Without it the sentence
// above is a claim about a design nobody built, and the first person to
// "simplify" the header by giving the switch a ramp of its own would have
// nothing to read.
// ---------------------------------------------------------------------------
void testTheProductOfTwoRampsIsNeitherTrajectory()
{
    std::printf ("\nThe rejected design: a switch ramp multiplied by the level ramp\n");

    const double rate = 48000.0;
    const double step = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);

    // A send sitting near the top of its travel, switched on at the moment
    // somebody pulls the level down to a whisper.
    const double loud = 3.0, quiet = 0.1;

    // ---- the shipped design: ONE gain, whose target is the composition.
    // The level is read once a block; a 64 sample block at 48 kHz is what
    // somebody tracking is running.
    const int block = 64;

    GainRamp::Ramp one;
    one.latch (0.0);

    double shippedPeak = 0.0;
    std::vector<double> shippedTrace;

    // ---- the rejected design: a switch ramp and a level ramp, multiplied.
    GainRamp::Ramp sw, lvl;
    sw.latch (0.0);
    lvl.latch (loud);

    double productPeak = 0.0;
    bool productMonotone = true;
    double previous = 0.0;

    for (int n = 0; n < 4000; ++n)
    {
        // The level the engine would read for this block: it starts at `loud`
        // and is pulled to `quiet` at the same moment the switch comes up.
        const double level = n < block ? loud : quiet;

        const double target = SendEnable::levelTarget (true, SendTap::Tap::postFader, level, 1.0);
        const double v = one.next (target, step);
        shippedTrace.push_back (v);
        shippedPeak = std::max (shippedPeak, v);

        const double product = sw.next (1.0, step) * lvl.next (level, step);
        productPeak = std::max (productPeak, product);

        if (product < previous - 1.0e-15 && sw.value < 1.0)
            productMonotone = false;

        previous = product;
    }

    // The shipped one cannot exceed the loudest target it was ever given, and
    // settles at the quiet one.
    check (shippedPeak <= loud + 1.0e-12,
           "the single gain exceeded the loudest target it was given, which it cannot do");
    check (identical (shippedTrace.back(), quiet),
           "the single gain did not settle at the level it was left on");

    // The product reaches most of the way to the loud level and then falls to
    // the quiet one, which is a trajectory neither the switch nor the level
    // was asked for.
    check (productPeak > 4.0 * quiet,
           "the rejected design did not overshoot here, so this measurement is not telling the "
           "two designs apart and the header's argument has no check behind it");

    std::printf ("  one gain peaks at %.4f, the product of two peaks at %.4f,\n",
                 shippedPeak, productPeak);
    std::printf ("    against a level of %.2f: %.1f dB above where the send was sent\n",
                 quiet, 20.0 * std::log10 (productPeak / quiet));
    std::printf ("  (the product's path is %s)\n",
                 productMonotone ? "monotone here" : "not monotone");
}

} // namespace

int main()
{
    std::printf ("SendEnable\n==========\n\n");

    testOffIsExactlyZeroAndOnIsBitIdentical();
    testTheSwitchBeatsSoloAndMute();
    testTheFadeOutAndBackInThroughTheRealRamp();
    testADeviceThatHasNotOpenedYet();
    testTheProductOfTwoRampsIsNeitherTrajectory();

    std::printf ("\n%ld send targets swept in all.\n", sweptConfigurations);

    if (failures != 0)
    {
        std::printf ("%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("All checks passed.\n");
    return 0;
}
