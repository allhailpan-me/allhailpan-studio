#!/usr/bin/env python3
"""
Mutation testing for Source/Quantise.h against Tests/QuantiseTest.cpp.

Quantise is the destructive half of this studio's timing: it moves notes that
were played. `Groove.h` does the opposite job at playback and has already been
audited here; this file had never been a target at all. What it gets wrong is
audible in the way this project keeps meeting, which is not a crash and not a
silence: a note placed where nothing asked for it, or one quietly deleted, in a
part that still plays.

Each mutation is one plausible mistake, not a random edit: a sign, a bound, a
tie broken the other way, a factor of two in what a swing percentage is a
percentage OF, a guard removed. Every one of them leaves a quantiser that works.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, for the reason CLAUDE.md records: four deliberate breakages
of bounds checks elsewhere in this project looked like they survived, and every
one was an out of bounds read that the sanitized suite catches and a plain -O2
build does not.

WHAT THE A/B COLUMN IS FOR

Each mutation is run twice: once against Tests/QuantiseTest.cpp as it stands,
and once against a copy with this audit's new checks switched off. A mutation
caught both ways was already covered; one caught only with them on is a gap they
close. Printed as BOTH or NEW, so the claim this audit makes for its own
additions is a measurement rather than an assertion.

The unmutated tree is built and run first, both ways, so that a result of
nothing but NO BUILD cannot be read as a harness that found no faults.

    python3 Research/quantise-mutations.py            all of them
    python3 Research/quantise-mutations.py 3 11       just those two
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

TEST = "QuantiseTest.cpp"

# The checks this audit added, switched off by name for the B run. The calls
# are replaced rather than the functions removed, so the B build is the same
# file with these properties unasserted.
NEW_CHECKS = """    bothEndsOnTheGridMeansBothEndsOnTheGrid();
    anUnusableGridBehavesLikeASixteenth();
    aNotePastTheFileLimitIsLeftWhereItIsEvenOffTheGrid();
    theOverlapPassAnswersForAnIndexItsBeforePictureLacks();
    everyPassComesBackInPlayingOrderIncludingItsTies();
    theFloorIsExactlyOneExportTick();
"""
NEW_CHECKS_OFF = """    (void) bothEndsOnTheGridMeansBothEndsOnTheGrid;
    (void) anUnusableGridBehavesLikeASixteenth;
    (void) aNotePastTheFileLimitIsLeftWhereItIsEvenOffTheGrid;
    (void) theOverlapPassAnswersForAnIndexItsBeforePictureLacks;
    (void) everyPassComesBackInPlayingOrderIncludingItsTies;
    (void) theFloorIsExactlyOneExportTick;
"""

# ---------------------------------------------------------------------------
# Anchors, quoted from the header so a drift in it shows up as a stale anchor
# rather than as a mutation that quietly does nothing.

PAIR_INDEX = "    const auto pairIndex = (index >= 0 ? index / 2 : -((-index + 1) / 2));"

OFFBEAT = "    return pairStart + swing * (step * 2.0);"

DOWNBEAT_GUARD = """    if ((index - pairIndex * 2) == 0)
        return pairStart;"""

SEARCH_SPAN = "    for (long long p = pairIndex - 1; p <= pairIndex + 1; ++p)"

FLOOR = "    const auto pairIndex = (long long) std::floor (beat / pair);"

TIE = "            if (bestDistance < 0.0 || distance < bestDistance)"

OVERFLOW_GUARD = """    if (! (std::abs (beat / pair) < kMaxPairIndex))
        return beat;"""

TOLERANCE = "    const double tolerance = clampedRange (o) * stepBeats (o) * 0.5;"

GATE_SENSE = """    return o.gate == Gate::include ? distance <= tolerance
                                   : distance > tolerance;"""

INTERPOLATION = "    return beat + strength * (target - beat);"

STRENGTH_ZERO = """    if (strength <= 0.0)
        return beat;"""

STEP_FALLBACK = """    if (! std::isfinite (o.grid) || o.grid <= 0.0)
        return 0.25;"""

SWING_CLAMP = "    return std::clamp (o.swing, kMinSwing, kMaxSwing);"

STRENGTH_NAN = """    if (! std::isfinite (o.strength))
        return 0.0;"""

MOVE_FLAGS = """    const bool moveStarts = (o.target != Target::ends);
    const bool moveEnds   = (o.target != Target::starts);"""

KEEP_LENGTH = "    const bool keepLength = o.preserveLength && preserveLengthApplies (o);"

HAS_WINDOW = "    const bool hasWindow = o.windowEnd > o.windowStart;"

HELD = """        if (hasWindow && newStart != oldStart
            && oldStart >= o.windowStart && oldStart < o.windowEnd
            && (newStart < o.windowStart || newStart >= o.windowEnd))"""

NEGATIVE_START = """        if (newStart < 0.0)
            newStart = 0.0;"""

NOTHING_MOVED = """        if (newStart == oldStart && newEnd == oldEnd)
            continue;"""

MIN_LENGTH = "        n.length = std::max (kMinLengthBeats, newLength);"

NAN_START = """        if (! std::isfinite (n.start))
        {
            n.start = 0.0;
            anyChanged = true;
        }"""

SORT_LONGEST = "        return a.note.length > b.note.length;"

SCAN_RUN = "        for (auto it = kept.rbegin(); it != kept.rend() && it->note.note == e.note.note; ++it)"

KEEP_AUDIBLE = "                if (e.note.length > it->note.length)"

TRIM = """            if (! overlappedBefore (before, it->index, e.index)
                && e.note.start - it->note.start >= kMinLengthBeats
                && it->note.start + it->note.length > e.note.start)"""

OVERLAP_HALF_OPEN = """    return first.start < second.start + second.length
        && second.start < first.start + first.length;"""

TOGETHER = "    return std::abs (before[a].start - before[b].start) < kMinLengthBeats;"

DIFFERS = """        const bool differs = e.index >= before.size()
                          || e.note.start != before[e.index].start
                          || e.note.length != before[e.index].length;"""


# ---- batch two: what batch one did not reach -------------------------------

AVID_CONVERSION = "    return 0.5 + percent / 600.0;"

PRESERVE_APPLIES = "    return o.target == Target::starts;"

RANGE_NAN = """    if (! std::isfinite (o.range))
        return 0.0;"""

STRENGTH_CLAMP = "    return std::clamp (o.strength, 0.0, 1.0);"

MIN_LENGTH_CONSTANT = "inline constexpr double kMinLengthBeats = 1.0 / (double) kMidiExportPpq;"

OVERLAP_BOUNDS = """    if (a >= before.size() || b >= before.size())
        return false;

    const auto& first = before[a];"""

TOGETHER_BOUNDS = """    if (a >= before.size() || b >= before.size())
        return false;

    return std::abs (before[a].start - before[b].start) < kMinLengthBeats;"""

TAKE_THE_PLACE = """                    it->note = e.note;
                    it->index = e.index;
                    it->trimmed = false;"""

PLAYING_ORDER = """    std::stable_sort (kept.begin(), kept.end(), [] (const Entry& a, const Entry& b)
    {
        if (a.note.start != b.note.start) return a.note.start < b.note.start;
        return a.note.note < b.note.note;
    });"""

COUNT_RESET = """    result.moved = 0;
    result.trimmed = 0;"""

BEFORE_PICTURE = "    const std::vector<TimebaseNote> before = notes;"

NOTHING_CHANGED = """    if (! anyChanged)
        return result;"""

LENGTH_REPAIR = """        if (! std::isfinite (n.length) || n.length <= 0.0)"""

MAX_BEATS_GUARD = """    if (! std::isfinite (beat) || std::abs (beat) > kMaxBeats)
        return beat;"""

GATE_ASKED_ABOUT = "    if (! passesGate (beat, target, o))"

HELD_COUNT = """            newStart = oldStart;
            ++result.held;"""

THE_EXCEPTION = """            if (e.note.start - it->note.start < kMinLengthBeats
                && (! drawnTogether || (oneOnsetNow && ! wasOneOnset)))"""

ONE_TICK = """    return midiTicksFromBeats (a, kMidiExportPpq) == midiTicksFromBeats (b, kMidiExportPpq);"""


# (name, what it breaks for a player, header, old, new)
MUTATIONS = [
    # ---- the grid itself -------------------------------------------------
    ('a swing percentage is read as a fraction of one step, not of the pair',
     'every swing setting is half the swing it says, so an edit and the groove disagree',
     'Quantise.h', OFFBEAT, "    return pairStart + swing * step;"),

    ('the swing fraction is measured from the offbeat rather than the pair start',
     'the offbeat lands past the following downbeat at any swing above a half',
     'Quantise.h', OFFBEAT, "    return pairStart + step + swing * (step * 2.0);"),

    ('the downbeats move with the swing too',
     'a swing setting is a timing error rather than a feel: the whole grid slides',
     'Quantise.h', DOWNBEAT_GUARD,
     """    if ((index - pairIndex * 2) == 0)
        return pairStart + (swing - 0.5) * step;"""),

    ('pairs are counted toward zero on the left of the origin',
     'the grid is a step out everywhere before the clip origin, where a dragged left edge puts it',
     'Quantise.h', PAIR_INDEX,
     "    const auto pairIndex = (index >= 0 ? index / 2 : -((-index) / 2));"),

    ('the pair index truncates toward zero rather than flooring',
     'the search looks at the wrong three pairs just left of the origin',
     'Quantise.h', FLOOR, "    const auto pairIndex = (long long) (beat / pair);"),

    ('the search looks at one pair rather than three',
     'a note in the first half of a pair is never offered the downbeat behind it, so it quantises forward',
     'Quantise.h', SEARCH_SPAN, "    for (long long p = pairIndex; p <= pairIndex; ++p)"),

    ('the search stops one pair short on the right',
     'a note just before a downbeat is never offered that downbeat',
     'Quantise.h', SEARCH_SPAN, "    for (long long p = pairIndex - 1; p <= pairIndex; ++p)"),

    ('a tie goes to the later grid point',
     'eighths on a quarter grid all quantise forward rather than back, which is half a pattern',
     'Quantise.h', TIE, "            if (bestDistance < 0.0 || distance <= bestDistance)"),

    ('the overflow guard on the pair count is dropped',
     'a note far out with a fine grid overflows the signed pair counter, which is undefined',
     'Quantise.h', OVERFLOW_GUARD, "    if (false)\n        return beat;"),

    # ---- strength --------------------------------------------------------
    ('strength is a percentage of the step rather than of the distance',
     'Ableton read literally: a half strength overshoots the grid instead of approaching it',
     'Quantise.h', INTERPOLATION,
     """    const double stepped = strength * stepBeats (o);
    return target > beat ? std::min (target, beat + stepped)
                         : std::max (target, beat - stepped);"""),

    ('strength is measured from the grid rather than from the note',
     'the control runs backwards: a low strength snaps hard and a high one does nothing',
     'Quantise.h', INTERPOLATION, "    return target + strength * (beat - target);"),

    ('a strength of nothing still rewrites the note',
     'a quantise that was asked to do nothing moves every note by a rounding error',
     'Quantise.h', STRENGTH_ZERO, "    if (false)\n        return beat;"),

    ('a strength that is not a number quantises fully',
     'a corrupt setting snaps a whole performance to the grid rather than leaving it alone',
     'Quantise.h', STRENGTH_NAN, """    if (! std::isfinite (o.strength))
        return 1.0;"""),

    # ---- the gate --------------------------------------------------------
    ('the gate window is a whole step either side rather than half',
     "Avid's quarter grid at 50 per cent catches a quarter note area, not an eighth",
     'Quantise.h', TOLERANCE,
     "    const double tolerance = clampedRange (o) * stepBeats (o);"),

    ('the two senses of the gate are swapped',
     'the notes that were already right are tidied and the stragglers are left',
     'Quantise.h', GATE_SENSE,
     """    return o.gate == Gate::include ? distance > tolerance
                                   : distance <= tolerance;"""),

    ('the gate boundary belongs to neither sense',
     'a note exactly on the edge of the window is refused by both settings',
     'Quantise.h', GATE_SENSE,
     """    return o.gate == Gate::include ? distance < tolerance
                                   : distance > tolerance;"""),

    ('an unusable grid divides by zero rather than falling back',
     'a grid of zero makes every position infinite or not a number',
     'Quantise.h', STEP_FALLBACK, "    if (false)\n        return 0.25;"),

    ('the swing clamp is dropped',
     'a swing of one puts the offbeat on the downbeat, so the nearest grid point is a coin toss',
     'Quantise.h', SWING_CLAMP, "    return o.swing;"),

    # ---- what moves ------------------------------------------------------
    ('both ends moving stops moving the start',
     'a both-ends quantise is an ends-only quantise wearing the wrong name',
     'Quantise.h', MOVE_FLAGS,
     """    const bool moveStarts = (o.target == Target::starts);
    const bool moveEnds   = (o.target != Target::starts);"""),

    ('both ends moving stops moving the end',
     'a both-ends quantise leaves every note off ragged and reports success',
     'Quantise.h', MOVE_FLAGS,
     """    const bool moveStarts = (o.target != Target::ends);
    const bool moveEnds   = (o.target == Target::ends);"""),

    ('preserve length is honoured where it contradicts itself',
     "Avid's refused combination is silently resolved one way, so the dialog lies",
     'Quantise.h', KEEP_LENGTH, "    const bool keepLength = o.preserveLength;"),

    # ---- the clip window -------------------------------------------------
    ('a note already outside the window is protected too',
     'a hidden note is pinned where it was played instead of being tidied with the rest',
     'Quantise.h', HELD,
     """        if (hasWindow && newStart != oldStart
            && (newStart < o.windowStart || newStart >= o.windowEnd))"""),

    ('the back edge of the window is inclusive',
     'a note quantised exactly onto the clip end is kept there, in the pattern and silent',
     'Quantise.h', HELD,
     """        if (hasWindow && newStart != oldStart
            && oldStart >= o.windowStart && oldStart < o.windowEnd
            && (newStart < o.windowStart || newStart > o.windowEnd))"""),

    ('the front edge of the window is not checked',
     'a note quantised to before a dragged left edge falls out of the clip and is silent',
     'Quantise.h', HELD,
     """        if (hasWindow && newStart != oldStart
            && oldStart >= o.windowStart && oldStart < o.windowEnd
            && (newStart >= o.windowEnd))"""),

    ('a degenerate window counts as a window',
     'a caller that gave no window gets every note held at zero beats',
     'Quantise.h', HAS_WINDOW, "    const bool hasWindow = o.windowEnd >= o.windowStart;"),

    ('a note may be quantised to before the pattern starts',
     'a note at a negative beat, which nothing plays and nothing draws',
     'Quantise.h', NEGATIVE_START, "        if (false)\n            newStart = 0.0;"),

    # ---- the repairs and the floors --------------------------------------
    ('a note may come out with no length',
     'a note on and a note off at the same tick, which some studios draw and none play',
     'Quantise.h', MIN_LENGTH, "        n.length = newLength;"),

    ('a note at a position that is not a number is left as one',
     'the overlap sort compares against a NaN, so its ordering is not an ordering',
     'Quantise.h', NAN_START, "        if (false)\n        {\n            n.start = 0.0;\n            anyChanged = true;\n        }"),

    ('a pass that moved nothing still rewrites every length',
     'a quantise at strength zero is not bit for bit, so two patterns that should match do not',
     'Quantise.h', NOTHING_MOVED, "        if (false)\n            continue;"),

    # ---- the overlap pass ------------------------------------------------
    ('of two notes on one point the earlier is kept rather than the louder',
     'a sub-tick artefact deletes the two beat bass note it was struck in front of',
     'Quantise.h', KEEP_AUDIBLE, "                if (false)"),

    ('of two notes on one point the later is always kept',
     'the longer note is thrown away whenever the shorter one was played second',
     'Quantise.h', KEEP_AUDIBLE, "                if (true)"),

    ('two notes beginning together are not sorted longest first',
     'which of an exactly simultaneous pair survives is whichever was drawn first',
     'Quantise.h', SORT_LONGEST, "        return a.note.length < b.note.length;"),

    ('only the last note of a pitch is compared',
     'an inherited overlap sitting between two notes this pass collided hides the collision',
     'Quantise.h', SCAN_RUN,
     "        for (auto it = kept.rbegin(); it != kept.rend() && it == kept.rbegin(); ++it)"),

    ('the exception for a pair the player struck together is dropped',
     "a flam somebody drew loses one of its two notes to a pass that did not move it",
     'Quantise.h', THE_EXCEPTION,
     "            if (e.note.start - it->note.start < kMinLengthBeats)"),

    ('an overlap the pass did not create is trimmed anyway',
     'a re-struck piano note loses its tail to a pass that was asked about something else',
     'Quantise.h', TRIM,
     """            if (e.note.start - it->note.start >= kMinLengthBeats
                && it->note.start + it->note.length > e.note.start)"""),

    ('a trim may leave less than a tick',
     'a drawn flam is trimmed down to a note nothing plays',
     'Quantise.h', TRIM,
     """            if (! overlappedBefore (before, it->index, e.index)
                && it->note.start + it->note.length > e.note.start)"""),

    ('an overlap test counts two notes that merely abut',
     'a legato run reads as pre-existing overlap, so nothing in it is ever resolved',
     'Quantise.h', OVERLAP_HALF_OPEN,
     """    return first.start <= second.start + second.length
        && second.start <= first.start + first.length;"""),

    ('struck together is measured to a wider window than a tick',
     'two notes a thirty-second apart count as one strike, so one of them is lost',
     'Quantise.h', TOGETHER,
     "    return std::abs (before[a].start - before[b].start) < kMinLengthBeats * 64.0;"),

    ('a change of length alone is not counted as a move',
     'the roll reports no work on a pattern it trimmed, so nobody knows a tail went',
     'Quantise.h', DIFFERS,
     """        const bool differs = e.index >= before.size()
                          || e.note.start != before[e.index].start;"""),

    # ---- batch two -------------------------------------------------------
    ('the Avid swing conversion is off by the factor it exists to get right',
     "a swing number read off a Pro Tools dialog comes across four times too strong",
     'Quantise.h', AVID_CONVERSION, "    return 0.5 + percent / 150.0;"),

    ('the Avid swing conversion forgets that straight is a half',
     'nought per cent on the published scale converts to the bottom of the clamp rather than to straight',
     'Quantise.h', AVID_CONVERSION, "    return percent / 600.0;"),

    ('preserve length is offered for an ends only quantise as well',
     "a control the dialog should grey out is live, and Avid's rule is only half followed",
     'Quantise.h', PRESERVE_APPLIES, "    return o.target != Target::both;"),

    ('a gate range that is not a number opens the window fully',
     'a corrupt range turns Exclude Within into a pass that moves nothing',
     'Quantise.h', RANGE_NAN, """    if (! std::isfinite (o.range))
        return 1.0;"""),

    ('the strength clamp lets a setting past one through',
     'a strength above full overshoots the grid, which is not a quantiser',
     'Quantise.h', STRENGTH_CLAMP, "    return o.strength;"),

    ('the shortest allowed note is half an export tick',
     'a note the export cannot describe, so a bounce loses it',
     'Quantise.h', MIN_LENGTH_CONSTANT,
     "inline constexpr double kMinLengthBeats = 0.5 / (double) kMidiExportPpq;"),

    ('the overlap test reads the before picture out of range',
     'a caller passing a shorter before picture reads past the end of a vector',
     'Quantise.h', OVERLAP_BOUNDS, """    const auto& first = before[a];"""),

    ('the struck together test reads the before picture out of range',
     'the same read, on the path that decides whether a flam is left alone',
     'Quantise.h', TOGETHER_BOUNDS,
     "    return std::abs (before[a].start - before[b].start) < kMinLengthBeats;"),

    ('the note that takes the place of a dropped one keeps the dropped one index',
     'the counts are compared against the wrong note, so a move is reported as a stay',
     'Quantise.h', TAKE_THE_PLACE, """                    it->note = e.note;
                    it->trimmed = false;"""),

    ('the trim flag is not cleared when a note is replaced',
     'nothing, by the argument in the comment above it: a no-op kept for symmetry',
     'Quantise.h', TAKE_THE_PLACE, """                    it->note = e.note;
                    it->index = e.index;"""),

    ('the notes are not put back into playing order',
     'the roll and the file get a pattern sorted by pitch, so everything after the edit reads it wrongly',
     'Quantise.h', PLAYING_ORDER, "    (void) 0;"),

    ('playing order breaks its ties by nothing',
     'two notes struck together come back in an order that depends on the pitch sort before it',
     'Quantise.h', PLAYING_ORDER, """    std::stable_sort (kept.begin(), kept.end(), [] (const Entry& a, const Entry& b)
    {
        return a.note.start < b.note.start;
    });"""),

    ('the counts are not reset before they are recounted',
     'a move is counted twice, so the roll reports more work than it did',
     'Quantise.h', COUNT_RESET, "    (void) 0;"),

    ('the before picture is taken after the notes have been moved',
     'the pass compares the pattern against itself, so it resolves nothing and reports nothing',
     'Quantise.h', BEFORE_PICTURE, "    const std::vector<TimebaseNote> before;"),

    ('a pass that changed nothing still runs the overlap pass',
     'a quantise that moved no note still reorders the pattern and can trim it',
     'Quantise.h', NOTHING_CHANGED, "    if (false)\n        return result;"),

    ('a note of no length is left at no length',
     'a note on and a note off at the same tick goes into the pass and out of it',
     'Quantise.h', LENGTH_REPAIR, "        if (! std::isfinite (n.length) || n.length < 0.0)"),

    ('the cap on how far out a note may be is dropped',
     'a note past what a file could hold overflows the pair counter, which is undefined',
     'Quantise.h', MAX_BEATS_GUARD, """    if (! std::isfinite (beat))
        return beat;"""),

    ('the gate is asked about the grid point rather than about the note',
     'every note passes Include Within and none passes Exclude Within, so the gate does nothing',
     'Quantise.h', GATE_ASKED_ABOUT, "    if (! passesGate (target, target, o))"),

    ('a note held inside its clip is not counted as held',
     'the roll reports nothing where it should say a note was kept off the grid to stay audible',
     'Quantise.h', HELD_COUNT, "            newStart = oldStart;"),

    # ---- batch three: the fault this audit found, re-broken on purpose ----
    ('the exception for a drawn pair is restored as it shipped',
     'a flam the pass puts on one tick keeps both strikes, and the bounce loses one of them',
     'Quantise.h', THE_EXCEPTION,
     """            if (e.note.start - it->note.start < kMinLengthBeats
                && ! drawnTogether)"""),

    ('a pair the pass has newly put on one tick is resolved only if it also overlaps now',
     'the same loss, on the pair that lands on one tick without overlapping',
     'Quantise.h', THE_EXCEPTION,
     """            if (e.note.start - it->note.start < kMinLengthBeats
                && (! drawnTogether || (oneOnsetNow && ! wasOneOnset
                                        && ! overlappedBefore (before, it->index, e.index))))"""),

    ('one onset to the file is measured in beats rather than in ticks',
     'the window that was wrong before is wrong again, under a new name',
     'Quantise.h', ONE_TICK, "    return std::abs (a - b) < kMinLengthBeats;"),

    ('the before picture is not asked whether the pair was already one onset',
     'a flam the file already held as one note loses a strike to a pass that did not move it',
     'Quantise.h', THE_EXCEPTION,
     """            if (e.note.start - it->note.start < kMinLengthBeats
                && (! drawnTogether || oneOnsetNow))"""),
]

EXPECTED_SURVIVORS = {
    'the strength clamp lets a setting past one through':
        "a genuine no-op, and an exact argument rather than a measurement. "
        "`place` returns the beat for any strength at or below zero and the "
        "grid point for any strength at or above one, so only a strength "
        "strictly between the two ever reaches the interpolation, and the "
        "clamp is the identity there. A strength that is not a number is "
        "answered before it. The clamp is kept because it states the range the "
        "published definitions give, 0 to 100 per cent, at the point the value "
        "is read.",

    'the trim flag is not cleared when a note is replaced':
        "a genuine no-op, and the header says so at the line itself: a trim of "
        "the note being replaced would need another note at least a tick after "
        "it and processed before this one, and the entries are in ascending "
        "order of start, so nothing reaching here has been trimmed. Kept "
        "because it would be true of the note being put in hand if it ever "
        "could.",

    'playing order breaks its ties by nothing':
        "a genuine no-op, resting on the sort before it. The entries are "
        "sorted by pitch, then start, then length, and the final sort by start "
        "is stable, so two notes sharing an onset are already in ascending "
        "order of pitch when the tiebreak is asked. The tiebreak is kept "
        "because the property is now asserted by "
        "everyPassComesBackInPlayingOrderIncludingItsTies rather than left to "
        "that accident, and a change to either sort would need it.",

    'the pair index truncates toward zero rather than flooring':
        "a genuine no-op, measured rather than argued. Only two pairs can hold "
        "the point nearest a beat: the pair the beat falls in and the one after "
        "it, because the pair before it ends at a point the beat is further "
        "from. Flooring searches that pair minus one to plus one and truncating "
        "toward zero searches it to plus two, so on the left of the origin the "
        "window shifts by one pair and still contains both pairs that matter. "
        "Both enumerate in ascending position order, so the tie also lands the "
        "same way. 0 of 2940000 positions differed across seven steps and seven "
        "swings, half of them negative.",

    'a strength of nothing still rewrites the note':
        "a genuine no-op. `strength * (target - beat)` with a strength of zero "
        "is exactly zero for every finite target, and `nearestGridBeat` returns "
        "a finite point for every finite beat it accepts, including a grid of "
        "DBL_MAX where the pair starts either side overflow: the point at the "
        "origin is always among the six candidates and is finite. 0 of 4320000 "
        "cases differed, over twelve grids including DBL_MAX, zero, negative "
        "and not-a-number, six swings and all three gates, with a negative zero "
        "strength checked separately. The guard is kept because it makes the "
        "published endpoint plain at the point it is promised, which is what "
        "Apple, Steinberg and Avid all state, rather than leaving it to be "
        "re-derived from the behaviour of a multiplication.",

    'a degenerate window counts as a window':
        "a genuine no-op. `hasWindow` is read in one place, and the test there "
        "needs the note to be inside the window as well, `oldStart >= "
        "windowStart && oldStart < windowEnd`, which is empty for every window "
        "whose end does not exceed its start. So an empty or reversed window "
        "admits no note whether it counts as a window or not: 0 notes held over "
        "200000 passes with empty and reversed windows, across every target, "
        "seven grids, five strengths and three swings.",
}


def build_and_run(source_dir, tests_dir, work, tag):
    """Compiles and runs the test against `source_dir`. Returns (status,
    detail), where status is one of NO BUILD, CAUGHT, CLEAN."""
    env = dict(os.environ)
    env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
    env["UBSAN_OPTIONS"] = "print_stacktrace=1"

    binary = os.path.join(work, "QuantiseTest-" + tag)

    compiled = subprocess.run(
        [os.environ.get("CXX", "g++")] + FLAGS
        + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
           "-I", source_dir,
           "-o", binary, os.path.join(tests_dir, TEST)],
        capture_output=True, text=True)

    if compiled.returncode != 0:
        return ("NO BUILD", (compiled.stderr.strip().splitlines() or [""])[-1])

    try:
        ran = subprocess.run([binary], capture_output=True, text=True,
                             timeout=1800, env=env)
    except subprocess.TimeoutExpired:
        return ("CAUGHT", "did not finish")

    if ran.returncode != 0:
        lines = [l for l in ran.stdout.splitlines() if "FAIL" in l]
        return ("CAUGHT", lines[0].strip() if lines else "exited %d" % ran.returncode)

    return ("CLEAN", "")


def tests_without_the_new_checks(work):
    """A copy of Tests/ with this audit's new checks switched off, for the B
    run. Written once and shared, because nothing mutates it."""
    tests = os.path.join(work, "Tests")
    shutil.copytree(os.path.join(ROOT, "Tests"), tests)

    path = os.path.join(tests, TEST)
    text = open(path).read()
    if text.count(NEW_CHECKS) != 1:
        return None
    open(path, "w").write(text.replace(NEW_CHECKS, NEW_CHECKS_OFF, 1))
    return tests


def run_one(args):
    index, without = args
    name, breaks, header, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # The whole of Source is copied and the mutation applied in the copy,
        # rather than putting one mutated header on an include path ahead of
        # the real tree: a quoted include resolves against the directory of the
        # file doing the including before it looks at any -I path.
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, header)
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR", "",
                    "the text to mutate appears %d times in %s" % (text.count(old), header))

        open(path, "w").write(text.replace(old, new, 1))

        full, detail = build_and_run(source, os.path.join(ROOT, "Tests"), work, "full")
        if full == "NO BUILD":
            return (index, name, breaks, "NO BUILD", "", detail)

        reach = ""
        if without is not None:
            bare, _ = build_and_run(source, without, work, "bare")
            reach = "BOTH" if bare == "CAUGHT" else "NEW"

        if full == "CLEAN":
            return (index, name, breaks, "SURVIVED", "", "")

        return (index, name, breaks, "CAUGHT", reach, detail)


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    holder = tempfile.mkdtemp()
    try:
        without = tests_without_the_new_checks(holder)
        if without is None:
            # Before this audit's checks exist there is nothing to switch off,
            # so the A/B column is left blank rather than being invented.
            without = None

        runs = [("as it stands", os.path.join(ROOT, "Tests"))]
        if without is not None:
            runs.append(("with the new checks off", without))

        for tag, tests in runs:
            with tempfile.TemporaryDirectory() as work:
                status, detail = build_and_run(os.path.join(ROOT, "Source"), tests, work, "base")
                if status != "CLEAN":
                    print("the unmutated tree is already %s %s: %s" % (status, tag, detail))
                    print("nothing below would mean anything until that is fixed.")
                    return 1

        results = []
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            for result in pool.map(run_one, [(i, without) for i in wanted]):
                results.append(result)
                index, name, breaks, verdict, reach, detail = result
                print("%-10s %-5s %2d  %-64s  %s" % (verdict, reach, index, name, detail))
                sys.stdout.flush()
    finally:
        shutil.rmtree(holder, ignore_errors=True)

    caught = [r for r in results if r[3] == "CAUGHT"]
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]
    only_new = [r for r in caught if r[4] == "NEW"]

    print()
    print("%d mutations: %d caught by the tests, %d would not compile, %d survived, "
          "%d anchors stale" % (len(results), len(caught), nobuild, len(survived), len(anchor)))
    if only_new:
        print("%d of the %d were caught only with this audit's new checks switched on."
              % (len(only_new), len(caught)))
        for r in only_new:
            print("  closed by the new checks  %2d  %s" % (r[0], r[1]))

    for r in survived:
        if r[1] in EXPECTED_SURVIVORS:
            print("  expected survivor    %2d  %s" % (r[0], r[1]))
            print("                           because %s" % EXPECTED_SURVIVORS[r[1]])
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (r[0], r[1], r[2]))

    unexpected = [r for r in survived if r[1] not in EXPECTED_SURVIVORS]
    return 1 if (unexpected or anchor) else 0


if __name__ == "__main__":
    sys.exit(main())
