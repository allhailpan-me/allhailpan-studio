#!/usr/bin/env python3
"""
Mutation testing for moving an effect between slots: Source/FxMove.h against
Tests/FxMoveTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a direction, a
loop bound, a clause dropped, two arms swapped. The kind of thing somebody
could write believing it, not a random character swap. Several of these are
exactly what the first version of the header did.

Why it matters here. Nothing in this feature can announce that it is wrong. A
plan that slides the wrong run still leaves a rack full of effects that all
still process audio, and a remap that is off by one still leaves automation
lanes that all still move a parameter. The second is the worse of the two and
it is the reason the header exists: a lane that has been redirected onto a
different plugin loads, plays, draws correctly and sounds wrong.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages of bounds
checks elsewhere in this project looked like they survived, and every one was
an out of bounds read that the sanitized suite catches and a plain -O2 build
does not. A harness weaker than the real test run reports gaps that are not
there and hides the ones that are.

    python3 Research/fx-move-mutations.py            all of them
    python3 Research/fx-move-mutations.py 3 11       just those two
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

TESTS = ["FxMoveTest.cpp"]

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    # ---- which way the displaced run slides ------------------------------
    ('slide direction inverted', 'a reorder pushes away from the vacated slot and can run out of rack',
     'FxMove.h',
     '            const int step = target > to ? 1 : -1;',
     '            const int step = target > to ? -1 : 1;'),

    ('the vacated slot is not free', 'a reorder slides a run into a slot that is still occupied',
     'FxMove.h',
     '                if (slot == target || ! rack.occupied[slot])',
     '                if (! rack.occupied[slot])'),

    ('the nearest gap either way', 'the first version: a downward drag changes nothing about the order',
     'FxMove.h',
     '        const int freeSlot = detail::freeTowards (rack, to, from);',
     '        const int freeSlot = detail::freeBelowThenAbove (rack, to);'),

    ('a move between racks slides up first', 'the destination occupant goes the way no manual documents',
     'FxMove.h',
     '            for (int slot = to + 1; slot < rack.slots; ++slot)\n'
     '                if (! rack.occupied[slot])\n'
     '                    return slot;\n'
     '\n'
     '            for (int slot = to - 1; slot >= 0; --slot)\n'
     '                if (! rack.occupied[slot])\n'
     '                    return slot;',
     '            for (int slot = to - 1; slot >= 0; --slot)\n'
     '                if (! rack.occupied[slot])\n'
     '                    return slot;\n'
     '\n'
     '            for (int slot = to + 1; slot < rack.slots; ++slot)\n'
     '                if (! rack.occupied[slot])\n'
     '                    return slot;'),

    # ---- the shifts themselves -------------------------------------------
    ('one slot too few shifted downward', 'the destination occupant stays where it is and is overwritten',
     'FxMove.h',
     '                for (int slot = freeSlot - 1; slot >= to; --slot)',
     '                for (int slot = freeSlot - 1; slot > to; --slot)'),

    ('one slot too few shifted upward', 'the same thing the other way up',
     'FxMove.h',
     '                for (int slot = freeSlot + 1; slot <= to; ++slot)',
     '                for (int slot = freeSlot + 1; slot < to; ++slot)'),

    ('one slot too many shifted', 'a plugin outside the run is dragged along with it',
     'FxMove.h',
     '                for (int slot = freeSlot - 1; slot >= to; --slot)',
     '                for (int slot = freeSlot - 1; slot >= to - 1; --slot)'),

    ('shifts emitted from the wrong end', 'each shift lands on a slot that has not moved yet',
     'FxMove.h',
     '                for (int slot = freeSlot - 1; slot >= to; --slot)\n'
     '                    plan.shifts[plan.numShifts++] = { slot, slot + 1 };',
     '                for (int slot = to; slot <= freeSlot - 1; ++slot)\n'
     '                    plan.shifts[plan.numShifts++] = { slot, slot + 1 };'),

    ('shifts move two slots', 'the run jumps over the gap it was sliding into',
     'FxMove.h',
     '                    plan.shifts[plan.numShifts++] = { slot, slot + 1 };',
     '                    plan.shifts[plan.numShifts++] = { slot, slot + 2 };'),

    ('the two directions swapped', 'the run slides away from the gap rather than into it',
     'FxMove.h',
     '            if (freeSlot > to)',
     '            if (freeSlot < to)'),

    # ---- what is allowed -------------------------------------------------
    ('an empty slot can be dragged', 'dropping nothing on a slot empties it and the plugin is gone',
     'FxMove.h',
     '            || ! rack.isOccupied (from)\n            || to < 0 || to >= rack.slots)',
     '            || to < 0 || to >= rack.slots)'),

    ('a drop into a gap still shifts', 'a plugin nobody touched is moved to make room that was already there',
     'FxMove.h',
     '        if (from == to || ! rack.occupied[to])\n            return plan;                    // lands in a gap, nothing displaced',
     '        if (from == to)\n            return plan;'),

    # The anchor carries the comment above it because `copyTo` now holds the
    # same three lines, and an anchor matching both would be rejected by the
    # count check rather than mutating whichever came first.
    ('a full rack is not refused', 'a plugin is displaced off the end of the destination rack',
     'FxMove.h',
     '        // -1 means the destination rack is full. Refused rather than displacing\n'
     '        // whatever is at the far end out of the rack: see the header comment.\n'
     '        const int freeSlot = detail::freeBelowThenAbove (dest, to);\n'
     '        if (freeSlot < 0)\n'
     '            return plan;',
     '        // -1 means the destination rack is full. Refused rather than displacing\n'
     '        // whatever is at the far end out of the rack: see the header comment.\n'
     '        const int freeSlot = detail::freeBelowThenAbove (dest, to);\n'
     '        if (freeSlot < 0)\n'
     '            plan.allowed = true;',
     ),

    ('a rack longer than a plan is accepted', 'a shift is written past the end of the plan',
     'FxMove.h',
     '        if (rack.slots <= 0 || rack.slots > maxSlots\n',
     '        if (rack.slots <= 0\n'),

    ('an out of range slot is read anyway', 'the rack is read past its own end to decide whether to move',
     'FxMove.h',
     '            return slot >= 0 && slot < slots && occupied[slot];',
     '            return occupied[slot];'),

    # ---- the remap, which is what the header is for ----------------------
    ('the dragged plugin is not remapped', 'every lane on the effect that was moved is left on the old slot',
     'FxMove.h',
     '        if (plan.kind == Kind::move\n'
     '            && address.insert == fromInsert && address.slot == plan.fromSlot)\n'
     '            return { toInsert, plan.toSlot };',
     '        if (false)\n            return { toInsert, plan.toSlot };'),

    ('the displaced plugins are not remapped', 'every lane on an effect the shift moved is redirected',
     'FxMove.h',
     '        if (address.insert == toInsert)\n'
     '            for (int i = 0; i < plan.numShifts; ++i)\n'
     '                if (plan.shifts[i].from == address.slot)\n'
     '                    return { toInsert, plan.shifts[i].to };',
     '        if (false)\n'
     '            for (int i = 0; i < plan.numShifts; ++i)\n'
     '                if (plan.shifts[i].from == address.slot)\n'
     '                    return { toInsert, plan.shifts[i].to };'),

    ('the remap reads a shift backwards', 'a lane is sent to where the plugin came from',
     'FxMove.h',
     '                if (plan.shifts[i].from == address.slot)\n                    return { toInsert, plan.shifts[i].to };',
     '                if (plan.shifts[i].to == address.slot)\n                    return { toInsert, plan.shifts[i].from };'),

    ('the shifts are tested before the dragged plugin', 'the moved effect is sent wherever the first shift went',
     'FxMove.h',
     '        if (plan.kind == Kind::move\n'
     '            && address.insert == fromInsert && address.slot == plan.fromSlot)\n'
     '            return { toInsert, plan.toSlot };\n'
     '\n'
     '        if (address.insert == toInsert)\n'
     '            for (int i = 0; i < plan.numShifts; ++i)\n'
     '                if (plan.shifts[i].from == address.slot)\n'
     '                    return { toInsert, plan.shifts[i].to };',
     '        if (address.insert == toInsert)\n'
     '            for (int i = 0; i < plan.numShifts; ++i)\n'
     '                if (plan.shifts[i].from == address.slot)\n'
     '                    return { toInsert, plan.shifts[i].to };\n'
     '\n'
     '        if (plan.kind == Kind::move\n'
     '            && address.insert == fromInsert && address.slot == plan.fromSlot)\n'
     '            return { toInsert, plan.toSlot };'),

    ('the remap ignores which insert', 'a lane on another insert is moved because its slot number matches',
     'FxMove.h',
     '        if (address.insert == toInsert)\n            for (int i = 0; i < plan.numShifts; ++i)',
     '        if (true)\n            for (int i = 0; i < plan.numShifts; ++i)'),

    ('the remap sends the dragged lane to the wrong insert', 'a cross rack move leaves the lane on the source insert',
     'FxMove.h',
     '            return { toInsert, plan.toSlot };',
     '            return { fromInsert, plan.toSlot };'),

    ('a no-op move still remaps', 'dropping a plugin on its own slot moves the addresses off it',
     'FxMove.h',
     '        if (! plan.movesAnything())\n            return address;',
     '        if (false)\n            return address;'),

    ('movesAnything ignores the slots', 'a plan that does nothing is applied as though it did',
     'FxMove.h',
     '            return allowed && (kind == Kind::copy || ! sameRack || fromSlot != toSlot);',
     '            return allowed;'),
]

# A survivor recorded here is a judgement that the mutation changes no property
# the code exists to produce. Anything not in here that survives is a gap in
# the test and the harness exits non-zero.
EXPECTED_SURVIVORS = {
    "the shifts are tested before the dragged plugin":
        "the two orders answer identically, and the reason is an invariant the "
        "test asserts directly rather than a coincidence. No shift ever names "
        "the slot being vacated, because that slot is what a reorder's shifts "
        "slide into, and the reorder sweep checks exactly that ('a shift moved "
        "the plugin being dragged'). For a move between racks the two tests "
        "are about different inserts and cannot both match. So this is a "
        "no-op, and the header comment that used to call the order load "
        "bearing was wrong: it says what really holds it up now.",

    "a no-op move still remaps":
        "the guard is a statement of intent and not behaviour, which is worth "
        "knowing rather than chasing. With it removed, a plan whose source and "
        "destination are the same slot sends an address at that slot to "
        "{ toInsert, toSlot }, which is the slot it is already on, and carries "
        "no shifts to apply. A refused plan carries -1 in both, which no real "
        "address can equal. Both come out as the identity by arithmetic. It is "
        "kept because a reader should not have to work that out to know that "
        "nothing happens, and because it is the line that would have to change "
        "first if a plan ever grew a case where it is not the identity.",
}


def run_one(index):
    name, breaks, header, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # The whole of Source is copied and the mutation applied in the copy,
        # rather than putting one mutated header on an include path ahead of
        # the real tree. A quoted include resolves against the directory of the
        # file doing the including before it looks at any -I path, so a mutated
        # header on the include path with the real Source behind it is read by
        # the test and ignored by everything in Source that includes it. That
        # mistake reported a clean result for the send tap harness: see the
        # comment carrying it in Research/send-tap-mutations.py.
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, header)
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times in %s" % (text.count(old), header))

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

        if noticed:
            return (index, name, breaks, "CAUGHT", " | ".join(noticed))

        return (index, name, breaks, "SURVIVED", "")


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    results = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for result in pool.map(run_one, wanted):
            results.append(result)
            index, name, breaks, verdict, detail = result
            print("%-10s %2d  %-48s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the tests, %d would not compile, %d survived, "
          "%d anchors stale" % (len(results), caught, nobuild, len(survived), len(anchor)))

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
