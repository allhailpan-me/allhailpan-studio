// ---------------------------------------------------------------------------
// Measures the three breakages of MidiTimebase.h that Research's mutation
// harness records as genuine no-ops rather than as gaps in the test.
//
// Kept because "that guard is a no-op" is an argument, and this project has
// twice recorded a survivor reasoned to be harmless that was not. Each claim
// below is a claim about two spellings of the same line, so the shipped
// spelling is called through the real header and the broken one is written out
// beside it: that is the one case where a probe may reimplement the thing it
// is measuring, and the reimplementation is the mutant rather than the code.
//
// Not run by run.sh, which only runs *Test.cpp. Run it by hand when one of
// those three survivors is doubted:
//
//   g++ -std=c++20 -O1 -I Source -o /tmp/probe Tests/MidiTimebaseProbe.cpp && /tmp/probe
// ---------------------------------------------------------------------------

#include "MidiTimebase.h"

#include <cmath>
#include <cstdio>
#include <limits>

// The mutant of `midiTicksFromBeats`'s resolution guard: `ppq <= 0` relaxed to
// `ppq < 0`, so a resolution of zero is accepted.
static long long ticksWithTheZeroResolutionAccepted (double beats, int ppq) noexcept
{
    if (! std::isfinite (beats) || ppq < 0)
        return 0;

    const double ticks = std::floor (beats * (double) ppq + 0.5);
    if (ticks <= 0.0)
        return 0;
    if (ticks >= (double) kMidiMaxTick)
        return kMidiMaxTick;

    return (long long) ticks;
}

// The mutant of the tick cap's comparison: `>=` relaxed to `>`.
static long long ticksWithTheCapExclusive (double beats, int ppq) noexcept
{
    if (! std::isfinite (beats) || ppq <= 0)
        return 0;

    const double ticks = std::floor (beats * (double) ppq + 0.5);
    if (ticks <= 0.0)
        return 0;
    if (ticks > (double) kMidiMaxTick)
        return kMidiMaxTick;

    return (long long) ticks;
}

int main()
{
    int disagreements = 0;

    // ---- the resolution guard ---------------------------------------------
    //
    // The claim: at a resolution of zero every beat multiplies to nothing, so
    // the floor at zero returns 0 whatever the beat was, which is what the
    // guard returns. Swept rather than sampled, because a claim about every
    // beat is not evidenced by three of them.
    {
        int differed = 0;

        const double awkward[] =
        {
            0.0, -0.0, 1.0, -1.0, 0.5, -0.5, 1.0e-300, -1.0e-300,
            std::numeric_limits<double>::denorm_min(),
            std::numeric_limits<double>::min(),
            std::numeric_limits<double>::max(),
            -std::numeric_limits<double>::max(),
            1.0e30, -1.0e30, 4.5, 1118481.0,
        };

        for (double beats : awkward)
            if (midiTicksFromBeats (beats, 0) != ticksWithTheZeroResolutionAccepted (beats, 0))
                ++differed;

        for (int i = -200000; i <= 200000; ++i)
        {
            const double beats = (double) i * 0.37;
            if (midiTicksFromBeats (beats, 0) != ticksWithTheZeroResolutionAccepted (beats, 0))
                ++differed;
        }

        std::printf ("the resolution guard at ppq 0, over 400017 beats and 16 awkward ones:\n");
        std::printf ("  the two spellings disagree on %d of them\n", differed);
        std::printf ("  (the infinities and the NaN never reach it: the finite test is ahead of it)\n\n");

        disagreements += differed;
    }

    // ---- the tick cap's comparison ----------------------------------------
    //
    // The claim: the two spellings differ only when the rounded tick is
    // exactly the cap, and there both return the cap, because the cap is what
    // the conversion of that very number gives.
    {
        int differed = 0;
        bool reachedTheBoundary = false;

        for (int i = -4; i <= 4; ++i)
        {
            const double beats = ((double) kMidiMaxTick + (double) i) / (double) kMidiExportPpq;
            const double ticks = std::floor (beats * (double) kMidiExportPpq + 0.5);

            const long long shipped = midiTicksFromBeats (beats, kMidiExportPpq);
            const long long mutant  = ticksWithTheCapExclusive (beats, kMidiExportPpq);

            if (ticks == (double) kMidiMaxTick)
                reachedTheBoundary = true;

            if (shipped != mutant)
                ++differed;

            std::printf ("  cap%+d: %.1f ticks, shipped %lld, mutant %lld%s\n",
                         i, ticks, shipped, mutant, shipped == mutant ? "" : "   DIFFERENT");
        }

        std::printf ("the tick cap's comparison, across the boundary:\n");
        std::printf ("  the boundary itself was%s reached\n", reachedTheBoundary ? "" : " NOT");
        std::printf ("  the two spellings disagree on %d of 9 positions\n", differed);
        std::printf ("  (long long) %.1f is %lld, which is the cap itself\n\n",
                     (double) kMidiMaxTick, (long long) (double) kMidiMaxTick);

        disagreements += differed;
        if (! reachedTheBoundary)
            ++disagreements;
    }

    // ---- the velocity finite guard ----------------------------------------
    //
    // The claim: the clamp behind the guard does the same job, because the
    // rounding of a NaN gives a number far outside 1 to 127 and the clamp
    // brings it back to 1, which is what the guard returns. This one is a
    // claim about the library on this target, so the number is printed rather
    // than asserted.
    {
        volatile float nan = std::nanf ("");
        const long rounded = std::lround (nan * 127.0f);

        std::printf ("the velocity finite guard:\n");
        std::printf ("  lround of a NaN velocity is %ld\n", rounded);
        std::printf ("  clamped into 1..127 that is %d, and the guard returns 1\n",
                     (int) (rounded < 1 ? 1 : (rounded > 127 ? 127 : rounded)));
        std::printf ("  the shipped function returns %d\n\n", midiVelocityToByte (nan));

        if (midiVelocityToByte (nan) != 1)
            ++disagreements;
        if ((rounded >= 1 && rounded <= 127))
        {
            std::printf ("  THE CLAMP DOES NOT COVER IT: the guard is load bearing here\n");
            ++disagreements;
        }
    }

    if (disagreements != 0)
    {
        std::printf ("%d measurement(s) contradict the no-op claims in "
                     "Research/midi-timebase-mutations.py\n", disagreements);
        return 1;
    }

    std::printf ("All three breakages measure as no-ops on this target.\n");
    return 0;
}
