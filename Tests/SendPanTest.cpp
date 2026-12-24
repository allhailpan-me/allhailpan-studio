// ---------------------------------------------------------------------------
// Checks where a send sits in the stereo field: SendPan.h.
//
// Nothing in here can announce that it is wrong. Every function returns either
// a pair of gains that multiplies a buffer or a bool that decides whether a
// copy is taken, and every mistake available loads, plays and sounds like a
// mixer: a reverb a few decibels down, a send stuck in the middle, a wet path
// that moves when it should not. So the properties below are the claims the
// header makes in prose, asserted directly, and not the arithmetic that
// happens to implement them.
//
// Five of them are worth more than the rest.
//
//   * THE KEYSTONE. An unlinked send whose position equals the strip's comes
//     out bit for bit identical to a linked post fader send on that strip,
//     over every mode, every law and thousands of positions. That is the one
//     property a double application of the law cannot pass, and a double
//     application is the fault this whole header exists to avoid: the send
//     used to be copied out of the already panned buffer, so panning the copy
//     as well would be `(1 + 2 p_strip)` times `(1 + 2 p_send)` on a leg.
//   * UNITY IS NOT CENTRE. A linked pre fader send applies exactly 1.0 on both
//     legs, for every mode and every law. Under a compensated law a centred
//     position happens to give the same thing, so a mutation that resolves
//     "follow the strip" to a position instead of to a pair is invisible
//     there; under an uncompensated law in pan mode a centred position is
//     0.7071 and the mutation is a 3 dB drop on every linked pre fader send in
//     the session. Both readings are measured below and printed, because the
//     only thing separating them is that measurement.
//   * THE LINK PASSES THE STRIP'S PAIR THROUGH UNTOUCHED, including pairs no
//     law could ever produce, and an unlinked send cannot see that pair at
//     all. Those two together are what say the stage is one stage.
//   * BALANCE AND PANNER ARE BOTH WIRED. A mono source through a balance mode
//     send loses exactly 3.0103 dB at hard one side and a stereo source is
//     untouched bit for bit at centre, while the same mono source through a
//     compensated panner loses nothing at centre and nothing anywhere else.
//     One path serving both cannot satisfy both, which is why both are here.
//   * THE COPY GUARD IS ENUMERATED, over every tap combination crossed with a
//     fade of nothing, a fade of everything and fades in between, against an
//     independently written model of the sentence it is supposed to mean:
//     some tap being read this block is not the pre fader one.
//
// And the measurements are pointed at things known to be bad before they are
// believed. Four wrong implementations of `target` are written out at the
// bottom: the double application, "follow the strip" resolved to a centre
// position, the two branches swapped, and the legs swapped. Each has to be
// rejected by the property that owns it, and the matrix is printed. A sweep
// that catches nothing is indistinguishable from code with no bugs.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "SendPan.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace
{

//==============================================================================
// A failure sink rather than a global counter, because the same property
// functions are run twice: once against the real header, printing, and once
// against each deliberately broken implementation, silent, where a failure is
// the result being asked for.
struct Sink
{
    int  failures = 0;
    bool print    = true;

    void fail (const std::string& what)
    {
        ++failures;

        if (! print)
            return;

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
};

Sink real;   // the one the exit code comes from

std::string num (double v)
{
    char buffer[64];
    std::snprintf (buffer, sizeof (buffer), "%.17g", v);
    return buffer;
}

// Bit for bit, not ==, because 0.0 == -0.0 is true and the claims this file
// makes about the keystone and about a stereo source at centre are claims
// about the exact value that reaches a multiply.
bool sameBits (double a, double b)
{
    std::uint64_t x = 0, y = 0;
    std::memcpy (&x, &a, sizeof (x));
    std::memcpy (&y, &b, sizeof (y));
    return x == y;
}

bool samePair (PanLaw::Gains a, PanLaw::Gains b)
{
    return sameBits (a.left, b.left) && sameBits (a.right, b.right);
}

std::string pairText (PanLaw::Gains g)
{
    return "(" + num (g.left) + ", " + num (g.right) + ")";
}

//==============================================================================
// The two modes and the seven laws, read out of the header rather than listed,
// so a law added without a thought here fails loudly rather than quietly going
// unswept.
const PanLaw::Mode modes[] = { PanLaw::Mode::balance, PanLaw::Mode::pan };

std::vector<PanLaw::Law> allLaws()
{
    std::vector<PanLaw::Law> laws;

    for (int i = 0; i < PanLaw::numLaws; ++i)
        laws.push_back (PanLaw::lawAt (i));

    return laws;
}

std::string where (PanLaw::Mode mode, PanLaw::Law law)
{
    return std::string (PanLaw::name (mode)) + " / " + PanLaw::name (law);
}

// Every tap the enum has. SendTap::Tap carries two enumerators, which is what
// `numTaps` says, and the enumeration below is written out rather than
// generated: if a third tap ever arrives this list is stale, so the count is
// asserted against the header's own figure before anything uses it.
const SendTap::Tap taps[] = { SendTap::Tap::postFader, SendTap::Tap::preFader };
constexpr int numTapsHere = 2;

//==============================================================================
// The signature every implementation of the pan stage has, so that the real
// one and the four broken ones can be run through the same properties.
using TargetFn = PanLaw::Gains (*) (const SendPan::Control&, SendTap::Tap,
                                    PanLaw::Gains, PanLaw::Mode, PanLaw::Law);

PanLaw::Gains realTarget (const SendPan::Control& c, SendTap::Tap tap,
                          PanLaw::Gains stripPan, PanLaw::Mode mode, PanLaw::Law law)
{
    return SendPan::target (c, tap, stripPan, mode, law);
}

//==============================================================================
// 1. THE KEYSTONE
//
// An unlinked send sitting where the strip sits is a linked post fader send,
// bit for bit. The comparison is against `PanLaw::gains (mode, law, position)`
// as the strip itself computes it, which is what makes this a statement about
// the law being applied once rather than a statement about the header agreeing
// with itself.
void checkKeystone (TargetFn target, Sink& sink)
{
    std::mt19937_64 rng (0x5e4d9a41);
    std::uniform_real_distribution<double> anywhere (-1.0, 1.0);

    for (auto mode : modes)
    {
        for (auto law : allLaws())
        {
            for (int i = 0; i < 4000; ++i)
            {
                // A handful of exact edges first, because a sweep of doubles
                // never lands on a hard one side and those are where a law is
                // at its most lopsided.
                const double p = i == 0 ? -1.0
                               : i == 1 ?  1.0
                               : i == 2 ?  0.0
                               : i == 3 ? -0.0
                               : i == 4 ? std::nextafter (1.0, 0.0)
                               : i == 5 ? -std::nextafter (1.0, 0.0)
                                        : anywhere (rng);

                const PanLaw::Gains stripPan = PanLaw::gains (mode, law, p);

                const SendPan::Control linked   { p, false };
                const SendPan::Control unlinked { p, true  };

                const auto a = target (linked,   SendTap::Tap::postFader, stripPan, mode, law);
                const auto b = target (unlinked, SendTap::Tap::postFader, stripPan, mode, law);

                if (! samePair (a, b))
                    sink.fail ("keystone, " + where (mode, law) + " at " + num (p)
                               + ": linked gives " + pairText (a)
                               + " and unlinked at the same position gives " + pairText (b));

                // And both of them are the strip's own pair. Stated
                // separately: the two agreeing with each other while both
                // disagree with the strip would be a law applied nowhere.
                if (! samePair (a, stripPan))
                    sink.fail ("keystone, " + where (mode, law) + " at " + num (p)
                               + ": a linked post fader send gives " + pairText (a)
                               + " where the strip is at " + pairText (stripPan));
            }
        }
    }
}

//==============================================================================
// 2. UNITY IS NOT CENTRE
//
// A linked pre fader send applies exactly 1.0 on both legs. Under a
// compensated law a centred position gives the same pair, so this only has
// teeth where it is measured against what a centred position actually gives,
// which is what the second half of this does.
void checkUnityNotCentre (TargetFn target, Sink& sink)
{
    std::mt19937_64 rng (0x1c0ffee5);
    std::uniform_real_distribution<double> anywhere (-1.0, 1.0);
    std::uniform_real_distribution<double> gain (0.0, 1.0);

    for (auto mode : modes)
    {
        for (auto law : allLaws())
        {
            for (int i = 0; i < 400; ++i)
            {
                // The stored position of a linked send is whatever the user
                // last left its knob at, and it must not reach the answer.
                const SendPan::Control linked { anywhere (rng), false };

                // Nor may the strip's pair, at this tap.
                const PanLaw::Gains stripPan { gain (rng), gain (rng) };

                const auto g = target (linked, SendTap::Tap::preFader, stripPan, mode, law);

                if (! (sameBits (g.left, 1.0) && sameBits (g.right, 1.0)))
                    sink.fail ("a linked pre fader send under " + where (mode, law)
                               + " applies " + pairText (g) + " rather than exactly (1, 1)");
            }
        }
    }
}

// The measurement that gives the check above its teeth, and the one figure
// this file prints that is a fact about the laws rather than about the header:
// what a centred position is worth under each mode and law. Where it is not
// unity, resolving "follow the strip" to a position is a drop of that many
// decibels on every linked pre fader send in the session.
void reportCentreAgainstUnity()
{
    std::printf ("  what a centred position gives, against the unity a linked pre fader send wants:\n");

    for (auto mode : modes)
    {
        for (auto law : allLaws())
        {
            const auto centred = PanLaw::gains (mode, law, SendPan::centre);
            const double db    = 20.0 * std::log10 (centred.left);

            std::printf ("    %-22s %-22s centre %.4f  %+.4f dB%s\n",
                         PanLaw::name (mode), PanLaw::name (law),
                         centred.left, db,
                         sameBits (centred.left, 1.0) ? "" : "   <- a position would drop it");
        }
    }
}

//==============================================================================
// 3. THE LINK PASSES THE STRIP'S PAIR THROUGH, AND AN UNLINKED SEND CANNOT SEE IT
//
// Two halves of one sentence. The strip's pair is fed in as arbitrary numbers,
// including pairs no law could produce, so anything done to it on the way
// through shows up; and the strip's pair is fed in as deliberate nonsense
// while an unlinked send is asked for its answer, so any leak of it shows up
// too. A double application fails the second half at every position.
void checkLinkCarriesTheStrip (TargetFn target, Sink& sink)
{
    std::mt19937_64 rng (0x9e3779b9);
    std::uniform_real_distribution<double> anywhere (-1.0, 1.0);
    std::uniform_real_distribution<double> arbitrary (0.0, 2.0);

    for (auto mode : modes)
    {
        for (auto law : allLaws())
        {
            for (int i = 0; i < 600; ++i)
            {
                const PanLaw::Gains stripPan { arbitrary (rng), arbitrary (rng) };
                const double own = anywhere (rng);

                const auto linked = target (SendPan::Control { own, false },
                                            SendTap::Tap::postFader, stripPan, mode, law);

                if (! samePair (linked, stripPan))
                    sink.fail ("a linked post fader send under " + where (mode, law)
                               + " turned the strip's " + pairText (stripPan)
                               + " into " + pairText (linked));

                const auto unlinked = target (SendPan::Control { own, true },
                                              SendTap::Tap::postFader, stripPan, mode, law);
                const auto expected = PanLaw::gains (mode, law, own);

                if (! samePair (unlinked, expected))
                    sink.fail ("an unlinked post fader send at " + num (own) + " under "
                               + where (mode, law) + " gives " + pairText (unlinked)
                               + " with the strip at " + pairText (stripPan)
                               + ", where its own position alone gives " + pairText (expected));

                // The same send at the pre fader tap: its own panner is its
                // own panner wherever it is tapped. Only the LINKED answer
                // differs between the taps.
                const auto unlinkedPre = target (SendPan::Control { own, true },
                                                 SendTap::Tap::preFader, stripPan, mode, law);

                if (! samePair (unlinkedPre, expected))
                    sink.fail ("an unlinked pre fader send at " + num (own) + " under "
                               + where (mode, law) + " gives " + pairText (unlinkedPre)
                               + " rather than " + pairText (expected));
            }
        }
    }
}

//==============================================================================
// 4. BALANCE AND PANNER, THROUGH THE CHAIN THE HEADER NAMES
//
// Stated through `SendPan::sample` so that what is being asserted is a send's
// output and not a gain pair: a send's source carries no pan, and its output
// is that source times its level times this pair.
void checkModesAreWired (TargetFn target, Sink& sink)
{
    std::mt19937_64 rng (0xfeedface);
    std::uniform_real_distribution<double> signal (-1.0, 1.0);
    std::uniform_real_distribution<double> levels (0.05, 3.0);

    for (int i = 0; i < 2000; ++i)
    {
        const double s     = signal (rng);
        const double level = levels (rng);

        if (s == 0.0)
            continue;

        // ---- a mono source is the same samples in both legs ----
        const auto mono = [&] (PanLaw::Mode mode, PanLaw::Law law, double position)
        {
            const auto g = target (SendPan::Control { position, true },
                                   SendTap::Tap::postFader, PanLaw::Gains { 0.3, 0.9 },
                                   mode, law);

            const double l = SendPan::sample (s, level, g.left);
            const double r = SendPan::sample (s, level, g.right);
            return l * l + r * r;
        };

        // Balance mode, hard one side: the opposite leg is multiplied by
        // nothing, so a mono source loses half its power. Exactly 3.0103 dB,
        // which is the figure PanLaw.h and CLAUDE.md both name.
        for (auto law : allLaws())
        {
            const double centred = mono (PanLaw::Mode::balance, law, SendPan::centre);
            const double hardR   = mono (PanLaw::Mode::balance, law,  1.0);
            const double hardL   = mono (PanLaw::Mode::balance, law, -1.0);

            for (auto [side, name] : { std::pair<double, const char*> { hardR, "hard right" },
                                       std::pair<double, const char*> { hardL, "hard left" } })
            {
                const double db = 10.0 * std::log10 (side / centred);

                if (! (std::abs (db + 3.0102999566398120) < 1.0e-12))
                    sink.fail (std::string ("a mono source through a balance mode send at ")
                               + name + " under " + PanLaw::name (law) + " loses "
                               + num (-db) + " dB rather than 3.0103");
            }
        }

        // A compensated panner takes nothing off a mono source at centre, and
        // takes nothing off it anywhere: that is what constant power means and
        // it is the reason the mode exists.
        for (auto law : { PanLaw::Law::minus3Compensated })
        {
            const double centred = mono (PanLaw::Mode::pan, law, SendPan::centre);
            const double unity   = 2.0 * (s * level) * (s * level);

            if (! (std::abs (10.0 * std::log10 (centred / unity)) < 1.0e-12))
                sink.fail ("a mono source through a compensated panner at centre loses "
                           + num (-10.0 * std::log10 (centred / unity)) + " dB");

            for (int k = 0; k <= 20; ++k)
            {
                const double p  = -1.0 + 0.1 * k;
                const double db = 10.0 * std::log10 (mono (PanLaw::Mode::pan, law, p) / centred);

                if (! (std::abs (db) < 1.0e-9))
                    sink.fail ("a mono source through a compensated panner at " + num (p)
                               + " is " + num (db) + " dB off its own centre");
            }
        }
    }

    // ---- a stereo source centred in balance mode is untouched, bit for bit ----
    //
    // Which is the half that says balance is a balance control: not "within a
    // rounding error of untouched", exactly untouched, so switching an insert
    // to it cannot click.
    for (int i = 0; i < 2000; ++i)
    {
        const double sl = signal (rng), sr = signal (rng), level = levels (rng);

        for (auto law : allLaws())
        {
            const auto g = target (SendPan::Control { SendPan::centre, true },
                                   SendTap::Tap::postFader, PanLaw::Gains { 0.3, 0.9 },
                                   PanLaw::Mode::balance, law);

            if (! (sameBits (SendPan::sample (sl, level, g.left),  sl * level)
                && sameBits (SendPan::sample (sr, level, g.right), sr * level)))
                sink.fail ("a centred stereo source through a balance mode send under "
                           + std::string (PanLaw::name (law)) + " is not bit for bit untouched: "
                           + pairText (g));
        }
    }
}

// The same two facts, measured once and printed, so the figures this file
// rests on are visible rather than only asserted.
void reportModeFigures()
{
    const double s = 0.5, level = 0.75;

    const auto power = [&] (PanLaw::Mode mode, PanLaw::Law law, double position)
    {
        const auto g = SendPan::target (SendPan::Control { position, true },
                                       SendTap::Tap::postFader, PanLaw::Gains { 0.3, 0.9 },
                                       mode, law);
        const double l = SendPan::sample (s, level, g.left);
        const double r = SendPan::sample (s, level, g.right);
        return l * l + r * r;
    };

    const double balanceCentre = power (PanLaw::Mode::balance, PanLaw::defaultLaw, 0.0);
    const double balanceHard   = power (PanLaw::Mode::balance, PanLaw::defaultLaw, 1.0);
    const double panCentre     = power (PanLaw::Mode::pan,     PanLaw::Law::minus3Compensated, 0.0);
    const double panHard       = power (PanLaw::Mode::pan,     PanLaw::Law::minus3Compensated, 1.0);
    const double unity         = 2.0 * (s * level) * (s * level);

    std::printf ("  a mono source through a send's pan stage, against no pan stage at all:\n");
    std::printf ("    balance, centre     %+.4f dB\n", 10.0 * std::log10 (balanceCentre / unity));
    std::printf ("    balance, hard right %+.4f dB\n", 10.0 * std::log10 (balanceHard / unity));
    std::printf ("    panner, centre      %+.4f dB\n", 10.0 * std::log10 (panCentre / unity));
    std::printf ("    panner, hard right  %+.4f dB\n", 10.0 * std::log10 (panHard / unity));
}

//==============================================================================
// 5. WHAT A STORED NUMBER HAS TO PASS
//
// A NaN is the one input that survives a clamp and then multiplies a buffer to
// silence with nothing to say where it came from, so it is checked for its own
// sake rather than through an equivalence that a NaN satisfies vacuously.
void checkSanitiseAndIsSound (Sink& sink)
{
    const double nan  = std::numeric_limits<double>::quiet_NaN();
    const double snan = std::numeric_limits<double>::signaling_NaN();
    const double inf  = std::numeric_limits<double>::infinity();

    // The NaN branch, stated as the header states it: centre, exactly, and a
    // number.
    //
    // Worth knowing which half of this is load bearing, because a mutation run
    // asked. In `sanitise` the `isnan` test is the whole of it: `std::clamp`
    // compares, every comparison against a NaN is false, and the clamp hands
    // the NaN straight back. In `isSound` the bound IS a pair of comparisons,
    // so a NaN fails `position >= -1.0` on its own and the `isnan` test there
    // buys nothing a caller can observe. Removing it is a no-op this file
    // cannot see, by construction rather than by omission, and
    // `Research/send-pan-mutations.py` records it as one.
    for (double bad : { nan, -nan, snan })
    {
        sink.check (sameBits (SendPan::sanitise (bad), SendPan::centre),
                    "sanitise of a NaN gives " + num (SendPan::sanitise (bad))
                        + " rather than exactly centre");
        sink.check (! SendPan::isSound (bad), "isSound accepted a NaN");
    }

    // Outside the range, clamped to the end it went out of.
    const std::pair<double, double> clamps[] =
    {
        {  1.0 + 1.0e-12,  1.0 }, { -1.0 - 1.0e-12, -1.0 },
        {  1.5,  1.0 }, { -1.5, -1.0 }, { 1.0e300, 1.0 }, { -1.0e300, -1.0 },
        {  inf,  1.0 }, { -inf, -1.0 },
    };

    for (auto [in, out] : clamps)
    {
        sink.check (sameBits (SendPan::sanitise (in), out),
                    "sanitise of " + num (in) + " gives " + num (SendPan::sanitise (in))
                        + " rather than " + num (out));
        sink.check (! SendPan::isSound (in), "isSound accepted " + num (in));
    }

    // Inside it, untouched, and the ends are inside.
    std::mt19937_64 rng (0xbadc0de5);
    std::uniform_real_distribution<double> inside (-1.0, 1.0);

    for (int i = 0; i < 20000; ++i)
    {
        const double p = i == 0 ? -1.0 : i == 1 ? 1.0 : i == 2 ? 0.0 : i == 3 ? -0.0
                       : i == 4 ? std::nextafter (-1.0, 0.0)
                       : i == 5 ? std::nextafter (1.0, 0.0)
                                : inside (rng);

        sink.check (sameBits (SendPan::sanitise (p), p),
                    "sanitise moved a sound position " + num (p)
                        + " to " + num (SendPan::sanitise (p)));
        sink.check (SendPan::isSound (p), "isSound refused " + num (p));
    }

    // And the two agree about where the boundary is. Written as the
    // equivalence rather than as two separate sweeps because the engine stores
    // what `sanitise` gives and asks `isSound` whether it had to: a boundary
    // the two disagreed about would be a loader that corrects a position it
    // then reports as having been fine, or the other way round.
    std::uniform_real_distribution<double> wide (-3.0, 3.0);

    for (int i = 0; i < 20000; ++i)
    {
        const double p = wide (rng);
        sink.check (SendPan::isSound (p) == sameBits (SendPan::sanitise (p), p),
                    "sanitise and isSound disagree at " + num (p));
    }
}

// A NaN position must give finite gains on both legs, through `target`, at
// every tap and under every mode and law. This is the one that matters: the
// clamp is upstream of the multiply, and a NaN that gets past it does not go
// quiet, it silences everything downstream of the send's destination.
void checkGarbageNeverReachesAMultiply (TargetFn target, Sink& sink)
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    for (double bad : { nan, -nan, inf, -inf, 1.0e308, -1.0e308, 7.5, -7.5 })
    {
        for (auto mode : modes)
        {
            for (auto law : allLaws())
            {
                for (auto tap : taps)
                {
                    for (bool ownPanner : { true, false })
                    {
                        const auto g = target (SendPan::Control { bad, ownPanner }, tap,
                                               PanLaw::gains (mode, law, 0.0), mode, law);

                        if (! (std::isfinite (g.left) && std::isfinite (g.right)))
                            sink.fail ("a stored position of " + num (bad) + " under "
                                       + where (mode, law) + " gives " + pairText (g));

                        // And it reaches a buffer as a number, not as a NaN.
                        const double out = SendPan::sample (0.5, 0.7, g.left);

                        if (! std::isfinite (out))
                            sink.fail ("a stored position of " + num (bad)
                                       + " silences a sample: " + num (out));
                    }
                }
            }
        }
    }
}

//==============================================================================
// 6. THE SHAPE OF THE SWEEP
//
// Monotone, mirrored, and bounded. The bounds are checked rather than assumed,
// and the assumption worth not making is "no gain is ever above 1": a
// compensated law in pan mode divides by its own centre gain, so it reaches
// 1.4142, 1.6818 and 2.0 at the extremes, by construction and by Logic's own
// description of what compensated means. So the claim asserted is the one that
// is true: never negative, never above the law's own reciprocal centre gain,
// and above unity exactly where compensation puts it there.
void checkShape (TargetFn target, Sink& sink)
{
    for (auto mode : modes)
    {
        for (auto law : allLaws())
        {
            const bool compensates = mode == PanLaw::Mode::pan && PanLaw::isCompensated (law);
            const double ceiling = 1.0 / PanLaw::centreGain (mode == PanLaw::Mode::balance
                                                                 ? PanLaw::Curve::flat
                                                                 : PanLaw::curveOf (law));

            const auto at = [&] (double p)
            {
                return target (SendPan::Control { p, true }, SendTap::Tap::postFader,
                               PanLaw::Gains { 0.3, 0.9 }, mode, law);
            };

            auto previous = at (-1.0);
            double highest = 0.0;

            for (int i = 0; i <= 4000; ++i)
            {
                const double p = -1.0 + 2.0 * i / 4000.0;
                const auto g = at (p);

                highest = std::max ({ highest, g.left, g.right });

                sink.check (g.left >= 0.0 && g.right >= 0.0,
                            "a negative gain at " + num (p) + " under " + where (mode, law)
                                + ": " + pairText (g));

                sink.check (g.left <= (compensates ? ceiling : 1.0) + 1.0e-12
                         && g.right <= (compensates ? ceiling : 1.0) + 1.0e-12,
                            "a gain above the ceiling at " + num (p) + " under "
                                + where (mode, law) + ": " + pairText (g));

                sink.check (g.left <= previous.left + 1.0e-15
                         && g.right >= previous.right - 1.0e-15,
                            "not monotone at " + num (p) + " under " + where (mode, law)
                                + ": " + pairText (previous) + " then " + pairText (g));

                // Mirror, bit for bit, which PanLaw.h earns by reading one
                // curve at `t` and at `1 - t` rather than one side as one
                // minus the other.
                const auto mirrored = at (-p);

                sink.check (sameBits (g.left, mirrored.right) && sameBits (g.right, mirrored.left),
                            "not mirrored at " + num (p) + " under " + where (mode, law)
                                + ": " + pairText (g) + " against " + pairText (mirrored));

                previous = g;
            }

            // The other direction of the bound: a compensated panner is
            // SUPPOSED to exceed unity, so a check that only ever asserted an
            // upper bound of one would be passing for the wrong reason.
            sink.check (compensates ? highest > 1.0 + 1.0e-9 : highest <= 1.0 + 1.0e-12,
                        "the highest gain over the sweep under " + where (mode, law)
                            + " is " + num (highest)
                            + ", which is the wrong side of unity for this law");
        }
    }
}

//==============================================================================
// 7. THE COPY GUARD
//
// Enumerated over every tap combination crossed with a fade of nothing, a fade
// of everything and fades in between, against a model of the sentence written
// out independently below: a send reads the pre pan copy at every tap that is
// not the pre fader one, so the copy is wanted when some tap being read this
// block is not the pre fader one.
//
// Which taps are read in one block is the thing worth stating once: the tap
// the send is on, the tap `routeSends` still has latched, and the tap a
// running crossfade is still mixing away from.
std::vector<SendTap::Tap> tapsReadThisBlock (SendTap::Tap tap, SendTap::Tap activeTap,
                                             double fade, SendTap::Tap fadeFrom)
{
    std::vector<SendTap::Tap> read { tap, activeTap };

    if (fade > 0.0)
        read.push_back (fadeFrom);

    return read;
}

void checkCopyGuard (Sink& sink)
{
    sink.check (SendTap::numTaps == numTapsHere,
                "SendTap::Tap has grown a tap and the enumeration in this test is stale");

    const double fades[] = { 0.0, 1.0, 0.5, 1.0e-300, 0.25, 0.75 };

    int wantedPrePan = 0, wantedPreFader = 0, wantedBoth = 0, cases = 0;

    for (auto tap : taps)
    {
        for (auto activeTap : taps)
        {
            for (auto fadeFrom : taps)
            {
                for (double fade : fades)
                {
                    ++cases;

                    const auto read = tapsReadThisBlock (tap, activeTap, fade, fadeFrom);

                    bool anyPostPan = false, anyPreFader = false;

                    for (auto t : read)
                    {
                        if (SendTap::sourceIsPreFader (t))
                            anyPreFader = true;
                        else
                            anyPostPan = true;
                    }

                    const bool prePan = SendPan::prePanCopyWanted (tap, activeTap, fade, fadeFrom);
                    const bool pre    = SendTap::preFaderCopyWantedBeforeRouting (tap, activeTap,
                                                                                  fade, fadeFrom);

                    const std::string what =
                        std::string ("tap ") + SendTap::shortName (tap)
                            + ", active " + SendTap::shortName (activeTap)
                            + ", fade " + num (fade)
                            + " from " + SendTap::shortName (fadeFrom);

                    sink.check (prePan == anyPostPan,
                                "prePanCopyWanted says " + std::string (prePan ? "yes" : "no")
                                    + " where a tap being read is "
                                    + (anyPostPan ? "not the pre fader one" : "only the pre fader one")
                                    + " (" + what + ")");

                    // The mirror in SendTap.h, asked here as well, because the
                    // two guards together are what decides whether the buffer
                    // a send reads was filled this block.
                    sink.check (pre == anyPreFader,
                                "preFaderCopyWantedBeforeRouting says "
                                    + std::string (pre ? "yes" : "no")
                                    + " where a tap being read is "
                                    + (anyPreFader ? "the pre fader one" : "never the pre fader one")
                                    + " (" + what + ")");

                    // Something is always read, so at least one of the two
                    // copies is always wanted. A block where neither is would
                    // be a send reading a buffer nothing filled.
                    sink.check (prePan || pre, "neither copy is wanted (" + what + ")");

                    // Both are wanted exactly when the reads span the two
                    // buffers, which is what a crossfade between the taps is.
                    sink.check ((prePan && pre) == (anyPostPan && anyPreFader),
                                "both copies against a crossfade that does not span the taps ("
                                    + what + ")");

                    wantedPrePan   += prePan ? 1 : 0;
                    wantedPreFader += pre ? 1 : 0;
                    wantedBoth     += (prePan && pre) ? 1 : 0;
                }
            }
        }
    }

    std::printf ("  copy guard: %d tap and fade combinations, pre pan copy wanted in %d, "
                 "pre fader copy in %d, both in %d\n",
                 cases, wantedPrePan, wantedPreFader, wantedBoth);

    // The two named cases, spelled out rather than left to the enumeration, so
    // that a sweep passing for the wrong reason is still a failing test.
    sink.check (! SendPan::prePanCopyWanted (SendTap::Tap::preFader, SendTap::Tap::preFader,
                                             0.0, SendTap::Tap::preFader),
                "a send reading only the pre fader tap still wants the pre pan copy");

    sink.check (SendTap::preFaderCopyWantedBeforeRouting (SendTap::Tap::preFader,
                                                          SendTap::Tap::preFader,
                                                          0.0, SendTap::Tap::preFader),
                "a send reading only the pre fader tap does not want the pre fader copy");

    for (auto [from, to] : { std::pair<SendTap::Tap, SendTap::Tap>
                                 { SendTap::Tap::preFader, SendTap::Tap::postFader },
                             std::pair<SendTap::Tap, SendTap::Tap>
                                 { SendTap::Tap::postFader, SendTap::Tap::preFader } })
    {
        sink.check (SendPan::prePanCopyWanted (to, to, 0.5, from)
                 && SendTap::preFaderCopyWantedBeforeRouting (to, to, 0.5, from),
                    "a crossfade spanning the two taps does not want both copies");
    }
}

//==============================================================================
// 8. THE DEFAULTS, WHICH ARE WHAT EVERY SAVED PROJECT IS
//
// A value initialised Control is a send that follows the strip from centre,
// which is what every send in every project saved before this header existed
// was doing. The flag is stored as "has its own panner" for exactly this
// reason, so the default has to be checked rather than read.
// WHETHER THE STAGE CAN BE SKIPPED, which is the guard that decides whether the
// pan multiply happens at all.
//
// It had no check and no mutation entry in the first version of this file, and
// an audit proved what that cost: inverting the comparison, and replacing it
// with a tolerance, both SURVIVED the whole suite. Neither is a no-op in the
// engine. Inverted, a linked post fader send on an off centre strip reports
// itself transparent with its ramps settled, the mixing loop skips the stage,
// and the send carries no pan at all: precisely the regression the whole
// feature undoes, with every test passing.
//
// So the exactness is asserted from both sides: unity is transparent, and the
// nearest representable double to unity on either leg is not.
void checkTransparency (Sink& sink)
{
    sink.check (SendPan::isTransparent (SendPan::unity()),
                "unity is not reported transparent");
    sink.check (SendPan::isTransparent ({ 1.0, 1.0 }), "a unity pair is not reported transparent");

    // Both signs of zero, since a position of -0.0 is reachable and the pair it
    // gives must still be judged by value rather than by bits.
    sink.check (SendPan::isTransparent ({ 1.0 + -0.0, 1.0 }),
                "unity reached past a negative zero is not reported transparent");

    const double justUnder = std::nextafter (1.0, 0.0);
    const double justOver  = std::nextafter (1.0, 2.0);

    // One rounding step is a multiply that has to happen. A tolerance here
    // would skip it, which is a send a rounding step away from where it was
    // told to be and nothing to say so.
    sink.check (! SendPan::isTransparent ({ justUnder, 1.0 }),
                "a left gain one step under unity is reported transparent");
    sink.check (! SendPan::isTransparent ({ 1.0, justUnder }),
                "a right gain one step under unity is reported transparent");
    sink.check (! SendPan::isTransparent ({ justOver, 1.0 }),
                "a left gain one step over unity is reported transparent");
    sink.check (! SendPan::isTransparent ({ 1.0, justOver }),
                "a right gain one step over unity is reported transparent");

    // The cases the engine actually meets, which is what makes the two
    // assertions above more than arithmetic. A hard panned balance pair and a
    // compensated panner's own ceiling must both be refused, and a centred pair
    // under every mode and law must be accepted exactly when it is unity.
    sink.check (! SendPan::isTransparent ({ 1.0, 0.0 }),
                "a hard panned pair is reported transparent");
    sink.check (! SendPan::isTransparent ({ 1.0, 0.25 }),
                "an off centre balance pair is reported transparent");
    sink.check (! SendPan::isTransparent ({ 0.0, 1.4142135623730951 }),
                "a compensated panner's hard pair is reported transparent");

    int transparentCentres = 0;

    for (const auto mode : modes)
        for (const auto law : allLaws())
        {
            const auto centred = PanLaw::gains (mode, law, SendPan::centre);
            const bool unity   = centred.left == 1.0 && centred.right == 1.0;

            sink.check (SendPan::isTransparent (centred) == unity,
                        "isTransparent disagrees with the pair a centred position gives");

            if (unity)
                ++transparentCentres;
        }

    // Both answers have to occur over that sweep, or the equality above is
    // being satisfied by one of them alone: the uncompensated laws are 3 dB
    // down on both legs at centre and are not transparent, which is the same
    // fact "unity is not centre" is about.
    const int total = (int) ((sizeof (modes) / sizeof (modes[0])) * allLaws().size());

    sink.check (transparentCentres > 0 && transparentCentres < total,
                "a centred position is transparent under all laws or none: "
                  + num ((double) transparentCentres) + " of " + num ((double) total));

    std::printf ("  transparency: a centred position is unity under %d of %d mode and law pairs\n",
                 transparentCentres, total);
}

void checkDefaults (Sink& sink)
{
    const SendPan::Control fresh {};

    sink.check (sameBits (fresh.position, SendPan::centre),
                "a default send does not sit at centre: " + num (fresh.position));
    sink.check (! fresh.ownPanner, "a default send has its own panner");
    sink.check (SendPan::followsStrip (fresh), "a default send does not follow the strip");
    sink.check (sameBits (SendPan::centre, 0.0),
                "centre is not zero: " + num (SendPan::centre));
    sink.check (SendPan::followsStrip (SendPan::Control { 0.5, false })
             && ! SendPan::followsStrip (SendPan::Control { 0.5, true }),
                "followsStrip is not the negation of ownPanner");

    sink.check (sameBits (SendPan::unity().left, 1.0) && sameBits (SendPan::unity().right, 1.0),
                "unity is " + pairText (SendPan::unity()));

    // And what that default does at each tap, which is the old behaviour on
    // both: the strip's pair after the pan, unity before it.
    for (auto mode : modes)
    {
        for (auto law : allLaws())
        {
            const PanLaw::Gains stripPan = PanLaw::gains (mode, law, 0.37);

            sink.check (samePair (SendPan::target (fresh, SendTap::Tap::postFader,
                                                   stripPan, mode, law), stripPan),
                        "a default send at the post fader tap under " + where (mode, law)
                            + " does not carry the strip's pan");

            sink.check (samePair (SendPan::target (fresh, SendTap::Tap::preFader,
                                                   stripPan, mode, law), SendPan::unity()),
                        "a default send at the pre fader tap under " + where (mode, law)
                            + " is not unity");
        }
    }
}

//==============================================================================
// 9. THE CHAIN
//
// `sample` is one multiply and is here so the test can state the chain rather
// than reimplement it. What is asserted is the order, because that is the only
// thing about it that could be wrong in a way worth catching: source, then
// level, then the pan pair.
void checkSample (Sink& sink)
{
    std::mt19937_64 rng (0x2b1c3d4e);
    std::uniform_real_distribution<double> signal (-1.5, 1.5);
    std::uniform_real_distribution<double> levels (0.0, 3.2);
    std::uniform_real_distribution<double> gains (0.0, 2.0);

    int differingAssociations = 0;

    for (int i = 0; i < 20000; ++i)
    {
        const double s = signal (rng), l = levels (rng), g = gains (rng);

        sink.check (sameBits (SendPan::sample (s, l, g), (s * l) * g),
                    "sample is not source, then level, then pan at "
                        + num (s) + " " + num (l) + " " + num (g));

        if (! sameBits ((s * l) * g, s * (l * g)))
            ++differingAssociations;

        // A pan gain of nothing is silence, a pan gain of one leaves the level
        // alone, and a level of nothing is silence whatever the pan does.
        sink.check (SendPan::sample (s, l, 0.0) == 0.0, "a pan gain of nothing is not silence");
        sink.check (sameBits (SendPan::sample (s, l, 1.0), s * l),
                    "a pan gain of one does not leave the level alone");
        sink.check (SendPan::sample (s, 0.0, g) == 0.0, "a level of nothing is not silence");
    }

    std::printf ("  sample: %d of 20000 random triples where the two associations of the "
                 "same product differ in their last bit\n", differingAssociations);
}

//==============================================================================
// DELIBERATELY WRONG IMPLEMENTATIONS OF THE PAN STAGE
//
// Pointed at the same properties, and required to be rejected. Each is a
// mistake somebody could make while believing it, and each is one the header's
// own comments name as the thing it exists to prevent.

// The fault the whole design is against: the law applied twice, once by the
// strip into the buffer and once again by the send's stage.
PanLaw::Gains doubleApplied (const SendPan::Control& c, SendTap::Tap tap,
                             PanLaw::Gains stripPan, PanLaw::Mode mode, PanLaw::Law law)
{
    const auto own = PanLaw::gains (mode, law, SendPan::sanitise (c.position));

    if (c.ownPanner)
        return { own.left * stripPan.left, own.right * stripPan.right };

    return SendTap::carriesPan (tap) ? stripPan : SendPan::unity();
}

// "Follow the strip" resolved to a centre position rather than to a pair,
// which is unity under a compensated law and 3 dB down under every other one.
PanLaw::Gains centreNotUnity (const SendPan::Control& c, SendTap::Tap tap,
                              PanLaw::Gains stripPan, PanLaw::Mode mode, PanLaw::Law law)
{
    if (c.ownPanner)
        return PanLaw::gains (mode, law, SendPan::sanitise (c.position));

    return SendTap::carriesPan (tap) ? stripPan : PanLaw::gains (mode, law, SendPan::centre);
}

// The two branches of the link swapped, which at the post fader tap is
// invisible to the keystone: both arms agree when the positions agree.
PanLaw::Gains branchesSwapped (const SendPan::Control& c, SendTap::Tap tap,
                               PanLaw::Gains stripPan, PanLaw::Mode mode, PanLaw::Law law)
{
    if (! c.ownPanner)
        return PanLaw::gains (mode, law, SendPan::sanitise (c.position));

    return SendTap::carriesPan (tap) ? stripPan : SendPan::unity();
}

// The legs swapped on the way out.
PanLaw::Gains legsSwapped (const SendPan::Control& c, SendTap::Tap tap,
                           PanLaw::Gains stripPan, PanLaw::Mode mode, PanLaw::Law law)
{
    const auto g = SendPan::target (c, tap, stripPan, mode, law);
    return { g.right, g.left };
}

struct Property
{
    const char* name;
    void (*run) (TargetFn, Sink&);
};

const Property properties[] =
{
    { "keystone",                 checkKeystone },
    { "unity is not centre",      checkUnityNotCentre },
    { "the link carries the strip", checkLinkCarriesTheStrip },
    { "balance and panner wired", checkModesAreWired },
    { "garbage",                  checkGarbageNeverReachesAMultiply },
    { "shape of the sweep",       checkShape },
};

struct Broken
{
    const char* name;
    TargetFn    fn;
    const char* mustBeCaughtBy;   // the property that owns it, by name
};

const Broken broken[] =
{
    { "the law applied twice",          doubleApplied,   "the link carries the strip" },
    { "follow resolved to centre",      centreNotUnity,  "unity is not centre" },
    { "the two branches swapped",       branchesSwapped, "the link carries the strip" },
    { "the legs swapped",               legsSwapped,     "keystone" },
};

bool runTheMeasurementAgainstKnownBadCode()
{
    bool ok = true;

    std::printf ("  the properties above, pointed at four wrong implementations:\n");

    for (const auto& b : broken)
    {
        std::string noticed;
        bool owner = false;

        for (const auto& p : properties)
        {
            Sink quiet;
            quiet.print = false;
            p.run (b.fn, quiet);

            if (quiet.failures > 0)
            {
                noticed += (noticed.empty() ? "" : ", ");
                noticed += p.name;

                if (std::string (p.name) == b.mustBeCaughtBy)
                    owner = true;
            }
        }

        std::printf ("    %-30s caught by: %s\n", b.name,
                     noticed.empty() ? "NOTHING" : noticed.c_str());

        if (noticed.empty())
        {
            real.fail (std::string ("nothing in this file notices ") + b.name);
            ok = false;
        }
        else if (! owner)
        {
            real.fail (std::string ("the property that is supposed to own ")
                       + b.name + ", which is \"" + b.mustBeCaughtBy
                       + "\", did not notice it");
            ok = false;
        }
    }

    return ok;
}

} // namespace

//==============================================================================
int main()
{
    std::printf ("SendPan.h: where a send sits in the stereo field\n\n");

    std::printf ("1. the keystone: an unlinked send at the strip's position is a linked one\n");
    checkKeystone (realTarget, real);

    std::printf ("2. unity is not centre\n");
    checkUnityNotCentre (realTarget, real);
    reportCentreAgainstUnity();

    std::printf ("3. the link carries the strip's pair and nothing else does\n");
    checkLinkCarriesTheStrip (realTarget, real);

    std::printf ("4. balance and panner are both wired\n");
    checkModesAreWired (realTarget, real);
    reportModeFigures();

    std::printf ("5. what a stored number has to pass\n");
    checkSanitiseAndIsSound (real);
    checkGarbageNeverReachesAMultiply (realTarget, real);

    std::printf ("6. the shape of the sweep\n");
    checkShape (realTarget, real);

    std::printf ("7. the copy guard\n");
    checkCopyGuard (real);

    std::printf ("8. the defaults, which are what every saved project is\n");
    checkDefaults (real);

    std::printf ("8b. whether the stage can be skipped\n");
    checkTransparency (real);

    std::printf ("9. the chain\n");
    checkSample (real);

    std::printf ("10. can this file fail?\n");
    runTheMeasurementAgainstKnownBadCode();

    std::printf ("\n");

    if (real.failures > 0)
    {
        std::printf ("SendPanTest: %d failure(s)\n", real.failures);
        return 1;
    }

    std::printf ("SendPanTest: every property held.\n");
    return 0;
}
