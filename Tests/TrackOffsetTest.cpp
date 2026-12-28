// ---------------------------------------------------------------------------
// Checks the per insert time offset: TrackOffset.h.
//
// The header is a handful of lines of arithmetic and almost none of its claims
// is about the arithmetic. They are about DIRECTION, about IDENTITY, about a
// figure meaning the same amount of time at every sample rate, and about a
// search window being wide enough in a direction this studio has never looked
// in before. So this file asserts the prose.
//
// Twelve properties, in descending order of what going wrong would cost. The
// last four arrived with the instrument half, where the part itself is read at
// a shifted position, and the first of those four is the one with the largest
// cost of anything in this file:
//
//   * A MOVED READ LEAVES NOTHING SOUNDING. No manufacturer documents what
//     happens to a note that is already sounding when a track's delay moves,
//     and this is the half of the feature that needed deciding rather than
//     looking up. Nothing revisits the stretch of the part the read has just
//     left, so a note off waiting in it is never delivered and the note rings
//     until the transport is next stopped. Checked over randomised parts under
//     randomised offset changes, and checked a second time with the release
//     taken out, counting the cases that then hang: a property that holds
//     whether or not the code is there is not being measured at all.
//
//   * A PART MOVES BY EXACTLY ITS OFFSET, in both directions. The same part is
//     read twice, once with no offset and once with one, and every event has to
//     come out moved by the offset in samples and by nothing else.
//
//   * AN EVENT LANDS WHERE THE SHIFTED SPAN SAYS, not where the block does.
//     Move the span and place against the block and the whole part sits a block
//     away from where it should be, correct only at an offset of nothing, with
//     every note present and every spacing inside a block right.
//
//   * WHICH INSERT GOVERNS A CHANNEL'S NOTES, which is a choice with no
//     authority behind it, so what is asserted is the properties the choice was
//     made for rather than a second copy of the rule.
//
// And the eight the audio half came with. The count was "seven" over eight
// bullets before this change and is corrected here, which is a small thing in a
// file whose subject is figures beside arguments:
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
//     hand edited project file, and every comparison against a NaN is false.
//     What follows from that was written backwards here and in three comments
//     in Source until an audit measured it: both span tests were written as
//     refusals, and a refusal built out of comparisons that are all false
//     refuses nothing, so a NaN read position was ACCEPTED by both and handed
//     to ClipResampler::read, which casts it to an int and then overflows that
//     int. Tests/TrackOffsetProbe.cpp reproduces all three steps.
//     Research/BACKLOG.md carries an open question about NaN attributes across
//     the rest of the file.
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
// where this says it should, and that the latched shift reaches the automation
// inside a clip as well as the notes in it, which is what keeps a bend from
// drifting against the note it bends. Two more an audit named, both in the
// release rather than in the read: that it only runs while the transport is
// rolling, and that ONE channel's shift moving runs it over EVERY channel,
// which is harmless because the release asks each channel at its own read beat
// and is invisible to everything here. These functions are what the engine calls, and a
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

#include <algorithm>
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
        // arrive as a NaN read position, which section 9 below measures the
        // real consequence of: the span tests accept it rather than refusing
        // it, and it ends in an undefined cast inside the clip read. Both ends
        // are guarded now and both are kept, because the point of a guard at
        // the door is that nothing behind it has to be trusted.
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

    // -----------------------------------------------------------------------
    // 9. The two span tests, which have to agree with each other and with the
    //    window.
    //
    // `renderAudioClips` asks two questions. Once per clip: could this block
    // reach the span at all, given the widened window. Then once per sample:
    // does this insert's read position land inside it. The second decides what
    // is heard and the first only exists to skip clips cheaply, so the first
    // must never refuse a clip the second would have read.
    //
    // That is the one property, and until this audit it was reasoned rather
    // than asserted, because both tests were a pair of comparisons written out
    // in a six thousand line file that needs JUCE. There is nothing arithmetic
    // in it: it is three facts about four comparison operators, and widening
    // the refusal by one sample is the front or the back of a clip going
    // silent with no click, no error and nothing on screen.
    // -----------------------------------------------------------------------

    // The operators themselves first, pinned one at a time, because a sweep
    // over random spans lands on a boundary with probability zero and the
    // boundary is the whole of what these say.
    {
        // Half open: a beat on the start is inside, a beat on the end is not,
        // because a clip's end is the next clip's start and a beat on the join
        // belongs to one of them and not to both.
        check (TrackOffset::spanHoldsBeat (4.0, 4.0, 12.0),
               "a beat exactly on a clip's start is not read, so one sample of its front is lost");
        check (! TrackOffset::spanHoldsBeat (12.0, 4.0, 12.0),
               "a beat exactly on a clip's end is read, so a join is read from both clips");
        check (TrackOffset::spanHoldsBeat (11.999, 4.0, 12.0),
               "a beat just inside a clip's end is not read");
        check (! TrackOffset::spanHoldsBeat (3.999, 4.0, 12.0),
               "a beat just before a clip's start is read");

        // And the cheap test, whose two ends are not the same shape: a clip
        // ending exactly on the lowest beat of the widened block has nothing
        // left to contribute, because the per sample test is half open at that
        // end, while a clip starting exactly on the highest beat has that one
        // sample to contribute and must not be refused.
        check (! TrackOffset::spanCouldBeRead (4.0, 12.0, 12.0, 20.0),
               "a clip ending exactly on the block's lowest beat is still searched");
        check (TrackOffset::spanCouldBeRead (4.0, 12.0, 11.999, 20.0),
               "a clip ending a hair after the block's lowest beat is refused, and that hair "
               "is a sample of its back edge");
        check (TrackOffset::spanCouldBeRead (4.0, 12.0, 0.0, 4.0),
               "a clip starting exactly on the block's highest beat is refused, and that is a "
               "sample of its front edge gone silent");
        check (! TrackOffset::spanCouldBeRead (4.0, 12.0, 0.0, 3.999),
               "a clip starting after the block's highest beat is still searched");
    }

    // A NaN is refused by both, which is the correction this section was added
    // for. Written as acceptances rather than as refusals for exactly this:
    // every comparison against a NaN is false, so a refusal assembled out of
    // them refuses nothing and a NaN was accepted twice and handed to the
    // read. Tests/TrackOffsetProbe.cpp has the measurement of where that goes.
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();

        check (! TrackOffset::spanHoldsBeat (nan, 4.0, 12.0),
               "a NaN read position is accepted by the per sample span test");
        check (! TrackOffset::spanHoldsBeat (8.0, nan, 12.0),
               "a clip with a NaN start is read");
        check (! TrackOffset::spanHoldsBeat (8.0, 4.0, nan),
               "a clip with a NaN end is read");
        check (! TrackOffset::spanCouldBeRead (4.0, 12.0, nan, 20.0),
               "a NaN lowest beat lets every clip through to the per sample read");
        check (! TrackOffset::spanCouldBeRead (4.0, 12.0, 0.0, nan),
               "a NaN highest beat lets every clip through to the per sample read");
        check (! TrackOffset::spanCouldBeRead (nan, nan, 0.0, 20.0),
               "a clip with a NaN span is searched");
    }

    // Then the implication, over the model of the loop that section 7 drives,
    // with clip edges placed exactly on beats an insert reads rather than
    // generated and hoped over. Three of the four clips per trial are built
    // from a real read position for that reason: a clip whose front edge is
    // exactly the last beat the block reaches is the case the cheap test is
    // one operator away from refusing, and nothing random would ever produce
    // it.
    for (int trial = 0; trial < 3000; ++trial)
    {
        const double bpm  = uniform (20.0, 300.0);
        const double rate = rates[uniformInt (0, numRates - 1)];
        const double bps  = bpm / 60.0 / rate;

        std::vector<int> shifts ((std::size_t) numInserts, 0);
        TrackOffset::Window window;

        for (int i = 0; i < numInserts; ++i)
        {
            const int compensation = uniformInt (0, 1) == 0 ? 0 : uniformInt (0, 9600);
            const double ms = uniformInt (0, 2) == 0
                                ? 0.0
                                : uniform (-TrackOffset::limitMs, TrackOffset::limitMs);

            shifts[(std::size_t) i] = TrackOffset::readShift (compensation,
                                                              TrackOffset::samplesFor (ms, rate));
            TrackOffset::widen (window, shifts[(std::size_t) i]);
        }

        // A small block, because deciding whether a clip is needed means
        // asking every insert at every sample and this loop is the product of
        // the two. The property does not depend on the block being long.
        const int    blockSize = uniformInt (1, 64);
        const double firstBeat = uniform (0.0, 10000.0);

        const double lo = firstBeat - (double) window.back * bps;
        const double hi = firstBeat + (double) (blockSize - 1) * bps
                            + (double) window.forward * bps;

        // One real read position to hang the awkward clips off.
        const int    pickInsert = uniformInt (0, numInserts - 1);
        const int    pickSample = uniformInt (0, blockSize - 1);
        const double pickBeat
            = TrackOffset::beatRead (firstBeat + (double) pickSample * bps,
                                     TrackOffset::shiftBeats (shifts[(std::size_t) pickInsert], bps));

        const double length = uniform (0.25, 32.0);

        const double starts[] = { pickBeat,               // the beat is its first sample
                                  pickBeat - length,      // the beat is exactly its end
                                  pickBeat - length + bps,// the beat is its last sample
                                  uniform (-32.0, 10032.0) };

        for (const double clipStart : starts)
        {
            const double clipEnd = clipStart + length;

            bool needed = false;

            for (int i = 0; i < numInserts && ! needed; ++i)
            {
                const double shift = TrackOffset::shiftBeats (shifts[(std::size_t) i], bps);

                for (int sample = 0; sample < blockSize; ++sample)
                {
                    const double beat
                        = TrackOffset::beatRead (firstBeat + (double) sample * bps, shift);

                    if (TrackOffset::spanHoldsBeat (beat, clipStart, clipEnd))
                    {
                        needed = true;
                        break;
                    }
                }
            }

            if (needed && ! TrackOffset::spanCouldBeRead (clipStart, clipEnd, lo, hi))
                fail ("a clip the per sample read would have played was refused by the cheap "
                      "test, which is silence at a clip edge with nothing to say so");
        }
    }

    // And the measurement that says the check above can fail at all, which is
    // the rule this project keeps: point it at something known to be wrong and
    // require it to notice. A cheap test one sample tighter at each end has to
    // refuse a clip the per sample read would have played, or nothing the loop
    // above asserts means anything.
    {
        const double bps = 120.0 / 60.0 / 48000.0;
        int caughtTooTight = 0;

        for (int trial = 0; trial < 2000; ++trial)
        {
            const double firstBeat = uniform (0.0, 1000.0);
            const int    blockSize = uniformInt (1, 64);
            const double lo        = firstBeat;
            const double hi        = firstBeat + (double) (blockSize - 1) * bps;

            // A clip whose front edge is exactly the last beat of the block,
            // which the honest test accepts and a tighter one refuses.
            const double clipStart = hi;
            const double clipEnd   = clipStart + 4.0;

            if (TrackOffset::spanCouldBeRead (clipStart, clipEnd, lo, hi)
                  && ! TrackOffset::spanCouldBeRead (clipStart, clipEnd, lo, hi - bps))
                ++caughtTooTight;
        }

        check (caughtTooTight == 2000,
               "the span check cannot tell a correct cheap test from one a sample too tight, so "
               "it is not measuring anything");
    }

    // -----------------------------------------------------------------------
    // 10. The two published figures, pinned rather than left to the code to
    //     define for itself.
    //
    // The travel is a choice and the header argues for it at length: it covers
    // a microphone array at a few tenths of a millisecond, a Haas double at
    // ten to thirty, and a feel nudge at one to twenty. Nothing asserted it.
    // Mutating it upward survived every check in this file and every check in
    // ControlTextTest, because both quantify over `limitMs` itself, and
    // mutating it downward was caught only by a hardcoded sweep bound in a
    // different file that does not say it is pinning anything. A published
    // figure held up by a coincidence in another file is the shape CLAUDE.md
    // asks for a check against.
    // -----------------------------------------------------------------------
    check (TrackOffset::limitMs == 500.0,
           "the travel is not the plus or minus 500 ms the header publishes, and the argument "
           "for that figure is in the header rather than in the code");

    check (TrackOffset::defaultMs == 0.0,
           "no offset is not zero milliseconds, which is what every project written before this "
           "existed means by saying nothing");

    // And the window's own defaults, on a window nothing has been folded into.
    //
    // The engine widens once per insert, so a default of -1 either way is
    // invisible there: it is overtaken by the first non negative shift, and
    // where every shift is negative it happens to be exactly tight, which was
    // measured. Both survived the whole suite. What they break is the
    // documented meaning of a `Window` that has been built and not widened,
    // which is what the struct exists to define, and the existing unshifted
    // mixer check cannot see it because it widens seventeen times first.
    {
        const TrackOffset::Window fresh;

        check (fresh.back == 0 && fresh.forward == 0,
               "a window nothing has been folded into already asks the clip search to look "
               "outside its own block");
    }

    // -----------------------------------------------------------------------
    // 11. WHICH INSERT'S OFFSET GOVERNS A CHANNEL'S NOTES.
    //
    // A choice, not a specification: no host documents a multi output
    // instrument split across strips with different offsets, and in Logic the
    // question cannot be asked at all because the extra buses land on auxes and
    // an aux has no Delay parameter. So what is asserted here is the PROPERTIES
    // the choice was made for, not a second copy of the rule, which would agree
    // with itself whatever either of them said.
    //
    // The property the rule exists for is the second one: splitting a channel's
    // buses is a menu item two clicks from the offset, and `setChannelSplitsBuses`
    // does not touch `busInsert`, so an untouched `busInsert` is zero and the
    // mixer reads zero as "this bus goes to the channel's own insert". Any rule
    // that did not read it the same way would stop a working offset the moment
    // somebody split the channel, with nothing on screen to say why.
    // -----------------------------------------------------------------------
    {
        int splitChangedTheAnswer = 0;

        for (int trial = 0; trial < 20000; ++trial)
        {
            const int racks      = uniformInt (1, numInserts);
            const int own        = uniformInt (-4, racks + 4);
            const int firstBus   = uniformInt (-4, racks + 4);
            const int buses      = uniformInt (1, 8);
            const bool split     = (nextBits() & 1) != 0;

            const int got = TrackOffset::notesInsert (split, buses, own, firstBus, racks);

            // (d) Always an insert this rack has. Everything else here is about
            // which one; this is about it being an index that can be used at
            // all, and it is the one whose failure is not a wrong figure.
            if (got < 0 || got >= racks)
                fail ("the insert governing a channel's notes is not an insert this rack has");

            const int clampedOwn = own < 0 ? 0 : (own > racks - 1 ? racks - 1 : own);

            // (a) A channel that is not split is governed by its own insert,
            // and (e) one output bus is not a split however the flag reads.
            if (! split || buses <= 1)
            {
                if (got != clampedOwn)
                    fail ("a channel that is not split is not governed by the insert it folds into");
            }
            else if (firstBus > 0)
            {
                // (c) A named destination for the first bus governs, clamped
                // away from the master, as the mixer clamps it.
                const int wanted = firstBus > racks - 1 ? racks - 1 : firstBus;

                if (got != (wanted < 1 ? (racks > 1 ? 1 : 0) : wanted))
                    fail ("a split channel is not governed by the insert its first output is "
                          "heard on");
            }
            else if (got != clampedOwn)
            {
                // (b) THE ONE THE RULE EXISTS FOR.
                fail ("splitting a channel's buses without routing them changed which insert "
                      "governs its notes, so splitting a channel silently moves it in time");
            }

            // How often the split flag is the deciding input at all, so that
            // the sweep is known to be exercising the branch rather than
            // agreeing with itself on a pile of unsplit channels.
            if (TrackOffset::notesInsert (true, buses, own, firstBus, racks)
                  != TrackOffset::notesInsert (false, buses, own, firstBus, racks))
                ++splitChangedTheAnswer;
        }

        check (splitChangedTheAnswer > 2000,
               "the sweep hardly ever reaches the split branch, so it is not measuring the rule "
               "it claims to be measuring");

        // And the two the engine itself depends on, pinned rather than left to
        // the sweep to happen to generate: a rack of nothing cannot be indexed,
        // and the default routing of every bus is zero.
        check (TrackOffset::notesInsert (true, 8, 5, 3, 0) == 0,
               "a rack with no inserts in it does not resolve to an index that can be used");

        check (TrackOffset::notesInsert (true, 8, 7, 0, numInserts) == 7
                 && TrackOffset::notesInsert (false, 8, 7, 0, numInserts) == 7,
               "a channel whose buses are all at their default destination is not governed by "
               "the insert it folds into");
    }

    // -----------------------------------------------------------------------
    // 12. WHERE AN EVENT LANDS IN THE BLOCK, which is half of reading a part at
    //     a shifted position and the half with no sound of its own.
    //
    // Move the span of beats a block reads and place the events against the
    // block's own first beat and every event is out by the shift, so the part
    // is heard a block away from where it should be and is right only at a
    // shift of nothing. Nothing about that is audible as a fault: the notes are
    // all there and the spacing inside a block is right.
    //
    // Four properties, and the last of them is why this is a function at all.
    // -----------------------------------------------------------------------
    {
        for (int trial = 0; trial < 20000; ++trial)
        {
            const double bps   = uniform (1.0e-5, 1.0e-2);
            const int    first = uniformInt (0, 400);
            const int    last  = first + uniformInt (0, 2047);
            const double start = uniform (-1000.0, 1000.0);
            const double beat  = start + uniform (-2.0, (double) (last - first + 64) * bps);

            const int got = TrackOffset::sampleFor (beat, start, bps, first, last);

            // (a) INSIDE THE SEGMENT, ALWAYS. The caller has already asked
            // spanHoldsBeat, so this is a guard rather than a decision, and
            // what it guards is a MIDI buffer index.
            if (got < first || got > last)
                fail ("an event was placed outside the segment it belongs to, which is an index "
                      "into a buffer");

            // (b) MONOTONIC. A later event never lands earlier, which is the
            // property that makes a part come out in its own order.
            const double later = beat + uniform (0.0, 8.0 * bps);

            if (TrackOffset::sampleFor (later, start, bps, first, last) < got)
                fail ("a later event was placed earlier in the block than an earlier one");
        }

        // (c) THE RESOLUTION IT CLAIMS. One sample of beats into the span is
        // one sample into the block, and the start of the span is the first
        // sample of it. Without this a placement could satisfy everything above
        // by collapsing every event onto one sample.
        //
        // Measured half a sample off the grid, for the reason 13a gives at
        // length: an event sitting exactly on a sample boundary is decided by
        // the last bit of a quotient, and `4.0 + bps` does not survive having
        // `4.0` taken off it. What the control quantises to is half a sample,
        // which the header publishes, so the claim this makes is the one the
        // control makes.
        {
            const double bps = 120.0 / 60.0 / 48000.0;

            check (TrackOffset::sampleFor (0.5 * bps, 0.0, bps, 0, 511) == 0,
                   "an event half a sample into the span is not the first sample of the block");

            check (TrackOffset::sampleFor (1.5 * bps, 0.0, bps, 0, 511) == 1,
                   "an event one sample into the span is not one sample into the block");

            check (TrackOffset::sampleFor (300.5 * bps, 0.0, bps, 0, 511) == 300,
                   "an event three hundred samples into the span is not three hundred samples "
                   "into the block");

            check (TrackOffset::sampleFor (300.5 * bps, 0.0, bps, 64, 511) == 364,
                   "a segment that does not start at the top of the block places its events as "
                   "though it did");

            check (TrackOffset::sampleFor (-0.5 * bps, 0.0, bps, 64, 511) == 64,
                   "an event just before the span is not held at the first sample of the "
                   "segment");
        }

        // (d) A FIGURE THAT IS NOT A FIGURE, and a block in which no time
        // passes. The cast in here is what is undefined for both, and
        // TrackOffsetProbe.cpp carries where that goes on the audio thread:
        // the sanitized build halts on it.
        {
            const double nan = std::numeric_limits<double>::quiet_NaN();
            const double inf = std::numeric_limits<double>::infinity();

            check (TrackOffset::sampleFor (nan, 4.0, 0.001, 0, 511) == 0,
                   "a NaN event beat is not placed on the first sample, so it was cast");

            check (TrackOffset::sampleFor (4.0, nan, 0.001, 0, 511) == 0,
                   "a NaN span start does not place on the first sample, so it was cast");

            check (TrackOffset::sampleFor (4.0, 1.0, nan, 0, 511) == 0,
                   "a NaN tempo does not place on the first sample, so it was cast");

            check (TrackOffset::sampleFor (inf, 4.0, 0.001, 0, 511) <= 511,
                   "an infinite event beat was placed past the end of the block");

            check (TrackOffset::sampleFor (4.0, 1.0, 0.0, 0, 511) == 0,
                   "a block in which no time passes does not place everything at its first "
                   "sample, and the division it did instead was by zero");

            check (TrackOffset::sampleFor (4.0, 1.0, -0.001, 0, 511) == 0,
                   "a negative tempo places events by dividing by it");

            // THE SAME CASE WITH THE NUMERATOR THE OTHER WAY UP, because an
            // audit mutated the tempo guard to `beatsPerSample == 0.0` and this
            // file still passed: with the event after the span start a negative
            // tempo gives a negative quotient, which the NaN guard next door
            // refuses, so the check above was passing on the sign of
            // `eventBeat - readStart` rather than on the guard it names. With
            // the event BEFORE the span start the quotient comes out positive
            // and only the tempo guard refuses it.
            check (TrackOffset::sampleFor (1.0, 4.0, -0.001, 0, 511) == 0,
                   "a negative tempo places an event before the span by dividing by it, which "
                   "lands it at the far end of the block");

            check (TrackOffset::sampleFor (4.0, 4.0, 0.001, 40, 7) == 40,
                   "a segment whose end is before its start does not collapse onto its start");
        }
    }

    // -----------------------------------------------------------------------
    // 13. READING A PART AT A SHIFTED POSITION, over a model of the real loop.
    //
    // THE MODEL IS A MODEL, and what it shares with the engine is named rather
    // than hoped for. `AudioEngine::scheduleMidi` calls `shiftBeats`,
    // `beatRead`, `spanCouldBeRead`, `spanHoldsBeat`, `sampleFor` and
    // `readMoved`, and writes none of their arithmetic out, so a model built
    // from the same six functions is reading through the same decisions. What
    // it cannot see is the engine's own structure around them: the segment
    // split at a loop wrap, the MIDI buffer, and that the latched shift reaches
    // the automation as well as the notes. Those need JUCE and a device and are
    // the auditor's to read rather than this file's to assert.
    //
    // Three properties here, and the first of them is the one the whole feature
    // is for.
    // -----------------------------------------------------------------------
    {
        // A note and a part, as the engine's snapshot has them.
        struct ModelNote { double on, off; int pitch; };

        struct ModelPart
        {
            double start = 0.0, end = 0.0;
            std::vector<ModelNote> notes;
        };

        struct Emission { long long sample; int pitch; bool isOn; };

        // WHAT TWO RUNS OF THE SAME PART ARE COMPARED BY, and it is deliberately
        // not the order the events came out in.
        //
        // The loop emits per note, both ends of one note before it looks at the
        // next, and a MIDI buffer sorts by sample. So where a block boundary
        // falls between two notes, moving the part reorders the sequence
        // without changing a single event or its position, and comparing the
        // sequences would call that a fault. The first version of this did, in
        // five hundred cases out of three thousand.
        //
        // What is compared instead is the two things the claim is actually
        // about: the sorted list of sample positions, which is what "moved by
        // exactly the offset" means, and a count of every note end by pitch,
        // which is what "and nothing was added or lost" means.
        auto sortedSamples = [] (const std::vector<Emission>& events)
        {
            std::vector<long long> samples;
            samples.reserve (events.size());

            for (const auto& e : events)
                samples.push_back (e.sample);

            std::sort (samples.begin(), samples.end());
            return samples;
        };

        auto endsByPitch = [] (const std::vector<Emission>& events)
        {
            std::vector<int> counts ((std::size_t) 256, 0);

            for (const auto& e : events)
                ++counts[(std::size_t) (e.pitch * 2 + (e.isOn ? 1 : 0))];

            return counts;
        };

        // One channel's worth of AudioEngine::scheduleMidi, block by block.
        struct Sequencer
        {
            const ModelPart& part;
            double bps = 0.0;
            int    blockSamples = 0;
            bool   releaseOnSplice = true;

            std::vector<Emission> out;
            bool sounding[128] = {};
            int  prevShift = 0;

            int soundingNow() const
            {
                int n = 0;
                for (int p = 0; p < 128; ++p)
                    if (sounding[p])
                        ++n;
                return n;
            }

            void runBlock (long long blockStartSample, int shiftSamples)
            {
                const double a = (double) blockStartSample * bps;
                const double b = (double) (blockStartSample + blockSamples - 1) * bps + bps;
                const double shiftInBeats = TrackOffset::shiftBeats (shiftSamples, bps);

                // The splice. releaseStaleClipNotes, asked at this channel's
                // own read beat, which is the engine's own order: the shift is
                // latched, then what the part no longer holds is let go of,
                // then the block is read.
                if (TrackOffset::readMoved (prevShift, shiftSamples))
                {
                    if (releaseOnSplice)
                    {
                        const double readBeat = TrackOffset::beatRead (a, shiftInBeats);

                        for (int p = 0; p < 128; ++p)
                        {
                            if (! sounding[p])
                                continue;

                            bool stillHeld = false;

                            if (TrackOffset::spanHoldsBeat (readBeat, part.start, part.end))
                                for (const auto& n : part.notes)
                                    if (n.pitch == p && n.on <= readBeat && n.off > readBeat)
                                    {
                                        stillHeld = true;
                                        break;
                                    }

                            if (! stillHeld)
                            {
                                out.push_back ({ blockStartSample, p, false });
                                sounding[p] = false;
                            }
                        }
                    }
                }

                prevShift = shiftSamples;

                const double aRead = TrackOffset::beatRead (a, shiftInBeats);
                const double bRead = TrackOffset::beatRead (b, shiftInBeats);

                if (! TrackOffset::spanCouldBeRead (part.start, part.end, aRead, bRead))
                    return;

                for (const auto& n : part.notes)
                {
                    if (TrackOffset::spanHoldsBeat (n.on, aRead, bRead))
                    {
                        out.push_back ({ blockStartSample
                                           + TrackOffset::sampleFor (n.on, aRead, bps,
                                                                     0, blockSamples - 1),
                                         n.pitch, true });
                        sounding[n.pitch] = true;
                    }

                    if (TrackOffset::spanHoldsBeat (n.off, aRead, bRead))
                    {
                        out.push_back ({ blockStartSample
                                           + TrackOffset::sampleFor (n.off, aRead, bps,
                                                                     0, blockSamples - 1),
                                         n.pitch, false });
                        sounding[n.pitch] = false;
                    }
                }
            }
        };

        // ------------------------------------------------------------------
        // 13a. A POSITIVE OFFSET PLAYS THE PART LATER, BY EXACTLY ITS OWN
        //      AMOUNT, and a negative one plays it earlier.
        //
        // The same part is run twice, once with no offset and once with one,
        // and every event has to come out moved by the offset in samples and by
        // nothing else. Both directions move the music, so this is the only
        // check in the file that can tell the control from its own inverse, and
        // CLAUDE.md records a modulation direction that was inverted
        // deliberately and survived everything else.
        //
        // The note positions are half a sample off the grid. That is not a
        // convenience: an event sitting exactly on a sample boundary is decided
        // by the last bit of a quotient taken from two different starting
        // points, so the exact claim belongs where the arithmetic is not
        // deciding a tie. The general case, at arbitrary positions, is the
        // sweep below it and is allowed the one sample the header already says
        // this control quantises to.
        // ------------------------------------------------------------------
        {
            int exactTrials = 0;

            for (int trial = 0; trial < 3000; ++trial)
            {
                const double rate   = rates[uniformInt (0, numRates - 1)];
                const double bpm    = uniform (40.0, 220.0);
                const double bps    = bpm / 60.0 / rate;
                const int    block  = 1 << uniformInt (4, 11);
                const double offset = uniform (-TrackOffset::limitMs, TrackOffset::limitMs);
                const int    shift  = TrackOffset::samplesFor (offset, rate);

                // Clear of the start of the timeline by more than the travel,
                // so that a part read early is not asking for beats before the
                // transport can go, which is a real behaviour of this control
                // and not what this check is about. One second clears 500 ms
                // with room to spare, and the leads and tails in this section
                // are kept to that rather than to a round four seconds because
                // every one of them is blocks that have to be stepped through:
                // the harness that mutates this header timed out on them.
                const long long firstSample = (long long) rate;

                ModelPart part;
                part.start = (double) firstSample * bps;
                part.end   = part.start + uniform (1.0, 16.0);

                const int howMany = uniformInt (1, 12);

                for (int i = 0; i < howMany; ++i)
                {
                    const long long onSample = firstSample
                                                 + (long long) uniformInt (0, (int) ((part.end - part.start) / bps) - 2);
                    const double on  = ((double) onSample + 0.5) * bps;
                    const double len = (double) uniformInt (1, 4096) * bps;

                    if (on + len >= part.end)
                        continue;

                    part.notes.push_back ({ on, on + len, uniformInt (0, 127) });
                }

                if (part.notes.empty())
                    continue;

                ++exactTrials;

                const long long lastSample = firstSample
                                               + (long long) ((part.end - part.start) / bps)
                                               + 3 * (long long) rate / 2;

                Sequencer plain { part, bps, block };
                Sequencer moved { part, bps, block };

                for (long long s = 0; s < lastSample; s += block)
                {
                    plain.runBlock (s, 0);
                    moved.runBlock (s, shift);
                }

                if (endsByPitch (plain.out) != endsByPitch (moved.out))
                {
                    fail ("an offset changed which note events a part produces, so a note is "
                          "missing or doubled rather than moved");
                    continue;
                }

                const auto was = sortedSamples (plain.out);
                const auto now = sortedSamples (moved.out);

                for (std::size_t i = 0; i < was.size(); ++i)
                    if (now[i] - was[i] != shift)
                    {
                        fail ("a part was not moved by the offset's own amount: a positive "
                              "offset must play it exactly that much later and a negative one "
                              "exactly that much earlier");
                        break;
                    }
            }

            check (exactTrials > 2500,
                   "most of the direction sweep generated no notes at all, so it is not "
                   "measuring the direction of anything");
        }

        // ------------------------------------------------------------------
        // 13b. AT ARBITRARY POSITIONS, within the half sample the control
        //      quantises to.
        //
        // The same claim where the note positions are not arranged to be clear
        // of a tie. What this adds is that the error stays inside the
        // quantisation the header publishes rather than growing with the block
        // size or the tempo, which is what a placement that used the wrong span
        // start would do.
        // ------------------------------------------------------------------
        for (int trial = 0; trial < 3000; ++trial)
        {
            const double rate   = rates[uniformInt (0, numRates - 1)];
            const double bps    = uniform (40.0, 220.0) / 60.0 / rate;
            const int    block  = 1 << uniformInt (4, 11);
            const int    shift  = TrackOffset::samplesFor (uniform (-TrackOffset::limitMs,
                                                                   TrackOffset::limitMs), rate);
            const long long firstSample = (long long) rate;

            ModelPart part;
            part.start = (double) firstSample * bps;
            part.end   = part.start + uniform (1.0, 16.0);

            for (int i = 0; i < 8; ++i)
            {
                const double on  = part.start + uniform (0.0, (part.end - part.start) * 0.5);
                const double len = uniform (bps, (part.end - part.start) * 0.4);
                part.notes.push_back ({ on, on + len, uniformInt (0, 127) });
            }

            const long long lastSample = firstSample
                                           + (long long) ((part.end - part.start) / bps)
                                           + 3 * (long long) rate / 2;

            Sequencer plain { part, bps, block };
            Sequencer moved { part, bps, block };

            for (long long s = 0; s < lastSample; s += block)
            {
                plain.runBlock (s, 0);
                moved.runBlock (s, shift);
            }

            if (endsByPitch (plain.out) != endsByPitch (moved.out))
            {
                fail ("an offset changed which note events a part produces at an arbitrary "
                      "position");
                continue;
            }

            const auto was = sortedSamples (plain.out);
            const auto now = sortedSamples (moved.out);

            for (std::size_t i = 0; i < was.size(); ++i)
            {
                const long long moveD = now[i] - was[i];

                if (moveD - shift > 1 || moveD - shift < -1)
                {
                    fail ("a part moved by something other than its offset, by more than the "
                          "half sample this control quantises to");
                    break;
                }
            }
        }

        // ------------------------------------------------------------------
        // 13c. NO OFFSET IS BIT IDENTICAL TO NO FEATURE, through the loop
        //      rather than through the arithmetic alone.
        //
        // Every project ever saved has no offset in it, so a part with none has
        // to be read at the identical positions and placed on the identical
        // samples this studio produced before any of this existed. The two
        // expressions the engine used to carry are written out here and
        // compared, which is the only place in the suite that still has them.
        // ------------------------------------------------------------------
        for (int trial = 0; trial < 20000; ++trial)
        {
            const double bps  = uniform (40.0, 220.0) / 60.0 / rates[uniformInt (0, numRates - 1)];
            const int    s0   = uniformInt (0, 1024);
            const int    s1   = s0 + uniformInt (1, 1024);
            const double a    = uniform (0.0, 4000.0);
            const double b    = a + (double) (s1 - s0) * bps;
            const double beat = a + uniform (-2.0 * bps, (double) (s1 - s0 + 2) * bps);

            const double shiftInBeats = TrackOffset::shiftBeats (0, bps);

            if (! sameBits (TrackOffset::beatRead (a, shiftInBeats), a))
                fail ("a part with no offset is not read at the beat the block is on");

            // The old per event test, written out: `beat >= a && beat < b`.
            if (TrackOffset::spanHoldsBeat (beat, a, b) != (beat >= a && beat < b))
                fail ("a part with no offset does not emit exactly the events it used to");

            // And the old placement, including its clamp.
            const int wasPlacedAt = [&]
            {
                const int raw = s0 + (int) ((beat - a) / bps);
                return raw < s0 ? s0 : (raw > s1 - 1 ? s1 - 1 : raw);
            }();

            if (TrackOffset::spanHoldsBeat (beat, a, b)
                && TrackOffset::sampleFor (beat, a, bps, s0, s1 - 1) != wasPlacedAt)
                fail ("a part with no offset is not placed on the sample it used to be placed "
                      "on");
        }

        // ------------------------------------------------------------------
        // 13d. A MOVED READ LEAVES NOTHING SOUNDING, which is the half of this
        //      no manufacturer documents.
        //
        // Nothing revisits the stretch of the part the read has just left, so a
        // note off waiting in it is never delivered. What that sounds like is
        // not a click and not a wrong figure: it is a note that rings until the
        // next stop, and stopTrackedNotes is the only thing that would end it.
        //
        // The sweep runs randomised parts under randomised offset changes and
        // requires that nothing is left sounding at the end. And it runs each
        // case a second time with the release taken out, and counts the cases
        // that then hang, because a property that holds whether or not the code
        // is there is not being measured by this at all. That counter is the
        // check this section rests on.
        // ------------------------------------------------------------------
        {
            int hangsWithoutTheRelease = 0;
            int soundingWithIt = 0;

            for (int trial = 0; trial < 4000; ++trial)
            {
                const double rate  = rates[uniformInt (0, numRates - 1)];
                const double bps   = uniform (40.0, 220.0) / 60.0 / rate;
                const int    block = 1 << uniformInt (4, 11);

                const long long firstSample = (long long) rate;

                ModelPart part;
                part.start = (double) firstSample * bps;
                part.end   = part.start + uniform (2.0, 12.0);

                // Long notes and short ones together: a splice that steps over
                // a short note skips both its ends, which hangs nothing, and
                // one that steps over the end of a long note is what this is
                // about.
                for (int i = 0; i < 10; ++i)
                {
                    const double on  = part.start + uniform (0.0, (part.end - part.start) * 0.7);
                    const double len = uniform (0.05, 4.0);
                    part.notes.push_back ({ on, std::min (on + len, part.end), uniformInt (0, 127) });
                }

                const long long lastSample = firstSample
                                               + (long long) ((part.end - part.start) / bps)
                                               + 3 * (long long) rate / 2;

                // The offsets this run moves between, and the block each change
                // lands on. Every change is in the first half, so the read is
                // settled long before the timeline ends and every note off the
                // part still holds has time to arrive. A change at the very end
                // would leave notes sounding for a reason that is not a fault.
                const int howManyChanges = uniformInt (1, 6);
                const long long settleBy = firstSample
                                             + (long long) ((part.end - part.start) / bps * 0.6);

                struct Change { long long at; int shift; };
                std::vector<Change> changes;

                for (int i = 0; i < howManyChanges; ++i)
                    changes.push_back ({ (long long) uniformInt ((int) firstSample, (int) settleBy),
                                         TrackOffset::samplesFor (uniform (-TrackOffset::limitMs,
                                                                           TrackOffset::limitMs),
                                                                  rate) });

                Sequencer kept   { part, bps, block, true };
                Sequencer naked  { part, bps, block, false };

                int shift = 0;
                bool spliced = false;

                for (long long s = 0; s < lastSample; s += block)
                {
                    for (const auto& c : changes)
                        if (c.at >= s && c.at < s + block && c.shift != shift)
                        {
                            shift = c.shift;
                            spliced = true;
                        }

                    kept.runBlock (s, shift);
                    naked.runBlock (s, shift);
                }

                // WHETHER THIS TRIAL SPLICED AT ALL IS READ OFF THE SCHEDULE
                // AND NOT OFF `readMoved`, which it was until an audit mutated
                // `readMoved` to false and watched this whole section skip
                // every trial and pass. A gate built from the function under
                // test turns the check below into a check on nothing, and the
                // message it would have printed describes exactly the breakage
                // it could no longer see.
                if (! spliced)
                    continue;

                if (kept.soundingNow() != 0)
                    ++soundingWithIt;

                if (naked.soundingNow() != 0)
                    ++hangsWithoutTheRelease;
            }

            check (soundingWithIt == 0,
                   "a note was left sounding after the offset moved, which is a note that rings "
                   "until the transport is next stopped");

            check (hangsWithoutTheRelease > 100,
                   "taking the release out of the model hangs almost nothing, so this sweep is "
                   "not measuring whether the release is there");
        }
    }

    if (failures != 0)
    {
        std::printf ("\n%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("TrackOffset: every check passed.\n");
    return 0;
}
