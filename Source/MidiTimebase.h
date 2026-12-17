#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// ---------------------------------------------------------------------------
// The arithmetic that gets a MIDI file in and out of this project's beats.
//
// No JUCE in here, so Tests/MidiTimebaseTest.cpp can build it in a second with
// sanitizers on and check the round trip exhaustively. That matters more than
// usual: a part exported a hair off the grid is the kind of thing nobody
// notices until it is opened in another studio next to a drum loop, and a
// length that rounds to nothing is a note that silently does not sound.
//
// Written against the Standard MIDI File 1.0 specification. The division word
// in the MThd chunk, with bit 15 clear, is "the number of delta time 'ticks'
// which make up a quarter-note", so a tick is a fixed fraction of a beat and
// the beat conversion does not involve tempo at all. Tempo only enters for
// the SMPTE form of that word, where a tick is a fixed fraction of a second
// instead, and for the Set Tempo meta event (FF 51 03), whose three bytes are
// microseconds per quarter note.
// ---------------------------------------------------------------------------

/** Ticks per quarter note this studio writes.

    960 is what most studios write and it is not arbitrary: very nearly every
    division this project can produce lands on a whole tick, and the one that
    does not is named below rather than glossed. A quarter is 960, and halving
    reaches a 128th note (30) before running out; the channel rack's 8, 16 and
    32 steps to the bar are 480, 240 and 120; eighth note triplets are 320 and
    quintuplets are 192. Septuplets divide exactly at no common resolution, so
    those round like anything else off the grid, by half a tick at worst, which
    at 120 bpm is a third of a millisecond.

    THE EXCEPTION, which turned up when the claim was put to the project's own
    lists rather than to a list written out beside it.

    The piano roll's snap settings are display beats, and
    `PianoRollComponent::snapValue` puts each through `Meter::snapQuartersAt`,
    which scales it by 4 / denominator. So the grid the project can actually
    produce is the product of the two, and one pair of the forty eight is not a
    whole tick: the finest snap, a quarter of a step, in a meter counted in
    thirty-seconds, is seven and a half ticks. A part drawn on that grid
    alternates eight and seven ticks apart on the way out.

    Half a tick is a quarter of a millisecond at 120 bpm, so there is nothing
    audible in it and nothing here worth changing to chase it. What was worth
    correcting is a sentence that said it could not happen.
    `MidiTimebaseTest` pins that pair by name, so a second one appearing is a
    failure rather than a figure quietly going up.
*/
static constexpr int kMidiExportPpq = 960;

/** The largest gap the file format can describe between two events.

    Ticks are written as a delta from the previous event, as a variable length
    quantity, and the Standard MIDI File specification limits one of those to
    four bytes: "Variable-length quantities ... are limited to 4 bytes, maximum
    value 0FFFFFFF". So this is a bound the format states rather than one this
    studio chooses. */
static constexpr long long kMidiMaxDelta = 0x0FFFFFFF;

/** The furthest out a tick may sit, which is one short of that delta.

    Every event in a track is a delta from the one before, the first of them
    being the track name at tick zero, so a tick inside this is a delta inside
    it too. One short rather than equal to it because a note's end can sit one
    tick past the cap: the floor that keeps a note sounding is applied after
    both of its ends have been capped.

    WHY THE FORMAT'S LIMIT AND NOT THE INT'S, which is what this comment used
    to name and which is four times too generous.

    JUCE narrows each timestamp to a 32 bit int, `auto tick = roundToInt
    (mm.getTimeStamp())` in 9.0.3's `MidiFile::writeTrack`, and that was given
    here as the thing the cap protects. It is not the binding one.
    `writeVariableLengthInt` takes a `uint32` and emits however many bytes the
    value needs, so past 0x0FFFFFFF it writes five, which is not a quantity the
    format has. Measured, by writing the bytes out: tick 268435456 goes into
    the file as 81 80 80 80 00, and a reader taking the four bytes the
    specification allows gets 2097152. The old cap of 1 << 30 was written as
    84 80 80 80 00 and read back as 8388608, which is a note 128 times too
    early rather than a note slightly out.

    Nothing reaches it by dragging. What makes it worth correcting is that the
    cap existed to keep the file writable and was set against the wrong limit,
    so it was blessing a file this studio cannot legally write, and the comment
    said the arithmetic could never be the thing that overflows.

    The length this leaves is 279620 beats, which is 69905 bars of four and
    about 38 hours at 120 bpm, 11 and a half at 400, the fastest the transport
    offers. That is the format's own ceiling rather than a choice, and the
    arithmetic above is what decides where it falls.

    The figure here also used to say "thousands of hours at any sane tempo",
    which was wrong by an order of magnitude and wrong in the direction that
    makes a cap look safer than it is. Two plausible numbers in the same
    argument, neither of them in the signal, which is the shape this project
    keeps meeting. Both ends are asked for in `MidiTimebaseTest` now: halving
    this figure and doubling it both passed every other check in the file. */
static constexpr long long kMidiMaxTick = kMidiMaxDelta - 1;

/** A note as this project holds it: beats, and velocity as a fraction. */
struct TimebaseNote
{
    double start    = 0.0;    // beats
    double length   = 0.25;   // beats
    int    note      = 60;
    float  velocity = 0.8f;   // 0..1
};

/** A note as a MIDI file holds it: two events at whole ticks, and a 7 bit
    velocity. The end is where the note off goes, so it is always at least one
    tick past the start: a note on and a note off at the same tick is a note
    that some studios draw and none of them play. */
struct TickNote
{
    long long startTick = 0;
    long long endTick   = 1;
    int       note      = 60;
    int       velocity  = 100;   // 1..127
};

// ---------------------------------------------------------------------------
// Scalars

inline long long midiTicksFromBeats (double beats, int ppq) noexcept
{
    if (! std::isfinite (beats) || ppq <= 0)
        return 0;

    const double ticks = std::floor (beats * (double) ppq + 0.5);
    if (ticks <= 0.0)
        return 0;
    if (ticks >= (double) kMidiMaxTick)
        return kMidiMaxTick;

    return (long long) ticks;
}

inline double midiBeatsFromTicks (long long ticks, int ppq) noexcept
{
    if (ppq <= 0)
        return 0.0;
    return (double) ticks / (double) ppq;
}

/** A note on with velocity 0 is a note off by convention every studio
    follows, so an exported note never carries one: the floor is 1. This is
    the same mapping the engine uses when it hands notes to a plugin, so what
    a file says and what you hear agree. */
inline int midiVelocityToByte (float velocity) noexcept
{
    if (! std::isfinite (velocity))
        return 1;
    const long rounded = std::lround (velocity * 127.0f);
    return (int) std::clamp (rounded, 1L, 127L);
}

inline float midiVelocityFromByte (int byteValue) noexcept
{
    return (float) std::clamp (byteValue, 1, 127) / 127.0f;
}

/** Microseconds per quarter note, for the Set Tempo meta event. The field is
    three bytes, so it cannot describe a tempo below about 3.6 bpm, which no
    project reaches; the clamp is there so a nonsense tempo cannot write a
    value that would be read back as something else entirely. */
inline int midiMicrosecondsPerQuarterNote (double bpm) noexcept
{
    if (! std::isfinite (bpm) || bpm <= 0.0)
        return 500000;        // 120 bpm, the value a file without a tempo means

    const double us = std::floor (60000000.0 / bpm + 0.5);
    return (int) std::clamp (us, 1.0, 16777215.0);
}

inline double midiBpmFromMicrosecondsPerQuarterNote (double microseconds) noexcept
{
    if (! std::isfinite (microseconds) || microseconds <= 0.0)
        return 120.0;
    return 60000000.0 / microseconds;
}

/** Seconds per tick for the SMPTE form of the header's division word, and 0.0
    for a word that does not describe a frame rate at all, which the caller
    refuses the file on.

    The word's upper byte is the frame rate as a negative number in two's
    complement, one of -24, -25, -29 and -30, and its lower byte is ticks per
    frame. -29 is 30 frames dropped to 30000/1001, which is what every piece of
    video equipment means by it, rather than 29 frames a second.

    THE THING THAT WAS WRONG, and it is why this is a function in a header with
    no JUCE in it rather than three lines beside the reader.

    The upper byte used to be taken as `(-divisionWord) >> 8`, which looks like
    "negate the rate and take the top byte" and is not. Negating the whole word
    borrows from the upper byte whenever the lower one is nonzero, and the
    lower one is ticks per frame, which is nonzero in every file that describes
    anything: a word of zero ticks per frame is refused below. So the frame
    code came out one too low, always, and every SMPTE file this studio has
    ever read was read at the wrong rate.

    Measured, at the ticks per frame a file actually carries: 25 frames came
    out as 24 and a part landed 4.17 per cent late, 30 came out as the drop
    frame rate and landed 0.1 per cent out, and 24 came out as 23, which is not
    one of the four, fell through to the thirty frame default, and landed 20
    per cent short. Twenty per cent is a four bar phrase finishing three bars
    and a beat in, which is not a drift but a different piece of music.

    Two things about the shape of it, because the shape is the lesson.

    An arithmetic shift of a negative number floors, so `-(divisionWord >> 8)`
    would have been right by exactly the rounding that the other spelling gets
    wrong, and it is what JUCE's own `convertTicksToSeconds` uses. The two
    differ by one in the only direction a frame code can be wrong, and a reader
    checking it against the specification sees the negation and the shift, both
    of which are called for, in an order that is not. It is right only for a
    sign extended short, though, which is all the caller ever has: handed the
    raw sixteen bit word it reads the frame code as -231, so it is not the
    spelling used below.

    And a frame code nobody recognises is refused here rather than defaulted to
    thirty frames. The default is what turned the film rate from a four per
    cent error into a twenty per cent one, and the caller has carried the
    message for a refusal all along: "its header gives an impossible frame
    rate". A rate this studio cannot name is better said out loud than guessed,
    which is the same argument `Synth/ModMatrix.h` makes for dropping a routing
    whose id nobody knows rather than pointing it somewhere.
*/
inline double midiSmpteSecondsPerTick (int divisionWord) noexcept
{
    // Taken as a byte and read as signed, so it does not matter whether the
    // caller hands this a sign extended short or the raw sixteen bit word.
    const int frameCode = -(int) (signed char) ((divisionWord >> 8) & 0xff);
    const int perFrame  = divisionWord & 0xff;

    double framesPerSecond = 0.0;

    switch (frameCode)
    {
        case 24: framesPerSecond = 24.0; break;
        case 25: framesPerSecond = 25.0; break;
        case 29: framesPerSecond = 30.0 * 1000.0 / 1001.0; break;
        case 30: framesPerSecond = 30.0; break;
        default: return 0.0;
    }

    if (perFrame <= 0)
        return 0.0;

    return 1.0 / (framesPerSecond * (double) perFrame);
}

/** Beats for a file whose division word is the SMPTE form, where a tick is a
    fraction of a second rather than of a beat. Rare, but a file written by a
    video tool will be one, and reading its ticks as beats would place a part
    hundreds of bars out. */
inline double midiBeatsFromSmpteTicks (long long ticks, double secondsPerTick, double bpm) noexcept
{
    // The seconds per tick half of this guard cannot fire today and is kept as
    // a statement of what the argument has to be: the only thing that produces
    // one is `midiSmpteSecondsPerTick` above, which returns either 0.0 or one
    // over the product of two positive finite numbers. Removing it survives
    // the suite, and `Research/midi-timebase-mutations.py` records that as a
    // no-op with this reason rather than leaving it looking unexamined. The
    // tempo half is the observable one and the test pins both of its ends.
    if (! std::isfinite (secondsPerTick) || ! std::isfinite (bpm) || bpm <= 0.0)
        return 0.0;
    return (double) ticks * secondsPerTick * bpm / 60.0;
}

// ---------------------------------------------------------------------------
// Notes

inline TickNote midiNoteToTicks (const TimebaseNote& n, int ppq) noexcept
{
    TickNote t;
    t.startTick = midiTicksFromBeats (n.start, ppq);

    // The end comes from the absolute end beat rather than from the length,
    // because that is what the file holds: two events, each at its own tick.
    // Taking it from the length instead would let a start that rounded up
    // drag the note off with it.
    const long long end = midiTicksFromBeats (n.start + n.length, ppq);

    t.endTick  = std::max (t.startTick + 1, end);
    t.note     = std::clamp (n.note, 0, 127);
    t.velocity = midiVelocityToByte (n.velocity);
    return t;
}

inline TimebaseNote midiNoteFromTicks (const TickNote& t, int ppq) noexcept
{
    TimebaseNote n;
    n.start    = midiBeatsFromTicks (t.startTick, ppq);
    n.length   = midiBeatsFromTicks (std::max (1LL, t.endTick - t.startTick), ppq);
    n.note     = std::clamp (t.note, 0, 127);
    n.velocity = midiVelocityFromByte (t.velocity);
    return n;
}

/** Puts a set of notes into a shape a MIDI file can actually hold, and says
    how many had to be thrown away.

    One MIDI channel has one note on and one note off per pitch, so two notes
    of the same pitch that overlap cannot both be described: the second note
    on arrives while the first is still sounding, and every reader resolves
    that by ending the first there. A piano roll will happily draw the
    overlap, so rather than write a file that reads back differently from what
    was written, the earlier note is shortened to where the later one starts.
    Two that begin on the same tick are a genuine loss, and counted.

    Running this twice changes nothing, which is what makes the round trip
    stable: a file exported, imported and exported again is the same file.
*/
inline int midiResolveSamePitchOverlaps (std::vector<TickNote>& notes)
{
    // By pitch, then by start, then longest first, so that of two notes
    // beginning on the same tick the one kept is the one that was audible.
    std::stable_sort (notes.begin(), notes.end(), [] (const TickNote& a, const TickNote& b)
    {
        if (a.note != b.note)           return a.note < b.note;
        if (a.startTick != b.startTick) return a.startTick < b.startTick;
        return a.endTick > b.endTick;
    });

    std::vector<TickNote> kept;
    kept.reserve (notes.size());
    int dropped = 0;

    for (const auto& n : notes)
    {
        if (! kept.empty() && kept.back().note == n.note
            && kept.back().startTick == n.startTick)
        {
            ++dropped;
            continue;
        }

        if (! kept.empty() && kept.back().note == n.note)
            kept.back().endTick = std::min (kept.back().endTick, n.startTick);

        kept.push_back (n);
    }

    // Back into playing order, so that a caller gets the notes in the order
    // they sound rather than grouped by pitch.
    //
    // Not because anything downstream needs it, which is what this comment
    // used to say, and it was checked rather than reasoned when two mutations
    // of this sort survived the whole suite. `MidiFileIO`'s writer sorts its
    // own events by tick before handing them over, and the engine's scheduler
    // scans every note and tests its own window, so both are order
    // independent. The sort earns its place as a predictable answer from a
    // function whose first act is to sort by something else.
    std::stable_sort (kept.begin(), kept.end(), [] (const TickNote& a, const TickNote& b)
    {
        if (a.startTick != b.startTick) return a.startTick < b.startTick;
        return a.note < b.note;
    });

    notes = std::move (kept);
    return dropped;
}

/** Beats to ticks for a whole pattern, resolved so the file holds exactly
    what will be read back out of it. */
inline std::vector<TickNote> midiNotesToTicks (const std::vector<TimebaseNote>& notes,
                                               int ppq, int* droppedOut = nullptr)
{
    std::vector<TickNote> ticks;
    ticks.reserve (notes.size());
    for (const auto& n : notes)
        ticks.push_back (midiNoteToTicks (n, ppq));

    const int dropped = midiResolveSamePitchOverlaps (ticks);
    if (droppedOut != nullptr)
        *droppedOut = dropped;

    return ticks;
}

inline std::vector<TimebaseNote> midiNotesFromTicks (const std::vector<TickNote>& ticks, int ppq)
{
    std::vector<TimebaseNote> notes;
    notes.reserve (ticks.size());
    for (const auto& t : ticks)
        notes.push_back (midiNoteFromTicks (t, ppq));
    return notes;
}

// ---------------------------------------------------------------------------
// Which of a pattern's notes a clip actually plays.
//
// A MIDI clip is a window onto its pattern: the pattern's beat `offset` is
// anchored to the clip's start, and only what falls inside the clip's length
// sounds, with the last note cut off at the clip's end. The engine does this
// when it builds its arrangement snapshot, and the export has to do exactly
// the same thing, or a part written to a file disagrees with the part that was
// heard. That is the oldest hazard in this codebase, so the arithmetic lives
// here where a test can hold the two to the same answer.

struct MidiClipWindow
{
    double start  = 0.0;   // beat the clip begins on
    double offset = 0.0;   // beats into the pattern the clip starts reading at
    double length = 0.0;   // beats the clip plays for

    double origin() const noexcept { return start - offset; }
    double endBeat() const noexcept { return start + length; }
};

/** True when the clip plays this note, filling in where it lands in the
    arrangement and how long it sounds for. A note is included by its start
    alone: one that begins inside the clip is cut off at the clip's end, and
    one that begins before the clip does not sound at all, however far it
    would have run. */
inline bool midiClipPlaysNote (const MidiClipWindow& clip,
                               double noteStart, double noteLength,
                               double& atOut, double& lengthOut) noexcept
{
    const double at = clip.origin() + noteStart;

    if (! (at >= clip.start) || ! (at < clip.endBeat()))
        return false;

    atOut     = at;
    lengthOut = std::min (at + noteLength, clip.endBeat()) - at;
    return true;
}
