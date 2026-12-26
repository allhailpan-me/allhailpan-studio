// ---------------------------------------------------------------------------
// Checks the per insert time offset: TrackOffset.h.
//
// The header is a handful of lines of arithmetic and almost none of its claims
// is about the arithmetic. They are about DIRECTION, about IDENTITY, about a
// figure meaning the same amount of time at every sample rate, and about a
// search window being wide enough in a direction this studio has never looked
// in before. So this file asserts the prose.
//
// Seven properties, in descending order of what going wrong would cost:
//
//   * THE SEARCH WINDOW IS SUFFICIENT, which is the only fault in here that
//     would be silence rather than a wrong number. `renderAudioClips` decides
//     which clips are worth reading by comparing their edges against the
//     block's lowest and highest beat, widened by this window. A window too
//     narrow in either direction rejects a clip that was going to be read, and
//     what that sounds like is the front or the back of a clip missing. It is
//     checked against a model of the real loop over thousands of random
//     mixers: every beat that every insert actually reads has to lie inside
//     the widened span, for every block beat in the block.
//
//   * A POSITIVE OFFSET IS LATER. Both directions move the music, so nothing
//     but a test that knows which way is which can tell a control from its own
//     inverse. CLAUDE.md records a modulation destination whose direction was
//     inverted deliberately and which nothing in the suite noticed for exactly
//     that reason.
//
//   * NO OFFSET IS BIT IDENTICAL TO NO FEATURE. Every project ever saved has
//     no offset in it, so the read positions under a zero offset have to be
//     the identical doubles this studio read before any of this existed, and
//     the window has to be the identical int the old `widestClipDelay` loop
//     produced. `==` on doubles would accept a `-0.0` where a `0.0` was
//     computed, so the comparison is on the bit patterns.
//
//   * THE FIGURE MEANS THE SAME TIME AT EVERY RATE, which is the whole reason
//     it is stored in milliseconds rather than in samples. Swept over the five
//     rates this studio runs at: the same figure has to come out as the same
//     amount of time to within the half sample the rounding is allowed.
//
//   * THE ROUNDING IS SYMMETRIC. An offset of plus a third of a sample and one
//     of minus a third have to behave the same way, or moving a part late by a
//     figure too small to act on does nothing while moving it early by the
//     same figure moves it. Truncation is the easy wrong thing to write and it
//     fails exactly here.
//
//   * A FIGURE THAT IS NOT A FIGURE READS AS NO OFFSET. A NaN arrives from a
//     hand edited project file, and every comparison against a NaN is false,
//     so a NaN read position would make the clip span test reject every sample
//     and the strip would play nothing at all while its control showed
//     something that looks like a number. Research/BACKLOG.md carries an open
//     question about this across the rest of the file.
//
//   * THE SUM IS NOT CLAMPED AT ZERO. The compensation is never negative and
//     the user's offset may be either sign, and a clamp at zero would silently
//     refuse every negative offset on an insert that happened to carry no
//     compensation, which is most of them.
//
//   * THE COMPENSATION GRAPH CANNOT SEE ANY OF THIS, which is the claim the
//     whole shape of the feature rests on: nothing else in the project moves
//     when one strip is offset, so `setInsertTimeOffsetMs` takes no graph lock
//     and calls no `updateLatency`. The real `LatencyGraph::compute` is run
//     over randomised mixers either side of every offset this control can
//     produce, and its `clipDelay` has to come back bit identical.
//
//     Read what that does and does not prove, because the first version of
//     this file claimed the stronger thing and an audit found four comments
//     repeating it. It proves that today's `compute` is a pure function of its
//     own `Setup`, so an offset cannot reach it through anything shared, and
//     it proves the compensation term in the sum comes back out of it
//     unaltered. It cannot prove that a future version could not put an offset
//     INTO the `Setup`: no test in C++ can assert the absence of an input. If
//     somebody reimplements this as a delay line in the insert, or adds an
//     offset to `LatencyGraph::Insert`, this file goes on passing. That gap is
//     recorded in Research/BACKLOG.md for the session that owns the graph.
//
// What is NOT asserted here, said plainly: that the engine actually reads
// where this says it should. These functions are what the engine calls, and a
// model of the loop is driven over them, but the loop itself needs JUCE and a
// device. The two things that would make the model a lie are a second copy of
// the arithmetic in the engine and the engine reading with its own sign, and
// both are guarded by the engine calling `shiftBeats` and `beatRead` rather
// than writing the subtraction out. Nothing here reaches the project file
// either, where a missing reset is the one of CLAUDE.md's four that survives
// testing.
// ---------------------------------------------------------------------------
#include "TrackOffset.h"
#include "LatencyGraph.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace
{
    int failures = 0;

    void fail (const char* what)
    {
        // Capped, because these checks run over tens of thousands of random
        // configurations and a systematic fault would otherwise bury its own
        // first line under twenty thousand copies of it. The count is still
        // exact; only the printing stops.
        if (failures < 20)
            std::printf ("FAIL: %s\n", what);
        else if (failures == 20)
            std::printf ("FAIL: ... and more of the same, printing stops here\n");

        ++failures;
    }

    void check (bool ok, const char* what)
    {
        if (! ok)
            fail (what);
    }

    /** Bit identity rather than `==`, which would accept a negative zero where
        a zero was computed, and the claim being checked is that nothing moved
        at all. */
    bool sameBits (double a, double b)
    {
        std::uint64_t x = 0, y = 0;
        std::memcpy (&x, &a, sizeof x);
        std::memcpy (&y, &b, sizeof y);
        return x == y;
    }

    // The file's own generator, as PanOneBreed.h uses, because <random>'s
    // distributions are not specified exactly and give different sequences on
    // MSVC: a failure here has to be reproducible on the machine that reports
    // it.
    std::uint64_t seed = 0x9e3779b97f4a7c15ull;

    std::uint64_t nextBits()
    {
        seed += 0x9e3779b97f4a7c15ull;
        std::uint64_t z = seed;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }

    double uniform (double lo, double hi)
    {
        return lo + (hi - lo) * ((double) (nextBits() >> 11) / 9007199254740992.0);
    }

    int uniformInt (int lo, int hi)
    {
        return lo + (int) (nextBits() % (std::uint64_t) (hi - lo + 1));
    }

    // Every rate the studio offers, which is what the header's claim about
    // milliseconds is quantified over.
    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 };
    constexpr int numRates = 5;

    constexpr int numInserts = 17;      // the master and sixteen, as the engine has
}

int main()
{
    // -----------------------------------------------------------------------
    // 1. No offset is bit identical to no feature.
    //
    // Two halves. The read position first: a zero shift has to leave the beat
    // alone to the bit, at every tempo and at every position in a song,
    // including the negative beats a block can reach while the window is
    // widened behind the start of the arrangement.
    // -----------------------------------------------------------------------
    for (int i = 0; i < 20000; ++i)
    {
        const double bpm  = uniform (20.0, 300.0);
        const double rate = rates[uniformInt (0, numRates - 1)];
        const double bps  = bpm / 60.0 / rate;
        const double beat = uniform (-64.0, 100000.0);

        if (! sameBits (TrackOffset::beatRead (beat, TrackOffset::shiftBeats (0, bps)), beat))
            fail ("a shift of zero moved the read position");

        // And the figure that produces that shift: no offset at all, which is
        // what every project ever saved carries, and what a fresh insert and a
        // cleared mixer come out as.
        if (TrackOffset::samplesFor (TrackOffset::defaultMs, rate) != 0)
            fail ("the default offset is not zero samples");
    }

    check (TrackOffset::defaultMs == 0.0, "the default offset is not zero milliseconds");

    // The second half: the window. With no offsets anywhere, this has to be
    // exactly the old loop, which took the largest compensation and widened
    // backwards by it and never forwards at all.
    for (int trial = 0; trial < 20000; ++trial)
    {
        TrackOffset::Window window;
        int widest = 0;

        for (int i = 0; i < numInserts; ++i)
        {
            // Compensation as the graph produces it: never negative, and zero
            // on most inserts in most projects.
            const int compensation = uniformInt (0, 1) == 0 ? 0 : uniformInt (0, 48000);
            widest = compensation > widest ? compensation : widest;

            TrackOffset::widen (window, TrackOffset::readShift (compensation, 0));
        }

        if (window.back != widest)
            fail ("with no offsets the window does not reach back by the largest compensation");

        if (window.forward != 0)
            fail ("with no offsets the window reaches forward at all");
    }

    // -----------------------------------------------------------------------
    // 2. A positive offset is later, and the amount is the amount.
    //
    // The direction claim is the one the header puts in capitals, and the
    // reason this is more than one assertion is that a sign error and a
    // factor error look the same from one sample: the position read has to be
    // earlier by exactly the shift, measured in beats, at every tempo.
    // -----------------------------------------------------------------------
    for (int i = 0; i < 20000; ++i)
    {
        const double bpm  = uniform (20.0, 300.0);
        const double rate = rates[uniformInt (0, numRates - 1)];
        const double bps  = bpm / 60.0 / rate;
        const double beat = uniform (0.0, 10000.0);
        const int    n    = uniformInt (1, 48000);

        const double later   = TrackOffset::beatRead (beat, TrackOffset::shiftBeats (n, bps));
        const double earlier = TrackOffset::beatRead (beat, TrackOffset::shiftBeats (-n, bps));

        if (! (later < beat))
            fail ("a positive shift does not read an earlier beat, so the music is not heard later");

        if (! (earlier > beat))
            fail ("a negative shift does not read a later beat, so the music is not heard earlier");

        // The amount, both ways, to the precision a double subtraction of two
        // positions of this size can carry.
        const double tolerance = 1e-9 * (1.0 + beat);

        if (std::fabs ((beat - later) - (double) n * bps) > tolerance)
            fail ("a positive shift did not read back by its own amount");

        if (std::fabs ((earlier - beat) - (double) n * bps) > tolerance)
            fail ("a negative shift did not read forward by its own amount");

        // Symmetric about the unshifted position, which is what makes the two
        // directions one control rather than two.
        if (std::fabs ((beat - later) - (earlier - beat)) > tolerance)
            fail ("the two directions of the same offset are not the same distance");
    }

    // -----------------------------------------------------------------------
    // 3. The figure means the same amount of time at every rate.
    //
    // This is the whole reason the offset is stored in milliseconds rather
    // than in samples, and the failure it guards against is a project written
    // at 48 kHz opening at 96 kHz with every offset in it halved.
    // -----------------------------------------------------------------------
    for (int i = 0; i < 20000; ++i)
    {
        const double ms = uniform (-TrackOffset::limitMs, TrackOffset::limitMs);

        for (int r = 0; r < numRates; ++r)
        {
            const double rate    = rates[r];
            const int    samples = TrackOffset::samplesFor (ms, rate);
            const double asTime  = TrackOffset::millisecondsFor (samples, rate);

            // Half a sample, expressed in milliseconds at that rate, which is
            // exactly what rounding to a whole sample is allowed to cost and
            // no more. A tenth of a millisecond of slack here would hide the
            // thing this is for.
            const double halfSampleMs = 0.5 * 1000.0 / rate;

            if (std::fabs (asTime - ms) > halfSampleMs + 1e-12)
                fail ("the offset does not mean the time it says at this rate");
        }

        // And the same figure at two rates is the same amount of time, which is
        // the claim stated the way somebody moving a project between machines
        // would state it. The budget is each rate's own half sample added
        // together, because each rounds independently and they can round in
        // opposite directions: the coarser one's half sample alone is the
        // tolerance this check was first written with, and it failed a
        // conversion that was correct.
        const int atLow  = TrackOffset::samplesFor (ms, 44100.0);
        const int atHigh = TrackOffset::samplesFor (ms, 192000.0);

        const double bothHalfSamplesMs = 0.5 * 1000.0 / 44100.0 + 0.5 * 1000.0 / 192000.0;

        if (std::fabs (TrackOffset::millisecondsFor (atLow, 44100.0)
                       - TrackOffset::millisecondsFor (atHigh, 192000.0)) > bothHalfSamplesMs + 1e-12)
            fail ("the same figure is a different amount of time at two rates");
    }

    // A whole number of samples survives the trip out to time and back exactly,
    // at every rate, which is what anything holding a sample count and showing
    // it as time depends on.
    for (int r = 0; r < numRates; ++r)
    {
        const double rate    = rates[r];
        const int    ceiling = (int) (TrackOffset::limitMs * 0.001 * rate);

        for (int i = 0; i < 4000; ++i)
        {
            const int n = uniformInt (-ceiling, ceiling);

            if (TrackOffset::samplesFor (TrackOffset::millisecondsFor (n, rate), rate) != n)
                fail ("a sample count did not survive the trip out to milliseconds and back");
        }
    }

    // -----------------------------------------------------------------------
    // 4. The rounding is symmetric, and it is a rounding rather than a cut.
    // -----------------------------------------------------------------------
    for (int i = 0; i < 20000; ++i)
    {
        const double ms   = uniform (0.0, TrackOffset::limitMs);
        const double rate = rates[uniformInt (0, numRates - 1)];

        if (TrackOffset::samplesFor (-ms, rate) != -TrackOffset::samplesFor (ms, rate))
            fail ("an offset early and the same offset late are not the same distance");
    }

    // Nearest rather than toward zero, checked where the difference lives: a
    // figure three quarters of a sample long has to become one sample, not
    // none. At 48 kHz a sample is 1000/48000 ms.
    {
        const double sampleMs = 1000.0 / 48000.0;

        check (TrackOffset::samplesFor (0.75 * sampleMs, 48000.0) == 1,
               "three quarters of a sample late did not round to a sample");
        check (TrackOffset::samplesFor (-0.75 * sampleMs, 48000.0) == -1,
               "three quarters of a sample early did not round to a sample");
        check (TrackOffset::samplesFor (0.25 * sampleMs, 48000.0) == 0,
               "a quarter of a sample late did not round to none");
        check (TrackOffset::samplesFor (-0.25 * sampleMs, 48000.0) == 0,
               "a quarter of a sample early did not round to none");
    }

    // -----------------------------------------------------------------------
    // 5. The travel, and figures that are not figures.
    // -----------------------------------------------------------------------
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();

        check (TrackOffset::clampMs (nan) == TrackOffset::defaultMs,
               "a NaN offset did not read as no offset");
        check (TrackOffset::clampMs (inf) == TrackOffset::limitMs,
               "an infinite offset did not clamp to the end of the travel");
        check (TrackOffset::clampMs (-inf) == -TrackOffset::limitMs,
               "a negative infinite offset did not clamp to the end of the travel");
        check (TrackOffset::clampMs (TrackOffset::limitMs * 4.0) == TrackOffset::limitMs,
               "an offset past the travel did not clamp to it");
        check (TrackOffset::clampMs (-TrackOffset::limitMs * 4.0) == -TrackOffset::limitMs,
               "an offset past the travel did not clamp to it");

        // The NaN has to be refused on the way to samples as well, which is the
        // path the audio thread is actually on. A NaN multiplied through would
        // arrive as a NaN read position, and every comparison against a NaN is
        // false, so the clip span test would reject every sample and the strip
        // would play nothing while its control showed a figure.
        for (int r = 0; r < numRates; ++r)
        {
            check (TrackOffset::samplesFor (nan, rates[r]) == 0,
                   "a NaN offset reached the audio thread as something other than zero");

            check (TrackOffset::samplesFor (inf, rates[r])
                     == (int) std::round (TrackOffset::limitMs * 0.001 * rates[r]),
                   "an infinite offset did not arrive as the end of the travel in samples");
        }

        // And a rate that is not a rate, which is what the engine reports
        // before a device has been opened.
        check (TrackOffset::samplesFor (10.0, 0.0) == 0,
               "an unopened device gave an offset in samples");
        check (TrackOffset::samplesFor (10.0, -48000.0) == 0,
               "a negative rate gave an offset in samples");
        check (TrackOffset::samplesFor (10.0, nan) == 0,
               "a NaN rate gave an offset in samples");
        check (TrackOffset::millisecondsFor (480, 0.0) == TrackOffset::defaultMs,
               "an unopened device gave an offset in milliseconds");
        check (TrackOffset::millisecondsFor (480, nan) == TrackOffset::defaultMs,
               "a NaN rate gave an offset in milliseconds");

        // Nothing inside the travel is touched, which is the other half of a
        // clamp being a clamp.
        for (int i = 0; i < 20000; ++i)
        {
            const double ms = uniform (-TrackOffset::limitMs, TrackOffset::limitMs);

            if (! sameBits (TrackOffset::clampMs (ms), ms))
                fail ("a figure inside the travel was altered");
        }
    }

    // -----------------------------------------------------------------------
    // 6. The sum, which is not clamped at zero and is not an override.
    // -----------------------------------------------------------------------
    for (int i = 0; i < 20000; ++i)
    {
        const int compensation = uniformInt (0, 48000);
        const int offsetSamples = uniformInt (-48000, 48000);
        const int shift = TrackOffset::readShift (compensation, offsetSamples);

        if (shift != compensation + offsetSamples)
            fail ("the compensation and the offset do not add");

        // The two are not the same kind of quantity and neither replaces the
        // other: the compensation on its own has to be exactly what it was
        // before this existed, and the offset on its own has to be the whole
        // shift on an insert that carries no compensation, in both directions.
        if (TrackOffset::readShift (compensation, 0) != compensation)
            fail ("the compensation alone is no longer the whole shift");

        if (TrackOffset::readShift (0, offsetSamples) != offsetSamples)
            fail ("the offset alone is not the whole shift on an uncompensated insert");
    }

    check (TrackOffset::readShift (0, -480) == -480,
           "a negative offset on an uncompensated insert was clamped away, so every negative "
           "offset in an ordinary project would do nothing");

    // -----------------------------------------------------------------------
    // 7. The search window is sufficient, over a model of the real loop.
    //
    // The engine takes the block's lowest and highest beat, widens the low end
    // by `back` and the high end by `forward`, and then rejects any clip whose
    // span misses that widened range. So the property that keeps it correct is
    // containment: every beat that any insert actually reads, for any beat in
    // the block, has to be inside the widened range. If it is not, a clip that
    // was going to be read is rejected, and the result is silence rather than a
    // wrong number.
    // -----------------------------------------------------------------------
    for (int trial = 0; trial < 20000; ++trial)
    {
        const double bpm  = uniform (20.0, 300.0);
        const double rate = rates[uniformInt (0, numRates - 1)];
        const double bps  = bpm / 60.0 / rate;

        std::vector<int> shifts ((std::size_t) numInserts, 0);
        TrackOffset::Window window;

        for (int i = 0; i < numInserts; ++i)
        {
            const int compensation = uniformInt (0, 1) == 0 ? 0 : uniformInt (0, 9600);

            // The offset as the control produces it: a figure in milliseconds,
            // through the real conversion, rather than a sample count invented
            // here. A window that is right for invented numbers and wrong for
            // the ones the control makes is a window that is wrong.
            const double ms = uniformInt (0, 2) == 0
                                ? 0.0
                                : uniform (-TrackOffset::limitMs, TrackOffset::limitMs);

            shifts[(std::size_t) i] = TrackOffset::readShift (compensation,
                                                              TrackOffset::samplesFor (ms, rate));
            TrackOffset::widen (window, shifts[(std::size_t) i]);
        }

        // A block of beats, evenly spaced as the engine's are, at some
        // position in a song.
        const int    blockSize = uniformInt (1, 2048);
        const double firstBeat = uniform (0.0, 10000.0);

        double lo = firstBeat;
        double hi = firstBeat + (double) (blockSize - 1) * bps;

        lo -= (double) window.back    * bps;
        hi += (double) window.forward * bps;

        for (int i = 0; i < numInserts; ++i)
        {
            const double shift = TrackOffset::shiftBeats (shifts[(std::size_t) i], bps);

            for (const int sample : { 0, blockSize / 2, blockSize - 1 })
            {
                const double beat = TrackOffset::beatRead (firstBeat + (double) sample * bps, shift);

                // A hair of slack for the arithmetic, and no more: the window
                // is computed from the same figures, so an honest window is
                // exact here and a window short by a sample fails by a whole
                // sample's worth of beats.
                const double slack = 1e-9 * (1.0 + std::fabs (beat));

                if (beat < lo - slack || beat > hi + slack)
                    fail ("an insert reads outside the widened search window, so a clip that was "
                          "going to be read would be rejected and its edge would be silence");
            }
        }
    }

    // The window is a maximum over the inserts and not a sum, and the two
    // directions do not borrow from each other: one insert late and one early
    // has to widen both ends, and swapping which end is which has to fail.
    {
        TrackOffset::Window window;
        TrackOffset::widen (window, 480);       // this insert is heard later
        TrackOffset::widen (window, -960);      // and this one earlier
        TrackOffset::widen (window, 240);

        check (window.back == 480,  "the window does not reach back by the latest insert");
        check (window.forward == 960, "the window does not reach forward by the earliest insert");
    }

    {
        // And nothing at all when nothing is shifted, which is the state every
        // project that does not use this is in.
        TrackOffset::Window window;

        for (int i = 0; i < numInserts; ++i)
            TrackOffset::widen (window, 0);

        check (window.back == 0 && window.forward == 0,
               "an unshifted mixer asks the clip search to look outside its own block");
    }

    // -----------------------------------------------------------------------
    // 8. The compensation graph cannot see any of this.
    //
    // The real LatencyGraph::compute, over randomised mixers, with every
    // offset this control can produce applied between the two runs through the
    // same functions the engine applies them through. Its figures have to come
    // back bit identical, and the compensation term has to come back out of
    // the sum unaltered.
    //
    // The header comment above says exactly what this proves and what it
    // cannot, and that paragraph is the point of this section as much as the
    // assertions are.
    // -----------------------------------------------------------------------
    for (int trial = 0; trial < 4000; ++trial)
    {
        LatencyGraph::Setup setup;
        setup.inserts.resize ((std::size_t) numInserts);
        setup.channels.resize (16);

        for (auto& insert : setup.inserts)
        {
            insert.fxLatency = uniformInt (0, 1) == 0 ? 0 : uniformInt (0, 9600);
            insert.monitored = uniformInt (0, 3) == 0;
            insert.sendTo.assign (2, 0);

            for (auto& to : insert.sendTo)
                to = uniformInt (0, 1) == 0 ? 0 : uniformInt (1, numInserts - 1);
        }

        for (auto& channel : setup.channels)
        {
            channel.latency = uniformInt (0, 1) == 0 ? 0 : uniformInt (0, 4800);
            channel.insert  = uniformInt (1, numInserts - 1);
        }

        LatencyGraph::Result before, after;
        LatencyGraph::compute (setup, before);

        // Every offset the control can produce, applied the way the engine
        // applies them: through samplesFor, into readShift, and into the
        // window. If any of that reached the graph, the second computation
        // would differ.
        const double rate = rates[uniformInt (0, numRates - 1)];
        std::vector<int> offsets ((std::size_t) numInserts, 0);
        TrackOffset::Window window;

        for (int i = 0; i < numInserts; ++i)
        {
            offsets[(std::size_t) i]
                = TrackOffset::samplesFor (uniform (-TrackOffset::limitMs, TrackOffset::limitMs), rate);

            TrackOffset::widen (window,
                                TrackOffset::readShift (before.clipDelay[(std::size_t) i],
                                                        offsets[(std::size_t) i]));
        }

        LatencyGraph::compute (setup, after);

        for (int i = 0; i < numInserts; ++i)
        {
            if (after.clipDelay[(std::size_t) i] != before.clipDelay[(std::size_t) i])
                fail ("an offset changed what the compensation graph computes, so the studio's "
                      "alignment now depends on a control that has no business in it");

            // And the compensation term comes back out of the sum untouched,
            // which is what makes the two figures separable at all: the graph
            // owns one of them and the user owns the other.
            const int shift = TrackOffset::readShift (before.clipDelay[(std::size_t) i],
                                                      offsets[(std::size_t) i]);

            if (shift - offsets[(std::size_t) i] != before.clipDelay[(std::size_t) i])
                fail ("the compensation this insert needs cannot be recovered from the shift, "
                      "so an offset has eaten part of the studio's own alignment");
        }

        // EVERY FIGURE THE GRAPH PRODUCES, and not the three that were here
        // first. Probing this check by feeding an offset into the master's own
        // effects found that it passed: insert 0's `fxLatency` reaches only
        // `totalLatency`, because the forward pass starts at insert 1, so a
        // comparison of `insertDelay`, `masterIn` and `widest` alone cannot
        // see the master at all. A check with a hole in it exactly where the
        // master is would have been this file's own version of the fault it
        // was written to catch.
        if (after.insertDelay   != before.insertDelay
              || after.sendDelay    != before.sendDelay
              || after.channelDelay != before.channelDelay
              || after.busDelay     != before.busDelay
              || after.outLat       != before.outLat
              || after.masterIn     != before.masterIn
              || after.widest       != before.widest
              || after.totalLatency != before.totalLatency)
            fail ("an offset changed a delay line in the mixer");
    }

    if (failures != 0)
    {
        std::printf ("\n%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("TrackOffset: every check passed.\n");
    return 0;
}
