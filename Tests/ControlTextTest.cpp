// ---------------------------------------------------------------------------
// Checks the one printer and the one parser every level and position on a
// mixer strip goes through: Source/ControlText.h.
//
// None of this can announce that it is wrong. A readout that prints a level a
// decibel out, a pan field that reads "50" as the wrong side, a trim that
// borrowed the fader's taper: nothing errors, nothing crackles, and the mix is
// simply somewhere else than the person who typed the figure intended. That is
// the exact shape of fault this project keeps a record of, so what is asserted
// here is what the text is *for* rather than the arithmetic that produced it.
//
// The properties, in the order the header argues for them:
//
//   * **A readout and its parser are inverses, in both directions.** The second
//     direction is the one with teeth and it is exhausted rather than sampled:
//     `formatPan` has exactly 201 possible outputs, so every one of them is
//     typed back in and has to come out character for character. That direction
//     is what caught the negative zero in `SendLevel.h`.
//   * **One spelling of each landmark.** No position prints `L0` or `R0`, no
//     level or trim prints `-0.0` or `+0.0`, and nothing but a position
//     rounding to centre prints `C`. Two spellings of one place is the round
//     trip break the header documents, and it is also somebody reading a
//     difference forty times finer than anything else on the display.
//   * **The pan text mirrors bit for bit.** `formatPan (-p)` is `formatPan (p)`
//     with the letters exchanged, for every position including the ones landing
//     on an exact half. Ardour rounds two complementary numbers independently
//     and can break this; this header rounds one magnitude, so it is asserted
//     rather than assumed. The ties are checked to land on the even neighbour,
//     which is what one rounding of one magnitude gives and what a
//     complementary pair does not.
//   * **The ends are exact.** `L100` is exactly -1.0, and the check does not
//     stop at the string: `PanLaw::sideGain` reaches the hard zero its comment
//     promises only if the position is exactly 1, so the far side's gain is
//     compared against zero with `==` for every mode and law.
//   * **The text is read by something other than the code that wrote it.**
//     Every pan string is taken apart by a reader written here, and the number
//     in it has to be the whole number of per cent nearest the distance from
//     centre. A measurement that recomputed `lrint (100 * |p|)` would prove
//     only that the test can copy.
//   * **One mixer, one printing.** `SendLevel::formatPosition` and
//     `ControlText::formatLevel` are compared as *outputs* over the whole
//     travel. That is the property the change exists to produce, and it must
//     not be satisfied by the observation that the same function was called.
//   * **Trim is not on the fader law.** Ardour runs two gain laws and puts trim
//     on the plain linear in decibels one (`parameter_descriptor.cc:439`
//     against `:441`). `StripInput::trimGain` is therefore asserted against
//     `std::pow (10, db / 20)` directly, not against anything in this project,
//     and the margin it holds to is printed beside the distance to what the
//     fader's taper would have given.
//
// The accepted forms are a table rather than a property, deliberately, and the
// table is the record of a decision rather than a description of behaviour. The
// references disagree about what a bare `50` means on four different axes, and
// a field that silently reinterprets `-50` puts a track on the wrong side of a
// mix with nothing on screen to say so. `L50R50` is in the table for the reason
// the header gives it: it begins with `L50`, so a parser that read a side and a
// number and ignored the tail would read Ardour's dead centre as half left.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "ControlText.h"
#include "TrackOffset.h"

#include "FaderLaw.h"
#include "PanLaw.h"
#include "SendLevel.h"
#include "StripInput.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <set>
#include <string>
#include <vector>

static int failures = 0;

static void fail (const std::string& what)
{
    ++failures;

    if (failures <= 25)
        std::printf ("  FAIL  %s\n", what.c_str());
    else if (failures == 26)
        std::printf ("  ... further failures not printed\n");
}

static void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

static void checkExact (double actual, double expected, const std::string& what)
{
    if (! (actual == expected))
        fail (what + ": got " + std::to_string (actual)
                   + ", expected exactly " + std::to_string (expected));
}

static void checkClose (double actual, double expected, double tolerance, const std::string& what)
{
    if (! (std::abs (actual - expected) <= tolerance))
        fail (what + ": got " + std::to_string (actual)
                   + ", expected " + std::to_string (expected)
                   + " within " + std::to_string (tolerance));
}

static void checkText (const std::string& actual, const std::string& expected, const std::string& what)
{
    if (actual != expected)
        fail (what + ": got \"" + actual + "\", expected \"" + expected + "\"");
}

//==============================================================================
// A reader of the pan text, written here and owing nothing to the header.
//
// Everything the display claims about a pan string is enforced in this one
// function: it is `C`, or a side letter and a whole number from 1 to 100, and
// nothing else is a legal readout at all. So "no position prints L0" and "there
// are exactly 201 possible outputs" are not separate checks below; they are
// this returning false.
struct PanRead
{
    bool centre = false;
    int  side   = 0;       // -1 left, 1 right
    int  percent = 0;
};

static bool readPan (const std::string& s, PanRead& out)
{
    out = {};

    if (s == "C")
    {
        out.centre = true;
        return true;
    }

    if (s.size() < 2 || s.size() > 4)
        return false;

    if (s[0] != 'L' && s[0] != 'R')
        return false;

    out.side = s[0] == 'L' ? -1 : 1;

    for (std::size_t i = 1; i < s.size(); ++i)
        if (s[i] < '0' || s[i] > '9')
            return false;

    out.percent = std::atoi (s.c_str() + 1);

    // A leading zero would be a second spelling of a number that already has
    // one, so it is refused here as well.
    if (s[1] == '0')
        return false;

    return out.percent >= 1 && out.percent <= 100;
}

/** The same string with its sides exchanged, which is what the mirror claim is
    about. `C` is its own mirror. */
static std::string mirrorPan (std::string s)
{
    for (char& c : s)
    {
        if (c == 'L')      c = 'R';
        else if (c == 'R') c = 'L';
    }

    return s;
}

/** Every string `formatPan` can emit: `C`, `L1`..`L100`, `R1`..`R100`. */
static std::vector<std::string> everyPanString()
{
    std::vector<std::string> all { "C" };

    for (int n = 1; n <= 100; ++n)
        all.push_back ("L" + std::to_string (n));

    for (int n = 1; n <= 100; ++n)
        all.push_back ("R" + std::to_string (n));

    return all;
}

int main()
{
    std::printf ("ControlTextTest\n");

    const std::vector<std::string> panStrings = everyPanString();
    const std::set<std::string> panStringSet (panStrings.begin(), panStrings.end());

    check (panStrings.size() == 201, "the pan readout no longer has 201 possible outputs");

    //=========================================================================
    // PAN
    //=========================================================================

    // -----------------------------------------------------------------------
    // 1a. A position survives a print and a parse, into the same display
    //     bucket. Print, parse, print again, and the strings have to be
    //     identical: a single round trip with a tolerance passes a readout that
    //     is consistently one per cent off, and this does not.
    {
        const int steps = 400000;
        int inexact = 0;

        for (int i = 0; i <= steps; ++i)
        {
            const double p = -1.0 + 2.0 * (double) i / (double) steps;
            const std::string printed = ControlText::formatPan (p);
            const auto parsed = ControlText::parsePan (printed);

            if (! parsed.has_value())
            {
                fail ("the pan readout printed something the parser refuses: \"" + printed + "\"");
                continue;
            }

            checkText (ControlText::formatPan (*parsed), printed,
                       "printing a parsed pan readout does not give the readout back, at "
                       + std::to_string (p));

            if (*parsed != p)
                ++inexact;
        }

        // Printed to a whole per cent, so most positions do not come back as
        // themselves. Said here so the check above does not read as a stronger
        // claim than it is.
        std::printf ("  %d of %d positions do not survive a pan print and parse exactly,"
                     " as a whole per cent implies\n", inexact, steps + 1);
    }

    // -----------------------------------------------------------------------
    // 1b. And the other direction, exhausted rather than sampled. Every string
    //     the readout can emit has to come back as itself, character for
    //     character. This is the direction that caught the negative zero in
    //     SendLevel.h: a string that parses to -0.0 reprints with a side on it.
    {
        for (const auto& s : panStrings)
        {
            const auto parsed = ControlText::parsePan (s);

            if (! parsed.has_value())
            {
                fail ("the pan parser refuses a string the pan readout prints: \"" + s + "\"");
                continue;
            }

            checkText (ControlText::formatPan (*parsed), s,
                       "a pan readout does not survive being typed back in");

            check (! std::signbit (*parsed) || *parsed < 0.0,
                   "\"" + s + "\" parses to a negative zero, which carries a side nobody chose");
        }
    }

    // -----------------------------------------------------------------------
    // 2. The text says what the position is, read by something other than the
    //    code that wrote it.
    //
    //    The claim is that the number is the whole number of per cent nearest
    //    the distance from centre, and that the letter is the side the position
    //    is on. Asserted against the position, not against a second copy of the
    //    rounding: a measurement that recomputed lrint (100 * |p|) would prove
    //    only that the test can copy.
    //
    //    An exact half is a tie, and a tie has to land on the even neighbour.
    //    That is not a tidiness: it is what ONE rounding of ONE magnitude gives
    //    under the default rounding mode, and it is the thing Ardour's
    //    complementary pair cannot promise, because 100 * (1 - |p|) is not a
    //    tie at the positions where 100 * |p| is.
    {
        int ties = 0;

        // A step of 1/2000 so that exact halves of a per cent land on the grid:
        // 0.005, 0.015, 0.125, 0.375 and the rest of them.
        const int steps = 2000;

        for (int i = -steps; i <= steps; ++i)
        {
            const double p = (double) i / (double) steps;
            const std::string printed = ControlText::formatPan (p);

            PanRead read;

            if (! readPan (printed, read))
            {
                fail ("the pan readout printed something that is not a legal readout: \""
                      + printed + "\" at " + std::to_string (p));
                continue;
            }

            const double distance = 100.0 * std::abs (p);
            const double n = read.centre ? 0.0 : (double) read.percent;

            if (std::abs (n - distance) > 0.5)
                fail ("the pan readout is not the nearest whole per cent: \"" + printed
                      + "\" at " + std::to_string (p));

            // The side, which is the half of this that puts a track on the
            // wrong side of a mix if it is wrong.
            if (! read.centre)
            {
                const int wanted = p < 0.0 ? -1 : 1;

                if (read.side != wanted)
                    fail ("the pan readout names the wrong side: \"" + printed
                          + "\" at " + std::to_string (p));
            }

            // The tie, where two answers are a half apart and only one of them
            // comes from a single rounding.
            if (distance - std::floor (distance) == 0.5)
            {
                ++ties;

                if (((int) n % 2) != 0)
                    fail ("a pan position on an exact half does not round to the even"
                          " neighbour, so it is not one rounding of one magnitude: \""
                          + printed + "\" at " + std::to_string (p));
            }
        }

        check (ties >= 100, "the sweep no longer lands on exact halves, so the tie check"
                            " above is asserting nothing");
        std::printf ("  %d of the swept pan positions land on an exact half of a per cent\n", ties);
    }

    // -----------------------------------------------------------------------
    // 2b. Nothing but a position rounding to centre prints C, and nothing that
    //     does prints anything else. Stated as a boundary rather than as a
    //     recomputation: half a per cent is where the bucket ends.
    {
        for (int i = 0; i <= 20000; ++i)
        {
            const double d = 0.02 * (double) i / 20000.0;   // 0 .. 0.02

            for (double p : { d, -d })
            {
                const std::string printed = ControlText::formatPan (p);

                if (std::abs (p) < 0.005 - 1.0e-9)
                    checkText (printed, "C",
                               "a position inside half a per cent of centre does not print as centre");

                if (std::abs (p) > 0.005 + 1.0e-9)
                    check (printed != "C",
                           "a position further than half a per cent from centre prints as centre, at "
                           + std::to_string (p));
            }
        }

        // And the two spellings that must not exist, which is the round trip
        // break the header documents for -0.0 in its other form: a knob a hair
        // left of centre and a knob a hair right of it would read differently
        // while the engine gave both of them the same pair of gains.
        checkText (ControlText::formatPan (0.0),  "C", "centre does not print as C");
        checkText (ControlText::formatPan (-0.0), "C", "a negative zero position does not print as C");
        checkText (ControlText::formatPan (0.004), "C", "a position inside the centre bucket prints a side");
        checkText (ControlText::formatPan (-0.004), "C", "a position inside the centre bucket prints a side");
    }

    // -----------------------------------------------------------------------
    // 3. The mirror, bit for bit.
    //
    //    PanLaw::gains already guarantees the GAINS are exact mirrors and says
    //    why. The text could have broken independently of it, which is why this
    //    is asserted rather than inherited.
    {
        const int steps = 200000;

        for (int i = 0; i <= steps; ++i)
        {
            const double p = (double) i / (double) steps;

            checkText (ControlText::formatPan (-p), mirrorPan (ControlText::formatPan (p)),
                       "the pan readout is not a mirror of itself at " + std::to_string (p));
        }

        // The exact halves on their own, written as decimals rather than
        // reached on a grid, because a tie is where two independent roundings
        // can disagree and a grid may step over the one that does.
        for (int n = 0; n < 100; ++n)
        {
            const double p = (2.0 * (double) n + 1.0) / 200.0;

            checkText (ControlText::formatPan (-p), mirrorPan (ControlText::formatPan (p)),
                       "the pan readout is not a mirror of itself at the exact half "
                       + std::to_string (p));
        }

        // And over randomised positions, which is what has found things here
        // that a grid did not.
        std::mt19937 rng (20261217u);
        std::uniform_real_distribution<double> draw (0.0, 1.0);

        for (int i = 0; i < 200000; ++i)
        {
            const double p = draw (rng);

            checkText (ControlText::formatPan (-p), mirrorPan (ControlText::formatPan (p)),
                       "the pan readout is not a mirror of itself at the randomised "
                       + std::to_string (p));
        }
    }

    // -----------------------------------------------------------------------
    // 4. The ends are exact, and the check does not stop at the number.
    //
    //    PanLaw::sideGain's comment promises a hard zero on the far side at the
    //    extremes, and says the same curve written as a cosine would leave
    //    6e-17 there instead. That promise is only kept if the position it is
    //    handed is exactly 1: a parser that landed on 0.99999999999 would leave
    //    a whisper of the opposite side in, which is inaudible and is exactly
    //    the sort of approximate fact this project refuses to state.
    {
        const auto left  = ControlText::parsePan ("L100");
        const auto right = ControlText::parsePan ("R100");

        check (left.has_value() && right.has_value(), "the ends of the pan range are refused");

        if (left.has_value() && right.has_value())
        {
            checkExact (*left,  -1.0, "hard left is not exactly -1");
            checkExact (*right,  1.0, "hard right is not exactly +1");

            for (int m = 0; m < 2; ++m)
            {
                const auto mode = m == 0 ? PanLaw::Mode::balance : PanLaw::Mode::pan;

                for (int l = 0; l < PanLaw::numLaws; ++l)
                {
                    const auto law = PanLaw::lawAt (l);

                    const auto atLeft  = PanLaw::gains (mode, law, *left);
                    const auto atRight = PanLaw::gains (mode, law, *right);

                    checkExact (atLeft.right, 0.0,
                                std::string ("hard left leaves signal in the right under ")
                                    + PanLaw::name (mode) + " " + PanLaw::name (law));
                    checkExact (atRight.left, 0.0,
                                std::string ("hard right leaves signal in the left under ")
                                    + PanLaw::name (mode) + " " + PanLaw::name (law));
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // 5. Out of range clamps rather than failing, which is what the level
    //    controls do and what Ardour's gain entry does. Somebody typing 200 is
    //    asking for as far as the control goes.
    {
        auto panIs = [] (const std::string& text, double expected, const std::string& what)
        {
            const auto got = ControlText::parsePan (text);

            if (! got.has_value())
                fail (what + ": \"" + text + "\" was refused");
            else
                checkExact (*got, expected, what + " for \"" + text + "\"");
        };

        panIs ("L200",  -1.0, "a figure past hard left clamps");
        panIs ("200",    1.0, "a bare figure past hard right clamps");
        panIs ("R200",   1.0, "a figure past hard right clamps");
        panIs ("-200",  -1.0, "a signed figure past hard left clamps");
        panIs ("<1000", -1.0, "a chevron figure past the end clamps");

        // And no string the parser accepts can ever leave the range, which is
        // the property the clamp exists to produce rather than those five
        // cases.
        for (const auto& s : panStrings)
        {
            const auto got = ControlText::parsePan (s);

            if (got.has_value())
                check (*got >= -1.0 && *got <= 1.0,
                       "a parsed pan position is outside the range: \"" + s + "\"");
        }
    }

    // -----------------------------------------------------------------------
    // 6. A position that is not a number reads as centre, matching what
    //    PanLaw::gains does with one at PanLaw.h:200. A corrupted project must
    //    not draw a position the engine is not using, and this is checked
    //    against the engine rather than against the literal "C".
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();

        checkText (ControlText::formatPan (nan), "C", "a position that is not a number does not read as centre");

        const auto drawn  = ControlText::parsePan (ControlText::formatPan (nan));
        const auto played = PanLaw::gains (PanLaw::Mode::pan, PanLaw::defaultLaw, nan);
        const auto atDrawn = drawn.has_value()
                                ? PanLaw::gains (PanLaw::Mode::pan, PanLaw::defaultLaw, *drawn)
                                : PanLaw::Gains { -1.0, -1.0 };

        checkExact (atDrawn.left,  played.left,  "the readout and the engine disagree about a position that is not a number");
        checkExact (atDrawn.right, played.right, "the readout and the engine disagree about a position that is not a number");

        // An infinity is clamped by the engine and read as centre by nothing,
        // so the readout follows isfinite rather than the clamp: a position is
        // bounded, and one outside its bounds carries no information at all.
        // Said this way because FaderLaw states the same rule for the opposite
        // reason at positionToDb.
        checkText (ControlText::formatPan (inf),  "C", "an infinite position does not read as centre");
        checkText (ControlText::formatPan (-inf), "C", "a negative infinite position does not read as centre");

        // Out of range, which the clamp takes rather than the isfinite branch.
        checkText (ControlText::formatPan (2.0),   "R100", "a position past hard right does not print as hard right");
        checkText (ControlText::formatPan (-2.0),  "L100", "a position past hard left does not print as hard left");
        checkText (ControlText::formatPan (1.0e300), "R100", "a huge position does not print as hard right");
    }

    // -----------------------------------------------------------------------
    // 6b. And whatever it is handed, the readout emits one of its 201 strings
    //     and nothing else. A display that can print a 202nd thing is a display
    //     with a case nobody has looked at.
    {
        std::mt19937 rng (771144u);
        std::uniform_real_distribution<double> wide (-5.0, 5.0);

        std::vector<double> odd { 0.0, -0.0, 1.0, -1.0, 2.0, -2.0,
                                  std::numeric_limits<double>::quiet_NaN(),
                                  std::numeric_limits<double>::infinity(),
                                  -std::numeric_limits<double>::infinity(),
                                  std::numeric_limits<double>::denorm_min(),
                                  -std::numeric_limits<double>::denorm_min(),
                                  std::numeric_limits<double>::max(),
                                  std::nextafter (0.005, 1.0),
                                  std::nextafter (0.005, -1.0) };

        for (int i = 0; i < 100000; ++i)
            odd.push_back (wide (rng));

        for (double p : odd)
            check (panStringSet.count (ControlText::formatPan (p)) == 1,
                   "the pan readout printed something outside its own 201 strings: \""
                   + ControlText::formatPan (p) + "\"");
    }

    // -----------------------------------------------------------------------
    // 7. THE DECIDED-AMBIGUITY TABLE.
    //
    //    The references disagree on every axis, including what a bare unsigned
    //    number means, so every form one of them documents gets a written down
    //    answer here. The point is not the behaviour; the point is that the
    //    behaviour is recorded. A silent reinterpretation of "-50" is a track
    //    on the wrong side of a mix with nothing on screen to say so, and this
    //    table is the only thing that would catch it.
    {
        auto panIs = [] (const std::string& text, double expected, const std::string& what)
        {
            const auto got = ControlText::parsePan (text);

            if (! got.has_value())
                fail (what + ": \"" + text + "\" was refused");
            else
            {
                checkClose (*got, expected, 1.0e-12, what + " for \"" + text + "\"");

                if (*got == 0.0)
                    check (! std::signbit (*got),
                           "\"" + text + "\" parses to a negative zero, which carries a side");
            }
        };

        auto panRefused = [] (const std::string& text, const std::string& what)
        {
            if (const auto got = ControlText::parsePan (text); got.has_value())
                fail (what + ": \"" + text + "\" was accepted as " + std::to_string (*got));
        };

        // The display's own form, and Reaper's documented trailing letter.
        panIs ("L50",  -0.5, "the display's own left form");
        panIs ("50L",  -0.5, "Reaper's trailing letter, left");
        panIs ("R50",   0.5, "the display's own right form");
        panIs ("50r",   0.5, "Reaper's trailing letter in lower case");

        // Pro Tools' chevron, which reads as the side it points to wherever it
        // sits. Only <100 and 100> are sourced; the rest are a superset,
        // accepted because the direction a chevron points has exactly one
        // meaning and refusing it is a refusal somebody has to learn.
        panIs ("<50",  -0.5, "a leading chevron pointing left");
        panIs ("50<",  -0.5, "a trailing chevron pointing left");
        panIs (">50",   0.5, "a leading chevron pointing right");
        panIs ("50>",   0.5, "a trailing chevron pointing right");

        // Steinberg's signed range, which is the only convention any vendor
        // documents for a bare number and the only reading that makes 0 mean
        // centre rather than hard left. Somebody arriving from Ardour's "Left"
        // spin box expects 50 to mean half LEFT and will be wrong, which is
        // why the conflict is named here rather than left in a mix.
        panIs ("-50",  -0.5, "Steinberg's signed left");
        panIs ("+50",   0.5, "an explicit plus");
        panIs ("50",    0.5, "a bare unsigned number, which reads as the right");

        // Centre: several spellings in, one out.
        panIs ("C",   0.0, "centre as the readout prints it");
        panIs ("c",   0.0, "centre in lower case");
        panIs ("0",   0.0, "centre as Logic and Steinberg label it");
        panIs ("-0",  0.0, "a negative zero typed in");
        panIs ("L0",  0.0, "a side letter with nothing off centre");
        panIs ("R0",  0.0, "the other side letter with nothing off centre");

        // The per cent sign, a courtesy. No reference prints one inside a pan
        // value; Ardour and Reaper both put it in a label beside the field.
        panIs ("50%",   0.5, "a trailing per cent sign");
        panIs ("L50%", -0.5, "a side letter and a per cent sign");

        // The per cent sign on the OTHER side of the letter, which the header
        // claimed to accept while the code refused it: the sign was taken off
        // before the markers, so in "50%L" the last character is the letter
        // and the '%' survived into the number, which then failed to be the
        // whole remainder. An audit found the comment and the code disagreeing
        // and proved nothing here could tell which was right. The sign is now
        // taken off on either side of the letter, and exactly one of them.
        panIs ("50%L", -0.5, "a per cent sign in front of a trailing side letter");
        panIs ("50%r",  0.5, "the same on the right, in lower case");
        panIs ("50%<", -0.5, "a per cent sign in front of a trailing chevron");
        panIs ("c%",    0.0, "centre with a per cent sign, which the reorder must not lose");

        // Space either side of the per cent sign, which looks like two more
        // spellings of the same thing and is what keeps two separate trailing
        // space strips in the parser honest. They were measured rather than
        // argued, by running every string up to five characters over the
        // alphabet that can matter through the parser with each strip disabled
        // in turn: 1652 strings change without the outer one and 2068 without
        // the inner one, so neither is the dead line the other makes it look.
        //
        //   "50% " needs the OUTER strip. Without it the '%' is not the last
        //   character when the per cent is taken off, so it survives into the
        //   number and the whole remainder then fails to be one.
        //
        //   "50 %" needs the INNER strip, which runs after the per cent comes
        //   off and takes the space the per cent was hiding.
        //
        // A marker makes the outer one look dead, because the second per cent
        // strip behind the marker covers for it, which is why these cases are
        // written WITHOUT a side letter as well as with one. The bare form is
        // the one that found the gap: a mutation removing the outer strip
        // survived this table while it held only "R50% ".
        panIs ("R50% ",   0.5, "a per cent sign with a space after it");
        panIs ("L50%\t", -0.5, "a per cent sign with a tab after it");
        panIs ("50% ",    0.5, "a bare figure, a per cent sign and a space after it");
        panIs ("50%\t",   0.5, "the same with a tab");
        panIs ("0% ",     0.0, "centre spelled with a per cent sign and a space");
        panIs ("50 %",    0.5, "a space in front of the per cent sign");
        panIs ("50\t%",   0.5, "a tab in front of the per cent sign");
        panIs ("R50 %",   0.5, "a side letter and a space in front of the per cent sign");

        // Space, where it is allowed and where it is not.
        panIs ("L 50",   -0.5, "a space between a side letter and its number");
        panIs ("  R50  ", 0.5, "surrounding space");

        // Clamped rather than refused.
        panIs ("L200", -1.0, "a figure past the end of the travel");
        panIs ("200",   1.0, "a bare figure past the end of the travel");
        panIs ("100.4", 1.0, "a figure a fraction past the end");
        panIs ("1e2",   1.0, "an exponent, which lands on the end through the clamp");

        // AND THE ONE THAT MATTERS MOST. Ardour's pair form begins with "L50",
        // so a parser that read a side letter and a number and ignored whatever
        // followed would read Ardour's DEAD CENTRE as HALF LEFT: a track moved
        // halfway across a mix by a string that meant it should not move at
        // all. The whole remainder has to be the number, and this is the only
        // thing standing between that string and that fault.
        panRefused ("L50R50", "Ardour's pair form, which a tail-ignoring parser reads as half left");

        // A side letter and a sign are two ways of saying the same thing, and
        // when they disagree the two readings are on opposite sides of a mix.
        panRefused ("L-50",  "a side letter contradicted by a sign");
        panRefused ("R-50",  "the other side letter contradicted by a sign");
        panRefused ("-50L",  "a trailing side letter contradicted by a sign");
        panRefused ("-50R",  "the other trailing side letter contradicted by a sign");
        panRefused ("<-50",  "a chevron contradicted by a sign");
        panRefused ("-50>",  "a trailing chevron contradicted by a sign");

        // AND THE POSITIVE HALF OF THE SAME RULE, which the header documented
        // and the code did not keep. The test was on the parsed value, `parsed
        // < 0.0`, so "L-50" was refused and "L+50" was accepted as HALF LEFT,
        // while this table's own line above makes a bare "+50" half right. An
        // audit found it, and found that a mutant making the code match its
        // comment survived the whole of this file: the rule was documented,
        // half implemented and entirely unpinned. A sign is now refused
        // alongside a marker by the character rather than by the value, which
        // is also what catches the negative zero: -0.0 is not less than 0.0,
        // so "l-0" came back as centre from a string that contradicts itself.
        panRefused ("L+50",  "a side letter contradicted by a plus");
        panRefused ("R+50",  "the other side letter contradicted by a plus");
        panRefused ("+50L",  "a trailing side letter contradicted by a plus");
        panRefused ("+50R",  "the other trailing side letter contradicted by a plus");
        panRefused ("<+50",  "a chevron contradicted by a plus");
        panRefused ("+50>",  "a trailing chevron contradicted by a plus");
        panRefused ("l-0",   "a side letter contradicted by a negative zero");
        panRefused ("l+0",   "a side letter contradicted by a positive zero");

        // The sign guard has to look past the space strtod skips, or it is the
        // same fault one character along. "L 50" is accepted on the line
        // above, so the guard cannot simply read the front of the string.
        panRefused ("L +50", "a plus behind the space between a letter and its number");
        panRefused ("L -50", "a minus behind the same space");
        panRefused ("<\t+50", "a plus behind a tab");

        // inf and nan are refused HERE where parseDb lets them clamp, and the
        // asymmetry is deliberate: a level has a bottom of travel that -inf is
        // the printed name of, so it has to come back. A pan has no such name,
        // and "inf" in a pan field is a typo.
        panRefused ("inf",  "an infinity, which no pan readout ever prints");
        panRefused ("-inf", "a negative infinity in a pan field");
        panRefused ("nan",  "a value that is not a number");

        panRefused ("abc",  "a word");
        panRefused ("",     "nothing typed");
        panRefused ("   ",  "only space");
        panRefused ("0x10", "hexadecimal, which strtod reads and nobody types");
        panRefused ("L",    "a side letter with no figure");
        panRefused ("%",    "a per cent sign on its own");
        panRefused ("50 L", "a space before a trailing side letter");
        panRefused ("5 0",  "a space inside the figure");
        panRefused ("50LR", "two trailing side letters");
        panRefused ("50%%", "two per cent signs, which is a typo");
        panRefused ("50% L", "a space between a per cent sign and a trailing letter");
    }

    // -----------------------------------------------------------------------
    // 9. A pan position never comes back as a negative zero.
    //
    //    Checked with signbit rather than with ==, because -0.0 == 0.0 is true
    //    and would hide it. A negative zero would carry a side the user did not
    //    choose: the engine clamps and divides on it, and the readout would
    //    reprint it with a letter on.
    {
        std::mt19937 rng (31415926u);

        // A fuzz over the alphabet this parser actually sees, which is also
        // what puts the sanitizers over every path in it. The assertions are
        // the invariants rather than particular answers: whatever comes back is
        // finite, inside the travel, never a negative zero, and reprints as one
        // of the 201 strings.
        const std::string alphabet = "LRlr<>+-0123456789., \t%cCxXeEinfab";
        std::uniform_int_distribution<int> lengthDraw (0, 8);
        std::uniform_int_distribution<std::size_t> charDraw (0, alphabet.size() - 1);

        int accepted = 0;

        for (int i = 0; i < 300000; ++i)
        {
            std::string s;
            const int n = lengthDraw (rng);

            for (int c = 0; c < n; ++c)
                s += alphabet[charDraw (rng)];

            const auto got = ControlText::parsePan (s);

            if (! got.has_value())
                continue;

            ++accepted;

            if (! std::isfinite (*got))
                fail ("the pan parser accepted \"" + s + "\" as something that is not finite");

            if (! (*got >= -1.0 && *got <= 1.0))
                fail ("the pan parser accepted \"" + s + "\" as a position outside the travel");

            if (*got == 0.0 && std::signbit (*got))
                fail ("the pan parser returned a negative zero for \"" + s + "\"");

            if (panStringSet.count (ControlText::formatPan (*got)) != 1)
                fail ("a parsed pan position does not print as a readout: \"" + s + "\"");
        }

        check (accepted > 1000, "the pan fuzz accepted almost nothing, so it is asserting nothing");
        std::printf ("  %d of 300000 generated strings were accepted as pan positions\n", accepted);
    }

    //=========================================================================
    // LEVEL
    //=========================================================================

    // -----------------------------------------------------------------------
    // 10. ONE MIXER, ONE PRINTING.
    //
    //     The property the change exists to produce, asserted as an equality of
    //     OUTPUTS over the whole travel rather than as the observation that the
    //     same function was called. A later night giving the send a readout of
    //     its own would pass everything else in this file.
    {
        const int steps = 200000;

        for (int i = 0; i <= steps; ++i)
        {
            const double p = (double) i / (double) steps;

            checkText (SendLevel::formatPosition (p), ControlText::formatLevel (p),
                       "a send prints a level differently from the fader at position "
                       + std::to_string (p));
        }

        // Including the positions whose figure rounds to zero, which is where
        // the two printers differed before this change: the send guarded its
        // negative zero and the fader did not.
        for (double db : { -0.049, -0.04, -0.01, -1.0e-12, 0.0, 1.0e-12, 0.01, 0.04, 0.049 })
        {
            const double p = FaderLaw::dbToPosition (db);

            checkText (SendLevel::formatPosition (p), ControlText::formatLevel (p),
                       "a send and the fader disagree about a level that rounds to zero, at "
                       + std::to_string (db) + " dB");
            checkText (ControlText::formatLevel (p), "0.0",
                       "a level that rounds to zero does not print as 0.0, at "
                       + std::to_string (db) + " dB");
        }

        // And at the bottom, where one of them is a branch rather than a
        // figure.
        checkText (SendLevel::formatPosition (0.0), ControlText::formatLevel (0.0),
                   "a send and the fader disagree about silence");
    }

    // -----------------------------------------------------------------------
    // 11. The bottom of the travel, which is the one string in the whole mixer
    //     that is a word rather than a figure.
    //
    //     `-inf` is the only one of the three candidates any reference sources,
    //     and it has to come back because it is what a closed fader prints.
    {
        checkText (ControlText::formatLevel (0.0), "-inf", "silence does not print as -inf");

        const auto parsed = ControlText::parseLevel ("-inf");
        check (parsed.has_value(), "the readout's own -inf is refused by its parser");

        if (parsed.has_value())
        {
            checkExact (*parsed, FaderLaw::minPosition, "-inf does not set the bottom of the travel");
            checkExact (FaderLaw::positionToGain (*parsed), 0.0, "-inf does not set exact silence");
            checkText (ControlText::formatLevel (*parsed), "-inf", "-inf does not round trip");
        }

        // Silence is tested against the gain and not against the position, and
        // that is FaderLaw's own instruction: a position is bounded, so one
        // that is not finite is corruption and must read quiet rather than as
        // the bottom of a scale that it is not on. This is the check that tells
        // the two tests apart, because they agree everywhere else.
        const double inf = std::numeric_limits<double>::infinity();

        checkText (ControlText::formatLevel (inf), "-inf",
                   "a position that is not on the travel reads as a figure rather than as silent");
        checkText (ControlText::formatLevel (std::numeric_limits<double>::quiet_NaN()), "-inf",
                   "a position that is not a number reads as a figure rather than as silent");

        // And the bottom of the CONTINUOUS travel is not silence. One is a
        // fader at the end of its scale and the other is a fader that is off.
        check (ControlText::formatLevel (std::nextafter (0.0, 1.0)) != "-inf",
               "a position just above silence prints as silence");
    }

    // -----------------------------------------------------------------------
    // 12. Every string the level readout emits comes back as itself, with one
    //     documented exception, pinned explicitly rather than excluded quietly.
    //
    //     The emittable set is exhausted rather than sampled: one decimal over
    //     a travel of -90 to +10 is 1001 figures and the word at the bottom.
    //
    //     The sliver just above silence is in the list as a position rather
    //     than as a figure, and it has to be: dbToPosition (-90) is the bottom
    //     of the travel, which prints "-inf", so sweeping figures alone never
    //     reaches the one string that does not come back. That is the whole
    //     exception, and a loop that could not reach it would report a clean
    //     round trip it had not measured.
    {
        int exceptions = 0;

        std::vector<double> emitting { std::nextafter (0.0, 1.0) };

        for (int tenths = -900; tenths <= 100; ++tenths)
            emitting.push_back (FaderLaw::dbToPosition ((double) tenths / 10.0));

        for (double p : emitting)
        {
            const std::string printed = ControlText::formatLevel (p);
            const auto parsed = ControlText::parseLevel (printed);

            if (! parsed.has_value())
            {
                fail ("the level readout printed something the parser refuses: \"" + printed + "\"");
                continue;
            }

            const std::string again = ControlText::formatLevel (*parsed);

            if (again == printed)
                continue;

            // The one exception, and it is a specific string rather than a
            // tolerance: a position a hair above silence prints -90.0, and
            // -90.0 typed back sets silence, because FaderLaw sends anything at
            // or below its floor to the bottom of the fader. The two differ by
            // a gain of 3.1623e-5, which is 1.036 least significant bits of a
            // 16 bit file and not a third of one: FaderLawTest.cpp asserts the
            // 1.036 and this comment had copied the figure FaderLaw.h records
            // having had wrong. The alternative is a position that reads as
            // silent and is not.
            if (printed == "-90.0" && again == "-inf")
            {
                ++exceptions;
                continue;
            }

            fail ("a level readout does not survive being typed back in: \"" + printed
                  + "\" came back as \"" + again + "\"");
        }

        check (exceptions == 1,
               "the documented floor exception is no longer exactly one case, which means"
               " either it has gone or there is a second one");

        // Pinned on its own as well, so that if it ever stops being true this
        // says so rather than the loop above quietly having nothing to skip.
        checkText (ControlText::formatLevel (std::nextafter (0.0, 1.0)), "-90.0",
                   "the bottom of the continuous travel no longer prints the floor");
        checkText (ControlText::formatLevel (*ControlText::parseLevel ("-90.0")), "-inf",
                   "typing the floor no longer sets silence, so this exception has gone"
                   " and the round trip above can take the whole travel");

        std::printf ("  1001 printable level figures plus -inf and the sliver above silence,"
                     " of which %d does not come back\n", exceptions);

        // And the same thing swept over positions rather than over figures,
        // because the forward direction branches on position while the inverse
        // branches on decibels: a wrong breakpoint in one is invisible from the
        // other. The bottom sliver is excluded and pinned above.
        std::mt19937 rng (5150u);
        std::uniform_real_distribution<double> draw (0.0, 1.0);

        double lowest = FaderLaw::dbToPosition (FaderLaw::floorDb + 0.05);

        for (int i = 0; i < 4; ++i)
            lowest = std::nextafter (lowest, 1.0);

        for (int i = 0; i < 200000; ++i)
        {
            const double p = lowest + draw (rng) * (1.0 - lowest);
            const std::string printed = ControlText::formatLevel (p);
            const auto parsed = ControlText::parseLevel (printed);

            if (! parsed.has_value())
            {
                fail ("the level readout printed something the parser refuses: \"" + printed + "\"");
                continue;
            }

            checkText (ControlText::formatLevel (*parsed), printed,
                       "printing a parsed level readout does not give the readout back");

            // And the figure is within the rounding one decimal implies, which
            // is what says the string agreement is not two wrongs agreeing.
            const double db = FaderLaw::positionToDb (p);
            const double parsedDb = FaderLaw::positionToDb (*parsed);

            if (std::abs (db - parsedDb) > 0.05 + 1.0e-9)
                fail ("a printed level parses back to a different level: "
                      + std::to_string (db) + " against " + std::to_string (parsedDb));
        }
    }

    // -----------------------------------------------------------------------
    // 13. A level never prints a negative zero.
    //
    //     Ardour's "%.1f" does print one for a level a few hundredths under
    //     unity, and this is a departure rather than a tidying up: a mixer
    //     showing -0.0 on one strip and 0.0 on the next invites somebody to
    //     read a difference forty times finer than anything else the display
    //     says, and it is the one input that breaks the readout's own round
    //     trip.
    {
        for (int i = 0; i <= 5000; ++i)
        {
            const double db = -0.0499 + 0.0998 * (double) i / 5000.0;
            const double p = FaderLaw::dbToPosition (db);

            checkText (ControlText::formatLevel (p), "0.0",
                       "a level a few hundredths from unity does not print as 0.0, at "
                       + std::to_string (db) + " dB");
        }

        checkText (ControlText::formatDb (-0.04), "0.0", "formatDb prints a negative zero");
        checkText (ControlText::formatDb (-0.0),  "0.0", "formatDb prints a negative zero for -0.0");
        checkText (ControlText::formatDb (0.0),   "0.0", "formatDb does not print 0.0 at zero");

        // The figures somebody will look for, so a reader can see what the
        // scale prints without evaluating the law in their head.
        checkText (ControlText::formatLevel (FaderLaw::dbToPosition (10.0)),  "10.0",  "the ceiling does not print");
        checkText (ControlText::formatLevel (FaderLaw::dbToPosition (0.0)),   "0.0",   "unity does not print as 0.0");
        checkText (ControlText::formatLevel (FaderLaw::dbToPosition (-6.0)),  "-6.0",  "-6 dB does not print");
        checkText (ControlText::formatLevel (FaderLaw::dbToPosition (-20.0)), "-20.0", "-20 dB does not print");

        // No leading plus on a level, which is the one thing every reference
        // read agrees about by omission: Ardour prints none in either of its
        // two printers.
        for (int tenths = 1; tenths <= 100; ++tenths)
        {
            const std::string printed = ControlText::formatLevel (FaderLaw::dbToPosition ((double) tenths / 10.0));

            if (! printed.empty() && printed.front() == '+')
                fail ("a level prints a leading plus: \"" + printed + "\"");
        }
    }

    //=========================================================================
    // TRIM
    //=========================================================================

    // -----------------------------------------------------------------------
    // 14. Sign symmetry: the same digits either side of zero, differing only in
    //     the sign character. A trim is an offset about zero rather than a
    //     position on a scale, so there is no reason for the two directions to
    //     print differently and every reason for a reader not to have to check.
    {
        auto digitsOf = [] (const std::string& s) { return s.substr (1); };

        for (int tenths = 1; tenths <= 600; ++tenths)
        {
            const double db = (double) tenths / 10.0;
            const std::string up = ControlText::formatTrimDb (db);
            const std::string down = ControlText::formatTrimDb (-db);

            if (up.empty() || down.empty())
            {
                fail ("formatTrimDb printed nothing");
                continue;
            }

            if (up.front() != '+')
                fail ("a boost does not print a leading plus: \"" + up + "\"");

            if (down.front() != '-')
                fail ("a cut does not print a leading minus: \"" + down + "\"");

            if (digitsOf (up) != digitsOf (down))
                fail ("a trim prints different digits either side of zero: \"" + up
                      + "\" against \"" + down + "\"");
        }

        // And over randomised values, including ones that round to zero from
        // both directions, where the two spellings are a sign apart and the
        // answer has to be the same string.
        std::mt19937 rng (606060u);
        std::uniform_real_distribution<double> draw (0.0, 60.0);

        for (int i = 0; i < 100000; ++i)
        {
            const double db = i < 1000 ? draw (rng) * 0.0008 : draw (rng);
            const std::string up = ControlText::formatTrimDb (db);
            const std::string down = ControlText::formatTrimDb (-db);

            if (up == "0.0" || down == "0.0")
            {
                checkText (up, "0.0", "a trim rounding to zero prints a sign on one side");
                checkText (down, "0.0", "a trim rounding to zero prints a sign on the other side");
                continue;
            }

            if (up.size() < 2 || down.size() < 2 || digitsOf (up) != digitsOf (down)
                 || up.front() != '+' || down.front() != '-')
                fail ("a trim is not symmetric about zero at " + std::to_string (db)
                      + ": \"" + up + "\" against \"" + down + "\"");
        }
    }

    // -----------------------------------------------------------------------
    // 15. Exactly one spelling of zero. A signed format has two ways to get
    //     this wrong and an unsigned one has one, so both directions are here,
    //     including the values that round to zero from either side.
    {
        checkText (ControlText::formatTrimDb (0.0),   "0.0", "a trim at the detent does not print 0.0");
        checkText (ControlText::formatTrimDb (-0.0),  "0.0", "a negative zero trim prints a sign");
        checkText (ControlText::formatTrimDb (-0.04), "0.0", "a trim rounding to zero from below prints a sign");
        checkText (ControlText::formatTrimDb (0.04),  "0.0", "a trim rounding to zero from above prints a sign");
        checkText (ControlText::formatTrimDb (-0.049), "0.0", "a trim a hair under zero prints a sign");
        checkText (ControlText::formatTrimDb (0.049),  "0.0", "a trim a hair over zero prints a sign");

        for (int i = -1000; i <= 1000; ++i)
        {
            const double db = 0.0001 * (double) i;
            const std::string printed = ControlText::formatTrimDb (db);

            if (printed == "+0.0" || printed == "-0.0")
                fail ("a trim prints a signed zero at " + std::to_string (db) + ": \"" + printed + "\"");
        }

        // And nowhere across the whole range either, in case a later night
        // changes the precision and reopens this at a different figure.
        for (int tenths = -600; tenths <= 600; ++tenths)
        {
            const std::string printed = ControlText::formatTrimDb ((double) tenths / 10.0);

            if (printed == "+0.0" || printed == "-0.0")
                fail ("a trim prints a signed zero: \"" + printed + "\"");
        }
    }

    // -----------------------------------------------------------------------
    // 16. Round trip over the whole symmetric range at the display's own
    //     quantisation, both directions.
    {
        const double range = StripInput::trimRangeDb;

        for (int tenths = -200; tenths <= 200; ++tenths)
        {
            const double db = (double) tenths / 10.0;
            const std::string printed = ControlText::formatTrimDb (db);
            const auto parsed = ControlText::parseTrimDb (printed, range);

            if (! parsed.has_value())
            {
                fail ("the trim readout printed something its parser refuses: \"" + printed + "\"");
                continue;
            }

            checkClose (*parsed, db, 1.0e-9, "a trim figure does not come back as itself");
            checkText (ControlText::formatTrimDb (*parsed), printed,
                       "printing a parsed trim does not give the readout back");
        }

        // And from the other end: every value in range prints something that
        // parses back into the same display bucket.
        std::mt19937 rng (242424u);
        std::uniform_real_distribution<double> draw (-range, range);

        for (int i = 0; i < 200000; ++i)
        {
            const double db = draw (rng);
            const std::string printed = ControlText::formatTrimDb (db);
            const auto parsed = ControlText::parseTrimDb (printed, range);

            if (! parsed.has_value())
            {
                fail ("the trim readout printed something its parser refuses: \"" + printed + "\"");
                continue;
            }

            checkText (ControlText::formatTrimDb (*parsed), printed,
                       "printing a parsed trim does not give the readout back at "
                       + std::to_string (db));

            if (std::abs (*parsed - db) > 0.05 + 1.0e-9)
                fail ("a printed trim parses back to a different figure: " + std::to_string (db)
                      + " against " + std::to_string (*parsed));
        }
    }

    // -----------------------------------------------------------------------
    // 17. The parser clamps to the range it was PASSED, at both ends, over
    //     several ranges. Sweeping ranges the studio does not ship is what says
    //     the range is honoured rather than hardcoded: this header is a text
    //     layer, and the control's own ends belong to the control.
    {
        for (double range : { 3.0, 6.0, 12.0, StripInput::trimRangeDb, 24.0, 60.0 })
        {
            const auto top = ControlText::parseTrimDb ("400", range);
            const auto bottom = ControlText::parseTrimDb ("-400", range);
            const auto inside = ControlText::parseTrimDb ("1.5", range);

            check (top.has_value() && bottom.has_value(), "a trim past the range is refused rather than clamped");

            if (top.has_value())
                checkExact (*top, range, "a trim above the range does not clamp to the range given");

            if (bottom.has_value())
                checkExact (*bottom, -range, "a trim below the range does not clamp to the range given");

            if (inside.has_value() && range > 1.5)
                checkClose (*inside, 1.5, 1.0e-12, "a trim inside the range is being clamped");

            // And the infinities, which parseDb reads as figures and lands on
            // the ends through the same clamp rather than through a case of
            // their own.
            const auto plusInf = ControlText::parseTrimDb ("inf", range);
            const auto minusInf = ControlText::parseTrimDb ("-inf", range);

            if (plusInf.has_value())
                checkExact (*plusInf, range, "an infinite trim does not land on the top of the range");

            if (minusInf.has_value())
                checkExact (*minusInf, -range, "a negative infinite trim does not land on the bottom");
        }
    }

    // -----------------------------------------------------------------------
    // 18. TRIM IS NOT ON THE FADER LAW.
    //
    //     Ardour runs two gain laws and trim is deliberately on the plain
    //     linear in decibels one: ParameterDescriptor::to_interface sends
    //     GainAutomation through gain_to_slider_position_with_max
    //     (parameter_descriptor.cc:439) and TrimAutomation through
    //     (dB (val) - dB (lower)) / range a few lines below at :441.
    //
    //     Asserted against std::pow directly rather than against anything in
    //     this project, because the easiest wrong thing to write here is to
    //     reuse FaderLaw since the function was already there, and a test that
    //     compared against FaderLaw would agree with that mistake.
    {
        double worstRelative = 0.0;
        double worstTaper = 0.0;

        for (int tenths = -200; tenths <= 200; ++tenths)
        {
            const double db = (double) tenths / 10.0;
            const double wanted = std::pow (10.0, db / 20.0);
            const double got = StripInput::trimGain (db);

            worstRelative = std::max (worstRelative, std::abs (got - wanted) / wanted);

            // How far the fader's taper is from this. Not an assertion about
            // the taper: it is the scale the tolerance above has to be read
            // against, because a tolerance means nothing beside an unnamed
            // alternative.
            //
            // The WORST difference and not the closest, which is a correction
            // rather than a preference. The two curves cross, at about -3.6 dB,
            // so the closest they come is a thousandth and that figure says
            // nothing about either of them. It is also the reason a test that
            // compared a trim against the fader instead of against pow would
            // pass at one figure and fail everywhere else, rather than the
            // other way round.
            worstTaper = std::max (worstTaper,
                                   std::abs (FaderLaw::dbToPosition (db) - wanted) / wanted);
        }

        check (worstRelative < 1.0e-15,
               "a trim's gain is not 10 to the db over 20: worst relative error "
                   + std::to_string (worstRelative));

        check (worstTaper > 0.5,
               "the fader's taper now sits within half of a decibel gain across the trim's"
               " whole range, so this check can no longer tell the two laws apart");

        std::printf ("  trim gain against pow (10, db / 20): worst relative error %.3g;"
                     " the fader taper is out by up to %.3g over the same range\n",
                     worstRelative, worstTaper);

        // Exactly one at the detent, which is what lets the engine skip the
        // whole stage on a strip nobody has touched, and which no taper borrowed
        // from a fader position would give.
        checkExact (StripInput::trimGain (0.0), 1.0, "a trim at the detent is not exactly unity");

        // A few figures a reader would check by hand.
        checkClose (StripInput::trimGain (6.0),   1.9952623149688795, 1.0e-12, "+6 dB of trim");
        checkClose (StripInput::trimGain (-6.0),  0.5011872336272722, 1.0e-12, "-6 dB of trim");
        checkClose (StripInput::trimGain (20.0),  10.0, 1.0e-12, "the top of the trim range");
        checkClose (StripInput::trimGain (-20.0), 0.1,  1.0e-12, "the bottom of the trim range");

        // And the text layer and the control agree about the range, which is
        // the only thing joining them: a figure typed into the readout must be
        // one the stage will accept unchanged.
        std::mt19937 rng (181818u);
        std::uniform_real_distribution<double> draw (-60.0, 60.0);

        for (int i = 0; i < 100000; ++i)
        {
            const double db = draw (rng);
            const std::string typed = ControlText::formatTrimDb (db);
            const auto parsed = ControlText::parseTrimDb (typed, StripInput::trimRangeDb);

            if (! parsed.has_value())
            {
                fail ("a trim readout is refused by its own parser: \"" + typed + "\"");
                continue;
            }

            checkExact (StripInput::clampTrimDb (*parsed), *parsed,
                        "a figure the trim readout accepts is clamped again by the control");
        }
    }

    //=========================================================================
    // THE SHARED PARSER
    //=========================================================================

    // -----------------------------------------------------------------------
    // 19. What parseDb takes and what it refuses. A list of decisions rather
    //     than a property: "6k" is a typo, and a parser that reads it as 6 sets
    //     a control to a figure nobody asked for when it had a perfectly good
    //     value before.
    {
        const double floorDb = FaderLaw::floorDb;
        const double ceilingDb = FaderLaw::ceilingDb;

        auto parsedIs = [floorDb, ceilingDb] (const std::string& text, double expected,
                                              const std::string& what)
        {
            const auto got = ControlText::parseDb (text, floorDb, ceilingDb);

            if (! got.has_value())
                fail (what + ": \"" + text + "\" was refused");
            else
                checkClose (*got, expected, 1.0e-9, what + " for \"" + text + "\"");
        };

        auto refused = [floorDb, ceilingDb] (const std::string& text, const std::string& what)
        {
            if (const auto got = ControlText::parseDb (text, floorDb, ceilingDb); got.has_value())
                fail (what + ": \"" + text + "\" was accepted as " + std::to_string (*got));
        };

        parsedIs ("-6",      -6.0, "a plain figure");
        parsedIs ("-6.0",    -6.0, "a figure with a decimal");
        parsedIs ("-6.5",    -6.5, "a figure with a half");
        parsedIs ("0",        0.0, "unity typed as zero");
        parsedIs ("-0",       0.0, "a negative zero typed in");
        parsedIs ("+3",       3.0, "an explicit plus");
        parsedIs ("3",        3.0, "a boost without a sign");

        // Both decimal separators, because Ardour parses in the user's locale
        // and a comma is a decimal point to half of Europe. This header has no
        // locale, so it takes either rather than refusing a figure somebody
        // typed correctly for where they live.
        parsedIs ("-6,5",    -6.5, "a comma as the decimal separator");
        parsedIs ("-6,5 dB", -6.5, "a comma and the unit together");

        // The unit, in any case, with a space in front of it but not inside the
        // figure.
        parsedIs ("-6 dB",   -6.0, "the unit with a space");
        parsedIs ("-6dB",    -6.0, "the unit without a space");
        parsedIs ("-6 db",   -6.0, "the unit in lower case");
        parsedIs ("-6 DB",   -6.0, "the unit in upper case");
        parsedIs ("-6 Db",   -6.0, "the unit in mixed case");
        parsedIs ("-6  dB",  -6.0, "two spaces in front of the unit");
        parsedIs ("-6\tdB",  -6.0, "a tab in front of the unit");
        parsedIs ("  -6  ",  -6.0, "surrounding space");
        parsedIs ("  -6 dB ", -6.0, "space at both ends and in front of the unit");
        parsedIs ("-6 dB\t",  -6.0, "a tab after the unit");

        // An exponent is a figure somebody could mean, and the clamp is where
        // an unreasonable one is dealt with.
        parsedIs ("1e2",      ceilingDb, "an exponent, clamped");
        parsedIs ("-1e2",     floorDb,   "a negative exponent, clamped");
        parsedIs ("1.5e1",    ceilingDb, "an exponent with a mantissa, clamped");

        // inf is a figure and not garbage, because C's own strtod reads it as
        // one and -inf is what a closed fader prints. It lands on an end
        // through the clamp with no special case.
        parsedIs ("-inf",     floorDb,   "the readout's own -inf");
        parsedIs ("inf",      ceilingDb, "a positive infinity");
        parsedIs ("infinity", ceilingDb, "an infinity spelled out");

        // Out of range clamps rather than failing.
        parsedIs ("20",   ceilingDb, "a figure above the ceiling");
        parsedIs ("-500", floorDb,   "a figure below the floor");

        refused ("",           "nothing typed");
        refused ("   ",        "only space");
        refused ("\t",         "only a tab");
        refused ("abc",        "a word");
        refused ("dB",         "the unit with no figure");
        refused ("-",          "a sign with no figure");
        refused ("+",          "a plus with no figure");
        refused (".",          "a decimal point on its own");
        refused ("6k",         "a figure with a typo after it");
        refused ("6 dB extra", "a figure with words after it");
        refused ("6 dBs",      "the unit with something after it");
        refused ("6dBdB",      "the unit twice");
        refused ("nan",        "a value that is not a number");
        refused ("-nan",       "a signed value that is not a number");
        refused ("0x10",       "hexadecimal, which strtod reads as 16 and nobody types");
        refused ("0X10",       "hexadecimal in upper case");
        refused ("+ 6",        "a space inside the figure");
        refused ("- 6",        "a space after the sign");
        refused ("6 6",        "two figures");

        // The decibel ends are the control's, not this function's, so the same
        // text through a different pair of bounds comes back at those bounds.
        // That is the property that lets one parser serve a fader, a send and a
        // trim without any of them knowing about the others.
        for (auto bounds : { std::pair<double, double> { -12.0, 12.0 },
                             std::pair<double, double> { -90.0, 10.0 },
                             std::pair<double, double> { -6.0, 0.0 } })
        {
            const auto high = ControlText::parseDb ("1000", bounds.first, bounds.second);
            const auto low  = ControlText::parseDb ("-1000", bounds.first, bounds.second);

            if (high.has_value())
                checkExact (*high, bounds.second, "parseDb does not clamp to the ceiling it was given");

            if (low.has_value())
                checkExact (*low, bounds.first, "parseDb does not clamp to the floor it was given");
        }

        // A fuzz, for the sanitizers and for the one invariant that holds over
        // every input: whatever comes back is inside the bounds it was given
        // and is a number.
        std::mt19937 rng (987654u);
        const std::string alphabet = "0123456789+-., \tdDbBxXeEinfa";
        std::uniform_int_distribution<int> lengthDraw (0, 10);
        std::uniform_int_distribution<std::size_t> charDraw (0, alphabet.size() - 1);

        int accepted = 0;

        for (int i = 0; i < 300000; ++i)
        {
            std::string s;
            const int n = lengthDraw (rng);

            for (int c = 0; c < n; ++c)
                s += alphabet[charDraw (rng)];

            const auto got = ControlText::parseDb (s, floorDb, ceilingDb);

            if (! got.has_value())
                continue;

            ++accepted;

            if (! (*got >= floorDb && *got <= ceilingDb))
                fail ("parseDb accepted \"" + s + "\" as " + std::to_string (*got)
                      + ", which is outside the bounds it was given");
        }

        check (accepted > 1000, "the parseDb fuzz accepted almost nothing, so it is asserting nothing");
        std::printf ("  %d of 300000 generated strings were accepted as decibel figures\n", accepted);
    }

    // -----------------------------------------------------------------------
    // 21. THE STEP MUST NOT BE FINER THAN THE FIGURE.
    //
    //     A JUCE slider quantises a typed value to its own interval AFTER the
    //     parser has returned it, and then reprints the quantised figure, so a
    //     control whose step is finer than its readout's own quantum replaces
    //     what somebody typed with something else and shows them that instead.
    //
    //     This is not a formula check. It is the property the three steps in
    //     ControlText.h exist to satisfy, asserted the way the control
    //     actually behaves: print a figure, parse it, snap it the way JUCE
    //     snaps it, print it again, and require the text not to have moved.
    //
    //     An audit found the fader carrying a 0.001 step from the days when it
    //     had no text box at all. 351 of the 1001 figures its readout can
    //     print came back changed, by up to 0.24 dB, because FaderLaw is
    //     piecewise linear in decibels and 0.001 of travel is 0.48 dB in the
    //     bottom segment: typing -72.0 showed -71.8, and typing -89.9 showed
    //     -inf. Nothing in this repository could see it, because the step was
    //     a number beside a slider in a file that needs JUCE. It is a constant
    //     in the header now so that this check can reach it, which is the
    //     whole reason it moved.
    {
        // JUCE's own, read at 9.0.3 rather than remembered:
        // NormalisableRange::snapToLegalValue is
        // `start + interval * floor ((v - start) / interval + 0.5)`, clamped,
        // and an interval of zero means no snapping at all.
        auto snap = [] (double v, double start, double end, double interval)
        {
            if (interval > 0.0)
                v = start + interval * std::floor ((v - start) / interval + 0.5);

            return std::min (std::max (v, start), end);
        };

        // The fader, over every figure its readout can print.
        {
            int moved = 0;
            std::string worst;

            for (int i = 0; i <= 2000; ++i)
            {
                const double position = FaderLaw::minPosition
                                      + (FaderLaw::maxPosition - FaderLaw::minPosition) * (double) i / 2000.0;
                const auto printed = ControlText::formatLevel (position);
                const auto typed   = ControlText::parseLevel (printed);

                if (! typed.has_value())
                {
                    fail ("the fader's own readout \"" + printed + "\" is refused by its parser");
                    continue;
                }

                const auto landed = snap (*typed, FaderLaw::minPosition, FaderLaw::maxPosition,
                                          ControlText::levelStep);

                if (const auto again = ControlText::formatLevel (landed); again != printed)
                {
                    ++moved;

                    if (worst.empty())
                        worst = printed + " -> " + again;
                }
            }

            check (moved == 0,
                   "the fader's step moves a typed figure: " + std::to_string (moved)
                       + " of 2001 change, worst " + worst);
            std::printf ("  fader: 2001 printable figures survive its step of %g\n",
                         ControlText::levelStep);
        }

        // The pan, over every one of the 201 strings it can print.
        {
            int moved = 0;

            for (int i = -200; i <= 200; ++i)
            {
                const double position = (double) i / 200.0;
                const auto printed = ControlText::formatPan (position);
                const auto typed   = ControlText::parsePan (printed);

                if (! typed.has_value())
                {
                    fail ("the pan's own readout \"" + printed + "\" is refused by its parser");
                    continue;
                }

                const auto landed = snap (*typed, -1.0, 1.0, ControlText::panStep);

                if (ControlText::formatPan (landed) != printed)
                    ++moved;
            }

            check (moved == 0, "the pan's step moves a typed figure: " + std::to_string (moved) + " of 401");
            std::printf ("  pan:   401 positions survive its step of %g\n", ControlText::panStep);
        }

        // The trim, over its whole range at the resolution it prints.
        {
            const double range = StripInput::trimRangeDb;
            int moved = 0;

            for (int i = 0; i <= 4800; ++i)
            {
                const double db = -range + 2.0 * range * (double) i / 4800.0;
                const auto printed = ControlText::formatTrimDb (db);
                const auto typed   = ControlText::parseTrimDb (printed, range);

                if (! typed.has_value())
                {
                    fail ("the trim's own readout \"" + printed + "\" is refused by its parser");
                    continue;
                }

                const auto landed = snap (*typed, -range, range, ControlText::trimStepDb);

                if (ControlText::formatTrimDb (landed) != printed)
                    ++moved;
            }

            check (moved == 0, "the trim's step moves a typed figure: " + std::to_string (moved) + " of 4801");
            std::printf ("  trim:  4801 figures survive its step of %g\n", ControlText::trimStepDb);
        }

        // And the check that this check is worth having: the step the fader
        // actually shipped with has to be caught by it. Without this, a step
        // of zero passes trivially and nobody learns whether the sweep above
        // can see anything at all.
        {
            int moved = 0;

            for (int i = 0; i <= 2000; ++i)
            {
                const double position = FaderLaw::minPosition
                                      + (FaderLaw::maxPosition - FaderLaw::minPosition) * (double) i / 2000.0;
                const auto printed = ControlText::formatLevel (position);
                const auto typed   = ControlText::parseLevel (printed);

                if (! typed.has_value())
                    continue;

                const auto landed = snap (*typed, FaderLaw::minPosition, FaderLaw::maxPosition, 0.001);

                if (ControlText::formatLevel (landed) != printed)
                    ++moved;
            }

            check (moved > 100,
                   "the step sweep cannot see the 0.001 step the fader shipped with, so it is asserting nothing");
            std::printf ("  the 0.001 step an audit removed moves %d of 2001 figures\n", moved);
        }
    }

    // -----------------------------------------------------------------------
    // 18. The time offset readout and its parser. TrackOffset.h carries what
    //     the control means; this is about the text layer only.
    //
    //     Three things that could each be wrong on their own: the printer
    //     keeping exactly one spelling of zero at two decimal places rather
    //     than one, the parser taking "ms" and refusing every other unit, and
    //     the round trip over the whole travel at the readout's own
    //     quantisation.
    {
        const double travel = TrackOffset::limitMs;

        // One spelling of zero, at the precision this printer actually uses.
        // The guard it shares with the decibel printer was written for one
        // decimal place, so a second decimal is exactly where a guard that
        // compares against a literal would stop working.
        checkText (ControlText::formatOffsetMs (0.0),    "0.00", "an offset at none does not print 0.00");
        checkText (ControlText::formatOffsetMs (-0.0),   "0.00", "a negative zero offset prints a sign");
        checkText (ControlText::formatOffsetMs (-0.004), "0.00", "an offset rounding to zero from below prints a sign");
        checkText (ControlText::formatOffsetMs (0.004),  "0.00", "an offset rounding to zero from above prints a sign");

        // And signed everywhere else, which is the whole of what a reader needs
        // from it: late and early are opposite instructions.
        checkText (ControlText::formatOffsetMs (12.5),  "+12.50", "a late offset does not print its sign");
        checkText (ControlText::formatOffsetMs (-12.5), "-12.50", "an early offset does not print its sign");

        for (int i = 0; i < 4001; ++i)
        {
            const double ms = -travel + 2.0 * travel * (double) i / 4000.0;
            const auto printed = ControlText::formatOffsetMs (ms);

            if (printed == "+0.00" || printed == "-0.00")
                fail ("an offset prints a signed zero: \"" + printed + "\"");

            if (ms > 0.005 && printed[0] != '+')
                fail ("a late offset does not print a leading plus: \"" + printed + "\"");
        }

        // The unit, which is the one thing this parser does that the decibel
        // one does not. Refusing a figure nobody can be sure of leaves the
        // control where it was, which is the right answer: reading "12.5 s" as
        // 12.5 would be a thousandth of what somebody asked for.
        check (ControlText::parseOffsetMs ("12.5", travel).has_value(),
               "a bare figure is refused");
        check (ControlText::parseOffsetMs ("12.5 ms", travel).has_value(),
               "the figure with its own unit is refused");
        check (ControlText::parseOffsetMs ("12.5ms", travel).has_value(),
               "the figure with its unit against it is refused");
        check (ControlText::parseOffsetMs ("12.5 MS", travel).has_value(),
               "the unit in capitals is refused");
        check (! ControlText::parseOffsetMs ("12.5 s", travel).has_value(),
               "seconds are read as milliseconds, which is a thousandth of what was asked for");
        check (! ControlText::parseOffsetMs ("12.5 dB", travel).has_value(),
               "a decibel figure is accepted as a time");
        check (! ControlText::parseOffsetMs ("ms", travel).has_value(),
               "a unit with no figure is accepted");
        check (! ControlText::parseOffsetMs ("0x10", travel).has_value(),
               "a hexadecimal figure is accepted, so a stray x sets a time nobody asked for");

        // The travel, clamped at both ends the way every other control in this
        // header clamps rather than refusing.
        if (const auto past = ControlText::parseOffsetMs ("9000", travel))
            checkClose (*past, travel, 1.0e-12, "a figure past the travel did not clamp to it");
        else
            fail ("a figure past the travel was refused rather than clamped");

        if (const auto past = ControlText::parseOffsetMs ("-9000", travel))
            checkClose (*past, -travel, 1.0e-12, "a figure past the travel did not clamp to it");
        else
            fail ("a figure past the travel was refused rather than clamped");

        // And the round trip, at the readout's own quantisation, over the
        // whole travel in both directions.
        for (int hundredths = -50000; hundredths <= 50000; hundredths += 7)
        {
            const double ms = (double) hundredths / 100.0;
            const std::string printed = ControlText::formatOffsetMs (ms);
            const auto parsed = ControlText::parseOffsetMs (printed, travel);

            if (! parsed.has_value())
            {
                fail ("the offset readout printed something its parser refuses: \"" + printed + "\"");
                continue;
            }

            checkClose (*parsed, ms, 1.0e-9, "an offset figure does not come back as itself");
            checkText (ControlText::formatOffsetMs (*parsed), printed,
                       "printing a parsed offset does not give the readout back");
        }
    }

    // -----------------------------------------------------------------------
    // 19. The shared spelling of zero, on its own, because two printers now
    //     depend on it and it has to leave everything that is not a plain
    //     printed figure alone.
    {
        checkText (ControlText::oneSpellingOfZero ("-0.0"),   "0.0",   "a signed zero at one decimal survives");
        checkText (ControlText::oneSpellingOfZero ("+0.000"), "0.000", "a signed zero at three decimals survives");
        checkText (ControlText::oneSpellingOfZero ("-0"),     "0",     "a signed zero with no point survives");
        checkText (ControlText::oneSpellingOfZero ("0.0"),    "0.0",   "an unsigned zero was altered");
        checkText (ControlText::oneSpellingOfZero ("-6.0"),   "-6.0",  "a real negative figure lost its sign");
        checkText (ControlText::oneSpellingOfZero ("-0.1"),   "-0.1",  "a small negative figure lost its sign");
        checkText (ControlText::oneSpellingOfZero ("+0.01"),  "+0.01", "a small positive figure lost its sign");

        // The one that matters for the fader: `-inf` is a figure this header
        // prints on purpose and it is not a zero, whatever its digits do.
        checkText (ControlText::oneSpellingOfZero ("-inf"), "-inf", "the closed fader lost its sign");
        checkText (ControlText::oneSpellingOfZero (""),     "",     "an empty string was altered");
    }

    if (failures == 0)
        std::printf ("ControlTextTest: all checks passed\n");
    else
        std::printf ("ControlTextTest: %d check(s) failed\n", failures);

    return failures == 0 ? 0 : 1;
}
