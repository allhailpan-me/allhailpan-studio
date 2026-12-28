// ---------------------------------------------------------------------------
// Checks quantise: where a note actually ends up when it is moved onto the
// grid, and what the strength, the swing and the range gate really do.
//
// Every number this produces is a claim about agreement with other studios,
// so the useful check is not that the program is self consistent. It is that
// the positions match the published definitions, worked out here from those
// definitions rather than from the code under test. A strength that is a
// percentage of the wrong thing, or a gate whose sign is inverted, both leave
// a control that visibly does something, to the wrong notes, and that is the
// hardest kind of wrong to notice: the part still plays.
//
// The things that fail quietly, and are therefore checked hard:
//
//   - A strength of nothing has to leave the performance alone bit for bit.
//     Apple, Steinberg and Avid all publish that endpoint, and a quantiser
//     that rewrites every length by a rounding error while claiming to do
//     nothing would never be noticed until something else compared two
//     patterns.
//   - Strength has to be a percentage of the distance to the grid, not of the
//     step. Both read as "50 per cent" in a dialog and only one of them is a
//     quantiser. The discriminator is Steinberg's published property that
//     "repeated use moves them progressively closer to the grid": two passes
//     at strength s leave exactly (1 - s)^2 of the offset, which no snapping
//     shortcut reproduces.
//   - The downbeats must never move, at any swing. A grid that nudges the
//     beats as well as the offbeats is not swing, it is a timing error.
//   - Destructive quantise and Groove.h have to agree about what a swing
//     number means, or the studio contradicts itself between an edit and a
//     playback setting. That is the same class of fault as playback and export
//     disagreeing.
//   - The gate's two senses have to be exactly complementary. Inverted, it is
//     a control that tidies the notes that were already right and leaves the
//     stragglers.
//   - A quantised pattern has to export as itself. Quantise is the operation
//     that lands two notes of one pitch on top of each other, and a file
//     cannot hold that, so anything left unresolved here is a note that
//     vanishes on the way out.
//   - No note may come out with no length. Both ends of a note shorter than
//     the grid can land on the same point, and a note on and a note off at the
//     same tick is a note nothing plays.
//   - A note sitting exactly between two grid lines has to go to the same one
//     every time. That is not a curiosity: quantising eighths to a quarter
//     grid puts every offbeat exactly there, so the tie is the ordinary case
//     and a tie broken the other way quantises half a pattern backwards.
//   - An overlap quantise did not create is none of its business. A piano roll
//     will draw two notes of one pitch on top of each other, and a pass that
//     tidies those while moving something else has deleted part of somebody's
//     arrangement without being asked.
//   - Where two notes really do collide, the earlier one loses its tail and
//     the later one lives. Dropping the later note instead leaves a pattern a
//     file can hold just as well and loses something that was played, which is
//     the worst thing this operation can do.
//   - A setting out of range has to behave like the bound it is clamped to. A
//     swing of one puts the offbeat on top of the next downbeat, where "the
//     nearest grid point" stops having an answer at all.
//
// Quantise.h has no JUCE in it, so this builds and runs on its own with
// sanitizers in a couple of seconds. CI runs it on every push.
//
//   ./Tests/run.sh
//
// Sources, all of them manufacturers' own manuals:
//   Avid, Pro Tools help, "What to Quantize" and "Additional Grid Quantize
//     Options": strength as a percentage moved toward the grid, Include Within
//     and Exclude Within with two worked examples that quantify the window,
//     and Preserve Note Duration being unavailable when both ends are
//     quantised.
//   Apple, Logic Pro User Guide, "Quantize parameters" and the quantize grid
//     table: Q-Strength's two endpoints, Q-Swing as the position of every
//     second grid point, and the six named presets 50, 54, 58, 62, 66, 71.
//   Steinberg, Cubase Operation Manual and Plug-in Reference: strength at
//     100 per cent forcing notes to the closest grid position, and repeated
//     iterative quantise moving them progressively closer.
//   Ableton Live manual: quantising a note end "will stretch the note".
//   Checked here against positions computed from those definitions, not from
//   Quantise.h.
// ---------------------------------------------------------------------------

#include "Quantise.h"
#include "Groove.h"
#include "MidiTimebase.h"

#include <cstdio>
#include <limits>
#include <random>
#include <string>
#include <vector>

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

static void checkClose (double a, double b, double tol, const std::string& what)
{
    if (! (std::abs (a - b) <= tol))
        fail (what + "  (" + std::to_string (a) + " vs " + std::to_string (b)
              + ", tol " + std::to_string (tol) + ")");
}

static void checkExact (double a, double b, const std::string& what)
{
    if (a != b)
        fail (what + "  (" + std::to_string (a) + " vs " + std::to_string (b) + ")");
}

static TimebaseNote note (double start, double length, int pitch = 60, float velocity = 0.8f)
{
    TimebaseNote n;
    n.start    = start;
    n.length   = length;
    n.note     = pitch;
    n.velocity = velocity;
    return n;
}

// The grid, worked out from the definition rather than from the header: every
// second point is an offbeat and sits at the swing fraction of its pair, and
// the others are whole numbers of steps from the origin.
static double expectedPoint (long long index, double step, double swing)
{
    // Floor division rather than C++'s truncating one, so that a negative
    // index counts its pairs the way a positive one does. A clip's notes can
    // sit left of its own origin, and a grid that counts pairs from zero
    // outward in one direction and inward in the other is not a grid.
    const long long pairIndex = (long long) std::floor ((double) index / 2.0);
    const double pairStart = (double) (pairIndex * 2) * step;
    return (index - pairIndex * 2 == 0) ? pairStart : pairStart + swing * step * 2.0;
}

// The nearest point of the grid, found by scanning the grid itself rather than
// by the six candidate search the header uses. The grid is written out from
// the definition: the downbeats are whole pairs from the origin, and every
// second point sits at the swing fraction of its pair. Scanning upward and
// keeping only a strictly nearer candidate is what "ties go to the earlier
// point" means, so this is the reference for the tie as well as for the
// distance.
static double nearestByDefinition (double beat, double step, double swing)
{
    const double pair = step * 2.0;
    const long long middle = (long long) std::floor (beat / pair);

    double best = 0.0;
    double bestDistance = -1.0;

    for (long long k = middle - 6; k <= middle + 6; ++k)
        for (int member = 0; member < 2; ++member)
        {
            const double candidate = expectedPoint (k * 2 + member, step, swing);
            const double distance = std::abs (beat - candidate);

            if (bestDistance < 0.0 || distance < bestDistance)
            {
                bestDistance = distance;
                best = candidate;
            }
        }

    return best;
}

static Quantise::Options straight (double grid, double strength = 1.0)
{
    Quantise::Options o;
    o.grid = grid;
    o.strength = strength;
    return o;
}

// ---------------------------------------------------------------------------

static void nothingHappensAtNoStrength()
{
    std::mt19937 rng (1234);
    std::uniform_real_distribution<double> position (0.0, 32.0);
    std::uniform_real_distribution<double> length (0.01, 2.0);

    std::vector<TimebaseNote> notes;
    for (int i = 0; i < 400; ++i)
        notes.push_back (note (position (rng), length (rng), 40 + (i % 40)));

    for (double grid : { 1.0, 0.5, 0.25, 1.0 / 3.0 })
    {
        for (double swing : { 0.5, 0.58, 0.6667 })
        {
            auto copy = notes;
            auto o = straight (grid, 0.0);
            o.swing = swing;
            const auto result = Quantise::apply (copy, o);

            check (result.moved == 0, "a strength of nothing moved a note");
            check (result.dropped == 0, "a strength of nothing lost a note");
            check (result.trimmed == 0, "a strength of nothing shortened a note");
            check (copy.size() == notes.size(), "a strength of nothing changed the note count");

            // Bit for bit, and in the order they were in. The material here
            // deliberately contains overlapping notes of the same pitch, which
            // a piano roll will draw and which quantise has no business
            // tidying when it has not moved anything.
            for (size_t i = 0; i < notes.size() && i < copy.size(); ++i)
            {
                checkExact (copy[i].start, notes[i].start,
                            "a strength of nothing moved a note");
                checkExact (copy[i].length, notes[i].length,
                            "a strength of nothing changed a note's length");
                check (copy[i].note == notes[i].note,
                       "a strength of nothing reordered the notes");
            }
        }
    }
}

static void fullStrengthLandsOnTheGrid()
{
    std::mt19937 rng (99);
    std::uniform_real_distribution<double> offset (-0.49, 0.49);

    for (double grid : { 1.0, 0.5, 0.25, 0.125 })
    {
        for (double swing : { 0.5, 0.54, 0.62, 0.71 })
        {
            auto o = straight (grid);
            o.swing = swing;

            for (long long index = 0; index < 64; ++index)
            {
                const double point = expectedPoint (index, grid, swing);

                // Near enough to this point that it is unambiguously the
                // nearest one, whatever the swing has done to the spacing.
                const double played = point + offset (rng) * grid * 0.4;

                checkClose (Quantise::place (played, o), point, 1.0e-12,
                            "a full strength quantise did not land on the grid point");
            }
        }
    }
}

static void strengthIsAPercentageOfTheDistance()
{
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> strengths (0.01, 0.99);
    std::uniform_real_distribution<double> away (-0.4, 0.4);

    for (int i = 0; i < 20000; ++i)
    {
        const double grid = (i % 2 == 0) ? 0.25 : 0.5;
        const double s = strengths (rng);
        const long long index = i % 32;
        const double point = expectedPoint (index, grid, 0.5);
        const double delta = away (rng) * grid;
        const double played = point + delta;

        auto o = straight (grid, s);
        const double placed = Quantise::place (played, o);

        // The displacement is the strength times the distance to the grid.
        checkClose (placed - played, s * (point - played), 1.0e-12,
                    "the displacement was not the strength times the distance");

        // And what is left of the offset is (1 - s) of it, which is the half
        // of the definition that a percentage of the step would get wrong.
        checkClose (placed - point, (1.0 - s) * delta, 1.0e-12,
                    "the remaining offset was not (1 - s) of the original");
    }
}

static void repeatedPassesCloseInWithoutArriving()
{
    // Steinberg: "Repeated use moves them progressively closer to the grid."
    // Interpolation leaves exactly (1 - s)^n of the offset after n passes, and
    // never zero below full strength. A quantiser that snaps anything within
    // some tolerance would arrive on the second pass.
    std::mt19937 rng (31337);
    std::uniform_real_distribution<double> strengths (0.05, 0.95);

    for (int i = 0; i < 4000; ++i)
    {
        const double grid = 0.25;
        const double s = strengths (rng);
        const double point = 2.0;
        const double delta = (i % 2 == 0 ? 1.0 : -1.0) * grid * 0.37;

        auto o = straight (grid, s);

        double where = point + delta;
        for (int pass = 1; pass <= 4; ++pass)
        {
            where = Quantise::place (where, o);
            const double expected = delta * std::pow (1.0 - s, (double) pass);

            checkClose (where - point, expected, 1.0e-12,
                        "a repeated pass did not leave (1 - s)^n of the offset");
            check (where != point, "a pass below full strength arrived exactly on the grid");
        }
    }
}

static void fullStrengthIsIdempotent()
{
    std::mt19937 rng (5150);
    std::uniform_real_distribution<double> position (0.0, 16.0);
    std::uniform_real_distribution<double> length (0.05, 1.5);

    std::vector<TimebaseNote> notes;
    for (int i = 0; i < 200; ++i)
        notes.push_back (note (position (rng), length (rng), 48 + (i % 24)));

    for (double swing : { 0.5, 0.66 })
    {
        for (auto target : { Quantise::Target::starts, Quantise::Target::ends,
                             Quantise::Target::both })
        {
            auto o = straight (0.25);
            o.swing = swing;
            o.target = target;

            auto once = notes;
            Quantise::apply (once, o);

            auto twice = once;
            const auto second = Quantise::apply (twice, o);

            check (second.dropped == 0, "a second full strength pass lost a note");
            check (once.size() == twice.size(), "a second pass changed the note count");

            if (target == Quantise::Target::starts)
            {
                // Quantising starts is a tidy up and has to be idempotent.
                check (second.moved == 0, "a second pass moved a start that was already on the grid");

                for (size_t i = 0; i < once.size() && i < twice.size(); ++i)
                {
                    checkExact (twice[i].start, once[i].start, "a second pass moved a start");
                    checkExact (twice[i].length, once[i].length, "a second pass changed a length");
                    check (twice[i].note == once[i].note, "a second pass reordered the notes");
                }
                continue;
            }

            // Quantising ends is not quite idempotent, and the reason is
            // structural rather than a fault: an end put on the grid and then
            // trimmed back to where the next note of its pitch begins is no
            // longer on the grid, because the trim answers to a different
            // constraint. What has to hold is that it settles, that it settles
            // downward, and that it never costs a note. Those three are what
            // tell this apart from an oscillation.
            auto thrice = twice;
            const auto third = Quantise::apply (thrice, o);
            check (third.dropped == 0, "a third pass lost a note");
            check (thrice.size() == twice.size(), "a third pass changed the note count");

            // Compared position by position, which is sound here because
            // both vectors come back out of the same sort: it is the
            // comparison against `once` that would not be, since a pass that
            // moves starts reorders what it returns, so the same index there
            // is not the same note.
            for (size_t i = 0; i < twice.size() && i < thrice.size(); ++i)
            {
                checkExact (thrice[i].start, twice[i].start, "the passes had not settled by the third");
                checkExact (thrice[i].length, twice[i].length, "the passes had not settled by the third");
                check (thrice[i].note == twice[i].note, "the passes had not settled by the third");
            }
        }
    }
}

static void closerAtEveryHigherStrength()
{
    const double grid = 0.5;
    const double point = 1.5;      // a straight grid point
    const double played = point + 0.21;

    double previous = std::abs (played - point);

    for (int percent = 0; percent <= 100; ++percent)
    {
        auto o = straight (grid, percent / 100.0);
        const double distance = std::abs (Quantise::place (played, o) - point);

        check (distance <= previous + 1.0e-15,
               "a higher strength left the note further from the grid");
        previous = distance;
    }

    checkClose (previous, 0.0, 1.0e-12, "full strength did not reach the grid");
}

static void aSettingOutOfRangeBehavesLikeItsBound()
{
    // A setting out of range is not a hypothetical: it arrives from a project
    // saved by a later version, from a host automating a parameter over its
    // own end, or from a number typed into a box. The header's answer is a
    // clamp, and the clamp has to be the whole answer, because each of the
    // three means something different gone wrong. A strength above one flings
    // the note past the grid and out the other side. A swing of one puts the
    // offbeat on top of the next downbeat, where the grid has half as many
    // distinct points and "the nearest" has no answer. A window wider than
    // the step reaches into the next step's territory.
    std::mt19937 rng (2600);
    std::uniform_real_distribution<double> position (-8.0, 40.0);

    for (int i = 0; i < 8000; ++i)
    {
        const double grid = (i % 3 == 0) ? 1.0 : (i % 3 == 1) ? 0.25 : 1.0 / 3.0;
        const double played = position (rng);

        auto atTheBound = straight (grid);
        auto beyond = atTheBound;

        atTheBound.strength = 1.0;
        beyond.strength = 1.0 + (double) (i % 7) + 0.25;
        checkExact (Quantise::place (played, beyond), Quantise::place (played, atTheBound),
                    "a strength above one did not behave like full strength");

        atTheBound.strength = 0.0;
        beyond.strength = -0.25 - (double) (i % 7);
        checkExact (Quantise::place (played, beyond), Quantise::place (played, atTheBound),
                    "a strength below nothing did not leave the performance alone");

        atTheBound.strength = beyond.strength = 1.0;

        atTheBound.swing = Quantise::kMaxSwing;
        beyond.swing = Quantise::kMaxSwing + 0.01 * (double) (1 + i % 40);
        checkExact (Quantise::place (played, beyond), Quantise::place (played, atTheBound),
                    "a swing above its bound did not behave like the bound");

        atTheBound.swing = Quantise::kMinSwing;
        beyond.swing = Quantise::kMinSwing - 0.01 * (double) (1 + i % 40);
        checkExact (Quantise::place (played, beyond), Quantise::place (played, atTheBound),
                    "a swing below its bound did not behave like the bound");

        // The window is measured on a swung grid on purpose. On a straight one
        // the nearest point is never more than half a step away, so a window
        // already a whole step wide covers every note and widening it further
        // cannot be seen at all: the measurement would have no power and would
        // report a clamp that is not there. Swung, the gap from a downbeat to
        // the offbeat after it is one and a half steps, and the notes sitting
        // in the middle of it are the ones a wider window reaches.
        atTheBound.swing = beyond.swing = Quantise::kMaxSwing;

        for (auto gate : { Quantise::Gate::include, Quantise::Gate::exclude })
        {
            atTheBound.gate = beyond.gate = gate;

            atTheBound.range = 1.0;
            beyond.range = 1.0 + 0.2 * (double) (1 + i % 20);
            checkExact (Quantise::place (played, beyond), Quantise::place (played, atTheBound),
                        "a window wider than the step did not behave like the whole step");

            atTheBound.range = 0.0;
            beyond.range = -0.1 * (double) (1 + i % 20);
            checkExact (Quantise::place (played, beyond), Quantise::place (played, atTheBound),
                        "a window narrower than nothing did not behave like no window at all");
        }
    }

    // And a setting that is not a number at all, which has to land on the
    // plainest value of the three rather than on arithmetic with a NaN in it.
    const double notANumber = std::numeric_limits<double>::quiet_NaN();

    auto nonsense = straight (0.25);
    nonsense.strength = notANumber;
    checkExact (Quantise::place (1.37, nonsense), 1.37,
                "a strength that is not a number moved a note");

    nonsense = straight (0.25);
    nonsense.swing = notANumber;
    checkExact (Quantise::place (1.37, nonsense), Quantise::place (1.37, straight (0.25)),
                "a swing that is not a number did not fall back to straight");

    nonsense = straight (0.25);
    nonsense.gate = Quantise::Gate::include;
    nonsense.range = notANumber;
    auto noWindow = nonsense;
    noWindow.range = 0.0;
    checkExact (Quantise::place (1.37, nonsense), Quantise::place (1.37, noWindow),
                "a window that is not a number did not fall back to no window at all");
}

// ---------------------------------------------------------------------------
// Swing

static void straightSwingIsNoSwing()
{
    std::mt19937 rng (4242);
    std::uniform_real_distribution<double> position (0.0, 24.0);

    for (int i = 0; i < 2000; ++i)
    {
        const double grid = (i % 3 == 0) ? 0.5 : 0.25;
        const double played = position (rng);

        auto swung = straight (grid);
        swung.swing = 0.5;

        // Worked out from the definition: with the offbeat at half of its
        // pair, every grid point is a whole number of steps from the origin.
        const double expected = std::round (played / grid) * grid;

        checkClose (Quantise::place (played, swung), expected, 1.0e-12,
                    "a swing of exactly half did not give a plain grid");
    }
}

static void theOffbeatLandsWhereTheNumberSays()
{
    // Apple's own table of named swing presets, which is six exact points on
    // the scale rather than one.
    for (double percent : { 50.0, 54.0, 58.0, 62.0, 66.0, 71.0 })
    {
        const double swing = percent / 100.0;

        for (double grid : { 0.5, 0.25 })
        {
            auto o = straight (grid);
            o.swing = swing;

            for (long long pair = 0; pair < 8; ++pair)
            {
                const double pairStart = (double) (pair * 2) * grid;
                const double offbeat = pairStart + swing * grid * 2.0;

                // A note played a hair off the swung offbeat has to come back
                // to it, and the downbeat must not move at all.
                checkClose (Quantise::place (offbeat + grid * 0.02, o), offbeat, 1.0e-12,
                            "an offbeat did not land at the swing percentage of its pair");
                checkExact (Quantise::place (pairStart, o), pairStart,
                            "a downbeat moved when swing was applied");
            }
        }
    }

    // The triplet, which is the one value with a name of its own: two thirds
    // of the way through the pair is the third triplet.
    auto o = straight (0.5);
    o.swing = 2.0 / 3.0;
    checkClose (Quantise::place (0.68, o), 2.0 / 3.0, 1.0e-12,
                "a swing of two thirds did not put the offbeat on the third triplet");
}

static void belowHalfPullsTheOffbeatEarly()
{
    // Apple: "values over 50% delay the beats; values under 50% pre-delay
    // (advance) them". Most implementations silently clamp the low side.
    const double grid = 0.25;
    auto early = straight (grid);
    early.swing = 0.42;

    const double offbeat = 0.42 * grid * 2.0;
    checkClose (Quantise::place (offbeat + 0.001, early), offbeat, 1.0e-12,
                "a swing below half did not advance the offbeat");
    check (offbeat < grid, "a swing below half did not place the offbeat early");
}

static void downbeatsNeverMoveAtAnySwing()
{
    for (int percent = 25; percent <= 75; ++percent)
    {
        for (double grid : { 1.0, 0.5, 0.25, 0.125 })
        {
            auto o = straight (grid);
            o.swing = percent / 100.0;

            for (long long pair = 0; pair < 16; ++pair)
            {
                const double downbeat = (double) (pair * 2) * grid;
                checkExact (Quantise::place (downbeat, o), downbeat,
                            "a downbeat moved at some swing value");
            }
        }
    }
}

static void theGridIsWhereTheDefinitionPutsIt()
{
    // The grid's own two claims, checked directly rather than through where a
    // note ends up: every second point is an offbeat that moves with the
    // swing, and the others "never move, for any swing value".
    //
    // Checked on both sides of the origin because the index arithmetic for a
    // negative pair is written differently from the positive one, and nothing
    // else in this file looks at it: a grid whose negative half is a pair out
    // of step is a clip whose notes move the wrong way as soon as it is
    // dragged left of where it was recorded.
    for (double step : { 1.0, 0.5, 0.25, 1.0 / 3.0, 0.125 })
    {
        for (int percent = 25; percent <= 75; ++percent)
        {
            const double swing = percent / 100.0;

            for (long long pair = -32; pair <= 32; ++pair)
            {
                const double downbeat = (double) (pair * 2) * step;

                checkExact (Quantise::gridPoint (pair * 2, step, swing), downbeat,
                            "a downbeat of the grid moved with the swing");
                checkExact (Quantise::gridPoint (pair * 2 + 1, step, swing),
                            downbeat + swing * step * 2.0,
                            "an offbeat of the grid is not at the swing fraction of its pair");
            }

            // And they come out in order. Monotonic is what makes "the nearest
            // point" a single answer, and it is the property a swing taken
            // past its bound would break.
            for (long long index = -64; index < 64; ++index)
                check (Quantise::gridPoint (index, step, swing)
                         < Quantise::gridPoint (index + 1, step, swing),
                       "the grid's points did not come out in increasing order");
        }
    }
}

static void theNearestPointIsTheNearestOneIncludingTies()
{
    // Checked against a scan of the grid rather than against the header's six
    // candidates, so a search that cannot see far enough, or an index that
    // counts pairs wrongly on one side of the origin, has nowhere to hide.
    //
    // The tie is the reason this is randomised over dyadic grids and swings:
    // with the offbeat at an exact fraction of its pair, the midpoint between
    // two grid points is exactly representable, so the tie is a real tie and
    // not a near miss. A note exactly between two lines is the common case
    // rather than a corner: quantising eighths to a quarter grid puts every
    // offbeat there, and a tie broken the other way moves half of a part
    // forward instead of back.
    std::mt19937 rng (6502);
    std::uniform_real_distribution<double> jitter (-3.0, 3.0);
    std::uniform_int_distribution<int> pairPick (-12, 12);

    const double steps[] = { 1.0, 0.5, 0.25, 0.125 };
    const double swings[] = { 0.25, 0.375, 0.5, 0.625, 0.75 };

    for (int i = 0; i < 20000; ++i)
    {
        const double step = steps[i % 4];
        const double swing = swings[(i / 4) % 5];
        const double pair = step * 2.0;
        const double downbeat = (double) (pairPick (rng) * 2) * step;
        const double offbeat = downbeat + swing * pair;

        auto o = straight (step);
        o.swing = swing;

        // The two midpoints inside a pair, which are the ties, and one beat
        // pulled off at random, which is not.
        const double beats[] = { (downbeat + offbeat) * 0.5,
                                 (offbeat + downbeat + pair) * 0.5,
                                 downbeat + jitter (rng) * step };

        for (double beat : beats)
            checkExact (Quantise::place (beat, o), nearestByDefinition (beat, step, swing),
                        "a note did not go to the nearest grid point, or a tie went to the later one");
    }

    // The awkward grids as well, where nothing is exact and the gaps either
    // side of an offbeat are unequal: no ties to speak of, but the search
    // still has to find the nearest point of an irregular grid.
    std::uniform_real_distribution<double> anywhere (-20.0, 60.0);
    const double odd[] = { 1.0 / 3.0, 1.0 / 6.0, 1.0 / 12.0, 1.0 / 7.0 };

    for (int i = 0; i < 20000; ++i)
    {
        const double step = odd[i % 4];
        const double swing = 0.25 + (double) (i % 51) * 0.01;
        const double beat = anywhere (rng);

        auto o = straight (step);
        o.swing = swing;

        checkExact (Quantise::place (beat, o), nearestByDefinition (beat, step, swing),
                    "a note did not go to the nearest point of an unevenly spaced grid");
    }
}

static void quantiseAndGrooveAgreeAboutSwing()
{
    // The cross-check that matters most: a note quantised destructively at a
    // swing, and a note left straight and played through a Groove at the same
    // swing, have to land in the same place. If these disagree the studio
    // contradicts itself between an edit and a playback setting.
    struct Resolution { Groove::Base base; double grid; };
    const Resolution resolutions[] = { { Groove::Base::eighth, 0.5 },
                                       { Groove::Base::sixteenth, 0.25 },
                                       { Groove::Base::thirtySecond, 0.125 } };

    for (const auto& resolution : resolutions)
    {
        for (int percent = 25; percent <= 75; ++percent)
        {
            Groove g;
            g.enabled = true;
            g.base = resolution.base;
            g.swing = percent / 100.0;
            g.amount = 1.0;
            g.velocity = 0.0;
            g.random = 0.0;

            auto o = straight (resolution.grid);
            o.swing = g.swing;

            for (long long step = 0; step < 32; ++step)
            {
                const double onGrid = (double) step * resolution.grid;
                const double byGroove = g.place (onGrid, 60);
                const double byQuantise = Quantise::place (onGrid, o);

                checkClose (byQuantise, byGroove, 1.0e-12,
                            "quantise and Groove disagree about where a swing puts a note");
            }
        }
    }
}

// ---------------------------------------------------------------------------
// The range gate

static void avidsWorkedExamplesComeOutRight()
{
    // Avid, Additional Grid Quantize Options: "the Quantize Grid set to
    // quarter notes with the Include Within option set to 50%" gives "an
    // eighth note area around each beat", so the window is half a quarter
    // wide and the tolerance is an eighth note either side... which is a
    // sixteenth of a beat wide each way. A note further off than that must
    // not move.
    auto include = straight (1.0);
    include.gate = Quantise::Gate::include;
    include.range = 0.5;

    const double tolerance = 0.25;    // half of 50 per cent of a quarter note

    checkClose (Quantise::place (1.0 + tolerance * 0.9, include), 1.0, 1.0e-12,
                "Include Within did not quantise a note inside its window");
    checkExact (Quantise::place (1.0 + tolerance * 1.1, include), 1.0 + tolerance * 1.1,
                "Include Within quantised a note outside its window");

    // "the Quantize Grid set to quarter notes with the Exclude Within option
    // set to 25%" gives "a sixteenth note area", inside which notes are not
    // quantised.
    auto exclude = straight (1.0);
    exclude.gate = Quantise::Gate::exclude;
    exclude.range = 0.25;

    const double safe = 0.125;

    checkExact (Quantise::place (1.0 + safe * 0.9, exclude), 1.0 + safe * 0.9,
                "Exclude Within quantised a note inside its safe zone");
    checkClose (Quantise::place (1.0 + safe * 1.1, exclude), 1.0, 1.0e-12,
                "Exclude Within did not quantise a note outside its safe zone");
}

static void theTwoSensesAreComplementary()
{
    // Whatever the window, every note is quantised by exactly one of the two
    // senses. This is the assertion that makes the sign impossible to ship
    // backwards, and it needs off grid material: a note already on the grid
    // does not move under either.
    std::mt19937 rng (808);
    std::uniform_real_distribution<double> position (0.0, 20.0);

    for (int i = 0; i < 20000; ++i)
    {
        const double grid = (i % 2 == 0) ? 0.25 : 0.5;
        const double range = 0.05 + (i % 19) * 0.05;
        const double played = position (rng);

        auto include = straight (grid);
        include.gate = Quantise::Gate::include;
        include.range = range;

        auto exclude = include;
        exclude.gate = Quantise::Gate::exclude;

        auto off = include;
        off.gate = Quantise::Gate::off;

        const double byOff = Quantise::place (played, off);

        // Off grid by construction: skip anything that happens to be sitting
        // on a grid point, where neither sense moves it and the test would be
        // measuring nothing.
        if (std::abs (byOff - played) < 1.0e-9)
            continue;

        const bool movedByInclude = Quantise::place (played, include) != played;
        const bool movedByExclude = Quantise::place (played, exclude) != played;

        check (movedByInclude != movedByExclude,
               "a note was quantised by both senses of the gate, or by neither");

        // And whichever one moves it lands it where no gate at all would.
        const double moved = movedByInclude ? Quantise::place (played, include)
                                            : Quantise::place (played, exclude);
        checkExact (moved, byOff, "the gate changed where a note landed, not whether it moved");
    }
}

static void aFullWindowIsNoGateOnAStraightGrid()
{
    std::mt19937 rng (2024);
    std::uniform_real_distribution<double> position (0.0, 12.0);

    for (int i = 0; i < 2000; ++i)
    {
        const double grid = 0.25;
        const double played = position (rng);

        auto include = straight (grid);
        include.gate = Quantise::Gate::include;
        include.range = 1.0;

        auto off = straight (grid);

        checkExact (Quantise::place (played, include), Quantise::place (played, off),
                    "a full window behaved differently from no gate at all");
    }

    // Under swing the gaps between grid points are unequal, so a full window
    // is not the whole step any more: this is a real consequence of Avid's
    // definition rather than a bug, and it is written down so nobody
    // "corrects" it. At a swing of 0.75 the gap from the downbeat to the
    // offbeat is one and a half steps, and its middle is three quarters of a
    // step from either, which is outside a window half a step wide.
    const double grid = 0.25;
    auto include = straight (grid);
    include.gate = Quantise::Gate::include;
    include.range = 1.0;
    include.swing = 0.75;

    const double middle = 0.75 * grid;
    checkExact (Quantise::place (middle, include), middle,
                "a full window moved a note sitting in a widened swing gap");
}

static void theWindowsOwnEdgeIsInsideIt()
{
    // Which side of the line the edge itself falls on would be a measure zero
    // question for a performance and is not one for a programmed part, where
    // notes sit on exact divisions: against a quarter note grid with Avid's
    // 50 per cent window, every eighth in the pattern is exactly on the edge.
    // Avid's wording is Include *Within*, and the header's own note that at a
    // full window "nothing is outside it" only holds if the edge is in.
    auto include = straight (1.0);
    include.gate = Quantise::Gate::include;
    include.range = 0.5;

    auto exclude = include;
    exclude.gate = Quantise::Gate::exclude;

    for (long long beatNumber = 0; beatNumber < 8; ++beatNumber)
    {
        const double onTheEdge = (double) beatNumber + 0.25;   // exactly the tolerance

        checkExact (Quantise::place (onTheEdge, include), (double) beatNumber,
                    "Include Within left a note sitting exactly on the edge of its window");
        checkExact (Quantise::place (onTheEdge, exclude), onTheEdge,
                    "Exclude Within quantised a note sitting exactly on the edge of its safe zone");
    }

    // And the whole step case the header relies on: a full window reaches
    // exactly halfway to the next point, so there is nowhere left outside it.
    // A note on an exact eighth against a sixteenth grid is this case.
    auto full = straight (0.25);
    full.gate = Quantise::Gate::include;
    full.range = 1.0;

    checkExact (Quantise::place (0.125, full), 0.0,
                "a full window did not reach halfway to the next grid point");
    checkExact (Quantise::place (1.375, full), 1.25,
                "a full window did not reach halfway to the next grid point");
}

static void aNoteOnTheGridIsLeftAloneByEveryGate()
{
    for (auto gate : { Quantise::Gate::off, Quantise::Gate::include, Quantise::Gate::exclude })
    {
        for (double range : { 0.0, 0.25, 0.5, 1.0 })
        {
            auto o = straight (0.25);
            o.gate = gate;
            o.range = range;

            for (long long index = 0; index < 16; ++index)
            {
                const double point = expectedPoint (index, 0.25, 0.5);
                checkExact (Quantise::place (point, o), point,
                            "a note already on the grid was moved by a gate");
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Lengths and ends

static void startsOnlyKeepsEveryLength()
{
    std::mt19937 rng (616);
    std::uniform_real_distribution<double> position (0.0, 16.0);
    std::uniform_real_distribution<double> length (0.02, 3.0);

    std::vector<TimebaseNote> notes;
    for (int i = 0; i < 300; ++i)
        notes.push_back (note (position (rng), length (rng), 30 + i));   // a pitch each, so nothing collides

    auto o = straight (0.25);
    o.target = Quantise::Target::starts;
    o.preserveLength = true;

    auto copy = notes;
    Quantise::apply (copy, o);

    check (copy.size() == notes.size(), "a starts only quantise lost a note");

    for (const auto& original : notes)
    {
        bool found = false;
        for (const auto& n : copy)
            if (n.note == original.note)
            {
                found = true;
                checkExact (n.length, original.length,
                            "a starts only quantise changed a note's length");
            }
        check (found, "a note disappeared from a starts only quantise");
    }
}

static void endsOnlyLeavesEveryStart()
{
    std::mt19937 rng (717);
    std::uniform_real_distribution<double> position (0.0, 16.0);
    std::uniform_real_distribution<double> length (0.02, 3.0);

    std::vector<TimebaseNote> notes;
    for (int i = 0; i < 300; ++i)
        notes.push_back (note (position (rng), length (rng), 30 + i));

    auto o = straight (0.25);
    o.target = Quantise::Target::ends;

    auto copy = notes;
    Quantise::apply (copy, o);

    for (const auto& original : notes)
        for (const auto& n : copy)
            if (n.note == original.note)
                checkExact (n.start, original.start,
                            "an ends only quantise moved a start");
}

static void aFixedEndMeansTheLengthChanges()
{
    // Avid: "When deselected with the Note On option selected, note end
    // points are not moved." So the note keeps its end and its length is
    // whatever that leaves.
    std::vector<TimebaseNote> notes { note (1.1, 0.8, 64) };

    auto o = straight (0.5);
    o.target = Quantise::Target::starts;
    o.preserveLength = false;

    auto copy = notes;
    Quantise::apply (copy, o);

    checkClose (copy[0].start, 1.0, 1.0e-12, "the start did not quantise");
    checkClose (copy[0].start + copy[0].length, 1.1 + 0.8, 1.0e-12,
                "the end moved when it was supposed to stay");
}

static void preserveLengthIsRefusedWhenBothEndsMove()
{
    // Avid makes the option unavailable in exactly this case rather than
    // silently honouring one of two contradictory requests.
    Quantise::Options both;
    both.target = Quantise::Target::both;
    check (! Quantise::preserveLengthApplies (both),
           "preserving a length was offered while both ends were being quantised");

    Quantise::Options starts;
    starts.target = Quantise::Target::starts;
    check (Quantise::preserveLengthApplies (starts),
           "preserving a length was refused for a starts only quantise");

    Quantise::Options ends;
    ends.target = Quantise::Target::ends;
    check (! Quantise::preserveLengthApplies (ends),
           "preserving a length was offered for an ends only quantise");

    // And asking for it anyway has to be refused, not quietly obeyed.
    std::mt19937 rng (909);
    std::uniform_real_distribution<double> position (0.0, 8.0);
    std::uniform_real_distribution<double> length (0.02, 1.0);

    std::vector<TimebaseNote> notes;
    for (int i = 0; i < 200; ++i)
        notes.push_back (note (position (rng), length (rng), 30 + i));

    for (auto target : { Quantise::Target::both, Quantise::Target::ends })
    {
        auto asked = straight (0.25);
        asked.target = target;
        asked.preserveLength = true;

        auto refused = asked;
        refused.preserveLength = false;

        auto a = notes, b = notes;
        Quantise::apply (a, asked);
        Quantise::apply (b, refused);

        check (a.size() == b.size(), "the refused request changed the note count");
        for (size_t i = 0; i < a.size() && i < b.size(); ++i)
        {
            checkExact (a[i].start, b[i].start, "the refused request moved a start");
            checkExact (a[i].length, b[i].length, "the refused request changed a length");
        }
    }
}

static void bothEndsOnTheGridStillLeavesANoteToPlay()
{
    // The case that produces the fault: notes far shorter than the grid, so
    // both of their ends want the same grid point.
    std::mt19937 rng (1001);
    std::uniform_real_distribution<double> position (0.0, 16.0);
    std::uniform_real_distribution<double> tiny (0.0005, 0.02);

    std::vector<TimebaseNote> notes;
    for (int i = 0; i < 500; ++i)
        notes.push_back (note (position (rng), tiny (rng), 20 + i % 100));

    for (double grid : { 1.0, 0.5, 0.25 })
    {
        auto o = straight (grid);
        o.target = Quantise::Target::both;

        auto copy = notes;
        Quantise::apply (copy, o);

        for (const auto& n : copy)
            check (n.length >= Quantise::kMinLengthBeats,
                   "a note came out shorter than a tick, which is a note nothing plays");
    }
}

static void bothEndsOnTheGridMeansBothEndsOnTheGrid()
{
    // The gap an audit found. `bothEndsOnTheGridStillLeavesANoteToPlay` above
    // asks only that a both-ends pass leaves a note long enough to play, and
    // `bothEndsCanBeAskedSeparately` asks only that the gate is consulted per
    // end, so between them nothing asserted that the END of the note actually
    // arrives on the grid. Breaking `moveEnds` so that Target::both stops
    // moving ends at all passed the whole suite: a quantise that moves only
    // the starts, reports success, and leaves every note off exactly as
    // ragged as it was played.
    //
    // The expected positions come from the grid written out in this file from
    // the published definition, not from the header.
    std::mt19937 rng (6400);
    std::uniform_real_distribution<double> position (0.0, 24.0);

    for (double grid : { 1.0, 0.5, 0.25 })
        for (double swing : { 0.5, 0.66 })
        {
            // One pitch each and lengths well over the grid, so nothing here
            // reaches the overlap pass: this check is about where the two ends
            // land, and a trim would answer a different question.
            std::vector<TimebaseNote> notes;
            for (int i = 0; i < 60; ++i)
                notes.push_back (note (position (rng), grid * 2.5, 20 + i));

            const auto before = notes;

            auto o = straight (grid);
            o.swing = swing;
            o.target = Quantise::Target::both;

            Quantise::apply (notes, o);

            check (notes.size() == before.size(), "a both-ends pass lost a note");

            for (size_t i = 0; i < notes.size() && i < before.size(); ++i)
            {
                // Index aligned: the pass sorts by start, and these were
                // generated unsorted, so find each note by its pitch.
                const TimebaseNote* played = nullptr;
                for (const auto& b : before)
                    if (b.note == notes[i].note)
                        played = &b;

                check (played != nullptr, "a pitch came out of a both-ends pass that did not go in");
                if (played == nullptr)
                    continue;

                const double wantedStart = nearestByDefinition (played->start, grid, swing);
                const double wantedEnd = nearestByDefinition (played->start + played->length, grid, swing);

                checkClose (notes[i].start, wantedStart, 1.0e-9,
                            "a both-ends pass did not put the start on the grid");
                checkClose (notes[i].start + notes[i].length, wantedEnd, 1.0e-9,
                            "a both-ends pass did not put the END on the grid");

                // And it has to be a different answer from leaving the end
                // where it was played, or the check above would pass against a
                // pass that moved nothing. A length of two and a half steps
                // cannot have both of its ends already on the grid.
                check (std::abs (wantedEnd - (played->start + played->length)) > 0.0
                       || std::abs (wantedStart - played->start) > 0.0,
                       "the generated note was already quantised, so this check proved nothing");
            }
        }
}

static void anUnusableGridBehavesLikeASixteenth()
{
    // `stepBeats` replaces an unusable grid with a sixteenth rather than
    // dividing by zero, and nothing checked it: the header's own fallback was
    // never called, because the one sweep that passes a grid of zero asserts
    // only the invariants, and a grid of zero satisfies all of them by moving
    // nothing at all. So removing the fallback passed the whole suite, and the
    // studio would have had a grid setting that silently does nothing instead
    // of one that falls back to a usable step.
    check (Quantise::stepBeats (straight (0.0)) == 0.25, "a grid of zero did not fall back to a sixteenth");
    check (Quantise::stepBeats (straight (-1.0)) == 0.25, "a negative grid did not fall back to a sixteenth");
    check (Quantise::stepBeats (straight (std::numeric_limits<double>::quiet_NaN())) == 0.25,
           "a grid that is not a number did not fall back to a sixteenth");
    check (Quantise::stepBeats (straight (std::numeric_limits<double>::infinity())) == 0.25,
           "an infinite grid did not fall back to a sixteenth");
    check (Quantise::stepBeats (straight (0.125)) == 0.125, "a usable grid was replaced");

    // And the fallback has to be the behaviour of the whole pass and not just
    // of one accessor, which is the half that would have been missed by
    // checking `stepBeats` alone: a note has to come out exactly where a
    // sixteenth grid would have put it, bit for bit.
    std::mt19937 rng (6401);
    std::uniform_real_distribution<double> position (0.0, 32.0);
    std::uniform_real_distribution<double> length (0.05, 2.0);
    std::uniform_int_distribution<int> pitch (0, 127);

    std::vector<TimebaseNote> played;
    for (int i = 0; i < 300; ++i)
        played.push_back (note (position (rng), length (rng), pitch (rng)));

    const double unusable[] = { 0.0, -1.0, -0.25,
                                std::numeric_limits<double>::quiet_NaN(),
                                std::numeric_limits<double>::infinity(),
                                -std::numeric_limits<double>::infinity() };

    for (double grid : unusable)
        for (int which = 0; which < 3; ++which)
            for (double strength : { 0.4, 1.0 })
            {
                auto asked = straight (grid, strength);
                asked.target = (Quantise::Target) which;

                auto sixteenth = asked;
                sixteenth.grid = 0.25;

                auto a = played, b = played;
                const auto ra = Quantise::apply (a, asked);
                const auto rb = Quantise::apply (b, sixteenth);

                check (a.size() == b.size(), "an unusable grid changed the note count");
                check (ra.moved == rb.moved && ra.dropped == rb.dropped
                       && ra.trimmed == rb.trimmed && ra.held == rb.held,
                       "an unusable grid reported something other than a sixteenth would");

                for (size_t i = 0; i < a.size() && i < b.size(); ++i)
                {
                    checkExact (a[i].start, b[i].start, "an unusable grid did not place a start like a sixteenth");
                    checkExact (a[i].length, b[i].length, "an unusable grid did not place a length like a sixteenth");
                }
            }
}

static void aNotePastTheFileLimitIsLeftWhereItIsEvenOffTheGrid()
{
    // `aNotePastWhatAFileCouldHoldIsLeftWhereItIs` above could not fail.
    // Every position it tries, 1e15, 1e19, -1e19 and 1e300, is an exact
    // multiple of every grid it tries them against, so the grid point nearest
    // each of them IS the position, and the check that the guard left it alone
    // passes identically whether the guard is there or not. Removing the
    // `kMaxBeats` test from `nearestGridBeat` altogether passed the whole
    // suite because of it.
    //
    // The two guards in that function are not the same guard. The second one,
    // on the pair count, exists to stop the signed arithmetic overflowing and
    // only fires when the grid is fine enough relative to the position; this
    // one exists because a position past what a file could hold is a fault
    // upstream and should be left where it is to be seen. `kMaxBeats` is about
    // 280 thousand beats, which a coarse grid reaches with the pair count
    // nowhere near its own limit, so each guard has a range the other does not
    // cover and the off-grid positions here are what separates them.
    for (double multiple : { 1.5, 4.0, 1000.0 })
        for (double grid : { 1.0, 2.0, 8.0, 64.0 })
            for (double sign : { 1.0, -1.0 })
            {
                // Deliberately not a multiple of any grid under test.
                const double beat = sign * (Quantise::kMaxBeats * multiple + 0.4583333333);

                auto o = straight (grid);
                o.swing = 0.62;

                check (std::abs (beat) > Quantise::kMaxBeats,
                       "the position this check is about is inside the limit, so it proves nothing");
                check (std::abs (beat / (grid * 2.0)) < Quantise::kMaxPairIndex,
                       "the pair guard fires here too, so this would not isolate the file limit");

                checkExact (Quantise::place (beat, o), beat,
                            "a note past what a file could hold was moved onto the grid");
            }
}

static void theOverlapPassAnswersForAnIndexItsBeforePictureLacks()
{
    // The header states this as a contract: an index the before picture does
    // not have answers no, "which means a caller that passes a shorter picture
    // than it has notes gets everything resolved. That is the useful answer for
    // a caller resolving a set it has just built." Nothing checked it, so
    // removing either bounds test read past the end of the vector and the
    // whole sanitized suite still passed, because `apply` always passes a
    // picture exactly as long as the notes.
    {
        // Two notes of one pitch on the same onset, with no before picture at
        // all: both are new, so the pair is this pass's to resolve and the
        // audible one has to survive.
        std::vector<TimebaseNote> notes { note (4.0, 0.25, 60), note (4.0, 2.0, 60) };
        const std::vector<TimebaseNote> before;
        Quantise::Result result;
        Quantise::resolveOverlaps (notes, before, result);

        check (notes.size() == 1, "an onset with no before picture was not resolved");
        if (notes.size() == 1)
            checkExact (notes[0].length, 2.0, "the audible note was not the one kept");
        check (result.dropped == 1, "the dropped note was not reported");
    }

    {
        // A picture shorter than the notes: the notes it covers keep their
        // inherited overlap, and the ones past its end are all resolved.
        const std::vector<TimebaseNote> before { note (0.0, 2.0, 60), note (1.0, 2.0, 60) };
        std::vector<TimebaseNote> notes { note (0.0, 2.0, 60), note (1.0, 2.0, 60),
                                          note (3.0, 2.0, 70), note (3.5, 2.0, 70) };
        Quantise::Result result;
        Quantise::resolveOverlaps (notes, before, result);

        check (notes.size() == 4, "a note was dropped where only a trim was due");
        for (const auto& n : notes)
            if (n.note == 60 && n.start == 0.0)
                checkExact (n.length, 2.0, "an inherited overlap inside the picture was shortened");
            else if (n.note == 70 && n.start == 3.0)
                checkExact (n.length, 0.5, "an overlap past the end of the picture was not resolved");
    }

    {
        // And the counts are this pass's own. `resolveOverlaps` is public and
        // takes the Result by reference, so it clears the two counts it owns
        // before recounting; without that a caller reusing a Result is told
        // about work twice.
        const std::vector<TimebaseNote> before { note (0.0, 0.5, 60), note (1.0, 2.0, 60) };
        std::vector<TimebaseNote> notes { note (0.0, 2.0, 60), note (1.0, 2.0, 60) };

        Quantise::Result result;
        result.moved = 7;
        result.trimmed = 3;
        Quantise::resolveOverlaps (notes, before, result);

        check (result.moved == 1, "the overlap pass added its count to one it was handed");
        check (result.trimmed == 1, "the overlap pass added its trim count to one it was handed");
    }
}

static void everyPassComesBackInPlayingOrderIncludingItsTies()
{
    // The sweep below asserts the notes come back in ascending order of start
    // and stops there, so the tiebreak in the final sort was never checked:
    // dropping it entirely passed. It happens to be a no-op today, because the
    // sort before it is pitch major and the final one is stable, but that is an
    // accident of the two sorts rather than a property anybody wrote down, and
    // a pattern sorted by start alone comes back with simultaneous notes in
    // whatever order the overlap pass happened to leave them.
    //
    // Quantise is the operation that creates ties: a chord played loosely has
    // every note of it on one grid point afterwards, so this is the ordinary
    // case rather than a corner.
    std::mt19937 rng (6402);
    std::uniform_real_distribution<double> lean (-0.09, 0.09);
    std::uniform_int_distribution<int> pitch (0, 127);

    for (double grid : { 1.0, 0.5, 0.25 })
        for (int round = 0; round < 200; ++round)
        {
            std::vector<TimebaseNote> notes;

            // Four loose chords, so the pass lands several pitches on each of
            // several grid points.
            for (int chord = 0; chord < 4; ++chord)
                for (int voice = 0; voice < 5; ++voice)
                    notes.push_back (note (chord * grid * 2.0 + lean (rng), grid * 0.5,
                                           pitch (rng)));

            auto o = straight (grid);
            const auto result = Quantise::apply (notes, o);
            check (result.moved > 0, "nothing moved, so the order this checks was not produced here");

            int ties = 0;
            for (size_t i = 1; i < notes.size(); ++i)
            {
                check (notes[i - 1].start <= notes[i].start, "the notes came back out of order");

                if (notes[i - 1].start == notes[i].start)
                {
                    // Not strictly ascending: two notes of ONE pitch can share
                    // an onset, where the player struck them inside a tick of
                    // each other and the file already held them as one note.
                    // `aFlamPlayedInsideOneTickSurvives` is where that case is
                    // checked; here it is only allowed for.
                    if (notes[i - 1].note != notes[i].note)
                        ++ties;

                    check (notes[i - 1].note <= notes[i].note,
                           "two notes on one onset came back out of order by pitch");
                }
            }

            check (ties > 0, "no two notes shared an onset, so the tie was not exercised");
        }
}

static void theFloorIsExactlyOneExportTick()
{
    // The shortest note quantise will leave is one export tick, and the reason
    // is `MidiTimebase.h`'s, that "a note on and a note off at the same tick is
    // a note that some studios draw and none of them play". Every check on the
    // floor compares against the constant itself, so halving the constant
    // halves what they demand and passes: the name and the reason stop being
    // true together and nothing says so.
    checkExact (Quantise::kMinLengthBeats * (double) kMidiExportPpq, 1.0,
                "the shortest allowed note is not one export tick");

    // Stated the other way round as well, through the conversion the export
    // itself uses, so the two cannot drift apart by a change to either.
    check (midiTicksFromBeats (Quantise::kMinLengthBeats, kMidiExportPpq) == 1,
                "one shortest note is not one tick to the export");
}

// ---------------------------------------------------------------------------
// Overlaps, and the export the pattern has to survive

static void aDrawnOverlapIsLeftAlone()
{
    // "Quantise cleans up after itself and reaches for nothing else." A piano
    // roll will draw two notes of one pitch on top of each other, and a held
    // note re-struck before it is released is ordinary material: sustained
    // piano, a re-triggered pad, a roll on one drum. A pass that resolves one
    // of those has deleted part of a performance nobody asked it to touch.
    //
    // The first version of this check built the overlapping pair exactly on
    // the grid, so neither note moved and the rule was never actually tested.
    // One of the two is deliberately off the grid here, because the rule that
    // matters is about the overlap having been there before rather than about
    // nothing having moved: under the weaker rule a thousandth of a beat of
    // movement cost the earlier note everything past the later one's onset.
    std::mt19937 rng (1848);
    std::uniform_int_distribution<int> where (0, 40);
    std::uniform_int_distribution<int> extra (1, 8);
    std::uniform_real_distribution<double> nudge (-0.3, 0.3);

    for (int round = 0; round < 3000; ++round)
    {
        const double grid = 0.25;

        // Which of the pair is nudged, and by how much, including the tiny
        // nudge that was the reported failure.
        const double amount = (round % 3 == 0) ? 0.001 : nudge (rng);
        const bool nudgeFirst = (round % 2 == 0);

        const double firstPoint = (double) where (rng) * grid;
        const double secondPoint = firstPoint + (double) extra (rng) * grid;
        const double firstLength = (secondPoint - firstPoint) + (double) extra (rng) * grid;
        const double secondLength = 2.0 * grid;

        const double firstStart = firstPoint + (nudgeFirst ? amount * grid : 0.0);
        const double secondStart = secondPoint + (nudgeFirst ? 0.0 : amount * grid);

        std::vector<TimebaseNote> notes { note (firstStart, firstLength, 60),
                                          note (secondStart, secondLength, 60) };

        auto o = straight (grid);
        o.target = Quantise::Target::starts;
        o.preserveLength = true;

        const auto result = Quantise::apply (notes, o);

        check (result.trimmed == 0, "quantise shortened an overlap that was already there");
        check (result.dropped == 0, "quantise deleted an overlap that was already there");
        check (notes.size() == 2, "quantise changed the note count of an overlap it inherited");

        // Both notes keep their full length: the pair is left exactly as it
        // was drawn, whichever of them the grid moved.
        for (const auto& n : notes)
            checkExact (n.length, std::abs (n.start - firstPoint) < grid * 0.5 ? firstLength : secondLength,
                        "a drawn overlap was shortened by a pass that did not create it");
    }
}

static void anOverlapCostsTheEarlierNoteItsTail()
{
    // The rule `MidiTimebase.h` established and this follows: the earlier note
    // is shortened to where the later one starts. Dropping the later note
    // instead leaves a pattern a file can hold just as well, and loses
    // something that was played, so the two outcomes are told apart here
    // rather than both being accepted as "resolved".
    //
    // The collision has to be one the pass creates, which means the notes must
    // not overlap as played: the first is played early and the second late, so
    // quantising pushes the first's tail into the second's onset. Played the
    // other way round the grid pulls them apart, which is why this is built
    // rather than nudged at random.
    std::mt19937 rng (1911);
    std::uniform_real_distribution<double> lean (0.1, 0.4);
    std::uniform_int_distribution<int> span (1, 4);
    std::uniform_int_distribution<int> start (0, 20);

    for (int round = 0; round < 3000; ++round)
    {
        const double grid = (round % 3 == 0) ? 1.0 : (round % 3 == 1) ? 0.5 : 0.25;

        const double firstPoint = (double) start (rng) * grid;
        const double secondPoint = firstPoint + (double) span (rng) * grid;

        const double early = lean (rng) * grid;    // the first note is ahead of its point
        const double late  = lean (rng) * grid;    // the second is behind its own

        const double firstStart = firstPoint - early;
        const double secondStart = secondPoint + late;

        // Just short of the second note as played, so nothing overlaps until
        // the grid moves them.
        const double firstLength = (secondStart - firstStart) - grid * 0.01;
        const double secondLength = grid * 0.5;

        std::vector<TimebaseNote> notes { note (firstStart, firstLength, 60),
                                          note (secondStart, secondLength, 60) };

        auto o = straight (grid);
        o.preserveLength = true;

        const auto result = Quantise::apply (notes, o);

        check (notes.size() == 2, "an overlap cost a note that could have been shortened instead");
        check (result.dropped == 0, "an overlap dropped a note instead of shortening one");
        check (result.trimmed == 1, "the note that overran the next one was not reported as shortened");

        if (notes.size() == 2)
        {
            checkExact (notes[0].start, firstPoint, "the earlier note did not land on its grid point");
            checkExact (notes[1].start, secondPoint, "the later note did not land on its grid point");
            checkExact (notes[0].start + notes[0].length, notes[1].start,
                        "the earlier note was not shortened to exactly where the later one starts");
            checkExact (notes[1].length, secondLength,
                        "the later note paid for the overlap instead of the earlier one");
        }
    }
}

static void ofTwoNotesOnOnePointTheAudibleOneSurvives()
{
    // The one kept is the one that was audible, which is also what
    // `midiResolveSamePitchOverlaps` does at export. The two have to agree: if
    // quantise kept one of them and the file kept the other, a bounce would
    // not be the pattern that was played back.
    //
    // Both notes are short enough not to reach each other as played, so the
    // collision is one the quantise creates by putting them on one point. Two
    // notes that already overlapped are a different case and are left alone.
    std::mt19937 rng (1963);
    std::uniform_real_distribution<double> lean (0.15, 0.45);
    std::uniform_int_distribution<int> start (0, 20);

    for (int round = 0; round < 3000; ++round)
    {
        const double grid = (round % 2 == 0) ? 0.5 : 0.25;
        const double point = (double) start (rng) * grid;

        const double early = lean (rng) * grid;
        const double late = lean (rng) * grid;

        // The longer note is the later one on half the rounds, so the check
        // cannot pass by keeping whichever came first.
        const bool longerIsLater = (round % 2 == 0);
        const double gap = early + late;
        const double longer = gap * 0.9;
        const double shorter = gap * 0.2;

        std::vector<TimebaseNote> notes
        {
            note (point - early, longerIsLater ? shorter : longer, 60),
            note (point + late,  longerIsLater ? longer : shorter, 60)
        };

        auto o = straight (grid);
        o.preserveLength = true;

        const auto result = Quantise::apply (notes, o);

        check (notes.size() == 1, "two notes quantised onto one point did not become one note");
        check (result.dropped == 1, "the note lost to a collision was not reported as lost");

        if (notes.size() == 1)
        {
            checkExact (notes[0].start, point, "the surviving note is not on the grid point");
            checkExact (notes[0].length, longer,
                        "the shorter of two notes beginning together was kept, so the audible one was thrown away");
        }
    }
}

static void aFlamPlayedInsideOneTickSurvives()
{
    // A double triggered drum, or a flam, is two onsets a few microseconds
    // apart. Played that way they overlap, so they are a drawn overlap and the
    // pass has no business touching them: that was the case the old rule
    // destroyed, and it is still the rule.
    //
    // But "no business touching them" has a limit, and this check used to
    // assert past it. Two onsets inside one tick of each other usually sit on
    // two export ticks, 2814 and 2815, which a file holds as two notes. A full
    // strength pass puts both of them on one grid point, so both on one tick,
    // and a file cannot hold that: the export throws the quieter one away and
    // the bounce is not the pattern that was played. This check generated two
    // thousand such flams on every CI run and asserted that both notes had to
    // survive, which is the behaviour that loses one in the bounce. Measured
    // across 1966 exportable pairs: 1963 of them.
    //
    // So the question each flam is asked here is the one that matters, which
    // is what the file ends up holding, and not how many notes are in the
    // vector.
    const double tick = Quantise::kMinLengthBeats;

    {
        // Left alone: the two onsets are not moved at all, because only the
        // ends are being quantised. Whatever the file made of this pair before
        // the pass it makes of it afterwards.
        std::vector<TimebaseNote> notes { note (3.37, 0.5, 60), note (3.37 + 0.4 * tick, 0.5, 60) };
        const auto before = notes;

        auto o = straight (0.25);
        o.target = Quantise::Target::ends;

        const auto result = Quantise::apply (notes, o);

        check (notes.size() == 2, "an ends only pass lost a strike of a flam it never moved");
        check (result.dropped == 0, "an ends only pass reported a strike of a flam as lost");
        checkExact (notes[0].start, before[0].start, "an ends only pass moved an onset");
    }

    {
        // Left alone: the two onsets were already one onset to the file, so
        // nothing this pass does makes them one and the pair is the player's
        // to keep. 2880 ticks is beat 3 exactly, and three tenths of a tick
        // either side of it rounds to the same tick.
        const double onTheTick = 2880.0 / (double) kMidiExportPpq;
        std::vector<TimebaseNote> notes { note (onTheTick, 0.5, 60),
                                          note (onTheTick + 0.3 * tick, 0.5, 60) };

        check (midiTicksFromBeats (notes[0].start, kMidiExportPpq)
               == midiTicksFromBeats (notes[1].start, kMidiExportPpq),
               "this pair is not on one tick, so it does not check what it says it does");

        auto o = straight (0.25, 0.8);
        const auto result = Quantise::apply (notes, o);

        check (notes.size() == 2, "a flam the file already held as one onset lost a strike");
        check (result.dropped == 0, "a flam the file already held as one onset was reported as a loss");
    }

    {
        // Resolved: two onsets the file held as two, put on one grid point and
        // therefore on one tick by this pass. One of them is going whatever
        // happens; the only question is whether it goes here, counted, with
        // the audible one kept, or silently in the bounce.
        std::vector<TimebaseNote> notes { note (2.9318723608438506, 0.25, 105),
                                          note (2.9315667326547650, 2.0, 105) };

        int droppedByInput = 0;
        midiNotesToTicks (notes, kMidiExportPpq, &droppedByInput);
        check (droppedByInput == 0, "this pair was not exportable to begin with");

        auto o = straight (0.5);
        const auto result = Quantise::apply (notes, o);

        check (notes.size() == 1, "two onsets this pass put on one tick were both left for the export");
        check (result.dropped == 1, "the strike this pass lost was not reported");
        if (notes.size() == 1)
            checkExact (notes[0].length, 2.0, "the strike kept was not the audible one");
    }

    // And the sweep, asking the only question that matters of every flam: a
    // pass must never leave the file a note to throw away that it did not have
    // to throw away before.
    std::mt19937 rng (2048);
    std::uniform_real_distribution<double> fraction (0.01, 0.98);
    std::uniform_real_distribution<double> position (0.0, 24.0);

    int survived = 0, resolved = 0;

    for (int round = 0; round < 2000; ++round)
    {
        const double first = position (rng);
        const double gap = fraction (rng) * tick;

        std::vector<TimebaseNote> notes { note (first, 0.5, 60),
                                          note (first + gap, 0.5, 60) };

        int droppedByInput = 0;
        midiNotesToTicks (notes, kMidiExportPpq, &droppedByInput);

        auto o = straight (0.25);
        o.target = (round % 2 == 0) ? Quantise::Target::ends : Quantise::Target::starts;

        const auto result = Quantise::apply (notes, o);

        check (notes.size() + (size_t) result.dropped == 2,
               "the dropped count does not account for the strike that went missing");

        int droppedByExport = 0;
        midiNotesToTicks (notes, kMidiExportPpq, &droppedByExport);

        check (droppedByExport <= droppedByInput,
               "a quantised flam left the export a note to throw away that it did not have before");

        if (notes.size() == 2)
            ++survived;
        else
            ++resolved;
    }

    // Both outcomes have to occur, or the sweep is only checking one of them.
    check (survived > 0, "no flam survived the sweep at all");
    check (resolved > 0, "no flam was resolved in the sweep, so the new rule was never reached");
}

static void twoOnsetsBroughtInsideOneTickBecomeOneNote()
{
    // The other half of it: when the pass itself brings two onsets within a
    // tick of each other, they are one onset, and of the two the one kept is
    // the one that was audible. That is this project's decision rather than
    // anybody's standard, because a tick is the finest position it keeps and
    // two strikes half a millisecond apart are one strike. The alternative is
    // a note nobody can see or select.
    //
    // Checked in both directions, because which note survives is the whole of
    // what makes this safe and an audit found the version that got it wrong.
    // A test where the longer note also happens to be the one sorted first
    // cannot tell the rule from "whichever came first wins", so the two cases
    // here differ only in which of the pair is the long one.
    //
    // Built so the gap is small and not zero, and so that the two onsets were
    // more than a tick apart to start with, which is what "brought together"
    // means: a pair that was already inside a tick is a flam somebody played
    // and is left alone. One note sits on the grid, the other is a tick and a
    // half late, and a half strength pass moves it to three quarters of a tick
    // away. Lengths are kept well clear of a tick so that the minimum length
    // rule is not what decides the comparison: see the sub-tick case below.
    const double tick = Quantise::kMinLengthBeats;
    const double point = 2.0;
    const double late = point + tick * 1.5;

    struct Case
    {
        double earlyLength;
        double lateLength;
        double survivor;
        const char* what;
    };

    // The survivor is the longer of the two, at its own onset as the pass left
    // it, whichever of the two that is. The note on the grid does not move at
    // all; the late one is drawn from a tick and a half out to three quarters
    // of a tick out, which is the gap that makes the two one onset.
    const double lateAfter = point + tick * 0.75;

    const Case cases[] =
    {
        { 0.5,  0.125, point,     "the long note on the grid did not survive a short one brought onto it" },
        { 0.125, 0.5,  lateAfter, "the long note brought onto the grid lost to a short one already there" },

        // Of two equally long notes the earlier is the one kept, which is the
        // tie `MidiTimebase.h` breaks the same way: it sorts longest first and
        // keeps the first of equals. Worth a case of its own because a
        // comparison written as >= rather than > passes everything else in
        // this file and quietly moves the survivor by a fraction of a tick.
        { 0.5,  0.5,   point,     "of two equally long notes brought together the later one was kept" },
    };

    for (const auto& c : cases)
    {
        std::vector<TimebaseNote> notes { note (point, c.earlyLength, 60),
                                          note (late, c.lateLength, 60) };

        auto o = straight (0.25, 0.5);
        o.preserveLength = true;

        const auto result = Quantise::apply (notes, o);

        check (notes.size() == 1, "two onsets the pass brought inside one tick did not become one note");
        check (result.dropped == 1, "the onset lost inside a tick was not reported as lost");

        if (notes.size() == 1)
        {
            checkExact (notes[0].start, c.survivor, c.what);

            // And it is the whole note that survives, not an onset with the
            // other note's length on it.
            checkExact (notes[0].length, std::max (c.earlyLength, c.lateLength),
                        "the surviving note did not keep its own length");
        }

        // And whatever the pass leaves, the file holds it: the point of
        // resolving this here rather than at export is that the export has
        // nothing left to repair.
        int droppedByExport = 0;
        midiNotesToTicks (notes, kMidiExportPpq, &droppedByExport);
        check (droppedByExport == 0, "the export still had to throw away an onset");
    }

    // A note the pass did not move keeps exactly the length it was played
    // with, deliberately, while one that moved has its length brought up to a
    // tick. So for a pair that was already shorter than a tick, the
    // comparison is between a clamped length and an unclamped one and the
    // musically longer note is not necessarily the one kept. Pinned rather
    // than argued, and harmless: nothing in the studio can make a note that
    // short. Drawing and recording floor a length at a sixty-fourth of a beat,
    // which is fifteen ticks, MIDI import at one tick, and the project file at
    // a two hundred and fifty sixth, which is just under four.
    {
        std::vector<TimebaseNote> notes { note (point, tick * 0.5, 60),
                                          note (late, tick * 0.3, 60) };

        auto o = straight (0.25, 0.5);
        o.preserveLength = true;

        const auto result = Quantise::apply (notes, o);

        check (notes.size() == 1, "two sub-tick onsets brought inside one tick did not become one note");
        check (result.dropped == 1, "the sub-tick onset lost was not reported as lost");

        if (notes.size() == 1)
            checkExact (notes[0].length, tick,
                        "a surviving sub-tick note was left shorter than a tick");
    }
}

static void theAudibleNoteSurvivesAnArtefactStruckJustBeforeIt()
{
    // The regression for what the third audit round found, which is the one
    // fault in this file that would have deleted somebody's performance.
    //
    // A sub-tick artefact a tick and a half before a two beat bass note of the
    // same pitch is ordinary material: a double triggered pad, a noisy input,
    // a controller that sends a stray note on. At eighty per cent strength,
    // which is the setting the piano roll's own menu offers as the one that
    // keeps the feel, the artefact is drawn to within a third of a tick of the
    // bass note and the two become one onset. The pass used to keep whichever
    // of the two was sorted later, which here is the bass note's turn to be
    // dropped: it kept a sixty-fourth of a beat at velocity 0.10 and threw
    // away two beats at 0.95.
    //
    // `MidiTimebase.h` resolves the identical pair by keeping the longer, so
    // the old rule also left the edit and the bounce disagreeing about which
    // of the two was the note.
    std::vector<TimebaseNote> notes { note (1.9984375, 0.015625, 40, 0.10f),
                                      note (2.0,       2.0,      40, 0.95f) };

    auto o = straight (1.0, 0.8);

    const auto result = Quantise::apply (notes, o);

    check (notes.size() == 1, "the artefact and the note it sat on did not become one note");
    check (result.dropped == 1, "the artefact was not reported as lost");

    if (notes.size() == 1)
    {
        checkExact (notes[0].length, 2.0, "the two beat note was the one thrown away");
        checkExact (notes[0].start, 2.0, "the surviving note did not keep its own onset");
        check (std::abs ((double) notes[0].velocity - 0.95) < 1.0e-6,
               "the surviving note is not the one that was played loud");
    }

    // Nothing was asked of the note that survived, so nothing is reported
    // against it.
    check (result.moved == 0, "a note that did not move was counted as moved");
}

static void theOverlapPassOnItsOwnKeepsItsContract()
{
    // resolveOverlaps is public and documented, so it is checked directly
    // rather than only through apply. Its contract is the "before" picture: a
    // pair that overlapped then is left alone, a pair that did not is
    // resolved, and the counts describe what changed rather than what was
    // attempted.
    {
        // Overlapped before, so untouched, even though both notes also overlap
        // now.
        std::vector<TimebaseNote> before { note (0.0, 2.0, 60), note (1.0, 2.0, 60) };
        auto notes = before;
        Quantise::Result result;
        Quantise::resolveOverlaps (notes, before, result);

        check (notes.size() == 2, "the overlap pass dropped a note from an overlap it inherited");
        check (result.trimmed == 0 && result.dropped == 0 && result.moved == 0,
               "the overlap pass reported work on an overlap it inherited");
        checkExact (notes[0].length, 2.0, "the overlap pass shortened an overlap it inherited");
    }

    {
        // Did not overlap before, and does now, so the earlier note is
        // shortened and that is reported.
        const std::vector<TimebaseNote> before { note (0.0, 0.5, 60), note (1.0, 2.0, 60) };
        std::vector<TimebaseNote> notes { note (0.0, 2.0, 60), note (1.0, 2.0, 60) };
        Quantise::Result result;
        Quantise::resolveOverlaps (notes, before, result);

        check (notes.size() == 2, "the overlap pass dropped a note it could have shortened");
        check (result.trimmed == 1, "the overlap pass did not report the note it shortened");
        check (result.moved == 1, "the overlap pass did not report the note it changed");
        checkExact (notes[0].length, 1.0, "the earlier note was not shortened to the later one's start");
    }

    {
        // Two notes that merely abut did not overlap, in either picture.
        const std::vector<TimebaseNote> before { note (0.0, 1.0, 60), note (1.0, 1.0, 60) };
        auto notes = before;
        Quantise::Result result;
        Quantise::resolveOverlaps (notes, before, result);

        check (result.trimmed == 0 && result.dropped == 0,
               "two notes that only touch were treated as an overlap");
    }
}

static void notesThatOnlyTouchAreNotReportedAsTrimmed()
{
    // A legato line quantises to notes whose ends land exactly on the next
    // note's start, which is the ordinary case rather than an overlap. The
    // counts are all the caller has to tell somebody what the pass did, so a
    // tidy up that is reported and did not happen is the same class of fault
    // as one that happened and was not reported.
    std::mt19937 rng (2112);
    std::uniform_real_distribution<double> nudge (-0.3, 0.3);
    std::uniform_int_distribution<int> start (0, 20);
    std::uniform_int_distribution<int> span (1, 4);

    for (int round = 0; round < 2000; ++round)
    {
        const double grid = (round % 2 == 0) ? 0.5 : 0.25;
        const double firstPoint = (double) start (rng) * grid;
        const double gap = (double) span (rng) * grid;

        // Exactly long enough to reach the second note's point, and no longer.
        std::vector<TimebaseNote> notes { note (firstPoint + nudge (rng) * grid, gap, 60),
                                          note (firstPoint + gap + nudge (rng) * grid, grid, 60) };

        auto o = straight (grid);
        o.preserveLength = true;

        const auto result = Quantise::apply (notes, o);

        check (result.trimmed == 0, "two notes that only touch were reported as trimmed");
        check (result.dropped == 0, "two notes that only touch cost one of themselves");
        check (notes.size() == 2, "two notes that only touch did not both survive");

        if (notes.size() == 2)
            checkExact (notes[0].length, gap,
                        "a note that only reached the next note's start was shortened anyway");
    }
}

static void nothingOverlapsThatDidNotOverlapBefore()
{
    // The invariant the whole overlap rule is for, and the one thing nothing
    // was asserting. Quantise may leave an overlap it inherited, and it may
    // not create one, because a pattern that holds an overlap of one pitch
    // plays differently from the way it bounces: the engine sends one note off
    // per pitch, so the earlier note's note off silences the later note, while
    // the export resolves the pair and keeps the later note whole. Playback
    // disagreeing with the bounce is the worst kind of fault this studio can
    // have.
    //
    // Chains of three or more notes on one pitch, with an inherited overlap
    // among them, because that is what breaks a rule that only ever compares
    // neighbours: the inherited pair is skipped, and it then stands between
    // two notes the pass has just brought into collision.
    std::mt19937 rng (5150);
    std::uniform_real_distribution<double> step (0.1, 1.4);
    std::uniform_real_distribution<double> length (0.1, 2.8);

    const double grids[] = { 1.0, 0.5, 0.25, 1.0 / 3.0 };

    auto overlaps = [] (const TimebaseNote& a, const TimebaseNote& b)
    {
        return a.note == b.note
            && a.start < b.start + b.length
            && b.start < a.start + a.length;
    };

    // An overlap has to be matched back to the exact pair of notes it came
    // from, and the only way to do that is to tag each note going in. The
    // velocity is the tag: `apply` carries it across untouched, and powers of
    // two over 128 compare exactly, so a note coming out can be identified
    // with certainty rather than by assuming nothing reordered.
    //
    // The first version of this check asked instead whether *any* pair in the
    // before picture overlapped, which is a different and far weaker
    // statement. An audit measured what that cost: 19749 of these 20000 rounds
    // contain some inherited overlap, so the assertion passed without looking
    // at the pair in question 98.7 per cent of the time, and restoring the
    // neighbours-only scan the invariant was written to catch produced zero
    // failures here. It could not tell the fixed code from the broken code.
    auto tagOf = [] (const TimebaseNote& n) { return (size_t) std::lround ((double) n.velocity * 128.0) - 1; };

    // An overlap shallower than this is floating point noise rather than a
    // pattern that plays differently from the way it bounces. A trim writes
    // `length = laterStart - earlierStart` and the test then evaluates
    // `start + length`, which is not guaranteed to land back on the later
    // start: measured, 232 of 200000 rounds finish a few ulp over, worst case
    // 4.4e-16 beats. A nanobeat is half a nanosecond at 120 bpm, which is
    // eleven orders of magnitude under one export tick, so nothing this
    // shallow can reach a file, a sample or an ear. Stated as a tolerance
    // rather than left as an exact comparison that would be either flaky or
    // quietly vacuous.
    const double shallowest = 1.0e-9;

    auto overlapDepth = [] (const TimebaseNote& a, const TimebaseNote& b)
    {
        if (a.note != b.note)
            return 0.0;

        return std::min (a.start + a.length, b.start + b.length) - std::max (a.start, b.start);
    };

    for (int round = 0; round < 20000; ++round)
    {
        std::vector<TimebaseNote> notes;
        const int count = 3 + (round % 6);
        double where = 0.3;
        for (int i = 0; i < count; ++i)
        {
            notes.push_back (note (where, length (rng), 60, (float) (i + 1) / 128.0f));
            where += step (rng);
        }

        const auto before = notes;

        Quantise::Options o;
        o.grid = grids[(size_t) (round % 4)];
        o.swing = (round % 3 == 0) ? 0.58 : 0.5;
        o.target = (Quantise::Target) (round % 3);
        o.preserveLength = (round % 2 == 0);

        Quantise::apply (notes, o);

        for (size_t i = 0; i < notes.size(); ++i)
            for (size_t j = i + 1; j < notes.size(); ++j)
            {
                if (overlapDepth (notes[i], notes[j]) <= shallowest)
                    continue;

                // It overlaps now, so these two notes have to have overlapped
                // before. Which two they are comes off their tags, so this
                // asks about the pair in hand and not about the pattern in
                // general.
                const size_t a = tagOf (notes[i]);
                const size_t b = tagOf (notes[j]);

                const bool known = a < before.size() && b < before.size();
                check (known, "a note came out carrying a tag that did not go in");

                if (! known)
                    continue;

                check (overlaps (before[a], before[b]),
                       "quantise left an overlap of one pitch that it created itself");
            }

        // And whatever it leaves, the file holds the same thing, so a bounce
        // cannot come out as a different pattern.
        int droppedByExport = 0;
        midiNotesToTicks (notes, kMidiExportPpq, &droppedByExport);
        check (droppedByExport == 0, "the export had to throw away a note quantise had left");
    }

    // The case the audit found, exactly. The first and third notes do not
    // overlap as played; the pass pushes the first note's end from 2.6 to 3.0,
    // which reaches into the third; and the second note sits between them in
    // the sorted order with an inherited overlap of its own, which is what a
    // neighbours-only rule never looks past.
    {
        std::vector<TimebaseNote> found { note (0.0, 2.6, 60),
                                          note (2.0, 0.3, 60),
                                          note (2.8, 0.8, 60) };

        auto o = straight (1.0);
        o.target = Quantise::Target::ends;

        Quantise::apply (found, o);

        for (size_t i = 0; i < found.size(); ++i)
            for (size_t j = i + 1; j < found.size(); ++j)
                if (found[i].note == found[j].note
                    && found[i].start < found[j].start + found[j].length
                    && found[j].start < found[i].start + found[i].length)
                {
                    const bool inherited = (found[i].start <= 2.0 && found[j].start <= 2.0);
                    check (inherited, "the overlap the audit found is being created again");
                }
    }
}

static void aNoteIsNotQuantisedOutOfItsOwnClip()
{
    // A note whose onset is outside the clip's window is in the pattern, drawn
    // in the roll, and silent: the engine and the export both take only the
    // notes whose onset is inside it. So the last sixteenth of a bar, pushed
    // onto the bar line by a quantise to the beat, disappears. It is held
    // where it was played instead.
    {
        // The back edge: one bar of sixteenths in a one bar clip, quantised to
        // the beat. The sixteenth at 3.75 would land on 4.0, which is the end
        // of the window.
        std::vector<TimebaseNote> notes;
        for (int i = 0; i < 16; ++i)
            notes.push_back (note (i * 0.25, 0.2, 60 + i));

        auto o = straight (1.0);
        o.windowStart = 0.0;
        o.windowEnd = 4.0;

        const auto result = Quantise::apply (notes, o);

        check (result.held == 1, "the note the clip would have silenced was not held back");

        int audible = 0;
        for (const auto& n : notes)
            if (n.start >= o.windowStart && n.start < o.windowEnd)
                ++audible;

        check (audible == (int) notes.size(), "a note was quantised out of the end of its clip");

        for (const auto& n : notes)
            if (n.note == 75)
                checkExact (n.start, 3.75, "the held note did not stay where it was played");
    }

    {
        // The front edge, which is reachable once the clip's left edge has
        // been dragged: the window then starts part way into the pattern. The
        // note at pattern beat 2.0 is exactly between the bar lines at 0 and
        // 4, and a tie goes to the earlier one, so it would land at 0.0, which
        // is outside a window that starts at 2.0.
        std::vector<TimebaseNote> notes { note (2.0, 0.5, 60) };

        auto o = straight (4.0);
        o.windowStart = 2.0;
        o.windowEnd = 4.0;

        const auto result = Quantise::apply (notes, o);

        check (result.held == 1, "the note the clip's front edge would have silenced was not held back");
        checkExact (notes[0].start, 2.0, "a note was quantised out of the front of its clip");
    }

    {
        // A note already outside the window is hidden whatever happens to it,
        // so it is not protected, and a window the caller does not know about
        // holds nothing back.
        std::vector<TimebaseNote> notes { note (6.1, 0.5, 60) };

        auto o = straight (1.0);
        o.windowStart = 0.0;
        o.windowEnd = 4.0;

        const auto result = Quantise::apply (notes, o);
        check (result.held == 0, "a note that was already silent was held back");
        checkClose (notes[0].start, 6.0, 1.0e-12, "a note outside the window was not quantised");

        std::vector<TimebaseNote> unbounded { note (3.9, 0.5, 60) };
        auto none = straight (1.0);
        const auto second = Quantise::apply (unbounded, none);
        check (second.held == 0, "something was held back with no window given");
        checkClose (unbounded[0].start, 4.0, 1.0e-12, "a note was held back with no window given");
    }
}

static void anImpossiblyFineGridIsNotUndefinedBehaviour()
{
    // The pair index the grid search counts with overflows on the beat divided
    // by the pair, not on the beat, so an ordinary position with a small
    // enough grid reaches it. Nothing in the studio asks for a grid like this,
    // and the function is public, and on a release build the overflow is an
    // arbitrary answer rather than a stop.
    for (double grid : { 1.0e-20, 1.0e-14, 1.0e-9 })
    {
        auto o = straight (grid);
        const double placed = Quantise::place (1000.0, o);
        check (std::isfinite (placed), "an impossibly fine grid gave back something that is not a number");
    }
}

static void aQuantisedPatternExportsAsItself()
{
    std::mt19937 rng (31415);
    std::uniform_real_distribution<double> position (0.0, 32.0);
    std::uniform_real_distribution<double> length (0.01, 2.0);
    std::uniform_int_distribution<int> pitch (36, 48);          // few pitches, so collisions are common
    std::uniform_int_distribution<int> howMany (2, 40);

    for (int pattern = 0; pattern < 2000; ++pattern)
    {
        // A pattern the export was already happy with, so that anything it
        // has to repair afterwards was created by the quantise. Notes of one
        // pitch are laid out in order and trimmed so none overlaps the next,
        // which is what playing a part in gives you.
        std::vector<TimebaseNote> notes;
        const int count = howMany (rng);

        for (int p = 36; p <= 48; ++p)
        {
            double where = position (rng) * 0.1;
            for (int i = 0; i < count / 4 + 1; ++i)
            {
                const double gap = 0.05 + length (rng);
                const double len = std::min (length (rng), gap * 0.9);
                notes.push_back (note (where, len, p));
                where += gap;
            }
        }

        int droppedByInput = 0;
        midiNotesToTicks (notes, kMidiExportPpq, &droppedByInput);
        check (droppedByInput == 0, "the test's own material was not exportable to begin with");

        auto o = straight ((pattern % 3 == 0) ? 1.0 : (pattern % 3 == 1) ? 0.5 : 0.25);
        o.target = (pattern % 2 == 0) ? Quantise::Target::starts : Quantise::Target::both;
        o.swing = (pattern % 5 == 0) ? 0.58 : 0.5;

        const auto before = notes.size();
        const auto result = Quantise::apply (notes, o);

        check (notes.size() + (size_t) result.dropped == before,
               "the dropped count does not account for the notes that went missing");

        // Nothing of one pitch may overlap anything else of that pitch.
        for (size_t i = 0; i < notes.size(); ++i)
            for (size_t j = i + 1; j < notes.size(); ++j)
                if (notes[i].note == notes[j].note)
                {
                    const auto& first = notes[i].start <= notes[j].start ? notes[i] : notes[j];
                    const auto& second = notes[i].start <= notes[j].start ? notes[j] : notes[i];
                    check (first.start + first.length <= second.start + 1.0e-12,
                           "two notes of one pitch overlap after quantising");
                }

        // In playing order, which is what a roll and a file both want.
        for (size_t i = 1; i < notes.size(); ++i)
            check (notes[i - 1].start <= notes[i].start, "the notes came back out of order");

        // And the file holds exactly this: nothing left for the export to
        // throw away.
        int droppedByExport = 0;
        const auto ticks = midiNotesToTicks (notes, kMidiExportPpq, &droppedByExport);
        check (droppedByExport == 0,
               "exporting a quantised pattern still had to throw a note away");
        check (ticks.size() == notes.size(), "the export changed the note count");

        for (const auto& t : ticks)
            check (t.endTick > t.startTick, "a quantised note exported with no length");
    }
}

static void everythingSurvivesAnythingAskedOfIt()
{
    // Thousands of randomised patterns against randomised options, including
    // nonsense ones, asserting only the invariants. This is the pass that has
    // found the most elsewhere in this project.
    std::mt19937 rng (27182);
    std::uniform_real_distribution<double> position (-1.0, 40.0);
    std::uniform_real_distribution<double> length (-0.1, 4.0);
    std::uniform_real_distribution<double> unit (-0.5, 1.5);
    std::uniform_int_distribution<int> pitch (0, 127);
    std::uniform_int_distribution<int> howMany (0, 30);
    std::uniform_int_distribution<int> which (0, 2);
    std::uniform_int_distribution<int> oddity (0, 24);

    const double grids[] = { 1.0, 0.5, 0.25, 1.0 / 3.0, 0.125, 1.0 / 12.0, 0.0, -1.0 };
    const double infinity = std::numeric_limits<double>::infinity();
    const double notANumber = std::numeric_limits<double>::quiet_NaN();

    for (int round = 0; round < 6000; ++round)
    {
        std::vector<TimebaseNote> notes;
        const int count = howMany (rng);
        for (int i = 0; i < count; ++i)
        {
            // A positive length shorter than a tick is a separate case, and
            // it is the one case where an untouched note legitimately comes
            // out under the floor, so it is kept out of this sweep and
            // checked on its own in bothEndsOnTheGridStillLeavesANoteToPlay.
            double len = length (rng);
            if (len > 0.0 && len < Quantise::kMinLengthBeats)
                len = Quantise::kMinLengthBeats;

            auto n = note (position (rng), len, pitch (rng));

            // A position that is not a number is a fault somewhere else, and
            // the one thing it must not be allowed to become is a comparison
            // that is not an ordering: the overlap pass sorts by start and by
            // length, and a sort whose comparator lies about its own operands
            // is free to walk off the end of the vector. One note in five
            // carries something a sort cannot order.
            switch (oddity (rng))
            {
                case 0:  n.start  = notANumber; break;
                case 1:  n.length = notANumber; break;
                case 2:  n.start  = infinity; break;
                case 3:  n.length = -infinity; break;
                case 4:  n.length = 0.0; break;

                // Far enough out that the pair index the grid search counts
                // with overflows its own type, which is undefined behaviour
                // rather than a wrong answer, and which the sanitizers here
                // are the only thing that would say so. `MidiTimebase.h` caps
                // its tick arithmetic for the same reason.
                case 5:  n.start = 1.0e19; break;
                case 6:  n.start = -1.0e19; break;
                default: break;
            }

            notes.push_back (n);
        }

        Quantise::Options o;
        o.grid = grids[(size_t) (round % 8)];
        o.strength = unit (rng);
        o.swing = unit (rng);
        o.range = unit (rng);
        o.target = (Quantise::Target) which (rng);
        o.gate = (Quantise::Gate) which (rng);
        o.preserveLength = (round % 2 == 0);

        const auto before = notes.size();
        const auto result = Quantise::apply (notes, o);

        check (notes.size() <= before, "quantising invented a note");
        check (result.dropped >= 0 && result.moved >= 0 && result.trimmed >= 0,
               "a count came back negative");

        for (const auto& n : notes)
        {
            check (std::isfinite (n.start) && std::isfinite (n.length),
                   "a note came out with a position that is not a number");
            check (n.start >= 0.0, "a note came out before the start of the clip");
            check (n.length >= Quantise::kMinLengthBeats,
                   "a note came out shorter than a tick, which is a note nothing plays");
            check (n.note >= 0 && n.note <= 127, "a pitch left the MIDI range");
        }

        // Playing order, once anything has moved. A pass that moved nothing
        // does not even reorder, which is the point of the early return.
        if (result.moved > 0)
            for (size_t i = 1; i < notes.size(); ++i)
                check (notes[i - 1].start <= notes[i].start, "the notes came back out of order");
    }
}

static void theGateDecidesWhichNotesMoveAndNothingElse()
{
    // Every other check on the gate calls `place` directly. This one goes
    // through `apply`, because that is where the gate meets lengths, counts
    // and the overlap pass, and a gate that is right on its own and wrong
    // there is still a gate that does the wrong thing to a pattern.
    std::mt19937 rng (3141);
    std::uniform_real_distribution<double> lean (0.05, 0.45);
    std::uniform_int_distribution<int> start (0, 20);

    for (int round = 0; round < 4000; ++round)
    {
        const double grid = (round % 2 == 0) ? 0.5 : 0.25;
        const double range = 0.2 + (round % 4) * 0.2;
        const double tolerance = range * grid * 0.5;

        // One note comfortably inside the window and one comfortably outside,
        // on different pitches so that nothing collides and the only thing
        // being measured is which of them the gate let through.
        //
        // The outside one has to stay nearer its own grid point than the next
        // one, or the point it is measured against is not the point it would
        // quantise to. That is the mistake this construction was written with
        // the first time, and it reads as the gate being wrong.
        const double near = (double) start (rng) * grid + tolerance * 0.5;
        const double outside = tolerance + (grid * 0.5 - tolerance) * lean (rng) * 2.0;
        const double far = (double) (start (rng) + 40) * grid + outside;

        std::vector<TimebaseNote> notes { note (near, grid, 60), note (far, grid, 64) };

        auto include = straight (grid);
        include.gate = Quantise::Gate::include;
        include.range = range;
        include.preserveLength = true;

        auto exclude = include;
        exclude.gate = Quantise::Gate::exclude;

        auto a = notes;
        const auto byInclude = Quantise::apply (a, include);
        auto b = notes;
        const auto byExclude = Quantise::apply (b, exclude);

        check (byInclude.moved == 1, "Include Within did not move exactly the note inside its window");
        check (byExclude.moved == 1, "Exclude Within did not move exactly the note outside its window");

        for (const auto& n : a)
            if (n.note == 64)
                checkExact (n.start, far, "Include Within moved the note outside its window");
        for (const auto& n : b)
            if (n.note == 60)
                checkExact (n.start, near, "Exclude Within moved the note inside its window");

        check (byInclude.dropped == 0 && byExclude.dropped == 0,
               "a gated pass lost a note with nothing to collide with");
    }
}

static void bothEndsCanBeAskedSeparately()
{
    // The header's one choice somebody could reasonably disagree with: with
    // both ends moving, the gate is asked about each end on its own, so a note
    // can have one end quantised and the other left where it was played. It is
    // what Avid's two separately selectable events mean, and it is written
    // down there, so it is pinned here rather than left to drift.
    const double grid = 1.0;
    const double point = 4.0;

    // The start is a hair off its point and the end is a long way off its own.
    const double started = point + 0.05;
    const double ended = point + 2.0 + 0.4;

    std::vector<TimebaseNote> notes { note (started, ended - started, 60) };

    auto o = straight (grid);
    o.target = Quantise::Target::both;
    o.gate = Quantise::Gate::include;
    o.range = 0.2;            // a tenth of a beat either side

    Quantise::apply (notes, o);

    checkClose (notes[0].start, point, 1.0e-12, "the end being out of range stopped the start quantising");
    checkClose (notes[0].start + notes[0].length, ended, 1.0e-12,
                "an end outside the gate's window was quantised anyway");
}

static void aSettledPatternReportsNothing()
{
    // What the counts are for. An end pushed onto the grid and then trimmed
    // straight back to where it already was has not moved a note, and the
    // piano roll decides from these numbers whether to write an undo step and
    // what to tell somebody the pass did. Reporting the attempt meant pressing
    // Quantise on a settled pattern claimed work on notes it had left exactly
    // as it found them.
    std::mt19937 rng (2718);
    std::uniform_real_distribution<double> position (0.0, 16.0);
    std::uniform_real_distribution<double> length (0.05, 1.2);

    for (int round = 0; round < 400; ++round)
    {
        std::vector<TimebaseNote> notes;
        for (int i = 0; i < 24; ++i)
            notes.push_back (note (position (rng), length (rng), 50 + (i % 3)));

        auto o = straight (0.25);
        o.target = (round % 2 == 0) ? Quantise::Target::ends : Quantise::Target::both;
        o.swing = (round % 3 == 0) ? 0.58 : 0.5;

        // Run it until it settles, then ask it once more.
        std::vector<TimebaseNote> previous;
        for (int pass = 0; pass < 40; ++pass)
        {
            previous = notes;
            Quantise::apply (notes, o);

            bool same = notes.size() == previous.size();
            for (size_t i = 0; same && i < notes.size(); ++i)
                if (notes[i].start != previous[i].start || notes[i].length != previous[i].length)
                    same = false;

            if (same)
                break;
        }

        auto settled = notes;
        const auto result = Quantise::apply (notes, o);

        check (result.moved == 0, "a pass on a settled pattern reported notes it had not moved");
        check (result.trimmed == 0, "a pass on a settled pattern reported notes it had not shortened");
        check (result.dropped == 0, "a pass on a settled pattern reported notes it had not lost");
        check (notes.size() == settled.size(), "a pass on a settled pattern changed the note count");
    }
}

static void repeatedPassesSettleAndSettleDownward()
{
    // The measurement the header cites, rather than a number in a comment with
    // nothing behind it.
    //
    // Quantising ends is not idempotent, and that is structural: an end put on
    // the grid and then trimmed back to where the next note of its pitch
    // begins is no longer on the grid, so a second pass has something to do to
    // it. What has to hold is that it settles, and quickly, because somebody
    // who presses Quantise twice to be sure must not get a third pattern.
    //
    // An earlier version of the overlap rule resolved any pair where either
    // note had moved, and under that rule a gated pass could cascade: a trim
    // moved an end closer to the grid, which brought it inside an include
    // window it had been outside of, which trimmed the note before it, one
    // note per pass. The audit found a line of twenty four notes that took
    // twenty five passes to settle. Resolving only the collisions the pass
    // itself created removed the cascade as well, which is why that case is
    // kept below as a regression rather than as a documented limitation.
    std::mt19937 rng (16180);
    std::uniform_real_distribution<double> position (0.0, 16.0);
    std::uniform_real_distribution<double> length (0.01, 2.5);

    const double grids[] = { 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 };
    const double swings[] = { 0.5, 0.54, 0.58, 0.62, 0.66, 0.71 };

    int worst = 0;

    for (int round = 0; round < 6000; ++round)
    {
        const bool gated = (round % 2 == 0);
        const bool endsOnly = (round % 4 < 2);

        std::vector<TimebaseNote> notes;
        const int pitches = 1 + (round % 6);
        for (int i = 0; i < 24; ++i)
            notes.push_back (note (position (rng), length (rng), 50 + (i % pitches)));

        Quantise::Options o;
        o.grid = grids[(size_t) (round % 6)];
        o.swing = swings[(size_t) ((round / 6) % 6)];
        o.target = endsOnly ? Quantise::Target::ends : Quantise::Target::both;
        o.preserveLength = (round % 8 < 4);
        o.gate = gated ? Quantise::Gate::include : Quantise::Gate::off;
        o.range = 0.5;

        // Whether the material itself carried an overlap of one pitch. It
        // matters for the growth check below: an inherited overlap is never
        // resolved, by design, so the earlier note's end is free to be
        // quantised outward and the pattern legitimately gets longer.
        bool inherited = false;
        for (size_t i = 0; i < notes.size() && ! inherited; ++i)
            for (size_t j = i + 1; j < notes.size() && ! inherited; ++j)
                if (notes[i].note == notes[j].note
                    && notes[i].start < notes[j].start + notes[j].length
                    && notes[j].start < notes[i].start + notes[i].length)
                    inherited = true;

        Quantise::apply (notes, o);

        int passes = 0;
        for (int pass = 1; pass <= 200; ++pass)
        {
            auto next = notes;
            Quantise::apply (next, o);

            bool same = next.size() == notes.size();
            for (size_t i = 0; same && i < next.size(); ++i)
                if (next[i].start != notes[i].start || next[i].length != notes[i].length)
                    same = false;

            // Downward, for an ends only pass over material that did not
            // arrive overlapping. Measured on the total rather than note by
            // note, because the index is not the note: the overlap pass sorts
            // what it returns. Two cases are left out because the growth in
            // them is right rather than wrong: with both ends moving a note
            // can grow because the note after it moved out of the way, and an
            // inherited overlap is never resolved, so nothing trims the end
            // that the grid has just pushed outward.
            if (endsOnly && ! inherited)
            {
                double lengthBefore = 0.0, lengthAfter = 0.0;
                for (const auto& n : notes) lengthBefore += n.length;
                for (const auto& n : next)  lengthAfter += n.length;

                check (lengthAfter <= lengthBefore + 1.0e-9,
                       "a later ends only pass added length to the pattern");
            }

            notes = next;
            if (same)
                break;
            passes = pass;
        }

        check (passes < 200, "repeated passes never settled");
        worst = std::max (worst, passes);
    }

    check (worst <= 1, "a pattern needed more than one further pass to settle");
    std::printf ("    worst over 6000 randomised patterns: %d further pass(es) to settle\n", worst);

    // The audit's own cascade, kept as a regression. Under the rule that
    // resolved any pair where either note had moved this did not settle for
    // three more passes; it settles at once now.
    {
        std::vector<TimebaseNote> found
        {
            note (12.60009974089343, 2.196193780604617, 60),
            note (13.036486417791123, 0.74350140283201738, 60),
            note (13.407968968881287, 2.6283424813882599, 60)
        };

        Quantise::Options o;
        o.grid = 1.0 / 3.0;
        o.target = Quantise::Target::ends;
        o.gate = Quantise::Gate::include;
        o.range = 0.5;

        Quantise::apply (found, o);

        auto again = found;
        const auto second = Quantise::apply (again, o);
        check (second.moved == 0, "the case the audit found still does not settle in one pass");
    }
}

static void aNotePastWhatAFileCouldHoldIsLeftWhereItIs()
{
    // A position far enough out overflows the signed arithmetic the grid
    // search counts pairs with, which is undefined behaviour rather than a
    // wrong answer: on a release build it is an arbitrary note position and
    // nothing says anything. Only reachable from a project file carrying
    // nonsense, which is exactly why it has to be harmless.
    for (double beat : { 1.0e15, 1.0e19, -1.0e19, 1.0e300 })
    {
        for (double grid : { 1.0, 0.25, 1.0 / 24.0 })
        {
            auto o = straight (grid);
            o.swing = 0.62;

            const double placed = Quantise::place (beat, o);
            check (std::isfinite (placed), "a note far out came back as something that is not a number");

            if (std::abs (beat) > Quantise::kMaxBeats)
                checkExact (placed, beat, "a note past what a file could hold was moved anyway");
        }
    }

    // And the one just inside the limit still quantises, so the guard is a
    // limit rather than a hole.
    auto o = straight (1.0);
    const double inside = Quantise::kMaxBeats * 0.5 + 0.25;
    checkClose (Quantise::place (inside, o), std::round (inside), 1.0e-6,
                "a note inside the limit was not quantised");
}

static void theAvidSwingScaleConverts()
{
    // Three points published by two different sources: 0 per cent straight,
    // 100 per cent the third triplet, 300 per cent the offbeat on the next
    // grid point.
    checkClose (Quantise::swingFromAvidPercent (0.0), 0.5, 1.0e-15,
                "Avid's zero per cent is not straight on this scale");
    checkClose (Quantise::swingFromAvidPercent (100.0), 2.0 / 3.0, 1.0e-15,
                "Avid's hundred per cent is not the third triplet on this scale");
    checkClose (Quantise::swingFromAvidPercent (300.0), 1.0, 1.0e-15,
                "Avid's three hundred per cent is not the next grid point");
}

int main()
{
    std::printf ("quantise\n");

    nothingHappensAtNoStrength();
    fullStrengthLandsOnTheGrid();
    strengthIsAPercentageOfTheDistance();
    repeatedPassesCloseInWithoutArriving();
    fullStrengthIsIdempotent();
    closerAtEveryHigherStrength();
    aSettingOutOfRangeBehavesLikeItsBound();

    straightSwingIsNoSwing();
    theOffbeatLandsWhereTheNumberSays();
    belowHalfPullsTheOffbeatEarly();
    downbeatsNeverMoveAtAnySwing();
    theGridIsWhereTheDefinitionPutsIt();
    theNearestPointIsTheNearestOneIncludingTies();
    quantiseAndGrooveAgreeAboutSwing();
    theAvidSwingScaleConverts();

    theGateDecidesWhichNotesMoveAndNothingElse();
    bothEndsCanBeAskedSeparately();
    aSettledPatternReportsNothing();
    repeatedPassesSettleAndSettleDownward();
    aNotePastWhatAFileCouldHoldIsLeftWhereItIs();

    avidsWorkedExamplesComeOutRight();
    theTwoSensesAreComplementary();
    aFullWindowIsNoGateOnAStraightGrid();
    theWindowsOwnEdgeIsInsideIt();
    aNoteOnTheGridIsLeftAloneByEveryGate();

    startsOnlyKeepsEveryLength();
    endsOnlyLeavesEveryStart();
    aFixedEndMeansTheLengthChanges();
    preserveLengthIsRefusedWhenBothEndsMove();
    bothEndsOnTheGridStillLeavesANoteToPlay();

    aDrawnOverlapIsLeftAlone();
    anOverlapCostsTheEarlierNoteItsTail();
    ofTwoNotesOnOnePointTheAudibleOneSurvives();
    aFlamPlayedInsideOneTickSurvives();
    twoOnsetsBroughtInsideOneTickBecomeOneNote();
    theAudibleNoteSurvivesAnArtefactStruckJustBeforeIt();
    theOverlapPassOnItsOwnKeepsItsContract();
    notesThatOnlyTouchAreNotReportedAsTrimmed();

    nothingOverlapsThatDidNotOverlapBefore();
    aNoteIsNotQuantisedOutOfItsOwnClip();
    anImpossiblyFineGridIsNotUndefinedBehaviour();
    aQuantisedPatternExportsAsItself();
    everythingSurvivesAnythingAskedOfIt();

    // What the audit of 2026-12-28 added, kept together so the harness in
    // Research/quantise-mutations.py can switch all of it off and measure
    // which breakages only these catch.
    bothEndsOnTheGridMeansBothEndsOnTheGrid();
    anUnusableGridBehavesLikeASixteenth();
    aNotePastTheFileLimitIsLeftWhereItIsEvenOffTheGrid();
    theOverlapPassAnswersForAnIndexItsBeforePictureLacks();
    everyPassComesBackInPlayingOrderIncludingItsTies();
    theFloorIsExactlyOneExportTick();

    if (failures != 0)
    {
        std::printf ("\n%d quantise check(s) failed\n", failures);
        return 1;
    }

    std::printf ("all quantise checks passed\n");
    return 0;
}
