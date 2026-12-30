#!/usr/bin/env python3
"""
Mutation testing for Source/HoldPedal.h against Tests/HoldPedalTest.cpp.

Kept because PR #87 reported a mutation run and did not keep it, so until now
the score could not be rechecked and the four gaps it says it closed could not
be shown still closed. The header is reached by the engine on every note, every
release and every transport event, and what goes wrong in it is a note that
never stops or a note cut off while a foot is still down.

Each mutation is one deliberate, individually plausible mistake: the kind of
thing somebody could write believing it, aimed at the places the header's own
comments argue hardest about, because those are the places somebody will one
day read as redundant and simplify:

    "a release forgets a pedalled note"     the original fault. The engine
        clears a key the moment it sends a note off for it, which the
        specification says is exactly when it must not
    "the lift puts the pedal back down"     the obvious repair for a latched
        note off, which is specified to re-catch every note a piano has just
        released and release nothing
    "the trailing setPedal dropped"         the header says this call, and not
        the `! liftPedal` term above it, is what makes the lift path correct
    "a wrap sends the note off again"       one message per finished note at
        every loop wrap, for as long as the foot stays down

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, including -D_GLIBCXX_ASSERTIONS and float-cast-overflow.
That is not a detail: six of the mutations below are a bounds guard removed or
moved by one, and all six are an out of bounds read or write of a plain array
rather than a wrong answer. `live`, `clip` and `down` are rows the engine owns,
so in the test they are arrays inside the test's own objects, which is exactly
the shape CLAUDE.md records as having fooled an audit here: a read one past the
end of a member array lands inside the next member and address sanitizer has
nothing to say about it. _GLIBCXX_ASSERTIONS is what sees those.

A mutation whose anchor text no longer appears exactly once in the header is
reported as a stale ANCHOR and fails the run. It is not counted as a survivor.
An unmutated file compiles clean and passes, which a harness with a stale
anchor prints as SURVIVED: the strongest possible result, from no mutation at
all.

    python3 Research/hold-pedal-mutations.py          all of them
    python3 Research/hold-pedal-mutations.py 4 9      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "HoldPedal.h")
TEST = os.path.join(ROOT, "Tests", "HoldPedalTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined,float-cast-overflow",
    "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

# Pulled out because several mutations share them and they are long.
CLEAR_LATCHED = """        for (int note = 0; note < kNotes; ++note)
        {
            if (c.live[note] == latched)
                c.live[note] = silent;

            if (c.clip != nullptr && c.clip[note] == latched)
                c.clip[note] = silent;
        }"""

NEEDED = """    int needed = (liftPedal ? 1 : 0) + (backstop ? 1 : 0);"""

OFF_AND_RECORD = """            out[count++] = { (unsigned char) (0x80 | channel), (unsigned char) note, 0 };
            keys[note] = stillDown ? latched : silent;"""

TRAILING_LIFT = """    if (liftPedal)
        setPedal (c, 0);"""

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- isDown: the receiver's half of the threshold ----------------------

    ("the threshold is off by one above",
     "64 read as a pedal that is up, which is the lowest value a receiver must read as down",
     "    return (value & 0x7f) >= kOnFrom;",
     "    return (value & 0x7f) > kOnFrom;"),

    ("the threshold is off by one below",
     "63 read as a pedal that is down, which is the highest value a receiver must read as up",
     "    return (value & 0x7f) >= kOnFrom;",
     "    return (value & 0x7f) >= kOnFrom - 1;"),

    ("the threshold is inverted",
     "every pedal press read as a lift and every lift as a press",
     "    return (value & 0x7f) >= kOnFrom;",
     "    return (value & 0x7f) < kOnFrom;"),

    ("the seven bit mask is dropped",
     "a raw byte with the high bit set answering differently from what the wire would have given",
     "    return (value & 0x7f) >= kOnFrom;",
     "    return value >= kOnFrom;"),

    ("only 127 is down",
     "the transmitter's sentence applied to a receiver, which is the confusion the header's threshold section is about",
     "    return (value & 0x7f) >= kOnFrom;",
     "    return (value & 0x7f) == 127;"),

    # ---- isSounding: the distinction the header exists to make --------------

    ("a latched key is not sounding",
     "the whole point of the header undone: the engine back to believing a pedalled note has stopped",
     "    return key != silent;",
     "    return key == sounding;"),

    ("every key is sounding",
     "a silent key reported audible, so a release writes a note off for all 128",
     "    return key != silent;",
     "    return true;"),

    # ---- needsNoteOff: which keys a release writes an off for ---------------

    ("a wrap sends the note off again",
     "the redundant off the header measures at five per wrap on a five note pattern, repeating for as long as the foot is down",
     "    return pedalComingUp ? isSounding (key) : key == sounding;",
     "    return isSounding (key);"),

    ("a lift skips what it already told to stop",
     "the belt over braces off dropped, so a receiver that drops a deferred release keeps the note",
     "    return pedalComingUp ? isSounding (key) : key == sounding;",
     "    return key == sounding;"),

    ("the two answers are swapped",
     "the wrap sending the redundant off and the lift skipping the one that matters",
     "    return pedalComingUp ? isSounding (key) : key == sounding;",
     "    return pedalComingUp ? key == sounding : isSounding (key);"),

    ("only a latched key gets an off",
     "a key that is plainly sounding getting nothing at a stop",
     "    return pedalComingUp ? isSounding (key) : key == sounding;",
     "    return key == latched;"),

    # ---- noteOn: what a retrigger under the pedal means ---------------------

    ("a retrigger keeps its latch",
     "the release a replayed note was owed still waiting, so the next lift cuts off a note struck after it",
     "        keys[note] = sounding;",
     "        keys[note] = keys[note] == latched ? latched : sounding;"),

    ("a note on is ignored for a key already down",
     "the same thing by another door: a key struck twice stays whatever it was",
     "        keys[note] = sounding;",
     "        keys[note] = keys[note] == silent ? sounding : keys[note];"),

    ("noteOn's bounds guard is dropped",
     "a write past the end of a 128 byte row, which is a memory fault and not a wrong answer",
     "    if (keys != nullptr && (unsigned) note < (unsigned) kNotes)\n        keys[note] = sounding;",
     "    if (keys != nullptr)\n        keys[note] = sounding;"),

    ("noteOn's bound is off by one",
     "note 128 accepted, one past the end of the row",
     "    if (keys != nullptr && (unsigned) note < (unsigned) kNotes)",
     "    if (keys != nullptr && (unsigned) note <= (unsigned) kNotes)"),

    # ---- noteOff: the normative sentence at the top of the file -------------

    ("a release forgets a pedalled note",
     "the original fault, exactly: the key cleared the moment an off is sent for it",
     "    keys[note] = pedalDown ? latched : silent;",
     "    keys[note] = silent;"),

    ("every release latches",
     "a note off with the pedal up leaving the key latched, so nothing ever clears it",
     "    keys[note] = pedalDown ? latched : silent;",
     "    keys[note] = latched;"),

    ("the pedal is read backwards",
     "deferring when the pedal is up and acting when it is down",
     "    keys[note] = pedalDown ? latched : silent;",
     "    keys[note] = pedalDown ? silent : latched;"),

    ("a note off for a silent key latches it",
     "the guard dropped, so an off nobody owed invents a key the model thinks is sounding",
     "    if (keys[note] == silent)\n        return;",
     ""),

    ("noteOff's bounds guard is dropped",
     "a read and a write past the end of a 128 byte row",
     "    if (keys == nullptr || (unsigned) note >= (unsigned) kNotes)\n        return;",
     "    if (keys == nullptr)\n        return;"),

    # ---- setPedal: what a lift releases -------------------------------------

    ("the pedal byte is inverted",
     "the model's own record of the pedal the wrong way round",
     "    *c.down = nowDown ? (unsigned char) 1 : (unsigned char) 0;",
     "    *c.down = nowDown ? (unsigned char) 0 : (unsigned char) 1;"),

    ("a lift releases nothing",
     "the latched keys left latched after the foot comes up, so they are never cleared at all",
     CLEAR_LATCHED,
     ""),

    ("a press releases instead of a lift",
     "the condition inverted: pressing the pedal clears what it should be catching",
     "    if (! nowDown)\n    {\n" + CLEAR_LATCHED,
     "    if (nowDown)\n    {\n" + CLEAR_LATCHED),

    ("a lift silences the keys still held",
     "a sounding key cleared along with the latched ones, so the engine forgets notes the player has not let go of",
     "            if (c.live[note] == latched)\n                c.live[note] = silent;",
     "            if (c.live[note] != silent)\n                c.live[note] = silent;"),

    ("a lift leaves the arrangement latched",
     "only the player's row released, so the clip notes a pedal on channel 1 caught are held for ever",
     "            if (c.clip != nullptr && c.clip[note] == latched)\n                c.clip[note] = silent;",
     ""),

    ("setPedal's loop runs one past the row",
     "a read and a write of byte 128 of a 128 byte row, on both rows",
     "        for (int note = 0; note < kNotes; ++note)\n        {\n            if (c.live[note] == latched)",
     "        for (int note = 0; note <= kNotes; ++note)\n        {\n            if (c.live[note] == latched)"),

    ("setPedal reports the wrong position",
     "the answer returned to the caller inverted while the byte it writes stays right",
     "    return nowDown;",
     "    return ! nowDown;"),

    # ---- receive: what arrives from the wire --------------------------------

    ("a note on at velocity nought is a note on",
     "the release a lot of hardware sends read as a key being struck, so the note never stops",
     "        if ((data[2] & 0x7f) != 0)",
     "        if (true)"),

    ("a note on at velocity nought is only a note off",
     "the other way round: every note on read as a release",
     "        if ((data[2] & 0x7f) != 0)",
     "        if (false)"),

    ("the channel nibble is not stripped",
     "the status compared whole, so nothing on MIDI channels 2 to 16 is tracked at all",
     "    const int status = data[0] & 0xf0;",
     "    const int status = data[0];"),

    ("a two byte message is read",
     "data[1] read from a one byte message, which is a read past the end of the buffer",
     "    if (! c.valid() || data == nullptr || numBytes < 2)",
     "    if (! c.valid() || data == nullptr || numBytes < 1)"),

    ("a controller with no value byte is read",
     "data[2] read from a two byte controller message, and a pedal nobody lifted lifted",
     "    if (status != 0xb0 || numBytes < 3)",
     "    if (status != 0xb0)"),

    ("Reset All Controllers carries its value to the pedal",
     "controller 121 with a value of 127 pressing the pedal, where the specification says its reset value is nothing",
     "        setPedal (c, first == kController ? value : 0);",
     "        setPedal (c, value);"),

    ("Reset All Controllers is ignored",
     "a control surface resetting the device while the model goes on believing the pedal is down",
     "    if (first == kController || first == kResetAllControllers)",
     "    if (first == kController)"),

    ("All Notes Off from the wire clears the rows",
     "the tidying the header refuses: a plugin that ignored the message is left with a note no later stop sends an off for",
     "    const int value = data[2] & 0x7f;",
     """    if (first == kAllNotesOff)
    {
        for (int note = 0; note < kNotes; ++note)
        {
            c.live[note] = silent;
            if (c.clip != nullptr)
                c.clip[note] = silent;
        }
        return;
    }

    const int value = data[2] & 0x7f;"""),

    # ---- releaseSequence: the order, the room and the record ----------------

    ("the lift puts the pedal back down",
     "the repair the header's NEVER PUT THE PEDAL BACK DOWN section is about, which re-catches every note a piano just released",
     "        out[count++] = { (unsigned char) (0xb0 | channel), (unsigned char) kController, 0 };",
     """        out[count++] = { (unsigned char) (0xb0 | channel), (unsigned char) kController, 0 };

        if (c.pedalDown())
            out[count++] = { (unsigned char) (0xb0 | channel), (unsigned char) kController, 127 };"""),

    ("the trailing setPedal is dropped as redundant",
     "the call the header says makes the lift path correct, read as the `! liftPedal` term's duplicate and removed",
     TRAILING_LIFT,
     ""),

    ("the `! liftPedal` term is dropped",
     "nothing, if the header's own claim about it is true: the trailing setPedal is what handles a lift",
     "    const bool stillDown = c.pedalDown() && ! liftPedal;",
     "    const bool stillDown = c.pedalDown();"),

    ("a wrap records its keys as silent",
     "the offs written and the keys forgotten while the pedal still holds them, which is the original fault inside the release",
     OFF_AND_RECORD,
     """            out[count++] = { (unsigned char) (0x80 | channel), (unsigned char) note, 0 };
            keys[note] = silent;"""),

    ("a lift records its keys as latched",
     "nothing released in the model after the foot came up",
     OFF_AND_RECORD,
     """            out[count++] = { (unsigned char) (0x80 | channel), (unsigned char) note, 0 };
            keys[note] = latched;"""),

    ("the backstop goes out before the note offs",
     "All Notes Off ahead of the individual offs, which is the order the specification's own advice reverses",
     """    if (backstop)
        out[count++] = { (unsigned char) (0xb0 | channel), (unsigned char) kAllNotesOff, 0 };""",
     ""),

    ("the pedal lift goes out after the note offs",
     "every off written behind a pedal that is still down, so the receiver latches all of them",
     """    if (liftPedal)
        out[count++] = { (unsigned char) (0xb0 | channel), (unsigned char) kController, 0 };""",
     ""),

    ("a release that exactly fits is refused",
     "the worst case refused, which with the engine's own buffer is every note off on the channel dropped",
     "    if (needed > capacity)",
     "    if (needed >= capacity)"),

    ("the refusal is dropped",
     "a release written past the end of the caller's buffer",
     "    if (needed > capacity)\n        return -1;",
     ""),

    ("the backstop is not counted",
     "the room counted one short of the room used, so the worst case writes one past the end",
     NEEDED,
     "    int needed = (liftPedal ? 1 : 0);"),

    ("the pedal lift is not counted",
     "the same off by one from the other end",
     NEEDED,
     "    int needed = (backstop ? 1 : 0);"),

    ("both rows are the player's",
     "the arrangement's keys never released and the player's released twice",
     "    unsigned char* const selected[2] { rows.clip ? c.clip : nullptr,\n                                       rows.live ? c.live : nullptr };",
     "    unsigned char* const selected[2] { rows.clip ? c.live : nullptr,\n                                       rows.live ? c.live : nullptr };"),

    ("the row selection is swapped",
     "asking for the player's keys and getting the arrangement's",
     "    unsigned char* const selected[2] { rows.clip ? c.clip : nullptr,\n                                       rows.live ? c.live : nullptr };",
     "    unsigned char* const selected[2] { rows.live ? c.clip : nullptr,\n                                       rows.clip ? c.live : nullptr };"),

    ("the MIDI channel is not zero based",
     "every message sent one channel up from the one asked for, and channel 16 wrapping to 1",
     "    const unsigned char channel = (unsigned char) ((midiChannel - 1) & 0x0f);",
     "    const unsigned char channel = (unsigned char) (midiChannel & 0x0f);"),

    ("the count returned is the room counted",
     "the two figures assumed equal, which they are until a key changes under the loop",
     "    return count;",
     "    return needed;"),

    ("the release's counting loop runs one past the row",
     "the room counted against a key in the next MIDI channel's row, so the count and the write disagree",
     """    for (auto* keys : selected)
        if (keys != nullptr)
            for (int note = 0; note < kNotes; ++note)
                if (needsNoteOff (keys[note], liftPedal))
                    ++needed;""",
     """    for (auto* keys : selected)
        if (keys != nullptr)
            for (int note = 0; note <= kNotes; ++note)
                if (needsNoteOff (keys[note], liftPedal))
                    ++needed;"""),

    ("the release's writing loop runs one past the row",
     "a note off emitted for note 128, and a key in the neighbouring row recorded as released",
     """        for (int note = 0; note < kNotes; ++note)
        {
            if (! needsNoteOff (keys[note], liftPedal))
                continue;""",
     """        for (int note = 0; note <= kNotes; ++note)
        {
            if (! needsNoteOff (keys[note], liftPedal))
                continue;"""),

    ("an unusable channel is a refusal",
     "nothing to send answered as a release that was refused, which a caller reads as every note off dropped",
     "    if (! c.valid() || out == nullptr)\n        return 0;",
     "    if (! c.valid() || out == nullptr)\n        return -1;"),
]

# A survivor that is a genuine no-op rather than a gap, with the reason. Named
# here so the run fails if one of them is ever caught, which would mean the
# reason has stopped being true.
EXPECTED_SURVIVORS = {
    "the count returned is the room counted":
        "a genuine no-op, and the test already contains the check that makes it one. "
        "`theRoomCountedIsTheRoomUsed` asserts the two figures are equal over 60000 "
        "releases, and they are equal in every reachable state for a structural reason: "
        "both loops walk the same rows in the same order under the same `needsNoteOff` "
        "call, and the only thing the writing loop changes is the key it has just "
        "written for. The two rows are never the same array, so neither loop can see "
        "the other's writes. So no input can separate them, and a check that caught this "
        "would have to be a check on which expression was written rather than on what it "
        "answers. Kept as a mutation because the equality is an invariant somebody could "
        "break later by putting a second condition on one loop and not the other, and "
        "then this entry turns into a NO LONGER A SURVIVOR line instead of silence.",

    "the `! liftPedal` term is dropped":
        "the header says so itself and this is the mutation that proves it: on a lift "
        "the trailing setPedal (c, 0) turns every remaining latched key back to silent, "
        "so stillDown only ever differs on a path where nothing reads it. Kept as a "
        "mutation because the claim is load bearing: it is the reason the NEXT reader is "
        "told to remove this term and not the setPedal call.",
}


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        include = os.path.join(work, "include")
        os.makedirs(include)

        source = open(HEADER).read()

        if source.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times" % source.count(old))

        mutated = source.replace(old, new, 1)

        # A mutation that changes nothing is a broken mutation, not an uncaught
        # one. See the note at the top of this file.
        if mutated == source:
            return (index, name, breaks, "ANCHOR", "the replacement is identical")

        open(os.path.join(include, "HoldPedal.h"), "w").write(mutated)

        # The mutated header first, the real Source second, so everything else
        # the test includes is the real thing.
        binary = os.path.join(work, "mutant")
        compile_result = subprocess.run(
            [os.environ.get("CXX", "g++")] + FLAGS
            + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
               "-I", include, "-I", os.path.join(ROOT, "Source"),
               "-o", binary, TEST],
            capture_output=True, text=True)

        if compile_result.returncode != 0:
            # A mutation that will not compile is caught, in the sense that it
            # could never ship, but it is recorded separately because the test
            # is not what noticed.
            last = compile_result.stderr.strip().splitlines()[-1:] or [""]
            return (index, name, breaks, "NO BUILD", last[0])

        env = dict(os.environ)
        env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1"

        try:
            run_result = subprocess.run([binary], capture_output=True, text=True,
                                        timeout=900, env=env)
        except subprocess.TimeoutExpired:
            return (index, name, breaks, "CAUGHT", "the test did not finish")

        if run_result.returncode != 0:
            first = [line for line in run_result.stdout.splitlines() if "FAIL" in line]
            if first:
                detail = first[0].strip()
            elif "runtime error" in run_result.stderr or "ERROR: AddressSanitizer" in run_result.stderr:
                # The sanitizers, not an assertion. Worth saying which, because
                # a memory fault and a wrong number are different findings.
                sanitiser = [line for line in run_result.stderr.splitlines()
                             if "runtime error" in line or "ERROR: AddressSanitizer" in line]
                detail = "sanitizer: " + sanitiser[0].strip()[:110]
            else:
                tail = [line for line in run_result.stderr.splitlines() if line.strip()][-1:] or [""]
                detail = "exited %d: %s" % (run_result.returncode, tail[0].strip()[:90])
            return (index, name, breaks, "CAUGHT", detail)

        return (index, name, breaks, "SURVIVED", "")


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    if shutil.which(os.environ.get("CXX", "g++")) is None:
        print("no compiler")
        return 1

    results = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for result in pool.map(run_one, wanted):
            results.append(result)
            index, name, breaks, verdict, detail = result
            print("%-10s %2d  %-46s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the test, %d would not compile, %d survived, %d anchors stale"
          % (len(results), caught, nobuild, len(survived), len(anchor)))

    unexpected = [r for r in survived if r[1] not in EXPECTED_SURVIVORS]

    for r in survived:
        if r[1] in EXPECTED_SURVIVORS:
            print("  expected survivor  %2d  %s" % (r[0], r[1]))
            print("                         because %s" % EXPECTED_SURVIVORS[r[1]])
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (r[0], r[1], r[2]))

    # The other direction: an expected survivor that is now caught means the
    # reason written above it has stopped being true, or the test has grown to
    # cover it, and either way this file is out of date.
    caught_names = {r[1] for r in results if r[3] == "CAUGHT"}
    now_caught = sorted(name for name in EXPECTED_SURVIVORS if name in caught_names)

    for name in now_caught:
        print("  NO LONGER A SURVIVOR  %s: the reason recorded for it is stale" % name)

    return 1 if (unexpected or anchor or now_caught) else 0


if __name__ == "__main__":
    sys.exit(main())
