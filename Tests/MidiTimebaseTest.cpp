// ---------------------------------------------------------------------------
// Checks the conversion between a MIDI file's ticks and this project's beats.
//
// A part that leaves this studio and is opened in another one is judged
// instantly: it either sits with the drums or it does not. The failure mode is
// not a crash, it is a part a few milliseconds early that nobody can explain,
// or a note so short the receiving studio throws it away. So the properties
// here are checked over hundreds of thousands of generated notes rather than
// a few hand picked ones, at the tempos and resolutions that actually break
// this, and the exactness claim is checked as exactness rather than as "close
// enough".
//
// MidiTimebase.h has no JUCE in it for exactly this reason, so there is
// nothing to stub.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "MidiTimebase.h"

#include <cstdio>
#include <limits>
#include <random>
#include <set>
#include <string>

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

static std::string str (double v) { return std::to_string (v); }
static std::string str (long long v) { return std::to_string (v); }

// The resolutions a file in the wild actually uses. 96 is the old sequencer
// default, 480 and 960 are what studios write, 120 and 384 turn up in files
// from trackers and hardware.
static const int ppqs[] = { 96, 120, 192, 240, 384, 480, 960, 1024 };

// ---------------------------------------------------------------------------
// A tick taken to beats and back has to be the same tick.
//
// This is the whole claim, and it is not free: a tick divided by 960 is not a
// number a double holds exactly, so the only reason it survives is that the
// error stays far below half a tick. Checking it at every tick across several
// bars, at every resolution, is cheap and makes that concrete rather than
// assumed.

static void testTickBeatIdentity()
{
    for (int ppq : ppqs)
    {
        for (long long tick = 0; tick <= (long long) ppq * 64; ++tick)
        {
            const double beats = midiBeatsFromTicks (tick, ppq);
            const long long back = midiTicksFromBeats (beats, ppq);

            if (back != tick)
            {
                fail ("tick " + str (tick) + " at " + str ((long long) ppq)
                      + " ppq came back as " + str (back));
                return;
            }
        }
    }

    // And far out in the arrangement, where the error grows with the value.
    // The last of these is the furthest tick the file format can hold, which
    // is what the cap is set from: it used to be (1 << 29) - 1, a tick the
    // writer cannot legally describe and which the cap now refuses.
    for (int ppq : ppqs)
    {
        for (long long tick : { 1LL << 20, 1LL << 24, kMidiMaxTick - 1 })
        {
            const double beats = midiBeatsFromTicks (tick, ppq);
            check (midiTicksFromBeats (beats, ppq) == tick,
                   "tick " + str (tick) + " at " + str ((long long) ppq) + " ppq did not survive");
        }
    }
}

// ---------------------------------------------------------------------------
// Every division this studio can produce has to land on a whole tick at the
// resolution it writes, or exported parts quantise themselves on the way out.

static void testProjectDivisionsAreExact()
{
    // Channel rack resolutions: 8, 16 and 32 steps to a four beat bar.
    for (int stepsPerBar : { 8, 16, 32 })
    {
        const double step = 4.0 / (double) stepsPerBar;
        for (int i = 0; i < stepsPerBar * 4; ++i)
        {
            const double beat = (double) i * step;
            const long long tick = midiTicksFromBeats (beat, kMidiExportPpq);
            check (midiBeatsFromTicks (tick, kMidiExportPpq) == beat,
                   "step " + str ((long long) i) + " of " + str ((long long) stepsPerBar)
                       + " per bar is not a whole tick");
        }
    }

    // Note values, straight and in triplets and quintuplets, as the comment in
    // MidiTimebase.h claims.
    const double values[] = { 4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 0.0625, 0.03125,
                              1.0 / 3.0, 0.5 / 3.0, 2.0 / 3.0, 1.0 / 5.0, 1.0 / 6.0 };

    for (double v : values)
    {
        const double ticks = v * (double) kMidiExportPpq;
        check (std::abs (ticks - std::floor (ticks + 0.5)) < 1.0e-9,
               "note value " + str (v) + " beats is " + str (ticks) + " ticks, not a whole number");
    }

    // The piano roll's own snap menu, which is the list the claim is really
    // about and which the list above is not. Transcribed from
    // PianoRollComponent.cpp, because that file carries JUCE and this test
    // cannot include it; nothing binds the two, which is recorded in
    // Research/HARDENING.md as what is still outside any test's reach.
    //
    // Asked as how far the position sits from a whole tick, which is what
    // "lands on a whole tick" means and what exact equality cannot express: a
    // third of a beat is not a number a double holds, so 5/3 beats is already
    // a bit away from five thirds before the conversion sees it and cannot
    // come back bit for bit. What distinguishes a division the resolution
    // holds from one it does not is the size of that gap. Measured it is
    // 3.6e-12 of a tick, which the run prints below so that the figure in this
    // comment cannot drift away from it; at a resolution that cannot hold
    // thirds it is a third of a tick, eleven decimal orders larger. The
    // threshold below is 1e-6, which sits six orders above anything this has
    // measured and five below the thing it exists to catch. An earlier version
    // of this comment said "a few millionths" and "five decimal orders", which
    // were a guess sitting two lines above the measurement that contradicted
    // it.
    const double snaps[] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 0.125, 1.0 / 12.0, 0.0625, 1.0 / 24.0 };

    double worst = 0.0;

    for (double snap : snaps)
    {
        for (int i = 0; i <= 96; ++i)
        {
            const double beat  = (double) i * snap;
            const double ticks = beat * (double) kMidiExportPpq;
            const double off   = std::abs (ticks - std::floor (ticks + 0.5));

            worst = std::max (worst, off);

            if (off > 1.0e-6)
            {
                fail ("snap " + str (snap) + " beats, step " + str ((long long) i) + ", is "
                      + str (ticks) + " ticks, which is " + str (off) + " of a tick off the grid");
                return;
            }

            // And the position still has to survive the file to within far
            // less than a tick, which is the consequence that matters.
            const long long tick = midiTicksFromBeats (beat, kMidiExportPpq);
            const double back = midiBeatsFromTicks (tick, kMidiExportPpq);

            if (std::abs (back - beat) > 1.0e-9)
            {
                fail ("snap " + str (snap) + " beats, step " + str ((long long) i) + ", moved "
                      + str (std::abs (back - beat)) + " beats through the file");
                return;
            }
        }
    }

    std::printf ("    the piano roll's snaps sit at worst %.3g of a tick off the grid\n", worst);

    // Those snaps as the roll actually computes them, which is not as they are
    // written above.
    //
    // They are display beats, and `PianoRollComponent::snapValue` puts each
    // through `Meter::snapQuartersAt`, which scales it by 4 / denominator. So
    // the grid the project can produce is the product, and checking the two
    // factors separately, which the block above does, is the 4/4 case alone.
    //
    // Asked as the product, one pair of the forty eight is not a whole tick,
    // and it is pinned here rather than smoothed over: the finest snap in the
    // finest meter is seven and a half ticks, so notes drawn on that grid
    // alternate eight and seven ticks apart on the way out. Half a tick is a
    // quarter of a millisecond at 120 bpm, which is nothing to hear; what it
    // is not is "every division this project can produce lands on a whole
    // tick", and MidiTimebase.h now says so instead of claiming otherwise.
    {
        int notWhole = 0;

        for (int denominator : { 1, 2, 4, 8, 16, 32 })
        {
            for (double snap : snaps)
            {
                const double quarters = snap * 4.0 / (double) denominator;
                const double ticks    = quarters * (double) kMidiExportPpq;
                const double off      = std::abs (ticks - std::floor (ticks + 0.5));

                if (off > 1.0e-6)
                {
                    ++notWhole;

                    // The one that is expected, named exactly, so that a
                    // second one appearing is a failure rather than a number
                    // going up.
                    const bool known = denominator == 32 && std::abs (snap - 0.0625) < 1.0e-12;

                    check (known, "a snap of " + str (snap) + " display beats in a x/"
                                      + str ((long long) denominator) + " meter is " + str (ticks)
                                      + " ticks, which is a division off the grid that nothing "
                                        "had recorded");
                    check (std::abs (off - 0.5) < 1.0e-9,
                           "the known off grid snap is " + str (off)
                               + " of a tick out rather than half of one");
                }
            }
        }

        check (notWhole == 1, "the number of snap and meter pairs that are not a whole tick is "
                                  + str ((long long) notWhole) + " rather than the one on record");
    }

    // And a bar of every time signature the project accepts, because "Bar" is
    // one of those snap settings and its length is the meter's. Denominators
    // are the powers of two from a whole note to a thirty-second and
    // numerators run to 99, which is Meter.h's `isDenominatorAllowed` and its
    // numerator bounds. A bar is numerator * 4 / denominator beats.
    for (int denominator : { 1, 2, 4, 8, 16, 32 })
    {
        for (int numerator = 1; numerator <= 99; ++numerator)
        {
            // A bar's length is exact in binary, the denominator being a
            // power of two, so this half is asked for as exactness.
            const double bar = (double) numerator * 4.0 / (double) denominator;
            const long long tick = midiTicksFromBeats (bar, kMidiExportPpq);

            if (midiBeatsFromTicks (tick, kMidiExportPpq) != bar)
            {
                fail ("a bar of " + str ((long long) numerator) + "/" + str ((long long) denominator)
                      + " is " + str (bar) + " beats, which does not survive the file");
                return;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// The cap on a tick, which is the one constant in the header with a
// requirement behind it rather than a preference, and which nothing stated.
//
// Both ends of it matter and they pull against each other, so a figure that
// satisfies one is not evidence of anything. Halving it passed every check
// here before this was written, and so did doubling it.

static void testTheTickCapHoldsBothItsEnds()
{
    // The top, and the bound that binds is the format's rather than the
    // machine's. A delta between two events is a variable length quantity and
    // the specification limits one to four bytes, 0x0FFFFFFF. JUCE's
    // writeVariableLengthInt takes a uint32 and emits as many bytes as the
    // value needs, so a tick past that goes into the file as five bytes, which
    // is not a quantity the format has: tick 268435456 is written as
    // 81 80 80 80 00 and read back by a conforming reader as 2097152.
    //
    // This is the check the first version of this test did not make. It asked
    // whether the cap fit a 32 bit int, which it did at four times the
    // format's limit, so a cap of 2000000000 passed.
    check (kMidiMaxTick + 1 <= kMidiMaxDelta,
           "a tick at the cap is a delta the file format cannot describe");
    check (kMidiMaxDelta == 0x0FFFFFFF,
           "the format's delta limit is not the four byte quantity the specification gives");

    // And the machine's bound as well, which is the weaker of the two and is
    // kept because it is the one JUCE's own narrowing imposes.
    check ((long long) kMidiMaxTick < (long long) std::numeric_limits<int>::max(),
           "the tick cap does not fit the 32 bit int the writer narrows to");

    // And a note's end may sit one tick past the cap, because the floor that
    // keeps a note sounding is applied after both of its ends have been
    // capped. That one tick is part of the requirement rather than an
    // oversight, so it is asked for here rather than assumed.
    TimebaseNote beyond;
    beyond.start  = 1.0e30;
    beyond.length = 1.0;
    const auto capped = midiNoteToTicks (beyond, kMidiExportPpq);

    check (capped.endTick == kMidiMaxTick + 1,
           "a note past the cap did not end one tick past it: " + str (capped.endTick));
    check (capped.endTick <= kMidiMaxDelta,
           "a note at the cap ends on a tick the file format cannot describe");

    // The bottom. The cap is the format's ceiling rather than a choice, so
    // what is asked here is only that it has been set from the format and not
    // from something far smaller: a quarter of it would still be hours of
    // music and would still be wrong.
    const double hoursAtTheFastestTempo =
        (double) kMidiMaxTick / (double) kMidiExportPpq / 400.0 / 60.0;

    std::printf ("    the tick cap is %lld ticks, %.0f beats, %.1f hours at 400 bpm\n",
                 (long long) kMidiMaxTick,
                 (double) kMidiMaxTick / (double) kMidiExportPpq, hoursAtTheFastestTempo);

    check (kMidiMaxTick == kMidiMaxDelta - 1,
           "the tick cap is not the furthest tick the format can describe");
    check (hoursAtTheFastestTempo >= 8.0,
           "the tick cap holds only " + str (hoursAtTheFastestTempo)
               + " hours at 400 bpm, which is a limit somebody could reach");
}

// ---------------------------------------------------------------------------
// Tempo. The file holds microseconds per quarter note, so the tempo that
// comes back is only as exact as that integer allows, and the test is that the
// error is small enough that nothing drifts audibly, and that a tempo written
// and read is a fixed point.

static void testTempo()
{
    for (double bpm : { 20.0, 60.0, 87.0, 100.0, 120.0, 128.0, 140.0, 174.0, 200.0, 300.0, 999.0 })
    {
        const int us = midiMicrosecondsPerQuarterNote (bpm);
        const double back = midiBpmFromMicrosecondsPerQuarterNote ((double) us);

        check (us >= 1 && us <= 16777215,
               "tempo " + str (bpm) + " wrote " + str ((long long) us)
                   + " microseconds, which does not fit in three bytes");

        // Worst case here is a microsecond of rounding on a quarter note. At
        // 999 bpm that is still under a part in fifty thousand, so a four
        // minute song lands within a few milliseconds of where it started.
        check (std::abs (back - bpm) / bpm < 2.0e-5,
               "tempo " + str (bpm) + " came back as " + str (back));

        // Reading then writing has to give the same bytes, or a project saved
        // and reopened would creep.
        check (midiMicrosecondsPerQuarterNote (back) == us,
               "tempo " + str (bpm) + " is not a fixed point");
    }

    // 128 is this project's own default and divides exactly, so it should be
    // bit for bit identical rather than merely close.
    check (midiMicrosecondsPerQuarterNote (128.0) == 468750, "128 bpm is not 468750 microseconds");
    check (midiBpmFromMicrosecondsPerQuarterNote (468750.0) == 128.0, "468750 microseconds is not 128 bpm");
    check (midiMicrosecondsPerQuarterNote (120.0) == 500000, "120 bpm is not 500000 microseconds");

    // Rounded to nearest rather than truncated, which 174 bpm tells apart:
    // 60000000/174 is 344827.586, so truncation writes 344827 and rounding
    // writes 344828. Every tempo in the loop above survives truncation,
    // because a microsecond out of sixty thousand is inside the bound it
    // allows, so without this the half is unasked for.
    check (midiMicrosecondsPerQuarterNote (174.0) == 344828,
           "174 bpm is not rounded to the nearest microsecond");
    check (midiMicrosecondsPerQuarterNote (87.0) == 689655,
           "87 bpm is not rounded to the nearest microsecond");

    // Both clamps, which are guards against a corrupt file rather than against
    // the transport: it offers 20 to 400 bpm, and the field stops describing a
    // tempo at all below about 3.58. What is written has to stay inside three
    // bytes, because JUCE's tempoMetaEvent takes the low three of whatever it
    // is given, so 16777216 would go into the file as zero and read back as an
    // infinite tempo, which is the "something else entirely" the header's
    // comment is about.
    for (double tooSlow : { 3.5, 1.0, 0.5, 1.0e-6 })
        check (midiMicrosecondsPerQuarterNote (tooSlow) <= 16777215,
               "a tempo of " + str (tooSlow) + " bpm wrote "
                   + str ((long long) midiMicrosecondsPerQuarterNote (tooSlow))
                   + " microseconds, which does not fit in three bytes");

    // And the other end, where the quarter note is shorter than a microsecond.
    // Zero in that field is the same fault read the other way round.
    for (double tooFast : { 1.0e7, 6.0e7, 1.0e9, 1.0e30 })
        check (midiMicrosecondsPerQuarterNote (tooFast) >= 1,
               "a tempo of " + str (tooFast) + " bpm wrote "
                   + str ((long long) midiMicrosecondsPerQuarterNote (tooFast))
                   + " microseconds, which reads back as no tempo at all");

    // Nonsense must not write a value that reads back as a plausible tempo.
    check (midiMicrosecondsPerQuarterNote (0.0) == 500000, "a zero tempo should fall back to 120 bpm");
    check (midiMicrosecondsPerQuarterNote (-5.0) == 500000, "a negative tempo should fall back to 120 bpm");
    check (midiBpmFromMicrosecondsPerQuarterNote (0.0) == 120.0, "zero microseconds should read as 120 bpm");
}

// ---------------------------------------------------------------------------
// Velocity is seven bits in the file, so it is quantised on the way out. What
// has to hold is that the quantisation is a fixed point, that it never writes
// zero (which is a note off), and that it matches what the engine does when it
// plays a note, so a file and the sound of it agree.

static void testVelocity()
{
    std::set<int> seen;

    for (int i = 0; i <= 1000; ++i)
    {
        const float v = (float) i / 1000.0f;
        const int byteValue = midiVelocityToByte (v);

        check (byteValue >= 1 && byteValue <= 127,
               "velocity " + str (v) + " wrote " + str ((long long) byteValue));

        // The engine's own conversion, from MainComponent's snapshot builder.
        const int engine = std::clamp ((int) std::lround (v * 127.0f), 1, 127);
        check (byteValue == engine,
               "velocity " + str (v) + " wrote " + str ((long long) byteValue)
                   + " but the engine plays " + str ((long long) engine));

        seen.insert (byteValue);
    }

    check (seen.size() == 127, "the velocity mapping does not reach all 127 values");

    // Every byte read and written again is the same byte, which is what makes
    // a second round trip change nothing.
    for (int b = 1; b <= 127; ++b)
        check (midiVelocityToByte (midiVelocityFromByte (b)) == b,
               "velocity byte " + str ((long long) b) + " is not a fixed point");

    // The floor on the way in as well as on the way out, and this one is a
    // guard against the unreachable too.
    //
    // A note on of velocity zero is a note off, and the import filters on
    // `isNoteOn()`, whose default argument is `returnTrueForVelocity0 =
    // false`, so the message whose velocity is read is never one of those.
    // Nothing else in Source calls `midiVelocityFromByte`. So byte 0 cannot
    // arrive today, and -9 and 9999 cannot arrive twice over, a MIDI data byte
    // being seven bits.
    //
    // They are checked anyway because the clamp is the only thing standing
    // between a byte and a velocity, and if one ever did arrive, reading it as
    // silence would put an inaudible note in the piano roll with nothing to
    // say why it cannot be heard. What is not claimed, and what an earlier
    // version of this comment did claim, is that a damaged file can produce
    // one through this path.
    check (midiVelocityFromByte (0) > 0.0f,
           "a velocity zero in a file reads as silence rather than as the quietest note");
    check (midiVelocityFromByte (0) == midiVelocityFromByte (1),
           "a velocity zero in a file does not read as the quietest note a file can hold");
    check (midiVelocityFromByte (-9) == midiVelocityFromByte (1),
           "a negative velocity in a file does not clamp up to the quietest note");
    check (midiVelocityFromByte (9999) == midiVelocityFromByte (127),
           "a velocity above the range does not clamp down to the loudest note");

    check (midiVelocityToByte (0.0f) == 1, "a silent velocity must not be written as a note off");
    check (midiVelocityToByte (-1.0f) == 1, "a negative velocity must clamp up to 1");
    check (midiVelocityToByte (99.0f) == 127, "a velocity above 1 must clamp to 127");
    check (midiVelocityToByte (std::nanf ("")) == 1, "a velocity that is not a number must clamp to 1");
}

// ---------------------------------------------------------------------------
// A note shorter than a tick still has to be a note. This is the case the
// piano roll produces at a fine snap setting, and a note on and note off at
// the same tick is a note most studios discard on load.

static void testShortNotes()
{
    for (int ppq : ppqs)
    {
        const double tickBeats = 1.0 / (double) ppq;

        for (double fraction : { 0.0, 1.0e-9, 0.01, 0.1, 0.49, 0.5, 0.9, 0.999 })
        {
            TimebaseNote n;
            n.start  = 4.0;
            n.length = tickBeats * fraction;

            const auto t = midiNoteToTicks (n, ppq);
            check (t.endTick > t.startTick,
                   "a note " + str (fraction) + " of a tick long collapsed at "
                       + str ((long long) ppq) + " ppq");

            const auto back = midiNoteFromTicks (t, ppq);
            check (back.length >= tickBeats * 0.999,
                   "a note shorter than a tick came back as " + str (back.length) + " beats");
        }

        // A note of exactly zero length is the degenerate case, and the one a
        // stuck note off produces.
        TimebaseNote zero;
        zero.start  = 0.0;
        zero.length = 0.0;
        check (midiNoteToTicks (zero, ppq).endTick == 1, "a zero length note did not become one tick");
    }
}

// ---------------------------------------------------------------------------
// The round trip, over randomly generated patterns.
//
// Notes are generated on the tick grid, because that is what any file this
// studio reads actually contains, and the claim being tested is that a file
// exported and imported again gives back the same notes. Starts, lengths,
// pitches and velocities are compared exactly.

static void testRoundTrip()
{
    std::mt19937 rng (0xA11Du);

    for (int iteration = 0; iteration < 4000; ++iteration)
    {
        const int ppq = ppqs[rng() % (sizeof (ppqs) / sizeof (ppqs[0]))];
        const int count = (int) (rng() % 40);

        std::vector<TickNote> original;
        original.reserve ((size_t) count);

        // A spread of pitches keeps same pitch collisions common rather than
        // rare, since that is the case worth getting right.
        std::uniform_int_distribution<int> pitch (58, 64);
        std::uniform_int_distribution<int> velocity (1, 127);
        std::uniform_int_distribution<long long> start (0, (long long) ppq * 8);
        std::uniform_int_distribution<long long> length (1, (long long) ppq * 2);

        for (int i = 0; i < count; ++i)
        {
            TickNote t;
            t.startTick = start (rng);
            t.endTick   = t.startTick + length (rng);
            t.note      = pitch (rng);
            t.velocity  = velocity (rng);
            original.push_back (t);
        }

        // What a file written from these would hold.
        auto onFile = original;
        midiResolveSamePitchOverlaps (onFile);

        // Resolving is idempotent, which is what keeps a second export
        // identical to the first.
        auto again = onFile;
        const int droppedSecondTime = midiResolveSamePitchOverlaps (again);
        check (droppedSecondTime == 0, "resolving overlaps a second time dropped notes");
        check (again.size() == onFile.size(), "resolving overlaps a second time changed the count");

        for (size_t i = 0; i < again.size() && i < onFile.size(); ++i)
            check (again[i].startTick == onFile[i].startTick
                       && again[i].endTick == onFile[i].endTick
                       && again[i].note == onFile[i].note
                       && again[i].velocity == onFile[i].velocity,
                   "resolving overlaps a second time moved a note");

        // Nothing left on the file may overlap another note of the same pitch,
        // because one channel cannot describe that.
        for (size_t a = 0; a < onFile.size(); ++a)
            for (size_t b = a + 1; b < onFile.size(); ++b)
                if (onFile[a].note == onFile[b].note)
                    check (onFile[a].endTick <= onFile[b].startTick
                               || onFile[b].endTick <= onFile[a].startTick,
                           "two notes of the same pitch still overlap after resolving");

        // Every note still sounds.
        for (const auto& t : onFile)
            check (t.endTick > t.startTick, "resolving overlaps left a note with no length");

        // The round trip itself: ticks to the project's beats and back.
        const auto imported = midiNotesFromTicks (onFile, ppq);
        const auto reExported = midiNotesToTicks (imported, ppq);

        if (reExported.size() != onFile.size())
        {
            fail ("the round trip changed the note count: " + str ((long long) onFile.size())
                  + " became " + str ((long long) reExported.size()));
            return;
        }

        for (size_t i = 0; i < onFile.size(); ++i)
        {
            const auto& was = onFile[i];
            const auto& now = reExported[i];

            if (was.startTick != now.startTick || was.endTick != now.endTick
                || was.note != now.note || was.velocity != now.velocity)
            {
                fail ("the round trip moved a note at " + str ((long long) ppq) + " ppq: "
                      + str (was.startTick) + ".." + str (was.endTick) + " pitch "
                      + str ((long long) was.note) + " velocity " + str ((long long) was.velocity)
                      + "  became  " + str (now.startTick) + ".." + str (now.endTick) + " pitch "
                      + str ((long long) now.note) + " velocity " + str ((long long) now.velocity));
                return;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Off grid notes cannot survive exactly, because a file only holds whole
// ticks. What has to hold is that the error is no worse than half a tick, that
// nothing moves backwards past zero, and that the second round trip is exact,
// so a part does not creep a little further every time it is exported.

static void testOffGridIsBoundedAndSettles()
{
    std::mt19937 rng (0xBEEFu);
    std::uniform_real_distribution<double> beat (0.0, 64.0);
    std::uniform_real_distribution<double> len (0.0, 4.0);

    for (int iteration = 0; iteration < 20000; ++iteration)
    {
        const int ppq = ppqs[rng() % (sizeof (ppqs) / sizeof (ppqs[0]))];
        const double halfTick = 0.5 / (double) ppq;

        TimebaseNote n;
        n.start    = beat (rng);
        n.length   = len (rng);
        n.note     = 60;
        n.velocity = 0.8f;

        const auto onFile   = midiNoteToTicks (n, ppq);
        const auto imported = midiNoteFromTicks (onFile, ppq);

        check (imported.start >= 0.0, "an imported note started before the beginning");
        check (imported.length > 0.0, "an imported note had no length");

        check (std::abs (imported.start - n.start) <= halfTick + 1.0e-12,
               "a start moved " + str (std::abs (imported.start - n.start))
                   + " beats, more than half a tick at " + str ((long long) ppq) + " ppq");

        // The end is a whole tick in the file, so it is either the rounded end
        // or, when rounding the two ends together would have collapsed the
        // note, exactly one tick past the start. Those are the only two
        // outcomes, and stating them separately is worth more than one loose
        // bound covering both: a note that quietly grew by a tick for any
        // other reason would pass a loose bound and is a bug.
        const double endWas = n.start + n.length;
        const double endNow = imported.start + imported.length;
        const double tick   = 1.0 / (double) ppq;

        if (midiTicksFromBeats (endWas, ppq) <= onFile.startTick)
        {
            check (onFile.endTick == onFile.startTick + 1,
                   "a note that rounded to nothing was not held to one tick");
            check (std::abs (imported.length - tick) < 1.0e-12,
                   "a note held to one tick came back as " + str (imported.length) + " beats");
        }
        else
        {
            check (std::abs (endNow - endWas) <= halfTick + 1.0e-12,
                   "an end moved " + str (std::abs (endNow - endWas)) + " beats at "
                       + str ((long long) ppq) + " ppq, more than half a tick");
        }

        // Once it has been through a file it is on the grid, so going round
        // again must not move it at all.
        const auto second = midiNoteToTicks (imported, ppq);
        check (second.startTick == onFile.startTick && second.endTick == onFile.endTick
                   && second.velocity == onFile.velocity && second.note == onFile.note,
               "a second round trip moved a note that was already on the grid");
    }
}

// ---------------------------------------------------------------------------
// The frame rate in the SMPTE form of the division word, which is the half of
// this that was wrong.
//
// Every value here is built as a file holds it, by putting the negated frame
// rate in the upper byte and the ticks per frame in the lower one, rather than
// by handing the decoder a frame code it has already worked out. That is the
// whole point: the fault was in getting the code out of the word, so a test
// that starts from the code cannot see it.

static void testSmpteFrameRates()
{
    struct Rate { int code; double fps; const char* name; };

    // The four the specification defines, and nothing else is one.
    const Rate rates[] =
    {
        { 24, 24.0,                      "24 frames, film" },
        { 25, 25.0,                      "25 frames" },
        { 29, 30.0 * 1000.0 / 1001.0,    "30 frames dropped to 29.97" },
        { 30, 30.0,                      "30 frames" },
    };

    for (const auto& rate : rates)
    {
        // Every ticks per frame a byte can hold, because the fault was that
        // the lower byte reached into the upper one: at one tick per frame it
        // was wrong, and at zero, the one value where the old spelling happened
        // to be right, the file is refused anyway.
        for (int perFrame = 1; perFrame <= 255; ++perFrame)
        {
            const int word = (((-rate.code) & 0xff) << 8) | perFrame;
            const double seconds = midiSmpteSecondsPerTick (word);
            const double wanted  = 1.0 / (rate.fps * (double) perFrame);

            if (std::abs (seconds - wanted) > 1.0e-15)
            {
                fail (std::string (rate.name) + " at " + str ((long long) perFrame)
                      + " ticks per frame reads as " + str (1.0 / (seconds * (double) perFrame))
                      + " frames a second, not " + str (rate.fps));
                return;
            }

            // And the same word sign extended, which is how it arrives from
            // JUCE's getTimeFormat.
            check (midiSmpteSecondsPerTick ((int) (short) word) == seconds,
                   std::string (rate.name) + " reads differently as a sign extended short");
        }
    }

    // The millisecond timing the specification gives as its example, which is
    // the case the old decoding got wrong by 4.17 per cent: 25 frames at 40
    // ticks a frame is a tick of exactly a millisecond, and reading the rate
    // as 24 made it 1/960 of a second instead.
    check (std::abs (midiSmpteSecondsPerTick (0xE728) - 0.001) < 1.0e-15,
           "25 frames at 40 ticks per frame is not a millisecond a tick");
    check (midiSmpteSecondsPerTick (0xE728) != 1.0 / 960.0,
           "25 frames at 40 ticks per frame is being read as 24 frames, which is the old fault");

    // A frame code that is not one of the four is refused rather than guessed
    // at. Thirty was the old default, and defaulting is what turned the film
    // rate from a 4 per cent error into a 20 per cent one.
    for (int code : { 0, 1, 23, 26, 28, 31, 50, 60, 100, 127 })
    {
        const int word = (((-code) & 0xff) << 8) | 40;
        check (midiSmpteSecondsPerTick (word) == 0.0,
               "a frame code of " + str ((long long) code)
                   + " was given a rate rather than refused");
    }

    // Zero ticks per frame describes nothing and is refused at every rate.
    for (const auto& rate : rates)
        check (midiSmpteSecondsPerTick ((((-rate.code) & 0xff) << 8) | 0) == 0.0,
               std::string (rate.name) + " with no ticks per frame was not refused");

    // The whole way through, from the word in the header to a beat, at the
    // rate a film is cut at: one second of 24 frame ticks at 120 bpm is two
    // beats whatever the ticks per frame.
    for (int perFrame : { 1, 4, 40, 100, 250 })
    {
        const int word = (((-24) & 0xff) << 8) | perFrame;
        const double seconds = midiSmpteSecondsPerTick (word);
        const long long ticksInASecond = (long long) 24 * perFrame;

        check (std::abs (midiBeatsFromSmpteTicks (ticksInASecond, seconds, 120.0) - 2.0) < 1.0e-12,
               "a second of film ticks at " + str ((long long) perFrame)
                   + " per frame is not two beats at 120 bpm");
    }
}

// ---------------------------------------------------------------------------
// The SMPTE form of the division word, where a tick is a fraction of a second.

static void testSmpte()
{
    // 25 frames per second, 40 ticks per frame, which is the millisecond
    // timing the specification gives as an example.
    const double secondsPerTick = (1.0 / 25.0) / 40.0;

    check (std::abs (midiBeatsFromSmpteTicks (1000, secondsPerTick, 120.0) - 2.0) < 1.0e-12,
           "a second of SMPTE ticks at 120 bpm is not two beats");
    check (std::abs (midiBeatsFromSmpteTicks (0, secondsPerTick, 120.0)) < 1.0e-12,
           "tick zero is not beat zero");
    check (midiBeatsFromSmpteTicks (1000, secondsPerTick, 0.0) == 0.0,
           "a zero tempo should not produce a position");

    // A tempo of zero gives nothing through the arithmetic as well as through
    // the guard, so it is the negative half that makes the guard load bearing.
    // A negative tempo cannot be read out of a file today, because the tempo
    // event's microseconds go through midiBpmFromMicrosecondsPerQuarterNote
    // and that only returns positives, but a note at a negative beat is the
    // kind of thing the rest of this header refuses rather than passes on.
    check (midiBeatsFromSmpteTicks (1000, secondsPerTick, -120.0) == 0.0,
           "a negative tempo produced a position");
    check (midiBeatsFromSmpteTicks (1000, secondsPerTick, std::nan ("")) == 0.0,
           "a tempo that is not a number produced a position");
}

// ---------------------------------------------------------------------------
// Values that should never reach here, but do when a file is corrupt.

static void testDegenerateInput()
{
    check (midiTicksFromBeats (-1.0, kMidiExportPpq) == 0, "a negative beat did not clamp to zero");
    check (midiTicksFromBeats (1.0, 0) == 0, "a zero resolution did not clamp to zero");
    check (midiBeatsFromTicks (960, 0) == 0.0, "a zero resolution did not read as beat zero");
    check (midiTicksFromBeats (std::nan (""), kMidiExportPpq) == 0, "a beat that is not a number did not clamp");
    check (midiTicksFromBeats (1.0e30, kMidiExportPpq) == kMidiMaxTick, "an absurd beat did not clamp to the cap");

    // The same values again, arriving at runtime, and the volatile is the
    // whole point of these four lines.
    //
    // The literal above is folded by the compiler, which picks zero for a
    // conversion that is undefined, so the check it makes passes whether the
    // guard in the header is there or not: deleting `! std::isfinite (beats)`
    // left every test in this repository passing. The sanitizers cannot stand
    // in for it either, because GCC does not include float-cast-overflow in
    // -fsanitize=undefined, which this project has already recorded against
    // the identical conversion in Fx/Unit.h. Measured with the guard removed
    // and a NaN that reaches the conversion at runtime: -9223372036854775808
    // ticks, which is a note before the beginning of time rather than at the
    // start of the file.
    //
    // An infinity refuses rather than clamping to the cap, and that is
    // deliberate: a beat of 1e30 is a position somebody could have reached by
    // dragging, an infinite one is a damaged file.
    //
    // Two of the three carry the guard and the third does not, which is worth
    // saying rather than leaving the reader to count. With the guard gone the
    // NaN and the positive infinity both fail; negative infinity still passes,
    // because it floors to minus infinity and the `ticks <= 0.0` test below
    // catches it on the way past. It is kept for the symmetry and not as
    // evidence.
    volatile double runtime = std::nan ("");
    check (midiTicksFromBeats (runtime, kMidiExportPpq) == 0,
           "a beat that is not a number did not clamp when it arrived at runtime");

    runtime = std::numeric_limits<double>::infinity();
    check (midiTicksFromBeats (runtime, kMidiExportPpq) == 0,
           "an infinite beat did not clamp when it arrived at runtime");

    runtime = -std::numeric_limits<double>::infinity();
    check (midiTicksFromBeats (runtime, kMidiExportPpq) == 0,
           "a beat at negative infinity did not clamp when it arrived at runtime");

    // Seven bits each way, and the reason is worse than a file that will not
    // open. `juce::MidiMessage::noteOn` is `noteNumber & 127` behind a
    // `jassert`, and an assertion is nothing in a release build, so a pitch of
    // 128 reaching the writer is written as pitch 0: a wrong note, in tune
    // with nothing, in a file that reads back perfectly. An earlier version of
    // this comment said the file would stop being readable at that event,
    // which would at least have been visible.
    //
    // Nothing can reach it from a file, a MIDI data byte being seven bits, and
    // `Project.h` is where a damaged one would have to come from. These four
    // checks pin a clamp against the unreachable rather than against anything
    // seen, which is the honest description of them.
    TimebaseNote tooHigh;
    tooHigh.note = 200;
    check (midiNoteToTicks (tooHigh, kMidiExportPpq).note == 127,
           "a pitch above the range was not clamped on the way out");

    TimebaseNote tooLow;
    tooLow.note = -5;
    check (midiNoteToTicks (tooLow, kMidiExportPpq).note == 0,
           "a pitch below the range was not clamped on the way out");

    TickNote fromFile;
    fromFile.note = 200;
    check (midiNoteFromTicks (fromFile, kMidiExportPpq).note == 127,
           "a pitch above the range was not clamped on the way in");

    fromFile.note = -5;
    check (midiNoteFromTicks (fromFile, kMidiExportPpq).note == 0,
           "a pitch below the range was not clamped on the way in");

    TickNote backwards;
    backwards.startTick = 100;
    backwards.endTick   = 20;
    const auto fixed = midiNoteFromTicks (backwards, kMidiExportPpq);
    check (fixed.length > 0.0, "a note off before its note on did not produce a positive length");

    std::vector<TickNote> empty;
    check (midiResolveSamePitchOverlaps (empty) == 0, "resolving an empty pattern reported a loss");
    check (empty.empty(), "resolving an empty pattern produced notes");
}

// ---------------------------------------------------------------------------
// Two notes of the same pitch starting on the same tick cannot both be
// written, and that has to be reported rather than silently losing one.

static void testCollisionsAreReported()
{
    std::vector<TickNote> notes;
    notes.push_back ({ 0,   480, 60, 100 });
    notes.push_back ({ 0,   240, 60, 80 });    // same pitch, same tick
    notes.push_back ({ 0,   480, 62, 100 });   // a different pitch is fine
    notes.push_back ({ 240, 480, 60, 90 });    // overlaps the first, so trims it

    const int dropped = midiResolveSamePitchOverlaps (notes);

    check (dropped == 1, "the duplicate was not reported: " + str ((long long) dropped) + " dropped");
    check (notes.size() == 3, "the wrong number of notes survived");

    // The one kept of the pair is the longer, and it is trimmed to where the
    // next note of that pitch begins.
    for (const auto& n : notes)
        if (n.note == 60 && n.startTick == 0)
            check (n.endTick == 240 && n.velocity == 100,
                   "the surviving duplicate is wrong: ends at " + str (n.endTick)
                       + " velocity " + str ((long long) n.velocity));

    for (const auto& n : notes)
        if (n.note == 62)
            check (n.endTick == 480, "a note of a different pitch was trimmed");

    // And the count has to survive the pattern conversion, which is the only
    // way it reaches anybody: MidiFileIO asks midiNotesToTicks for it and the
    // studio tells the user how many notes the file could not hold. A zero
    // there is a silent loss, which is the whole thing this count exists to
    // prevent.
    std::vector<TimebaseNote> sharingATick;
    sharingATick.push_back ({ 1.0, 1.0,  60, 0.8f });
    sharingATick.push_back ({ 1.0, 0.5,  60, 0.5f });   // same pitch, same beat
    sharingATick.push_back ({ 1.0, 1.0,  67, 0.8f });   // a different pitch is fine

    int reported = -1;
    const auto written = midiNotesToTicks (sharingATick, kMidiExportPpq, &reported);

    check (reported == 1, "the pattern conversion reported " + str ((long long) reported)
                              + " notes lost where one was");
    check (written.size() == 2, "the pattern conversion kept "
                                    + str ((long long) written.size()) + " notes of three");
}

// ---------------------------------------------------------------------------
// The clip window, held to the engine's own arithmetic.
//
// A bounce that disagrees with what was heard is the worst bug a studio can
// have, and the export reading a clip differently from the way it is played is
// exactly how that happens. The reference below is transcribed from the
// snapshot builder in MainComponent, which is what the engine plays, so if the
// two ever part company this stops rather than shipping two answers.

static void testClipWindowMatchesTheEngine()
{
    std::mt19937 rng (0xC11Du);
    std::uniform_real_distribution<double> position (-4.0, 16.0);
    std::uniform_real_distribution<double> span (0.0, 8.0);

    for (int iteration = 0; iteration < 200000; ++iteration)
    {
        MidiClipWindow clip;
        clip.start  = position (rng);
        clip.offset = span (rng);
        clip.length = span (rng);

        const double noteStart  = span (rng);
        const double noteLength = span (rng);

        // --- the engine, from MainComponent::pushArrangement ---
        const double engineStart  = clip.start;
        const double engineEnd    = clip.start + clip.length;
        const double engineOrigin = clip.start - clip.offset;
        const double engineOn     = engineOrigin + noteStart;
        const bool   enginePlays  = ! (engineOn < engineStart || engineOn >= engineEnd);
        const double engineOff    = std::min (engineOn + noteLength, engineEnd);

        // --- the export ---
        double at = 0.0, length = 0.0;
        const bool plays = midiClipPlaysNote (clip, noteStart, noteLength, at, length);

        if (plays != enginePlays)
        {
            fail ("the export and the engine disagree about whether a note sounds: clip at "
                  + str (clip.start) + " offset " + str (clip.offset) + " length "
                  + str (clip.length) + ", note at " + str (noteStart));
            return;
        }

        if (! plays)
            continue;

        if (at != engineOn)
        {
            fail ("the export and the engine start a note at different beats: export "
                  + str (at) + " but the engine plays " + str (engineOn));
            return;
        }

        // The engine holds the note's end, the export holds its length, so the
        // two cannot be compared bit for bit: adding the length back gives the
        // end to within a bit or so of the last one. The tolerance is there to
        // allow exactly that and nothing else. Any real disagreement about
        // which window a note belongs to is out by whole beats, so this still
        // catches it.
        const double drift = std::abs ((at + length) - engineOff);
        const double allowed = 8.0 * std::abs (engineOff) * 2.22e-16 + 1.0e-300;

        if (drift > allowed)
        {
            fail ("the export and the engine end a note differently: export "
                  + str (at + length) + " but the engine plays " + str (engineOff)
                  + ", out by " + str (drift));
            return;
        }

        check (length >= 0.0, "a windowed note came out with a negative length");
        check (length <= noteLength + allowed, "a windowed note came out longer than it was written");
        check (at + length <= clip.endBeat() + allowed, "a windowed note ran past the end of its clip");
    }

    // A clip of no length plays nothing, whatever its pattern holds.
    {
        MidiClipWindow empty { 4.0, 0.0, 0.0 };
        double at = 0.0, length = 0.0;
        check (! midiClipPlaysNote (empty, 0.0, 1.0, at, length),
               "a clip of no length still played a note");
    }

    // A note that starts before the clip does not sound, even if it would
    // have run into it. That is the engine's rule, and the export has to
    // agree rather than being helpful.
    {
        MidiClipWindow clip { 0.0, 2.0, 4.0 };   // reads the pattern from beat 2
        double at = 0.0, length = 0.0;
        check (! midiClipPlaysNote (clip, 1.0, 8.0, at, length),
               "a note beginning before the clip's offset was exported");
        check (midiClipPlaysNote (clip, 2.0, 1.0, at, length) && at == 0.0 && length == 1.0,
               "a note on the clip's offset was not placed at the clip's start");
    }

    // A note running past the clip's end is cut off there, not left hanging.
    {
        MidiClipWindow clip { 8.0, 0.0, 4.0 };
        double at = 0.0, length = 0.0;
        check (midiClipPlaysNote (clip, 3.0, 99.0, at, length),
               "a note just inside the clip did not sound");
        check (at == 11.0 && length == 1.0,
               "a note overrunning the clip was not cut off at its end: " + str (at)
                   + " for " + str (length));
    }

    // Values a corrupt project could hold must not produce a note at all
    // rather than a note somewhere impossible.
    {
        MidiClipWindow clip { 0.0, 0.0, 4.0 };
        double at = 0.0, length = 0.0;
        check (! midiClipPlaysNote (clip, std::nan (""), 1.0, at, length),
               "a note at no position was exported");

        MidiClipWindow broken { std::nan (""), 0.0, 4.0 };
        check (! midiClipPlaysNote (broken, 0.0, 1.0, at, length),
               "a clip at no position exported a note");
    }
}

// ---------------------------------------------------------------------------

int main()
{
    std::printf ("Checking the MIDI file timebase\n\n");

    struct { const char* name; void (*run)(); } tests[] =
    {
        { "a tick taken to beats and back is the same tick", testTickBeatIdentity },
        { "every division this studio produces is a whole tick", testProjectDivisionsAreExact },
        { "the tick cap holds both of its ends", testTheTickCapHoldsBothItsEnds },
        { "tempo survives the three byte field", testTempo },
        { "velocity matches what the engine plays", testVelocity },
        { "a note shorter than a tick is still a note", testShortNotes },
        { "notes on the grid round trip exactly", testRoundTrip },
        { "off grid notes move less than half a tick, then settle", testOffGridIsBoundedAndSettles },
        { "the SMPTE frame rate comes out of the division word", testSmpteFrameRates },
        { "the SMPTE timebase reads as beats", testSmpte },
        { "corrupt input cannot produce nonsense", testDegenerateInput },
        { "notes a file cannot hold are reported", testCollisionsAreReported },
        { "the export reads a clip exactly as the engine plays it", testClipWindowMatchesTheEngine },
    };

    for (const auto& t : tests)
    {
        const int before = failures;
        t.run();
        std::printf ("  %s  %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }

    std::printf ("\n");

    if (failures != 0)
    {
        std::printf ("%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("All checks passed.\n");
    return 0;
}
