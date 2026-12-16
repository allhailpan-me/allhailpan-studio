// ---------------------------------------------------------------------------
// Checks what a send's level means: the travel it is set over, the ends of
// that travel, and the text somebody reads it from and types into it.
//
// A send level is the quietest thing in a mixer to get wrong. Nothing errors,
// nothing crackles, and a reverb that is 6 dB further away than it was reads
// as a mix decision rather than as a fault. So these are the properties the
// change exists to produce, asserted directly, rather than the header's
// formulas typed out again:
//
//   * **The send travels under the fader's law, and not a second one.** Ardour
//     shares one gain law across its whole mixer by construction, and that is
//     the reason this header is three lines of arithmetic over FaderLaw rather
//     than a law of its own. The check compares the two functions' outputs
//     over the whole travel instead of trusting that the same function was
//     called, because a later night adding a "send taper" would otherwise pass
//     everything else in here.
//   * **The quiet end is reachable and the top stops hogging the travel.**
//     This is the purpose, and the first version of this check asserted the
//     wrong thing: it claimed the -30 to -10 dB band a reverb send lives in
//     was crammed into a tenth of a linear control's travel. Measured, that
//     band gets 28.5 per cent of a linear control against 25.0 under the law,
//     so the linear control is slightly better there and the claim was a
//     present, plausible and wrong number of exactly the kind this project
//     keeps meeting. What is true, and what is asserted, is that a linear
//     control spends half its travel on the top 6 dB and leaves one per cent
//     for everything below -40 dB. Both figures are printed so the claim can
//     be rechecked rather than believed.
//   * **A send can exceed unity, and stops where the fader stops.** The old
//     clamp was 1.0, which no documented product has. The ceiling is read out
//     of the law rather than written down here, so moving FaderLaw's ceiling
//     cannot leave this test asserting the old one.
//   * **Nothing a saved project holds moves.** A send was stored as a gain
//     coefficient and still is, so every stored value has to come back exactly
//     itself. Asserted as a bit equality over randomised values rather than as
//     a tolerance, because this is the half of the change that could damage
//     work somebody already has.
//   * **A new send is silent.** Ardour's and Avid's behaviour, already the
//     behaviour here, and previously a property of two defaults agreeing
//     rather than of anything that said so.
//   * **The readout and the parser are inverses to the precision printed.**
//     Printing one decimal and parsing it back is where a readout quietly
//     lies: the strong form asserted here is that printing, parsing and
//     printing again gives the same string, which no single round trip
//     tolerance can fake.
//
// The parse cases are listed one at a time rather than generated, because what
// a parser must refuse is a list of decisions and not a property. "6k" is a
// typo, and a parser that reads it as 6 sets a send to a figure nobody asked
// for.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "SendLevel.h"
#include "SendTap.h"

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
        std::printf ("  FAIL  %s\n", what.c_str());
    else if (failures == 21)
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

// The decibel figure a position means, for the places below that want to talk
// about a reading rather than about a gain. Not SendLevel's own, deliberately:
// a helper that called the code under test would agree with it however wrong
// it was.
static double dbOfGain (double gain)
{
    return 20.0 * std::log10 (gain);
}

int main()
{
    std::printf ("SendLevelTest\n");

    // -----------------------------------------------------------------------
    // The law is the fader's law, over the whole travel and at both ends.
    //
    // Bit exact rather than close. These are the same function by
    // construction, so anything other than equality means somebody has put a
    // second law in, which is the decision this header exists to prevent.
    {
        const int steps = 100000;

        for (int i = 0; i <= steps; ++i)
        {
            const double p = (double) i / (double) steps;

            checkExact (SendLevel::positionToGain (p), FaderLaw::positionToGain (p),
                        "a send's travel is not the fader's travel at position " + std::to_string (p));
        }

        // And the inverse, swept in gain rather than in position, because the
        // forward direction branches on position while the inverse branches on
        // decibels: a wrong breakpoint in one is invisible from the other.
        std::mt19937 rng (20261216u);
        std::uniform_real_distribution<double> dbDraw (FaderLaw::floorDb, FaderLaw::ceilingDb);

        for (int i = 0; i < 100000; ++i)
        {
            const double gain = std::pow (10.0, dbDraw (rng) / 20.0);

            checkExact (SendLevel::gainToPosition (gain), FaderLaw::gainToPosition (gain),
                        "a send's inverse is not the fader's inverse at gain " + std::to_string (gain));
        }
    }

    // -----------------------------------------------------------------------
    // The ends of the travel, exactly.
    {
        using namespace SendLevel;

        checkExact (positionToGain (0.0), 0.0,
                    "the bottom of a send's travel is not exact silence");
        checkExact (gainToPosition (0.0), 0.0,
                    "a stored silence does not come back at the bottom of the travel");

        // An approximate silence is the fault worth naming: a send that is off
        // and still feeding its bus at -140 dB is inaudible and shows on a
        // meter and in a null test, which is how somebody loses an evening.
        check (positionToGain (0.0) == 0.0 && ! (positionToGain (0.0) > 0.0),
               "silence is being produced by arithmetic rather than by a branch");

        checkExact (positionToGain (1.0), maxGain(),
                    "the top of the travel is not the ceiling the clamp uses");
        checkClose (dbOfGain (maxGain()), FaderLaw::ceilingDb, 1.0e-12,
                    "the ceiling is not the law's ceiling in decibels");

        // The figure itself, so that a reader can see what the ceiling is
        // without evaluating the law in their head. +10 dB is this project's
        // own fader ceiling, which is where the send's comes from; Ardour's is
        // +6.02 and Studio One's is +10.
        checkClose (maxGain(), 3.1622776601683795, 1.0e-12,
                    "the ceiling is no longer +10 dB");

        // The old control stopped here, and no documented product does.
        check (maxGain() > 1.0,
               "a send can no longer be pushed above unity, which was the fault");

        // AND THE CEILING SURVIVES THE REST OF THE MIXER, which is the check
        // this file did not have and an audit found the absence of. Asserting
        // that the law offers +10 dB says nothing about whether a bus ever
        // receives it: SendTap::levelTarget is what every send's ramp target
        // goes through, on playback and on export, and it read anything above
        // unity as a number it could not make sense of and returned silence.
        // So the whole top quarter of the new travel was a mute, the readout
        // went on printing 6.0, and two passing test programs contradicted
        // each other about the same question.
        //
        // Both ends and the middle, and through a float, because that is how
        // the engine stores it and the nearest float to the ceiling sits above
        // the ceiling.
        for (double gain : { 1.0, 1.0 + 1.0e-12, 1.5, 2.0, maxGain() })
        {
            const double stored = (double) (float) clampGain (gain);

            checkExact (SendTap::levelTarget (SendTap::Tap::postFader, stored, 1.0), stored,
                        "a level the engine's clamp allows is refused by the send's own level"
                        " target at " + std::to_string (gain));
            checkExact (SendTap::levelTarget (SendTap::Tap::preFader, stored, 1.0), stored,
                        "a pre fader send refuses a level the engine's clamp allows at "
                            + std::to_string (gain));
        }

        // The constant that bound is written as, pinned to the law so the two
        // cannot drift. This is the second half of the same fault: compared
        // against the ceiling as a double, a send at the very top of its
        // travel is refused and silenced.
        checkExact (storedCeiling, (double) (float) maxGain(),
                    "the stored ceiling is not the ceiling as the engine stores it");
        check (storedCeiling >= maxGain(),
               "the stored ceiling is below the ceiling, so the top of the travel is refusable");
        checkExact (SendTap::levelTarget (SendTap::Tap::postFader, storedCeiling, 1.0), storedCeiling,
                    "the stored ceiling itself is refused by the send's own level target");

        // And what is still refused, so the bound moved rather than vanished.
        checkExact (SendTap::levelTarget (SendTap::Tap::postFader, storedCeiling * 1.01, 1.0), 0.0,
                    "a level above the ceiling is no longer refused");
        checkExact (SendTap::levelTarget (SendTap::Tap::postFader, 1.0e9, 1.0), 0.0,
                    "a level a file should not hold is no longer refused");
        std::printf ("  the ceiling is %.4f, which is %.2f dB, against the old clamp of 1.0\n",
                     maxGain(), dbOfGain (maxGain()));
    }

    // -----------------------------------------------------------------------
    // Unity, from the law rather than from a constant written twice.
    {
        using namespace SendLevel;

        checkExact (unityPosition(), FaderLaw::unityPosition,
                    "the double click target is not where the law puts unity");
        checkExact (positionToGain (unityPosition()), 1.0,
                    "unity on a send's travel is not a gain of one");

        // Three quarters exactly, which is the reason this project picked its
        // own law over Ardour's (32/33)^8 = 0.7818.
        checkExact (unityPosition(), 0.75,
                    "unity has moved off three quarters of the travel");
    }

    // -----------------------------------------------------------------------
    // Strictly monotonic over the whole travel.
    //
    // A non-monotonic stretch in a warped law is a send that gets quieter as
    // it is pushed up, over part of its range only, which is the sort of thing
    // somebody reports as "the reverb is haunted".
    {
        const int steps = 200000;
        double previous = SendLevel::positionToGain (0.0);
        int notIncreasing = 0;

        for (int i = 1; i <= steps; ++i)
        {
            const double gain = SendLevel::positionToGain ((double) i / (double) steps);

            if (! (gain > previous))
                ++notIncreasing;

            previous = gain;
        }

        check (notIncreasing == 0,
               "the send's law is not strictly increasing: " + std::to_string (notIncreasing)
                   + " steps of " + std::to_string (steps) + " did not rise");
    }

    // -----------------------------------------------------------------------
    // THE PURPOSE: the range a reverb send lives in is reachable.
    //
    // Measured against the control this replaces rather than asserted as a
    // bare figure, so the check says what was fixed. The old control was a
    // position that was the amplitude itself, so the travel it gave a decibel
    // range is the difference of the amplitudes.
    {
        auto oldTravelBetween = [] (double lowDb, double highDb)
        {
            return std::pow (10.0, highDb / 20.0) - std::pow (10.0, lowDb / 20.0);
        };

        auto newTravelBetween = [] (double lowDb, double highDb)
        {
            return FaderLaw::dbToPosition (highDb) - FaderLaw::dbToPosition (lowDb);
        };

        // The quiet end, which is where a linear control has nothing at all.
        const double oldQuiet = oldTravelBetween (FaderLaw::floorDb, -40.0);
        const double newQuiet = newTravelBetween (FaderLaw::floorDb, -40.0);

        check (newQuiet > 0.1,
               "everything below -40 dB is crammed into a sliver of the travel");
        check (newQuiet > oldQuiet * 10.0,
               "the quiet end has not been given materially more travel than the linear control gave it");

        // The top, where a linear control spends half of itself on 6 dB.
        const double oldTop = oldTravelBetween (-6.0, 0.0);
        const double newTop = newTravelBetween (-6.0, 0.0);

        check (oldTop > 0.45,
               "the linear control no longer spends about half its travel on the top 6 dB,"
               " so the figure this change is argued from has moved");
        check (newTop < oldTop / 2.0,
               "the top 6 dB still takes anything like the travel it took under the linear control");

        // No segment of the law may be more than a sliver, which is the
        // property underneath both of the above: a fader is for setting a
        // level anywhere on its scale, not at one end of it.
        for (double lowDb = FaderLaw::floorDb; lowDb < FaderLaw::ceilingDb - 1.0e-9; lowDb += 10.0)
            check (newTravelBetween (lowDb, std::min (lowDb + 10.0, FaderLaw::ceilingDb)) > 0.01,
                   "ten decibels somewhere on the law's scale take under one per cent of the travel, from "
                       + std::to_string (lowDb));

        std::printf ("  below -40 dB:  %.1f%% of the travel, against %.1f%% on the linear control\n",
                     newQuiet * 100.0, oldQuiet * 100.0);
        std::printf ("  the top 6 dB:  %.1f%% of the travel, against %.1f%%\n",
                     newTop * 100.0, oldTop * 100.0);

        // And the band this test once claimed was the fault, printed rather
        // than asserted, because the linear control is slightly better there
        // and the correction is worth keeping in front of a reader.
        std::printf ("  -30 to -10 dB: %.1f%% of the travel, against %.1f%%, which is the one"
                     " band the linear control gave more of itself to\n",
                     newTravelBetween (-30.0, -10.0) * 100.0,
                     oldTravelBetween (-30.0, -10.0) * 100.0);
    }

    // -----------------------------------------------------------------------
    // Nothing a saved project holds moves.
    //
    // A send has always been stored as a gain coefficient in 0 .. 1, and still
    // is, so the loader has nothing to translate. The property is that every
    // such value survives the clamp bit exactly, and that is asserted rather
    // than reasoned about because it is the half of this change that could
    // touch work somebody already has.
    {
        std::mt19937 rng (6542231u);
        std::uniform_real_distribution<double> storedDraw (0.0, 1.0);

        for (int i = 0; i < 200000; ++i)
        {
            const double stored = storedDraw (rng);

            checkExact (SendLevel::clampGain (stored), stored,
                        "a stored send level does not survive the clamp");
        }

        checkExact (SendLevel::clampGain (0.0), 0.0, "a stored silence does not survive");
        checkExact (SendLevel::clampGain (1.0), 1.0, "a stored unity does not survive");

        // The round trip the mixer itself performs, which is the one piece of
        // this change that no test can reach directly: the strip reads a stored
        // gain, shows it as a position, and pushes the position back as a gain
        // when anything on the row changes. So a strip merely being selected
        // must not move a send. The wiring needs JUCE and is not compiled here,
        // but the arithmetic under it is this, and it is asserted over the
        // whole range including above unity.
        // Drawn from the floor upward, because below the floor the trip is not
        // the identity and that is a decision rather than an error. It is
        // pinned on its own just below.
        const double floorGain = std::pow (10.0, FaderLaw::floorDb / 20.0);
        std::uniform_real_distribution<double> gainDraw (floorGain, SendLevel::maxGain());
        double worstTrip = 0.0;

        for (int i = 0; i < 200000; ++i)
        {
            const double stored = gainDraw (rng);
            const double afterTrip = SendLevel::positionToGain (SendLevel::gainToPosition (stored));

            worstTrip = std::max (worstTrip, std::abs (afterTrip - stored) / stored);
        }

        check (worstTrip < 1.0e-12,
               "a send's level does not survive being shown and pushed back: worst relative error "
                   + std::to_string (worstTrip));

        // And what happens under the floor, pinned with its reason. A stored
        // gain below -90 dB has no position on the travel, so showing it and
        // pushing it back turns it into exact silence: FaderLaw decides that
        // deliberately, because the alternative is a control that reads as
        // silent and is not.
        //
        // Nothing any version of this studio could write is affected. The
        // control this replaces had a step of 0.001 on a 0 to 1 amplitude, so
        // the quietest level it could store that was not zero was -60 dB,
        // thirty decibels above the floor, and the new control cannot leave the
        // travel at all. A file hand edited to hold -120 dB on a send is the
        // only way to meet this, and -120 dB on a send is off.
        checkExact (SendLevel::positionToGain (SendLevel::gainToPosition (floorGain / 2.0)), 0.0,
                    "a stored level below the law's floor no longer becomes silence,"
                    " so this exception has gone and the draw above can start at zero");
        check (SendLevel::gainToPosition (0.001) > 0.0,
               "the quietest level the control this replaces could store does not survive at all");

        checkExact (SendLevel::positionToGain (SendLevel::gainToPosition (0.0)), 0.0,
                    "a silent send does not survive being shown and pushed back");
        checkExact (SendLevel::positionToGain (SendLevel::gainToPosition (SendLevel::maxGain())),
                    SendLevel::maxGain(),
                    "a send at the ceiling does not survive being shown and pushed back");
        std::printf ("  the worst relative error over a show and push back is %.3g\n", worstTrip);

        // What those old values read as now, pinned, so that the release note
        // and this test cannot drift apart.
        checkText (SendLevel::formatPosition (SendLevel::gainToPosition (1.0)), "0.0",
                   "a send stored at 1.0 no longer reads as unity");
        checkText (SendLevel::formatPosition (SendLevel::gainToPosition (0.5)), "-6.0",
                   "a send stored at 0.5 no longer reads as -6 dB");
        checkText (SendLevel::formatPosition (SendLevel::gainToPosition (0.1)), "-20.0",
                   "a send stored at 0.1 no longer reads as -20 dB");
        checkText (SendLevel::formatPosition (SendLevel::gainToPosition (0.0)), "-inf",
                   "a send stored at silence no longer reads as silent");
    }

    // -----------------------------------------------------------------------
    // The clamp, at both ends and on a value that is not a number.
    {
        using namespace SendLevel;

        checkExact (clampGain (-1.0), 0.0, "a negative gain is not taken to silence");
        checkExact (clampGain (maxGain() * 2.0), maxGain(), "a gain above the ceiling is not held at it");
        checkExact (clampGain (std::numeric_limits<double>::infinity()), maxGain(),
                    "an infinite gain is not held at the ceiling");
        checkExact (clampGain (std::numeric_limits<double>::quiet_NaN()), 0.0,
                    "a gain that is not a number does not go quiet");

        // Louder rather than quieter is the direction that matters: a control
        // that has lost its value must not come back louder than the one next
        // to it, which is FaderLaw's own rule.
        check (clampGain (std::numeric_limits<double>::quiet_NaN()) < 1.0,
               "a NaN gain comes back at or above unity");
    }

    // -----------------------------------------------------------------------
    // A new send is silent.
    {
        using namespace SendLevel;

        checkExact (defaultGain, 0.0, "a new send no longer starts silent");
        checkExact (gainToPosition (defaultGain), 0.0,
                    "a new send's control does not start at the bottom of the travel");
        checkText (formatPosition (gainToPosition (defaultGain)), "-inf",
                   "a new send does not read as silent");
    }

    // -----------------------------------------------------------------------
    // The readout and the parser are inverses to the precision printed.
    //
    // The strong form: print, parse, print again, and the two strings have to
    // be identical. A single round trip with a tolerance passes a parser that
    // is consistently a decibel out; this does not.
    {
        std::mt19937 rng (99118822u);
        std::uniform_real_distribution<double> posDraw (0.0, 1.0);
        int inexact = 0;

        // The bottom sliver of the travel is excluded and pinned on its own
        // below. Anything printing a figure at or under the law's floor parses
        // back to silence, by FaderLaw's own decision, so it cannot round trip
        // and saying so is better than quietly widening a tolerance until it
        // passes.
        // A few doubles above the boundary rather than at it: the position that
        // prints the lowest figure above the floor prints "-90.0" itself, so
        // the boundary is the first position that does NOT, which is one or
        // two ulps higher. An audit found the old line one ulp inside the
        // failing region, where 200000 draws over a range of 1 could never
        // land.
        //
        // Four doubles, a fixed step and no loop. The first version walked up
        // with nextafter until the round trip held, which is a loop whose
        // bound is the code under test: one mutation of the readout made it
        // never hold, and the harness sat on a fifteen minute timeout instead
        // of reporting in seconds. A test must not ask the thing it is testing
        // how long to run.
        double lowestRoundTripping = FaderLaw::dbToPosition (FaderLaw::floorDb + 0.05);

        for (int i = 0; i < 4; ++i)
            lowestRoundTripping = std::nextafter (lowestRoundTripping, 1.0);

        for (int i = 0; i < 200000; ++i)
        {
            const double p = lowestRoundTripping
                               + posDraw (rng) * (1.0 - lowestRoundTripping);
            const std::string printed = SendLevel::formatPosition (p);
            const auto parsed = SendLevel::parsePosition (printed);

            if (! parsed.has_value())
            {
                fail ("the readout printed something the parser refuses: \"" + printed + "\"");
                continue;
            }

            checkText (SendLevel::formatPosition (*parsed), printed,
                       "printing a parsed readout does not give the readout back");

            // And the figure itself is within the rounding one decimal place
            // implies, which is what says the string agreement above is not
            // two wrongs agreeing.
            const double db = FaderLaw::positionToDb (p);
            const double parsedDb = FaderLaw::positionToDb (*parsed);

            if (std::abs (db - parsedDb) > 0.05 + 1.0e-9)
                fail ("a printed readout parses back to a different level: "
                      + std::to_string (db) + " against " + std::to_string (parsedDb));

            if (*parsed != p)
                ++inexact;
        }

        // Printed to a tenth of a decibel, so most positions do not come back
        // as themselves, and saying so here stops the check above reading as a
        // stronger claim than it is.
        std::printf ("  %d of 200000 positions do not survive a print and parse exactly, as a tenth of a decibel implies\n",
                     inexact);
    }

    // -----------------------------------------------------------------------
    // What the readout prints at the figures somebody will look for.
    {
        using namespace SendLevel;

        checkText (formatPosition (FaderLaw::dbToPosition (0.0)),   "0.0",   "unity does not print as 0.0");
        checkText (formatPosition (FaderLaw::dbToPosition (10.0)),  "10.0",  "the ceiling does not print");
        checkText (formatPosition (FaderLaw::dbToPosition (-6.0)),  "-6.0",  "-6 dB does not print");
        checkText (formatPosition (FaderLaw::dbToPosition (-20.0)), "-20.0", "-20 dB does not print");
        checkText (formatPosition (0.0),                            "-inf",  "silence does not print as -inf");

        // The bottom of the continuous travel is not silence, and the two must
        // not print the same thing: one is a fader at the end of its scale and
        // the other is a send that is off.
        check (formatPosition (std::nextafter (0.0, 1.0)) != "-inf",
               "a position just above silence prints as silence");

        // And the one place the readout does not come back, pinned with its
        // reason rather than left to look like an oversight. The floor prints
        // as a figure, and that figure typed back sets silence, because
        // FaderLaw sends anything at or below its floor to the bottom of the
        // travel on purpose. The two differ by a gain of 3.2e-5.
        checkText (formatPosition (std::nextafter (0.0, 1.0)), "-90.0",
                   "the bottom of the continuous travel no longer prints the floor");
        checkText (formatPosition (*parsePosition ("-90.0")), "-inf",
                   "typing the floor no longer sets silence, so this exception has gone"
                   " and the round trip check can take the whole travel");
        check (std::abs (positionToGain (std::nextafter (0.0, 1.0))) < 1.0e-4,
               "the gain at the bottom of the continuous travel is no longer negligible,"
               " which is the whole argument for letting it print a figure");

        // Negative zero, which is where print and parse used to disagree: a
        // level a few hundredths under unity rounds to zero and must print the
        // same string as unity itself.
        checkText (formatPosition (FaderLaw::dbToPosition (-0.04)), "0.0",
                   "a level that rounds to zero prints as negative zero again");
        checkText (formatPosition (FaderLaw::dbToPosition (0.04)), "0.0",
                   "a level just above unity does not round to unity");
    }

    // -----------------------------------------------------------------------
    // What the parser takes, and what it refuses.
    {
        using namespace SendLevel;

        auto parsedIs = [] (const std::string& text, double expected, const std::string& what)
        {
            const auto got = parseDb (text);

            if (! got.has_value())
                fail (what + ": \"" + text + "\" was refused");
            else
                checkClose (*got, expected, 1.0e-9, what + " for \"" + text + "\"");
        };

        auto refused = [] (const std::string& text, const std::string& what)
        {
            if (parseDb (text).has_value())
                fail (what + ": \"" + text + "\" was accepted");
        };

        parsedIs ("-6",      -6.0, "a plain figure");
        parsedIs ("-6.0",    -6.0, "a figure with a decimal");
        parsedIs ("-6.5",    -6.5, "a figure with a half");
        parsedIs ("0",        0.0, "unity typed as zero");
        parsedIs ("+3",       3.0, "an explicit plus");
        parsedIs ("3",        3.0, "a boost without a sign");
        parsedIs ("-6 dB",   -6.0, "the unit with a space");
        parsedIs ("-6dB",    -6.0, "the unit without a space");
        parsedIs ("-6 db",   -6.0, "the unit in lower case");
        parsedIs ("-6 DB",   -6.0, "the unit in upper case");
        parsedIs ("  -6  ",  -6.0, "surrounding space");
        parsedIs ("  -6 dB ", -6.0, "space at both ends and in front of the unit");
        parsedIs ("-6 dB\t",  -6.0, "a tab after the unit");

        // A comma is a decimal point to half of Europe, and Ardour parses in
        // the user's locale. This header has none, so it takes either.
        parsedIs ("-6,5",    -6.5, "a comma as the decimal separator");

        // The bottom of the travel prints as -inf, so it has to come back.
        parsedIs ("-inf", FaderLaw::floorDb, "the readout's own -inf");
        checkExact (*parsePosition ("-inf"), 0.0, "-inf does not set silence");
        parsedIs ("inf",  FaderLaw::ceilingDb, "a positive infinity");

        // Out of range clamps rather than failing, which is what Ardour does
        // at both ends: somebody typing 20 into a control that stops at 10 is
        // asking for as much as it has.
        parsedIs ("20",   FaderLaw::ceilingDb, "a figure above the ceiling");
        parsedIs ("-500", FaderLaw::floorDb,   "a figure below the floor");
        checkExact (*parsePosition ("-500"), 0.0, "a figure below the floor does not set silence");

        refused ("",          "nothing typed");
        refused ("   ",       "only space");
        refused ("abc",       "a word");
        refused ("dB",        "the unit with no figure");
        refused ("-",         "a sign with no figure");
        refused ("6k",        "a figure with a typo after it");
        refused ("6 dB extra","a figure with words after it");
        refused ("nan",       "a value that is not a number");
        refused ("0x10",      "hexadecimal, which strtod reads and nobody types");
        refused ("+ 6",       "a space inside the figure");
        refused ("- 6",       "a space after the sign");

        // Left alone deliberately, and pinned so that stays a decision. Both
        // are a figure somebody could mean, and the clamp is where an
        // unreasonable figure is dealt with.
        parsedIs ("1e2",      FaderLaw::ceilingDb, "an exponent, clamped");
        parsedIs ("infinity", FaderLaw::ceilingDb, "an infinity spelled out");

        // The reason "6k" is refused rather than read as 6: a parser that
        // takes the leading figure of a typo sets a send to something nobody
        // asked for, and the control had a perfectly good value before.
    }

    if (failures == 0)
        std::printf ("SendLevelTest: all checks passed\n");
    else
        std::printf ("SendLevelTest: %d check(s) failed\n", failures);

    return failures == 0 ? 0 : 1;
}
