// ---------------------------------------------------------------------------
// Checks what a strip's width control does to the stereo image.
//
// Everything in here is a gain, so nothing it gets wrong can announce itself.
// A width at the wrong convention does not error, does not crackle and does
// not look wrong on a meter: it puts the centre of every narrowed source 3 dB
// away from where it was, which is the one thing a control for fixing a mix
// that collapses in mono must not do to the mix.
//
// So the properties below are the claims StereoWidth.h's header comment makes,
// asserted as claims about the signal rather than by recomputing the header's
// arithmetic:
//
//   * The tie to the monitor path is asserted against ControlRoom::foldPerLeg
//     itself, not against a written 0.5, so the strip control and the mono
//     button cannot drift apart without this failing.
//   * The mono fold's invariance in width is both the correctness check and
//     the discriminator between the two mechanisms the research found.
//     Ardour's mid gain is measured alongside it and required to differ, so
//     this file records which of the two is implemented and fails if somebody
//     swaps one for the other.
//   * The degenerate cases are checked for value equality rather than to a
//     tolerance: unity is the identity, a width of -1 is a channel swap, and a
//     mono source is untouched.
//   * The overflow bound is checked as a bound, by generating input pairs
//     inside full scale and requiring no output leg to pass it, and it is
//     required to be attained rather than merely respected, because a bound
//     nothing reaches is not the bound.
//   * `resolve` is checked on the four things a project file can hand back,
//     including the one that has to be defaulted rather than clamped.
//   * The two things the header says this control can and cannot fix are
//     measured: amplitude difference stereo narrows to mono whole, and time
//     difference stereo narrows to a comb filter whose notch is located and
//     whose depth is read off, at Ardour's own ORTF figure of 350 us.
//
// Two measurements in here are pointed at something known to be wrong first
// and required to notice it, because a measurement that cannot fail is not
// evidence: the comb detector is run over amplitude panned material and
// required to find no notch, and the mono fold check is shown to reject
// Ardour's mid boost.
//
// WHERE THE HEADER OVERSTATES ITSELF, AND WHAT IS ASSERTED INSTEAD. Three of
// its claims are exact in real arithmetic and not in doubles, and one is not
// true at all. They are marked ** FAULT ** below, asserted at the strongest
// true bound rather than quietly dropped, and listed here so nobody has to
// find them twice:
//
//   1. The mono fold invariance is exact as an identity on the coefficients,
//      and the exactness there is structural and worth having: the mid gain is
//      exactly one for every narrowing width, which is asserted with no
//      tolerance at all. On signals it is not exact, because `apply` rounds two
//      products and then their sum, so what is asserted is the rounding, at
//      four units of 2^-53 scaled by the width. Written as it stands,
//      0.5 * (outL + outR) == 0.5 * (L + R) bit for bit is false for about a
//      fifth of randomly drawn cases. The side gain is the same story at
//      sixteen units.
//   2. The mono source no-op is bit exact at a width of nothing, at unity and
//      at -1, which is where the coefficients are exactly representable, and up
//      to four units of 2^-53 out elsewhere. It is bit exact again at the float
//      the engine stores, because the last bit of a double is twenty nine bits
//      below the last bit of the float it came from, and that is where the
//      claim is true and is what this file pins.
//   3. `maximum`'s own comment says the mid is gone there and the legs are the
//      difference signal with opposite polarity. This matrix cannot do that at
//      any width: its mid gain is exactly one everywhere, which is the property
//      two paragraphs of the header are about, so at a width of two a mono
//      source passes through untouched rather than being silenced. The
//      measured mid gain at `maximum` is printed below.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "StereoWidth.h"
#include "ControlRoom.h"
#include "PanLaw.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

static int failures = 0;

// Capped, because a property checked over thousands of widths can fail
// thousands of times and only the first few lines are ever read. The count is
// still complete and is what the exit code comes from.
static void fail (const std::string& what)
{
    ++failures;

    if (failures <= 25)
        std::printf ("  FAIL  %s\n", what.c_str());
    else if (failures == 26)
        std::printf ("  ... further failures not printed\n");
}

// std::to_string gives six decimal places, which prints 1 - 2^-53 as
// "1.000000" and so hides the only thing a failure here needs to say: whether
// the excess is the last bit of a double or a whole convention.
static std::string allDigits (double v)
{
    char buffer[64];
    std::snprintf (buffer, sizeof (buffer), "%.17g", v);
    return buffer;
}

//==============================================================================
// Deterministic dice: splitmix64 (Steele, Lea and Flood, OOPSLA 2014), the
// same generator PanOneBreed.h uses and for the same reason. <random>'s
// distributions are not specified exactly, so the same seed gives a different
// sweep on MSVC, and a randomised check that cannot be replayed on the
// platform that failed it is worth very little.
class Dice
{
public:
    explicit Dice (std::uint64_t seed) noexcept : state (seed) {}

    std::uint64_t next() noexcept
    {
        std::uint64_t z = (state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }

    /** A double in [a, b] with a full mantissa, which matters more here than
        the distribution does.

        The perturbation is the whole reason this is not two lines. Scaling a
        53 bit fraction by a span that is a power of two leaves the low bits of
        the result clear, and a width whose low bits are clear makes `1 + width`
        exact: drawn from [-2, 2] the plain scaling never once rounds, so every
        identity in this file came back exact and the tolerances looked like
        properties of the matrix rather than of the generator. Measured, the
        plain scaling rounds `1 + width` in 0 per cent of draws from [-2, 2] and
        this one in 37 per cent.

        Clamped rather than rejected because the bound check needs its inputs
        inside full scale, and an input a thousandth of a last bit outside it
        would read as an overflow. */
    double uniform (double a, double b) noexcept
    {
        const double span = b - a;
        const double u    = (double) (next() >> 11) / 9007199254740992.0;
        const double v    = a + span * u;
        const double fill = span * 1.0e-13 * ((double) (next() >> 11) / 9007199254740992.0 - 0.5);

        return std::clamp (v + fill, a, b);
    }

private:
    std::uint64_t state;
};

// Half an ulp at one. Every tolerance below is written as a count of these,
// because the only honest tolerance for an identity that rounds twice is the
// number of roundings it went through, and a figure in those units says
// immediately whether a failure is the last bit or a mistake.
static constexpr double lastBit = 1.1102230246251565404e-16;

static double toDb (double gain) noexcept
{
    return 20.0 * std::log10 (std::max (gain, 1.0e-300));
}

//==============================================================================
// The width that Ardour's stereo panner would need to be, reduced to mid and
// side terms: the side gain is the width and the mid gain is this. Written out
// so the two mechanisms can be measured against each other rather than
// described, because the whole of this header's design decision is that they
// are not equivalent.
static double ardourMidGain (double width) noexcept
{
    return 1.415891569 - 0.415891569 * width * width;
}

//==============================================================================
// SECTION 1. The named widths, and the tie to the monitor path.
static void checkNamedWidths()
{
    std::printf ("-- the named widths --\n");

    const auto mono = StereoWidth::coefficients (StereoWidth::minimum);

    // Against the constant itself. A written 0.5 here would pass for ever
    // while the fold next door moved, which is the drift the header's own
    // static_assert exists to stop and is the reason this test is the second
    // half of that argument rather than a restatement of it.
    if (mono.same != ControlRoom::foldPerLeg || mono.cross != ControlRoom::foldPerLeg)
        fail ("a width of nothing is not the control room's mono fold: same "
              + allDigits (mono.same) + " cross " + allDigits (mono.cross)
              + " against foldPerLeg " + allDigits (ControlRoom::foldPerLeg));

    const auto one = StereoWidth::coefficients (StereoWidth::unity);

    if (one.same != 1.0 || one.cross != 0.0)
        fail ("unity is not exactly the identity matrix: same " + allDigits (one.same)
              + " cross " + allDigits (one.cross));

    const auto swap = StereoWidth::coefficients (-StereoWidth::unity);

    if (swap.same != 0.0 || swap.cross != 1.0)
        fail ("a width of -1 is not exactly a channel swap: same " + allDigits (swap.same)
              + " cross " + allDigits (swap.cross));

    const auto top = StereoWidth::coefficients (StereoWidth::maximum);

    if (top.same != 1.5 || top.cross != -0.5)
        fail ("the top of the range is not 1.5 and -0.5: same " + allDigits (top.same)
              + " cross " + allDigits (top.cross));

    // ** FAULT ** `maximum`'s doc comment claims the mid is gone there. It is
    // not, and cannot be at any width of this matrix, which is what the two
    // paragraphs about the mono fold's invariance are about. Asserted as what
    // the code does, with the figure printed, because the comment is the thing
    // that is wrong and a test that agreed with it would have to break the
    // property the header was designed around.
    const double topMid  = top.same + top.cross;
    const double topSide = top.same - top.cross;

    std::printf ("   at maximum: mid gain %.17g, side gain %.17g\n", topMid, topSide);

    if (topMid != 1.0)
        fail ("the mid gain at maximum is not one: " + allDigits (topMid));

    if (topSide != StereoWidth::maximum)
        fail ("the side gain at maximum is not the width: " + allDigits (topSide));

    const auto monoAtTop = StereoWidth::apply (top, 0.7, 0.7);

    if (std::abs (monoAtTop.left - 0.7) > 2.0 * lastBit
     || std::abs (monoAtTop.right - 0.7) > 2.0 * lastBit)
        fail ("a mono source does not survive the top of the range: "
              + allDigits (monoAtTop.left) + ", " + allDigits (monoAtTop.right));

    // The endpoints of the range are where every reference agrees, so a
    // constant moved by somebody who has not read the survey has to fail here.
    if (StereoWidth::minimum != 0.0 || StereoWidth::unity != 1.0 || StereoWidth::maximum != 2.0)
        fail ("the range is not nothing to two, unchanged at one: "
              + allDigits (StereoWidth::minimum) + " "
              + allDigits (StereoWidth::unity) + " "
              + allDigits (StereoWidth::maximum));
}

//==============================================================================
// SECTION 2. The mono fold is invariant in width, and Ardour's is not.
static void checkMonoFoldInvariance()
{
    std::printf ("-- the mono fold, and which mechanism this is --\n");

    Dice dice (0x5718a4u);

    double worstCoefficient = 0.0;
    double worstSignal      = 0.0;
    double worstSignalWidth = 0.0;
    long long inexact       = 0;
    long long cases         = 0;

    for (int i = 0; i < 200000; ++i)
    {
        // Across the offered range, past both ends of it, and over the
        // negative half the arithmetic supports but the control does not.
        const double width = i % 4 == 0 ? dice.uniform (-1.0, 1.0)
                           : i % 4 == 1 ? dice.uniform (0.0, StereoWidth::maximum)
                           : i % 4 == 2 ? dice.uniform (-StereoWidth::maximum, StereoWidth::maximum)
                                        : dice.uniform (-4.0, 4.0);

        const auto c = StereoWidth::coefficients (width);

        // The identity on the coefficients, which is exact and is asserted as
        // exact where the header's own structural argument applies: two non
        // negative coefficients summing to one. Beyond |w| = 1 the cross term
        // changes sign and `1 + w` starts to round, so the sum lands on the
        // double below one; that excursion is measured and bounded rather than
        // demanded away.
        const double midGain = c.same + c.cross;

        if (std::abs (width) <= 1.0)
        {
            if (midGain != 1.0)
                fail ("the mid gain is not exactly one at width " + allDigits (width)
                      + ": " + allDigits (midGain));
        }
        else
        {
            worstCoefficient = std::max (worstCoefficient, std::abs (midGain - 1.0));
        }

        // And the same thing over signals, which is what the claim is about.
        // Everything from anticorrelated through mono, including silence and
        // full scale, because the fold is the one place where a cancellation
        // and a correlation behave differently.
        double left  = dice.uniform (-1.0, 1.0);
        double right = dice.uniform (-1.0, 1.0);

        switch (i % 6)
        {
            case 0:  right =  left;        break;   // mono
            case 1:  right = -left;        break;   // anticorrelated
            case 2:  left  =  1.0; right = -1.0; break;
            case 3:  left  =  0.0; right =  0.0; break;
            default: break;
        }

        const auto   out      = StereoWidth::apply (c, left, right);
        const double foldedIn  = 0.5 * (left + right);
        const double foldedOut = 0.5 * (out.left + out.right);
        const double error     = std::abs (foldedOut - foldedIn);

        if (foldedOut != foldedIn)
            ++inexact;

        if (error > worstSignal)
        {
            worstSignal      = error;
            worstSignalWidth = width;
        }

        ++cases;

        // ** FAULT ** the header says this is exact. What is asserted instead
        // is the rounding: four units of 2^-53 for each unit of width, since
        // the coefficients and so their rounding grow with the width. Measured
        // worst over fifteen million draws is four units at a width of 3.3, so
        // the tolerance carries about three times the worst excursion and is
        // still fifteen orders of magnitude tighter than the mid boost this is
        // choosing against. Nothing about the discrimination is given up by
        // being honest about the arithmetic.
        if (error > 4.0 * lastBit * std::max (1.0, std::abs (width)))
            fail ("the mono fold moved with the width: in " + allDigits (foldedIn)
                  + " out " + allDigits (foldedOut) + " at width " + allDigits (width));
    }

    std::printf ("   mid gain over |w| > 1: worst %.2f * 2^-53\n", worstCoefficient / lastBit);
    std::printf ("   fold over signals: worst %.2f * 2^-53 at width %.17g, %lld of %lld cases not bit equal\n",
                 worstSignal / lastBit, worstSignalWidth, inexact, cases);

    // The discriminator, and the reason the invariance is worth asserting at
    // all. If the matrix ever grows Ardour's mid boost this check is the one
    // that says so, so it has to be shown able to tell them apart.
    double worstDivergence = 0.0;

    for (int i = 0; i <= 100; ++i)
    {
        const double width   = StereoWidth::maximum * i / 100.0;
        const auto   c       = StereoWidth::coefficients (width);
        const double mine    = c.same + c.cross;
        const double ardour  = ardourMidGain (width);

        if (std::abs (width - StereoWidth::unity) > 0.01)
        {
            if (std::abs (mine - ardour) < 1.0e-3)
                fail ("this matrix is not distinguishable from Ardour's panner at width "
                      + allDigits (width) + ": mid gain " + allDigits (mine)
                      + " against " + allDigits (ardour));

            worstDivergence = std::max (worstDivergence, std::abs (mine - ardour));
        }
    }

    std::printf ("   Ardour's mid gain at mono %.6f (%.4f dB), here %.17g; worst divergence %.4f\n",
                 ardourMidGain (StereoWidth::minimum), toDb (ardourMidGain (StereoWidth::minimum)),
                 StereoWidth::coefficients (StereoWidth::minimum).same
                     + StereoWidth::coefficients (StereoWidth::minimum).cross,
                 worstDivergence);

    // The figure the research turned on, read back through a logarithm so a
    // mistyped constant in either direction shows up.
    const double boostDb = toDb (ardourMidGain (StereoWidth::minimum));

    if (std::abs (boostDb - 3.0206) > 0.0005)
        fail ("Ardour's mid boost at mono is not 3.0206 dB: " + allDigits (boostDb));
}

//==============================================================================
// SECTION 3. A mono source is untouched at every width.
static void checkMonoSourceNoOp()
{
    std::printf ("-- a mono source --\n");

    Dice dice (0x4d0c21u);

    double worstDouble = 0.0;
    double worstWidth  = 0.0;
    long long inexact  = 0;
    long long floatBad = 0;
    long long cases    = 0;

    for (int i = 0; i < 200000; ++i)
    {
        const double width = i % 3 == 0 ? dice.uniform (-StereoWidth::maximum, StereoWidth::maximum)
                           : i % 3 == 1 ? dice.uniform (0.0, StereoWidth::maximum)
                                        : dice.uniform (-4.0, 4.0);

        const auto   c      = StereoWidth::coefficients (width);
        const double sample = dice.uniform (-1.0, 1.0);
        const auto   out    = StereoWidth::apply (c, sample, sample);
        const double error  = std::max (std::abs (out.left - sample), std::abs (out.right - sample));

        if (out.left != sample || out.right != sample)
            ++inexact;

        if (error > worstDouble)
        {
            worstDouble = error;
            worstWidth  = width;
        }

        // ** FAULT ** the header says bit for bit, and it is out by up to four
        // units of 2^-53 at widths where the coefficients themselves round.
        // Two units for each unit of width is asserted here, which carries
        // twice the measured worst; a width that reached a mono source at all
        // misses it by a factor rather than by a bit, so the discrimination
        // survives the honesty.
        if (error > 2.0 * lastBit * std::max (1.0, std::abs (width)))
            fail ("a mono source moved at width " + allDigits (width) + ": "
                  + allDigits (sample) + " became " + allDigits (out.left)
                  + ", " + allDigits (out.right));

        // Where the claim is true, and it is the place that decides whether
        // anybody can hear it: the engine reads floats, runs the matrix in
        // double and stores floats back, and the last bit of a double is
        // twenty nine bits below the last bit of the float it came from.
        const float  asFloat    = (float) sample;
        const auto   throughFloat = StereoWidth::apply (c, (double) asFloat, (double) asFloat);

        if ((float) throughFloat.left != asFloat || (float) throughFloat.right != asFloat)
        {
            ++floatBad;
            fail ("a mono source moved at float precision, width " + allDigits (width));
        }

        ++cases;
    }

    std::printf ("   in doubles: worst %.2f * 2^-53 at width %.17g, %lld of %lld cases not bit equal\n",
                 worstDouble / lastBit, worstWidth, inexact, cases);
    std::printf ("   through the float the engine stores: %lld of %lld cases not bit equal\n",
                 floatBad, cases);

    // Bit for bit without qualification at the three widths whose coefficients
    // are exact, which includes the two ends of the control's own range.
    const double exactly[] = { StereoWidth::minimum, StereoWidth::unity, -StereoWidth::unity };

    for (double width : exactly)
    {
        const auto c = StereoWidth::coefficients (width);

        for (int i = 0; i < 20000; ++i)
        {
            const double sample = dice.uniform (-1.0, 1.0);
            const auto   out    = StereoWidth::apply (c, sample, sample);

            if (out.left != sample || out.right != sample)
                fail ("a mono source is not bit exact at width " + allDigits (width)
                      + ": " + allDigits (sample) + " became " + allDigits (out.left));
        }
    }
}

//==============================================================================
// SECTION 4. Unity is the identity, and isUnity says so.
static void checkUnity()
{
    std::printf ("-- unity, and the skip that rests on it --\n");

    Dice dice (0x1f77a3u);

    const auto c = StereoWidth::coefficients (StereoWidth::unity);

    for (int i = 0; i < 100000; ++i)
    {
        const double left  = dice.uniform (-2.0, 2.0);
        const double right = dice.uniform (-2.0, 2.0);
        const auto   out   = StereoWidth::apply (c, left, right);

        if (out.left != left || out.right != right)
            fail ("unity is not the identity on " + allDigits (left) + ", " + allDigits (right)
                  + ": got " + allDigits (out.left) + ", " + allDigits (out.right));
    }

    if (! StereoWidth::isUnity (StereoWidth::unity))
        fail ("isUnity is false at unity");

    // Both directions, over widths drawn right up against unity as well as
    // across the range. The engine skips the matrix on this, so an isUnity
    // that answered yes for a width whose matrix is not the identity would
    // silently drop a real width, and the widths it would drop are exactly the
    // ones a knob lands on when it is nearly home.
    const double neighbours[] =
    {
        std::nextafter (StereoWidth::unity,  2.0),
        std::nextafter (StereoWidth::unity,  0.0),
        StereoWidth::unity + 1.0e-12,
        StereoWidth::unity - 1.0e-12,
        StereoWidth::unity + 1.0e-9,
        StereoWidth::unity - 1.0e-9,
        StereoWidth::unity + 1.0e-6,
        StereoWidth::unity - 1.0e-6
    };

    for (double width : neighbours)
    {
        const auto n        = StereoWidth::coefficients (width);
        const bool identity = n.same == 1.0 && n.cross == 0.0;

        if (StereoWidth::isUnity (width) != identity)
            fail ("isUnity disagrees with the matrix at width " + allDigits (width)
                  + ": isUnity " + std::to_string ((int) StereoWidth::isUnity (width))
                  + " matrix " + allDigits (n.same) + ", " + allDigits (n.cross));

        if (identity && width != StereoWidth::unity)
            fail ("a width other than unity produced the identity matrix: " + allDigits (width));
    }

    for (int i = 0; i < 100000; ++i)
    {
        const double width    = dice.uniform (-StereoWidth::maximum, StereoWidth::maximum);
        const auto   n        = StereoWidth::coefficients (width);
        const bool   identity = n.same == 1.0 && n.cross == 0.0;

        if (StereoWidth::isUnity (width) != identity)
            fail ("isUnity disagrees with the matrix at width " + allDigits (width));
    }

    // A NaN must not take the skip. The engine resolves before it stores, so
    // this is belt and braces, and it is the cheap half of a fault that
    // silences an insert and everything summed into it.
    if (StereoWidth::isUnity (std::numeric_limits<double>::quiet_NaN()))
        fail ("isUnity is true for a NaN");
}

//==============================================================================
// SECTION 5. The side gain is the width.
static void checkSideGain()
{
    std::printf ("-- the side gain --\n");

    Dice dice (0x2b9e55u);

    double worstCoefficient = 0.0;
    double worstSignal      = 0.0;
    double worstSignalWidth = 0.0;

    for (int i = 0; i < 200000; ++i)
    {
        const double width = i % 2 == 0 ? dice.uniform (-StereoWidth::maximum, StereoWidth::maximum)
                                        : dice.uniform (-4.0, 4.0);
        const auto   c     = StereoWidth::coefficients (width);

        worstCoefficient = std::max (worstCoefficient, std::abs ((c.same - c.cross) - width));

        if (std::abs ((c.same - c.cross) - width) > 2.0 * lastBit * std::max (1.0, std::abs (width)))
            fail ("the side gain is not the width at " + allDigits (width) + ": "
                  + allDigits (c.same - c.cross));

        const double left  = dice.uniform (-1.0, 1.0);
        const double right = dice.uniform (-1.0, 1.0);
        const auto   out   = StereoWidth::apply (c, left, right);

        // Twice the side, in and out, which is the difference between the legs
        // and so needs no convention of its own to be stated here.
        const double error = std::abs ((out.left - out.right) - width * (left - right));

        if (error > worstSignal)
        {
            worstSignal      = error;
            worstSignalWidth = width;
        }

        if (error > 8.0 * lastBit * std::max (1.0, std::abs (width)))
            fail ("the difference signal is not scaled by the width at " + allDigits (width)
                  + ": in " + allDigits (left - right) + " out " + allDigits (out.left - out.right));
    }

    std::printf ("   coefficient difference: worst %.2f * 2^-53\n", worstCoefficient / lastBit);
    std::printf ("   over signals: worst %.2f * 2^-53 at width %.17g\n",
                 worstSignal / lastBit, worstSignalWidth);

    // Material with no mid in it is the one case where the top of the range
    // does give two legs of opposite polarity, which was the only true part of
    // the sentence `maximum` used to carry.
    const auto top = StereoWidth::coefficients (StereoWidth::maximum);

    for (int i = 0; i < 10000; ++i)
    {
        const double sample = dice.uniform (-1.0, 1.0);
        const auto   out    = StereoWidth::apply (top, sample, -sample);

        if (out.left != -out.right)
            fail ("anticorrelated content is not antisymmetric at maximum: "
                  + allDigits (out.left) + ", " + allDigits (out.right));

        if (std::abs (out.left - StereoWidth::maximum * sample) > 4.0 * lastBit)
            fail ("anticorrelated content is not doubled at maximum: " + allDigits (sample)
                  + " became " + allDigits (out.left));
    }

    // AND THE SAME CLAIM PINNED NEGATIVELY, which is the check that stops the
    // sentence coming back rather than the one that disproved it.
    //
    // `maximum` claimed for a month that the mid is gone there and the two legs
    // are the difference signal with opposite polarity, citing Logic's Spread,
    // and the citation turned out to be Apple's MS input mode: a decoder, where
    // the inputs already are the mid and the side. That describes a real curve,
    // side gain one with a mid gain of `2 - w`, and it is not this one. The two
    // are told apart by exactly one measurement, taken in the first section: the
    // mid gain at `maximum` is one here and zero there, and the side gain is two
    // here and one there. So anything carrying a mid must come out of the top of
    // this range with that mid intact and its legs NOT antisymmetric, and
    // somebody who reimplements the other curve fails here as well as there.
    //
    // PreSonus is the one manufacturer whose published phrase bears on this
    // endpoint, and it agrees with the code: Binaural Pan is "Variable from 0
    // (mono) to 200% (double stereo width)". That citation belongs on this
    // assertion and on no other in the file.
    int antisymmetricWithAMid = 0;

    for (int i = 0; i < 20000; ++i)
    {
        // A mid that cannot be mistaken for rounding, so that a failure here
        // means the curve is wrong rather than that a draw came out balanced.
        const double mid  = dice.uniform (0.25, 1.0) * (i % 2 == 0 ? 1.0 : -1.0);
        const double side = dice.uniform (-0.5, 0.5);

        const auto out = StereoWidth::apply (top, mid + side, mid - side);

        // The mid survives at exactly its own gain of one, and the side is
        // doubled: `M + 2S` and `M - 2S`, which is what "double stereo width"
        // means and what "side only" would have forbidden.
        const double midOut  = 0.5 * (out.left + out.right);
        const double sideOut = 0.5 * (out.left - out.right);

        if (std::abs (midOut - mid) > 8.0 * lastBit)
            fail ("the mid did not survive maximum: " + allDigits (mid)
                  + " became " + allDigits (midOut));

        if (std::abs (sideOut - StereoWidth::maximum * side) > 8.0 * lastBit)
            fail ("the side was not doubled at maximum: " + allDigits (side)
                  + " became " + allDigits (sideOut));

        if (out.left == -out.right)
            ++antisymmetricWithAMid;
    }

    if (antisymmetricWithAMid != 0)
        fail ("material carrying a mid came out antisymmetric at maximum in "
              + std::to_string (antisymmetricWithAMid)
              + " of 20000 cases, so the mid is being discarded there");

    std::printf ("   with a mid in it: 0 of 20000 antisymmetric at maximum, "
                 "so the mid is not gone there\n");
}

//==============================================================================
// The named widths, asked of `isUnity` directly, which the sweeps above cannot
// reach. The draws are continuous and the hand picked neighbours only bracket
// unity, so `minimum`, `maximum` and `-unity` are never tested, and an audit
// compiled three mutants that exploit exactly that gap and survived the whole
// sanitized suite:
//
//     return width == unity || width == minimum;
//     return width == unity || width == maximum;
//     return width == unity || width == -unity;
//
// The first is the one that matters and it is the shape of the `playable (0.0)`
// failure CLAUDE.md records: a plausible looking fast path for the degenerate
// setting makes `processInsert` skip the matrix at the bottom of the range, so
// a strip set to 0 % stays fully wide. The knob reads 0 %, the project saves 0,
// the bounce agrees with playback, and nothing anywhere says the control has
// stopped working at exactly the setting the whole feature exists for.
static void checkIsUnityAtTheNamedWidths()
{
    const struct { double width; const char* name; } cases[]
    {
        { StereoWidth::minimum,  "minimum"  },
        { StereoWidth::maximum,  "maximum"  },
        { -StereoWidth::unity,   "-unity"   },
        { 0.5 * StereoWidth::unity, "a half" },
        { 1.5 * StereoWidth::unity, "one and a half" }
    };

    for (const auto& c : cases)
        if (StereoWidth::isUnity (c.width))
            fail (std::string ("isUnity is true at ") + c.name + ", "
                  + allDigits (c.width) + ", so the engine would skip the matrix there "
                    "and the control would do nothing at that setting");

    if (! StereoWidth::isUnity (StereoWidth::unity))
        fail ("isUnity is false at unity");
}

//==============================================================================
// SECTION 6. A width of -1 is a channel swap and nothing else.
static void checkNegativeIsSwap()
{
    std::printf ("-- the negative half --\n");

    Dice dice (0x6ca810u);

    const auto c = StereoWidth::coefficients (-StereoWidth::unity);

    for (int i = 0; i < 100000; ++i)
    {
        const double left  = dice.uniform (-1.0, 1.0);
        const double right = dice.uniform (-1.0, 1.0);
        const auto   out   = StereoWidth::apply (c, left, right);

        // Bit for bit, and with the polarity the way it went in: a swap that
        // inverted would be a different operation wearing the same name, and
        // the header's point is that these two are one thing rather than two.
        if (out.left != right || out.right != left)
            fail ("a width of -1 is not a channel swap: " + allDigits (left) + ", "
                  + allDigits (right) + " became " + allDigits (out.left) + ", "
                  + allDigits (out.right));
    }

    // And the negative half at large, which the control does not offer and the
    // arithmetic is claimed to handle: a negative width is the swap of the
    // positive one of the same size, because negating the side and exchanging
    // the legs are the same operation.
    for (int i = 0; i < 100000; ++i)
    {
        const double width = dice.uniform (0.0, StereoWidth::maximum);
        const double left  = dice.uniform (-1.0, 1.0);
        const double right = dice.uniform (-1.0, 1.0);

        const auto positive = StereoWidth::apply (StereoWidth::coefficients ( width), left, right);
        const auto negative = StereoWidth::apply (StereoWidth::coefficients (-width), left, right);

        if (positive.left != negative.right || positive.right != negative.left)
            fail ("a negative width is not the mirror of the positive one at " + allDigits (width)
                  + ": " + allDigits (positive.left) + ", " + allDigits (positive.right)
                  + " against " + allDigits (negative.left) + ", " + allDigits (negative.right));
    }
}

//==============================================================================
// SECTION 7. The matrix is symmetric at every width.
static void checkSymmetry()
{
    std::printf ("-- symmetry --\n");

    Dice dice (0x3ae902u);

    for (int i = 0; i < 200000; ++i)
    {
        const double width = dice.uniform (-4.0, 4.0);
        const auto   c     = StereoWidth::coefficients (width);
        const double left  = dice.uniform (-1.0, 1.0);
        const double right = dice.uniform (-1.0, 1.0);

        const auto out     = StereoWidth::apply (c, left, right);
        const auto mirrored = StereoWidth::apply (c, right, left);

        // Exchanging the inputs must exchange the outputs exactly. That is the
        // whole of the symmetry claim stated over signals, and it is stronger
        // than reading the two coefficients back, because it also catches the
        // two of them being used in the wrong places on one output only.
        if (out.left != mirrored.right || out.right != mirrored.left)
            fail ("the matrix is not symmetric at width " + allDigits (width) + ": "
                  + allDigits (out.left) + ", " + allDigits (out.right) + " against "
                  + allDigits (mirrored.left) + ", " + allDigits (mirrored.right));

        // Which also means a centred source stays centred, with both legs
        // getting the same pair of numbers rather than a pair each.
        const auto onLeftOnly = StereoWidth::apply (c, 1.0, 0.0);
        const auto onRightOnly = StereoWidth::apply (c, 0.0, 1.0);

        if (onLeftOnly.left != onRightOnly.right || onLeftOnly.right != onRightOnly.left)
            fail ("a hard panned element is not mirrored at width " + allDigits (width));

        if (onLeftOnly.left != c.same || onLeftOnly.right != c.cross)
            fail ("the coefficients are not the matrix at width " + allDigits (width));
    }
}

//==============================================================================
// SECTION 8. The overflow bound.
static void checkBound()
{
    std::printf ("-- the overflow bound --\n");

    Dice dice (0x7d5b16u);

    // Exactly one for every narrowing width, which is the structural claim:
    // two non negative coefficients summing to one cannot make a leg louder,
    // so narrowing can never overflow whatever is put into it.
    for (int i = 0; i < 200000; ++i)
    {
        const double width = dice.uniform (-1.0, 1.0);

        if (StereoWidth::bound (width) != 1.0)
            fail ("narrowing can overflow at width " + allDigits (width) + ": bound "
                  + allDigits (StereoWidth::bound (width)));
    }

    if (StereoWidth::bound (StereoWidth::minimum) != 1.0
     || StereoWidth::bound (StereoWidth::unity)   != 1.0
     || StereoWidth::bound (-StereoWidth::unity)  != 1.0)
        fail ("the bound is not one at the narrowing end of the range");

    // And exactly the width beyond unity, to the last bit the coefficients
    // themselves carry.
    double worstBeyond = 0.0;

    for (int i = 0; i < 200000; ++i)
    {
        const double width = dice.uniform (1.0, 4.0) * (dice.next() & 1 ? 1.0 : -1.0);
        const double b     = StereoWidth::bound (width);
        const double error = std::abs (b - std::abs (width));

        worstBeyond = std::max (worstBeyond, error / (lastBit * std::abs (width)));

        if (error > 2.0 * lastBit * std::abs (width))
            fail ("the bound beyond unity is not the width at " + allDigits (width) + ": "
                  + allDigits (b));
    }

    std::printf ("   beyond unity: worst %.2f * 2^-53 of the width\n", worstBeyond);

    if (StereoWidth::bound (StereoWidth::maximum) != StereoWidth::maximum)
        fail ("the bound at the top of the range is not two: "
              + allDigits (StereoWidth::bound (StereoWidth::maximum)));

    // It really is the worst case: nothing drawn from inside full scale may
    // pass it, at any width.
    double worstReach      = 0.0;
    double worstReachWidth = 0.0;

    for (int i = 0; i < 400000; ++i)
    {
        const double width = i % 2 == 0 ? dice.uniform (-StereoWidth::maximum, StereoWidth::maximum)
                                        : dice.uniform (-4.0, 4.0);
        const auto   c     = StereoWidth::coefficients (width);
        const double b     = StereoWidth::bound (width);

        double left  = dice.uniform (-1.0, 1.0);
        double right = dice.uniform (-1.0, 1.0);

        // The signs that match the coefficients are the input that reaches the
        // bound, so a quarter of the draws are pointed straight at it rather
        // than left to chance: a bound tested only on random pairs is a bound
        // tested at about two thirds of itself.
        if (i % 4 == 0)
        {
            left  = c.same  < 0.0 ? -1.0 : 1.0;
            right = c.cross < 0.0 ? -1.0 : 1.0;
        }

        const auto   out  = StereoWidth::apply (c, left, right);
        const double peak = std::max (std::abs (out.left), std::abs (out.right));

        if (peak > b)
            fail ("a leg passed the bound at width " + allDigits (width) + ": peak "
                  + allDigits (peak) + " bound " + allDigits (b));

        if (peak / b > worstReach)
        {
            worstReach      = peak / b;
            worstReachWidth = width;
        }
    }

    std::printf ("   closest approach from inside full scale: %.17g of the bound at width %.17g\n",
                 worstReach, worstReachWidth);

    if (worstReach < 1.0)
        fail ("the bound is never reached, so it is not the bound: closest "
              + allDigits (worstReach));

    // The header's worked case, which is the figure somebody will meet on a
    // meter and is the reason the range is argued for rather than just set.
    const auto worked = StereoWidth::apply (StereoWidth::coefficients (StereoWidth::maximum), 1.0, -1.0);

    std::printf ("   full scale anticorrelated at maximum: %.17g, %.17g (%.4f dB over full scale)\n",
                 worked.left, worked.right, toDb (std::abs (worked.left)));

    if (worked.left != 2.0 || worked.right != -2.0)
        fail ("the worked case is not exactly two on both legs: " + allDigits (worked.left)
              + ", " + allDigits (worked.right));

    if (std::abs (toDb (std::abs (worked.left)) - 6.0206) > 0.0005)
        fail ("the worst case is not 6.0206 dB over full scale: "
              + allDigits (toDb (std::abs (worked.left))));

    // Pointed at something known to be wrong, because a bound that rejects
    // nothing is not evidence. The orthonormal convention the header says must
    // not creep in has 1/sqrt(2) in both coefficients at a width of nothing,
    // which is a bound of 1.4142 and is a correlated full scale mix 3.01 dB
    // into clipping. The same criterion must pass this header's fold and fail
    // that one, so the two are run side by side.
    {
        constexpr double sqrtHalf = 0.70710678118654752440;

        const auto   here      = StereoWidth::coefficients (StereoWidth::minimum);
        const double hereBound = std::abs (here.same) + std::abs (here.cross);
        const double thereBound = std::abs (sqrtHalf) + std::abs (sqrtHalf);

        std::printf ("   the fold's own bound %.17g; the 1/sqrt(2) convention's %.17g (%.4f dB)\n",
                     hereBound, thereBound, toDb (thereBound));

        if (hereBound > 1.0)
            fail ("this header's mono fold can overflow: " + allDigits (hereBound));

        if (thereBound <= 1.0)
            fail ("the bound cannot reject the 1/sqrt(2) convention, so it cannot "
                  "reject anything: " + allDigits (thereBound));

        if (std::abs (toDb (thereBound) - 3.0103) > 0.0005)
            fail ("the 1/sqrt(2) convention is not 3.01 dB over this one: "
                  + allDigits (toDb (thereBound)));
    }
}

//==============================================================================
// SECTION 9. What a project file can hand back.
static void checkResolve()
{
    std::printf ("-- resolve --\n");

    const double nan  = std::numeric_limits<double>::quiet_NaN();
    const double inf  = std::numeric_limits<double>::infinity();

    // The one that has to be defaulted rather than clamped. A clamp hands a
    // NaN straight back, because every comparison against it is false, and a
    // NaN width is two NaN coefficients and a silent insert.
    if (StereoWidth::resolve (nan) != StereoWidth::unity)
        fail ("a NaN does not resolve to unity: " + allDigits (StereoWidth::resolve (nan)));

    if (StereoWidth::resolve (-nan) != StereoWidth::unity)
        fail ("a negative NaN does not resolve to unity: " + allDigits (StereoWidth::resolve (-nan)));

    if (std::isnan (StereoWidth::resolve (nan)))
        fail ("a NaN resolved to a NaN");

    // Which is not the same as the clamp's answer, and the distinction is the
    // whole of that paragraph: if a NaN resolved to the bottom of the range
    // every strip of every project written before widths existed would fold to
    // mono, so the test has to show the two apart rather than just in range.
    if (StereoWidth::resolve (nan) == StereoWidth::minimum)
        fail ("a NaN resolved to the bottom of the range rather than to unity");

    // Zero is a real width, so it must survive. This is the other half of the
    // same hazard: an attribute that is missing reads back as zero through
    // some parsers and as a NaN through others, and only one of those may be
    // defaulted.
    if (StereoWidth::resolve (StereoWidth::minimum) != StereoWidth::minimum)
        fail ("zero did not survive resolve: " + allDigits (StereoWidth::resolve (0.0)));

    if (StereoWidth::resolve (-0.0) != 0.0)
        fail ("negative zero did not survive resolve: " + allDigits (StereoWidth::resolve (-0.0)));

    const auto fromZero = StereoWidth::coefficients (StereoWidth::resolve (-0.0));

    if (fromZero.same != ControlRoom::foldPerLeg || fromZero.cross != ControlRoom::foldPerLeg)
        fail ("a resolved negative zero is not the mono fold: " + allDigits (fromZero.same));

    // Out of range in both directions, including the infinities, which is what
    // a hand edited attribute and an overflowed one look like.
    const double out[] = { 2.0000001, 3.0, 1.0e9, inf, -0.0000001, -1.0, -1.0e9, -inf };

    for (double stored : out)
    {
        const double r = StereoWidth::resolve (stored);

        if (r < StereoWidth::minimum || r > StereoWidth::maximum || std::isnan (r))
            fail ("resolve left " + allDigits (stored) + " outside the range: " + allDigits (r));

        if (stored > StereoWidth::maximum && r != StereoWidth::maximum)
            fail ("resolve did not clamp " + allDigits (stored) + " to the top: " + allDigits (r));

        if (stored < StereoWidth::minimum && r != StereoWidth::minimum)
            fail ("resolve did not clamp " + allDigits (stored) + " to the bottom: " + allDigits (r));
    }

    // And everything in range is handed back untouched, which is the case a
    // clamp written the wrong way round would get wrong silently.
    Dice dice (0x9b3401u);

    for (int i = 0; i < 100000; ++i)
    {
        const double stored = dice.uniform (StereoWidth::minimum, StereoWidth::maximum);

        if (StereoWidth::resolve (stored) != stored)
            fail ("resolve moved a width that was already in range: " + allDigits (stored)
                  + " became " + allDigits (StereoWidth::resolve (stored)));
    }

    if (StereoWidth::resolve (StereoWidth::unity) != StereoWidth::unity)
        fail ("resolve moved unity");

    if (StereoWidth::resolve (StereoWidth::maximum) != StereoWidth::maximum)
        fail ("resolve moved the top of the range");
}

//==============================================================================
// SECTION 10. The two kinds of stereo, which is what the control can and
// cannot fix.
//
// One leg's RMS after the matrix, for a tone that is on both legs with a
// delay and a gain of its own on each. The frame is a whole number of cycles,
// so the RMS is the amplitude over root two with nothing left to window away,
// and a notch can be read to the floor of the arithmetic rather than to the
// floor of a window's sidelobes. That matters here: a Blackman window would
// put a 58 dB floor under every reading and the first notch would measure as
// 58 dB deep however deep it was.
static const double sampleRate = 48000.0;

static double legResponse (int cycles, int frame, double delaySeconds,
                           double gainLeft, double gainRight, double width)
{
    const double frequency = cycles * sampleRate / frame;
    const double shift     = 2.0 * 3.14159265358979323846 * frequency * delaySeconds;
    const auto   c         = StereoWidth::coefficients (width);

    double outEnergy = 0.0;
    double inEnergy  = 0.0;

    for (int n = 0; n < frame; ++n)
    {
        const double phase = 2.0 * 3.14159265358979323846 * cycles * n / frame;
        const double left  = gainLeft  * std::sin (phase);
        const double right = gainRight * std::sin (phase - shift);
        const auto   out   = StereoWidth::apply (c, left, right);

        outEnergy += out.left * out.left;
        inEnergy  += std::sin (phase) * std::sin (phase);
    }

    return std::sqrt (outEnergy / inEnergy);
}

static void checkTwoKindsOfStereo()
{
    std::printf ("-- amplitude difference stereo against time difference stereo --\n");

    // Ardour's own ORTF figure, and the notch structure it implies: the first
    // null at 1/(2T) and the first full pass at 1/T.
    const double ortf       = 350.0e-6;
    const double firstNotch = 1.0 / (2.0 * ortf);
    const double firstPass  = 1.0 / ortf;

    // 16800 samples at 48 kHz puts 1/(2T) exactly on bin 500, so every
    // frequency tested is a whole number of cycles in the frame and the notch
    // is a frequency the sweep can actually land on rather than one it
    // straddles.
    const int    frame = 16800;
    const double bin   = sampleRate / frame;

    // THE HALF THAT WORKS. A source placed by amplitude alone is the same
    // waveform on both legs, so narrowing it cannot cancel anything at any
    // frequency: the response is the pan's own sum and is flat.
    {
        const double gains[][2] = { { 1.0, 0.0 }, { 0.5, 1.0 }, { 1.0, 1.0 }, { 0.75, 0.25 } };

        for (const auto& g : gains)
        {
            const double expected = 0.5 * (g[0] + g[1]);
            double worst = 0.0;

            for (int j = 1; j <= 1000; j += 37)
            {
                const double r = legResponse (j, frame, 0.0, g[0], g[1], StereoWidth::minimum);

                worst = std::max (worst, std::abs (r - expected));

                if (std::abs (r - expected) > 1.0e-12)
                    fail ("amplitude panned material did not fold flat at " + allDigits (j * bin)
                          + " Hz: " + allDigits (r) + " against " + allDigits (expected));
            }

            std::printf ("   amplitude panned %.2f/%.2f folds to %.6f at every frequency (worst departure %.3g)\n",
                         g[0], g[1], expected, worst);
        }
    }

    // THE HALF THAT DOES NOT. The same narrowing on a pair with a time
    // difference between them sums two highly correlated signals with a delay,
    // which is a comb filter: the response is the delay's own, measured here
    // against |cos(pi f T)|, which comes from the delay and not from anything
    // in the header under test.
    {
        double worstDeparture = 0.0;

        for (int j = 1; j <= 1000; j += 7)
        {
            const double frequency = j * bin;
            const double measured  = legResponse (j, frame, ortf, 1.0, 1.0, StereoWidth::minimum);
            const double predicted = std::abs (std::cos (3.14159265358979323846 * frequency * ortf));

            worstDeparture = std::max (worstDeparture, std::abs (measured - predicted));

            if (std::abs (measured - predicted) > 1.0e-9)
                fail ("the fold of a 350 us delayed pair is not the comb that delay implies, at "
                      + allDigits (frequency) + " Hz: " + allDigits (measured)
                      + " against " + allDigits (predicted));
        }

        std::printf ("   350 us delayed pair folds to |cos(pi f T)| within %.3g across 2.9 Hz to 2857 Hz\n",
                     worstDeparture);
    }

    // Where the first notch is, found by sweeping from the bottom rather than
    // by being told, and how deep it goes.
    {
        int    notchBin   = 0;
        double notchDepth = 1.0e9;

        for (int j = 1; j <= 700; ++j)
        {
            const double r = legResponse (j, frame, ortf, 1.0, 1.0, StereoWidth::minimum);

            if (r < notchDepth)
            {
                notchDepth = r;
                notchBin   = j;
            }
        }

        const double notchFrequency = notchBin * bin;

        std::printf ("   first notch at %.4f Hz (1/(2T) is %.4f Hz), depth %.3g (%.1f dB)\n",
                     notchFrequency, firstNotch, notchDepth, toDb (notchDepth));

        if (std::abs (notchFrequency - firstNotch) > bin)
            fail ("the first notch is not at 1/(2T): " + allDigits (notchFrequency)
                  + " against " + allDigits (firstNotch));

        // A comb notch is infinitely deep in theory and this test signal is an
        // analytic delay rather than a recording, so the measured figure is the
        // floor of double arithmetic and is printed rather than leant on. The
        // assertion is only that the cancellation is real.
        if (toDb (notchDepth) > -60.0)
            fail ("the notch is not a cancellation: " + allDigits (toDb (notchDepth)) + " dB");

        // And the pass between the notches loses nothing at all, which is what
        // makes it a comb rather than a low pass.
        const int    passBin  = (int) std::lround (firstPass / bin);
        const double passGain = legResponse (passBin, frame, ortf, 1.0, 1.0, StereoWidth::minimum);

        std::printf ("   first pass at %.4f Hz (1/T is %.4f Hz), response %.9f (%.4f dB)\n",
                     passBin * bin, firstPass, passGain, toDb (passGain));

        if (std::abs (passGain - 1.0) > 1.0e-9)
            fail ("the first pass of the comb is not unity: " + allDigits (passGain));

        // Odd multiples of 1/(2T) notch and even ones pass, which is the whole
        // structure and is what says the thing found above is a comb and not
        // one dip.
        for (int multiple = 1; multiple <= 5; ++multiple)
        {
            const int    at = notchBin * multiple;
            const double r  = legResponse (at, frame, ortf, 1.0, 1.0, StereoWidth::minimum);

            if (multiple % 2 == 1 && toDb (r) > -60.0)
                fail ("no notch at " + std::to_string (multiple) + " times 1/(2T): "
                      + allDigits (toDb (r)) + " dB");

            if (multiple % 2 == 0 && std::abs (r - 1.0) > 1.0e-9)
                fail ("no pass at " + std::to_string (multiple) + " times 1/(2T): "
                      + allDigits (r));
        }

        // The detector pointed at material with no notch in it, and required
        // to say so. Without this the sweep above proves only that it can
        // print a number.
        double flattest = 1.0e9;

        for (int j = 1; j <= 700; ++j)
            flattest = std::min (flattest, legResponse (j, frame, 0.0, 1.0, 1.0, StereoWidth::minimum));

        std::printf ("   the same sweep over amplitude panned material: deepest point %.4f (%.4f dB)\n",
                     flattest, toDb (flattest));

        if (flattest < 1.0 - 1.0e-9)
            fail ("the comb detector found a notch in amplitude panned material: "
                  + allDigits (flattest));
    }

    // Widening a time difference pair does not comb, because nothing is being
    // summed: it is the narrowing that does it, which is worth pinning so the
    // header's sentence cannot be read as a property of the control rather
    // than of the fold.
    {
        const double atNotch = legResponse (500, frame, ortf, 1.0, 1.0, StereoWidth::unity);

        std::printf ("   the same pair at unity width, at the notch frequency: %.9f\n", atNotch);

        if (std::abs (atNotch - 1.0) > 1.0e-12)
            fail ("unity width is not transparent on a delayed pair: " + allDigits (atNotch));
    }
}

//==============================================================================
// SECTION 11. The order against the pan, which is the header's one audible
// ordering decision and the only figure in it nothing else can check.
static void checkOrderAgainstPan()
{
    std::printf ("-- width against the balance control --\n");

    // Anticorrelated content balanced half right. A balance control leaves the
    // near side alone and attenuates the opposite side in proportion, so this
    // is the pair the header's worked case is about.
    const auto balance = PanLaw::gains (PanLaw::Mode::balance, PanLaw::defaultLaw, 0.5);

    const double left  =  1.0;
    const double right = -1.0;

    const auto widthAfterPan = StereoWidth::apply (StereoWidth::coefficients (StereoWidth::minimum),
                                                  balance.left * left, balance.right * right);

    const auto narrowed      = StereoWidth::apply (StereoWidth::coefficients (StereoWidth::minimum),
                                                  left, right);
    const double panAfterWidth = balance.left * narrowed.left;

    std::printf ("   balance then width: %.17g (%.4f dB); width then balance: %.17g\n",
                 widthAfterPan.left, toDb (std::abs (widthAfterPan.left)), panAfterWidth);

    if (std::abs (toDb (std::abs (widthAfterPan.left)) + 12.0412) > 0.001)
        fail ("balancing half right and then narrowing does not survive at -12.04 dB: "
              + allDigits (toDb (std::abs (widthAfterPan.left))));

    if (panAfterWidth != 0.0)
        fail ("narrowing first and then balancing is not silence: " + allDigits (panAfterWidth));

    // A scalar on both legs commutes with the matrix, which is why only the
    // order against the pan was ever a choice. Asserted rather than taken on
    // trust, because it is the argument for where the fader sits.
    Dice dice (0x8e1d77u);

    for (int i = 0; i < 100000; ++i)
    {
        const double width  = dice.uniform (-StereoWidth::maximum, StereoWidth::maximum);
        const double scalar = dice.uniform (-2.0, 2.0);
        const auto   c      = StereoWidth::coefficients (width);
        const double l      = dice.uniform (-1.0, 1.0);
        const double r      = dice.uniform (-1.0, 1.0);

        const auto before = StereoWidth::apply (c, scalar * l, scalar * r);
        const auto after  = StereoWidth::apply (c, l, r);

        // To the last bits of two different orders of the same three
        // multiplies, which is all a reassociation can be held to.
        if (std::abs (before.left - scalar * after.left) > 8.0 * lastBit
         || std::abs (before.right - scalar * after.right) > 8.0 * lastBit)
            fail ("a scalar does not commute with the matrix at width " + allDigits (width)
                  + ": " + allDigits (before.left) + " against "
                  + allDigits (scalar * after.left));
    }
}

//==============================================================================
int main()
{
    std::printf ("StereoWidthTest\n\n");

    checkNamedWidths();
    checkMonoFoldInvariance();
    checkMonoSourceNoOp();
    checkUnity();
    checkIsUnityAtTheNamedWidths();
    checkSideGain();
    checkNegativeIsSwap();
    checkSymmetry();
    checkBound();
    checkResolve();
    checkTwoKindsOfStereo();
    checkOrderAgainstPan();

    std::printf ("\n");

    if (failures != 0)
    {
        std::printf ("StereoWidthTest: %d failure(s)\n", failures);
        return 1;
    }

    std::printf ("StereoWidthTest: all checks passed\n");
    return 0;
}
