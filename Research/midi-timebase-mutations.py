#!/usr/bin/env python3
"""
Mutation testing for the MIDI timebase: Source/MidiTimebase.h against the three
tests that reach it, Tests/MidiTimebaseTest.cpp, Tests/QuantiseTest.cpp and
Tests/NoteSelectionTest.cpp. Quantise.h and NoteSelection.h both include the
header, so a breakage in it can be noticed by any of the three and all three
are run.

Each mutation is one deliberate, individually plausible mistake: a rounding
term dropped, an integer division where a real one was meant, a tie broken the
other way, a clamp off by one, a comparison that lets a note sit on a boundary
it should fall off. The kind of thing somebody could write believing it.

Why it matters here. This is the one place in the studio where the arithmetic
crosses a file format boundary, so its faults are read by other people's
software rather than by this one. Nothing errors: the symptom is a part that
sits a few milliseconds off the drums in whatever studio the file is opened in,
a note so short the receiving program discards it, or a velocity written as
zero, which every reader takes for a note off. All of that is silent here.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages elsewhere
in this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. A
harness weaker than the real test run reports gaps that are not there and hides
the ones that are.

WHAT THIS HARNESS CANNOT REACH, said here rather than left to be inferred: the
two call sites that need JUCE. MidiFileIO.cpp builds each imported note and
writes each exported one, and MainComponent.cpp:1415 is the engine's own copy
of the clip window that the test transcribes. Reading a note's `off` from the
wrong end in either of those, or letting the two windows part company, is a
fault no test in this repository would catch, and both are named in the pull
request for the auditor.

    python3 Research/midi-timebase-mutations.py           all of them
    python3 Research/midi-timebase-mutations.py 6 38      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

TESTS = ["MidiTimebaseTest.cpp", "QuantiseTest.cpp", "NoteSelectionTest.cpp"]

HEADER = "MidiTimebase.h"

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- beats to ticks -------------------------------------------------
    ('rounding-term-dropped',
     'beats truncate to ticks instead of rounding, so everything off the grid lands early',
     '    const double ticks = std::floor (beats * (double) ppq + 0.5);',
     '    const double ticks = std::floor (beats * (double) ppq);'),

    ('rounding-rounds-up',
     'ceil rather than floor of the half, so everything off the grid lands late',
     '    const double ticks = std::floor (beats * (double) ppq + 0.5);',
     '    const double ticks = std::ceil (beats * (double) ppq + 0.5);'),

    ('rounding-half-term-doubled',
     'a whole tick added rather than a half, so a note on the grid moves a tick late',
     '    const double ticks = std::floor (beats * (double) ppq + 0.5);',
     '    const double ticks = std::floor (beats * (double) ppq + 1.0);'),

    ('ppq-divided-not-multiplied',
     'beats divided by the resolution, which is the conversion the other way round',
     '    const double ticks = std::floor (beats * (double) ppq + 0.5);',
     '    const double ticks = std::floor (beats / (double) ppq + 0.5);'),

    ('beats-finite-guard-removed',
     'a NaN or infinite beat reaches the float to int conversion',
     '    if (! std::isfinite (beats) || ppq <= 0)\n        return 0;',
     '    if (ppq <= 0)\n        return 0;'),

    ('ticks-ppq-guard-off-by-one',
     'a resolution of zero is accepted and multiplies by nothing',
     '    if (! std::isfinite (beats) || ppq <= 0)\n        return 0;',
     '    if (! std::isfinite (beats) || ppq < 0)\n        return 0;'),

    ('negative-floor-relaxed',
     'the floor at zero accepts a negative tick, so a note moves behind the start of the file',
     '    if (ticks <= 0.0)\n        return 0;',
     '    if (ticks < -1.0e18)\n        return 0;'),

    ('cap-off-by-one',
     'the tick cap accepts one past itself',
     '    if (ticks >= (double) kMidiMaxTick)\n        return kMidiMaxTick;',
     '    if (ticks > (double) kMidiMaxTick)\n        return kMidiMaxTick;'),

    ('cap-removed',
     'an absurd beat position runs into the float to int conversion unbounded',
     '    if (ticks >= (double) kMidiMaxTick)\n        return kMidiMaxTick;\n\n',
     '\n'),

    ('cap-value-halved',
     'the tick cap is half what the format can hold',
     'static constexpr long long kMidiMaxTick = kMidiMaxDelta - 1;',
     'static constexpr long long kMidiMaxTick = (kMidiMaxDelta - 1) / 2;'),

    ('cap-past-the-format-limit',
     'a cap inside the 32 bit int but far past the four byte delta the format allows',
     'static constexpr long long kMidiMaxTick = kMidiMaxDelta - 1;',
     'static constexpr long long kMidiMaxTick = 2000000000LL;'),

    ('cap-is-the-delta-limit',
     'the cap equals the delta limit, so a note ending one tick past it is unwritable',
     'static constexpr long long kMidiMaxTick = kMidiMaxDelta - 1;',
     'static constexpr long long kMidiMaxTick = kMidiMaxDelta;'),

    ('delta-limit-is-five-bytes',
     'the format limit is taken as five bytes of variable length quantity rather than four',
     'static constexpr long long kMidiMaxDelta = 0x0FFFFFFF;',
     'static constexpr long long kMidiMaxDelta = 0x7FFFFFFF;'),

    ('cap-value-doubled',
     'the tick cap is past what the 32 bit int the writer narrows to can hold',
     'static constexpr long long kMidiMaxTick = kMidiMaxDelta - 1;',
     'static constexpr long long kMidiMaxTick = 1LL << 31;'),

    ('export-ppq-is-480',
     'the studio writes half the resolution it claims, so a triplet no longer divides',
     'static constexpr int kMidiExportPpq = 960;',
     'static constexpr int kMidiExportPpq = 480;'),

    ('export-ppq-is-1000',
     'a round number that no triplet or quintuplet divides exactly',
     'static constexpr int kMidiExportPpq = 960;',
     'static constexpr int kMidiExportPpq = 1000;'),

    # ---- ticks to beats -------------------------------------------------
    ('beats-from-ticks-integer-division',
     'the division is done in whole ticks before being widened, so every fraction of a beat is lost',
     '    return (double) ticks / (double) ppq;',
     '    return (double) (ticks / ppq);'),

    ('beats-from-ticks-multiplies',
     'ticks multiplied by the resolution rather than divided',
     '    return (double) ticks / (double) ppq;',
     '    return (double) ticks * (double) ppq;'),

    ('beats-from-ticks-ppq-guard-removed',
     'a resolution of zero divides by nothing',
     '    if (ppq <= 0)\n        return 0.0;\n    return (double) ticks / (double) ppq;',
     '    return (double) ticks / (double) ppq;'),

    # ---- velocity -------------------------------------------------------
    ('velocity-floor-is-zero',
     'a quiet note is written with velocity zero, which every reader takes for a note off',
     '    return (int) std::clamp (rounded, 1L, 127L);',
     '    return (int) std::clamp (rounded, 0L, 127L);'),

    ('velocity-ceiling-is-126',
     'the loudest note a file can hold is never written',
     '    return (int) std::clamp (rounded, 1L, 127L);',
     '    return (int) std::clamp (rounded, 1L, 126L);'),

    ('velocity-scaled-by-128',
     'the fraction is scaled by 128 rather than 127, so the top of the range clips flat',
     '    const long rounded = std::lround (velocity * 127.0f);',
     '    const long rounded = std::lround (velocity * 128.0f);'),

    ('velocity-truncated-not-rounded',
     'velocity truncates rather than rounds, so every note is written a step quiet',
     '    const long rounded = std::lround (velocity * 127.0f);',
     '    const long rounded = (long) (velocity * 127.0f);'),

    ('velocity-finite-guard-removed',
     'a velocity that is not a number reaches the rounding',
     '    if (! std::isfinite (velocity))\n        return 1;\n',
     ''),

    ('velocity-from-byte-scaled-by-128',
     'a byte read from a file comes back as a slightly quieter fraction than it was written',
     '    return (float) std::clamp (byteValue, 1, 127) / 127.0f;',
     '    return (float) std::clamp (byteValue, 1, 127) / 128.0f;'),

    ('velocity-from-byte-floor-is-zero',
     'a velocity zero note on in a file reads as silence rather than as the quietest note',
     '    return (float) std::clamp (byteValue, 1, 127) / 127.0f;',
     '    return (float) std::clamp (byteValue, 0, 127) / 127.0f;'),

    # ---- tempo ----------------------------------------------------------
    ('tempo-microseconds-wrong-by-ten',
     'the microseconds per quarter note are out by a factor of ten',
     '    const double us = std::floor (60000000.0 / bpm + 0.5);',
     '    const double us = std::floor (6000000.0 / bpm + 0.5);'),

    ('tempo-truncated-not-rounded',
     'the tempo field truncates, so a project saved and reopened creeps faster',
     '    const double us = std::floor (60000000.0 / bpm + 0.5);',
     '    const double us = std::floor (60000000.0 / bpm);'),

    ('tempo-ceiling-overflows-three-bytes',
     'the clamp allows a value one past what three bytes hold',
     '    return (int) std::clamp (us, 1.0, 16777215.0);',
     '    return (int) std::clamp (us, 1.0, 16777216.0);'),

    ('tempo-floor-is-zero',
     'a zero may be written, which reads back as an infinite tempo',
     '    return (int) std::clamp (us, 1.0, 16777215.0);',
     '    return (int) std::clamp (us, 0.0, 16777215.0);'),

    ('tempo-fallback-is-silence',
     'a nonsense tempo writes zero rather than the 120 bpm a file without a tempo means',
     '        return 500000;        // 120 bpm, the value a file without a tempo means',
     '        return 0;        // 120 bpm, the value a file without a tempo means'),

    ('tempo-zero-guard-off-by-one',
     'a tempo of exactly zero divides by nothing',
     '    if (! std::isfinite (bpm) || bpm <= 0.0)',
     '    if (! std::isfinite (bpm) || bpm < 0.0)'),

    ('bpm-from-microseconds-wrong-by-ten',
     'a tempo read out of a file is ten times what the file says',
     '    return 60000000.0 / microseconds;',
     '    return 600000000.0 / microseconds;'),

    ('bpm-fallback-is-zero',
     'a corrupt tempo event reads as a tempo of nothing rather than as 120',
     '    if (! std::isfinite (microseconds) || microseconds <= 0.0)\n        return 120.0;',
     '    if (! std::isfinite (microseconds) || microseconds <= 0.0)\n        return 0.0;'),

    ('bpm-zero-guard-off-by-one',
     'a tempo event of zero microseconds divides by nothing',
     '    if (! std::isfinite (microseconds) || microseconds <= 0.0)\n        return 120.0;',
     '    if (! std::isfinite (microseconds) || microseconds < 0.0)\n        return 120.0;'),

    # ---- the SMPTE division word ------------------------------------------
    ('smpte-negation-outside-the-shift',
     'the frame rate as it shipped: one too low in every file that has a frame rate',
     '    const int frameCode = -(int) (signed char) ((divisionWord >> 8) & 0xff);',
     '    const int frameCode = (-divisionWord) >> 8;'),

    ('smpte-unknown-code-defaults-to-thirty',
     'a frame code the specification does not define is guessed at rather than refused',
     '        default: return 0.0;\n    }',
     '        default: framesPerSecond = 30.0; break;\n    }'),

    ('smpte-drop-frame-is-twenty-nine',
     'the drop frame rate is read as 29 frames a second rather than 30000/1001',
     '        case 29: framesPerSecond = 30.0 * 1000.0 / 1001.0; break;',
     '        case 29: framesPerSecond = 29.0; break;'),

    ('smpte-drop-frame-divisor',
     'the drop frame rate is 1000/1001 the wrong way round',
     '        case 29: framesPerSecond = 30.0 * 1000.0 / 1001.0; break;',
     '        case 29: framesPerSecond = 30.0 * 1001.0 / 1000.0; break;'),

    ('smpte-upper-byte-read-unsigned',
     'the frame rate byte is read as unsigned, so no file has a rate this studio recognises',
     '    const int frameCode = -(int) (signed char) ((divisionWord >> 8) & 0xff);',
     '    const int frameCode = -(int) (unsigned char) ((divisionWord >> 8) & 0xff);'),

    ('smpte-upper-byte-not-masked',
     'the frame rate byte is taken without masking the word down to it first',
     '    const int frameCode = -(int) (signed char) ((divisionWord >> 8) & 0xff);',
     '    const int frameCode = -(int) (signed char) (divisionWord >> 8);'),

    ('smpte-ticks-per-frame-guard-removed',
     'a word giving no ticks per frame divides by nothing rather than being refused',
     '    if (perFrame <= 0)\n        return 0.0;\n\n    return 1.0 / (framesPerSecond * (double) perFrame);',
     '    return 1.0 / (framesPerSecond * (double) perFrame);'),

    ('smpte-ticks-per-frame-dropped',
     'a tick is a whole frame however many ticks the file puts in one',
     '    return 1.0 / (framesPerSecond * (double) perFrame);',
     '    return 1.0 / framesPerSecond;'),

    ('smpte-seconds-per-tick-inverted',
     'ticks per second where seconds per tick was meant',
     '    return 1.0 / (framesPerSecond * (double) perFrame);',
     '    return framesPerSecond * (double) perFrame;'),

    ('smpte-seconds-per-tick-guard-removed',
     'a seconds per tick that is not a number reaches the multiplication',
     '    if (! std::isfinite (secondsPerTick) || ! std::isfinite (bpm) || bpm <= 0.0)',
     '    if (! std::isfinite (bpm) || bpm <= 0.0)'),

    ('smpte-tempo-inverted',
     'the SMPTE conversion divides by the tempo where it should multiply',
     '    return (double) ticks * secondsPerTick * bpm / 60.0;',
     '    return (double) ticks * secondsPerTick * 60.0 / bpm;'),

    ('smpte-tempo-dropped',
     'a SMPTE file reads as seconds rather than as beats',
     '    return (double) ticks * secondsPerTick * bpm / 60.0;',
     '    return (double) ticks * secondsPerTick;'),

    ('smpte-minute-is-sixty-four',
     'the seconds to minutes conversion is not sixty',
     '    return (double) ticks * secondsPerTick * bpm / 60.0;',
     '    return (double) ticks * secondsPerTick * bpm / 64.0;'),

    ('smpte-bpm-guard-removed',
     'a SMPTE file with no tempo divides by nothing',
     '    if (! std::isfinite (secondsPerTick) || ! std::isfinite (bpm) || bpm <= 0.0)\n        return 0.0;',
     '    if (! std::isfinite (secondsPerTick) || ! std::isfinite (bpm))\n        return 0.0;'),

    # ---- a note to ticks and back ---------------------------------------
    ('note-end-taken-from-the-length',
     'the note off is the start tick plus the rounded length, so a start that rounded up drags the end with it',
     '    const long long end = midiTicksFromBeats (n.start + n.length, ppq);',
     '    const long long end = t.startTick + midiTicksFromBeats (n.length, ppq);'),

    ('note-may-collapse-to-nothing',
     'a note on and a note off on the same tick, which some studios draw and none play',
     '    t.endTick  = std::max (t.startTick + 1, end);',
     '    t.endTick  = std::max (t.startTick, end);'),

    ('note-minimum-is-two-ticks',
     'the shortest note a file can hold is twice as long as it should be',
     '    t.endTick  = std::max (t.startTick + 1, end);',
     '    t.endTick  = std::max (t.startTick + 2, end);'),

    ('note-end-is-the-rounded-end-alone',
     'the floor that keeps a note sounding is dropped, so a short note collapses',
     '    t.endTick  = std::max (t.startTick + 1, end);',
     '    t.endTick  = end;'),

    ('note-pitch-clamp-off-by-one',
     'a pitch of 128 may be written, which does not fit in seven bits',
     '    t.note     = std::clamp (n.note, 0, 127);',
     '    t.note     = std::clamp (n.note, 0, 128);'),

    ('imported-length-may-be-negative',
     'a note off before its note on reads back as a note of negative length',
     '    n.length   = midiBeatsFromTicks (std::max (1LL, t.endTick - t.startTick), ppq);',
     '    n.length   = midiBeatsFromTicks (t.endTick - t.startTick, ppq);'),

    ('imported-length-is-the-end',
     'the note on tick is not subtracted, so every imported note runs to its own position again',
     '    n.length   = midiBeatsFromTicks (std::max (1LL, t.endTick - t.startTick), ppq);',
     '    n.length   = midiBeatsFromTicks (std::max (1LL, t.endTick), ppq);'),

    ('imported-start-is-the-end-tick',
     'an imported note is placed where it stops rather than where it starts',
     '    n.start    = midiBeatsFromTicks (t.startTick, ppq);',
     '    n.start    = midiBeatsFromTicks (t.endTick, ppq);'),

    # ---- resolving same pitch overlaps -----------------------------------
    ('collision-keeps-the-shorter',
     'of two notes on one tick the one kept is the one that was all but inaudible',
     '        return a.endTick > b.endTick;',
     '        return a.endTick < b.endTick;'),

    ('sort-ignores-pitch',
     'notes are not grouped by pitch, so only neighbours in time are compared',
     '        if (a.note != b.note)           return a.note < b.note;\n',
     ''),

    ('sort-ignores-start',
     'notes of one pitch are not in time order when they are trimmed against each other',
     '        if (a.startTick != b.startTick) return a.startTick < b.startTick;\n        return a.endTick > b.endTick;',
     '        return a.endTick > b.endTick;'),

    ('sort-is-unstable',
     'the sort no longer keeps the order of notes it considers equal',
     '    std::stable_sort (notes.begin(), notes.end(), [] (const TickNote& a, const TickNote& b)',
     '    std::sort (notes.begin(), notes.end(), [] (const TickNote& a, const TickNote& b)'),

    ('overlap-not-trimmed',
     'the earlier note keeps its length, so the file holds an overlap no reader can play back as written',
     '            kept.back().endTick = std::min (kept.back().endTick, n.startTick);',
     '            kept.back().endTick = std::max (kept.back().endTick, n.startTick);'),

    ('trimmed-to-the-wrong-end',
     'the earlier note is trimmed to where the later one stops rather than where it starts',
     '            kept.back().endTick = std::min (kept.back().endTick, n.startTick);',
     '            kept.back().endTick = std::min (kept.back().endTick, n.endTick);'),

    ('trim-ignores-pitch',
     'a note is trimmed against the previous note of a different pitch',
     '        if (! kept.empty() && kept.back().note == n.note)\n            kept.back().endTick',
     '        if (! kept.empty())\n            kept.back().endTick'),

    ('trim-reads-the-first-note-kept',
     'every note of a pitch is trimmed against the first one rather than the previous one',
     '        if (! kept.empty() && kept.back().note == n.note)\n            kept.back().endTick = std::min (kept.back().endTick, n.startTick);',
     '        if (! kept.empty() && kept.front().note == n.note)\n            kept.front().endTick = std::min (kept.front().endTick, n.startTick);'),

    ('duplicates-are-kept',
     'two notes of one pitch on one tick are both written, which the file cannot describe',
     '        if (! kept.empty() && kept.back().note == n.note\n            && kept.back().startTick == n.startTick)\n        {\n            ++dropped;\n            continue;\n        }\n\n',
     ''),

    ('duplicate-test-is-not-strict',
     'any later note of the same pitch is dropped rather than only one on the same tick',
     '            && kept.back().startTick == n.startTick)',
     '            && kept.back().startTick <= n.startTick)'),

    ('loss-not-counted',
     'a note the file cannot hold is dropped and not reported, so nothing tells anybody',
     '            ++dropped;\n            continue;',
     '            continue;'),

    ('playing-order-not-restored',
     'the events are written grouped by pitch rather than in the order they sound',
     '    std::stable_sort (kept.begin(), kept.end(), [] (const TickNote& a, const TickNote& b)\n    {\n        if (a.startTick != b.startTick) return a.startTick < b.startTick;\n        return a.note < b.note;\n    });\n\n',
     ''),

    ('playing-order-ties-reversed',
     'notes on one tick are written from the top down rather than from the bottom up',
     '        if (a.startTick != b.startTick) return a.startTick < b.startTick;\n        return a.note < b.note;\n    });\n\n    notes = std::move (kept);',
     '        if (a.startTick != b.startTick) return a.startTick < b.startTick;\n        return a.note > b.note;\n    });\n\n    notes = std::move (kept);'),

    ('dropped-count-not-reported',
     'the pattern conversion always reports that nothing was lost',
     '    if (droppedOut != nullptr)\n        *droppedOut = dropped;',
     '    if (droppedOut != nullptr)\n        *droppedOut = 0;'),

    # ---- the clip window --------------------------------------------------
    ('window-start-is-exclusive',
     'a note exactly on the clip start does not sound, where the engine plays it',
     '    if (! (at >= clip.start) || ! (at < clip.endBeat()))',
     '    if (! (at > clip.start) || ! (at < clip.endBeat()))'),

    ('window-end-is-inclusive',
     'a note exactly on the clip end sounds, where the engine stops before it',
     '    if (! (at >= clip.start) || ! (at < clip.endBeat()))',
     '    if (! (at >= clip.start) || ! (at <= clip.endBeat()))'),

    ('window-guards-let-a-nan-through',
     'a note at no position is exported rather than refused',
     '    if (! (at >= clip.start) || ! (at < clip.endBeat()))',
     '    if (at < clip.start || at >= clip.endBeat())'),

    ('window-ignores-the-offset',
     'the pattern is read from its own beat zero rather than from the clip offset',
     '    const double at = clip.origin() + noteStart;',
     '    const double at = clip.start + noteStart;'),

    ('origin-adds-the-offset',
     'the clip reads the pattern the wrong way along its offset',
     '    double origin() const noexcept { return start - offset; }',
     '    double origin() const noexcept { return start + offset; }'),

    ('clip-end-subtracts-its-length',
     'a clip ends before it starts, so nothing in it sounds',
     '    double endBeat() const noexcept { return start + length; }',
     '    double endBeat() const noexcept { return start - length; }'),

    ('note-not-cut-at-the-clip-end',
     'a note runs past the end of its clip rather than stopping there',
     '    lengthOut = std::min (at + noteLength, clip.endBeat()) - at;',
     '    lengthOut = std::max (at + noteLength, clip.endBeat()) - at;'),

    ('note-length-is-not-relative',
     'the note length is taken from the clip end without subtracting where the note starts',
     '    lengthOut = std::min (at + noteLength, clip.endBeat()) - at;',
     '    lengthOut = std::min (at + noteLength, clip.endBeat());'),

    ('note-cut-against-the-clip-start',
     'a note is cut against the start of the clip rather than its end',
     '    lengthOut = std::min (at + noteLength, clip.endBeat()) - at;',
     '    lengthOut = std::min (at + noteLength, clip.start) - at;'),
]

# A survivor recorded here is one this project has measured and judged to be a
# genuine no-op rather than a gap. The reason is kept with it so a later night
# does not re-derive it, and the harness fails if one of them starts being
# caught, which would mean the reason has gone stale.
EXPECTED_SURVIVORS = {
    'ticks-ppq-guard-off-by-one':
        'a resolution of zero multiplies every beat by nothing, so the floor at zero '
        'below returns 0 for any beat anyway, which is what the guard returns. Measured '
        'over a sweep of beats in Tests/MidiTimebaseProbe.cpp rather than argued. '
        'The guard says the intent and the infinite case is caught by the finite test '
        'ahead of it',

    'cap-off-by-one':
        'the two spellings differ only when the rounded tick is exactly the cap, and '
        'there the value returned is the cap either way, because the conversion of that '
        'very number is that number. Measured across the boundary in '
        'Tests/MidiTimebaseProbe.cpp, which also checks that the boundary is reached, '
        'since a probe that cannot reach its own case demonstrates nothing',

    'smpte-upper-byte-not-masked':
        'a conversion to signed char already truncates to the low eight bits, so the mask '
        'in front of it cannot change the answer. Swept over every sixteen bit word in '
        'both forms: the two spellings agree on all of them. The mask says which byte is '
        'meant and is kept for that, the surrounding line being one this project got '
        'wrong once already',

    'smpte-seconds-per-tick-guard-removed':
        'nothing can hand that argument a value which is not a number. The only producer '
        'of one is midiSmpteSecondsPerTick, which returns either 0.0 or one over the '
        'product of two positive finite numbers, and the header now says so beside the '
        'guard rather than leaving this survivor looking unexamined',

    'velocity-finite-guard-removed':
        'the clamp behind it does the same job. `lround` of a NaN gives the smallest '
        'long on this target, which clamps up to 1, which is what the guard returns. '
        'Measured. The guard states the intent and buys nothing else, and a check '
        'written around the clamp would be pinning the library rather than the header',

    'sort-is-unstable':
        'stability can only be observed between two notes equal in pitch, start and end, '
        'and of such a pair one is dropped as a duplicate: the ticks that reach the file '
        'are identical whichever survives, only the velocity of the survivor differs, and '
        'between two notes identical in pitch, start and length there is no right answer. '
        'An unstable sort is still deterministic for one input, so a project exported '
        'twice still gives the same file',

    'playing-order-not-restored':
        'nothing downstream depends on this order, which is what the header used to claim '
        'and no longer does. MidiFileIO sorts its own events by tick before writing them '
        'and the engine scans every note against its own window, so both are order '
        'independent. The sort earns its place as a predictable answer and not as a '
        'requirement, and it is a no-op to break it',

    'playing-order-ties-reversed':
        'the same reason: the order of two notes on one tick is not read by anything. '
        'The writer sorts releases first and then by pitch itself',
}


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # The whole of Source is copied and the mutation applied in the copy,
        # rather than putting one mutated header ahead of the real tree on the
        # include path. A quoted include resolves against the directory of the
        # file doing the including before it looks at any -I path, which is the
        # same mechanism CLAUDE.md names for includes under Source, and it has
        # already made one harness in this directory report a clean result it
        # had not measured.
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, HEADER)
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times in %s" % (text.count(old), HEADER))

        open(path, "w").write(text.replace(old, new, 1))

        env = dict(os.environ)
        env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1"

        noticed = []

        for test in TESTS:
            binary = os.path.join(work, test.replace(".cpp", ""))

            compiled = subprocess.run(
                [os.environ.get("CXX", "g++")] + FLAGS
                + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
                   "-I", source,
                   "-o", binary, os.path.join(ROOT, "Tests", test)],
                capture_output=True, text=True)

            if compiled.returncode != 0:
                # A mutation that will not compile could never ship, but it is
                # recorded separately because the test is not what noticed.
                return (index, name, breaks, "NO BUILD",
                        (compiled.stderr.strip().splitlines() or [""])[-1])

            try:
                ran = subprocess.run([binary], capture_output=True, text=True,
                                     timeout=900, env=env)
            except subprocess.TimeoutExpired:
                noticed.append(test.replace("Test.cpp", "") + " did not finish")
                continue

            if ran.returncode != 0:
                lines = [l for l in ran.stdout.splitlines() if "FAIL" in l]
                detail = lines[0].strip() if lines else "exited %d" % ran.returncode
                noticed.append("%s: %s" % (test.replace("Test.cpp", ""), detail))

                # One test noticing is the whole question, so the rest are not
                # built. Which of the three noticed is recorded either way, and
                # the order above puts the header's own test first.
                break

        if noticed:
            return (index, name, breaks, "CAUGHT", " | ".join(noticed))

        return (index, name, breaks, "SURVIVED", "")


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    results = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        for result in pool.map(run_one, wanted):
            results.append(result)
            index, name, breaks, verdict, detail = result
            print("%-10s %2d  %-42s  %s" % (verdict, index, name, detail[:100]))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the tests, %d would not compile, %d survived, "
          "%d anchors stale" % (len(results), caught, nobuild, len(survived), len(anchor)))

    unexpected = [r for r in survived if r[1] not in EXPECTED_SURVIVORS]

    for r in survived:
        if r[1] in EXPECTED_SURVIVORS:
            print("  expected survivor    %2d  %s" % (r[0], r[1]))
            print("                           because %s" % EXPECTED_SURVIVORS[r[1]])
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (r[0], r[1], r[2]))

    ran = {MUTATIONS[r[0]][0] for r in results}
    caught_names = {r[1] for r in results if r[3] == "CAUGHT"}
    now_caught = sorted(n for n in EXPECTED_SURVIVORS if n in ran and n in caught_names)

    for name in now_caught:
        print("  NO LONGER A NO-OP    %s" % name)
        print("                       it was expected to survive because %s"
              % EXPECTED_SURVIVORS[name])

    for r in anchor:
        print("  STALE ANCHOR         %2d  %s  %s" % (r[0], r[1], r[4]))

    if not unexpected and not anchor and not now_caught:
        print()
        print("Every mutation was caught, or survived for a reason this file records.")

    return 0 if not unexpected and not anchor and not now_caught else 1


if __name__ == "__main__":
    sys.exit(main())
