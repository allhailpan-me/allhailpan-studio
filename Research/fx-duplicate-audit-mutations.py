#!/usr/bin/env python3
"""
Mutation testing for the audit of #134, aimed at what the two harnesses that
shipped with the move and the copy do NOT reach.

Research/fx-move-mutations.py and Research/fx-copy-mutations.py between them
point 23 breakages each at `within`, `across`, `copyTo` and `remap`, and both
were re-run against the tree as merged before this file was written: the copy's
23 of 23 caught, and the move's 21 of 23 with its two recorded no-ops intact.
So this harness deliberately does not aim there again. It aims at the parts of
FxMove.h neither of them touches:

  * `Rack::freeCount` and `Rack::isOccupied`, which are the two predicates the
    mixer's menu is built from rather than the plan, and which no mutation in
    either harness changes.
  * the shift list read as a LIST: whether a slot can be the source of two
    shifts, which is the invariant that makes `remap`'s first match loop and an
    applier's sequential walk the same reading of it.
  * `freeBelowThenAbove`'s choice of WHICH free slot, as distinct from which
    direction, which is all either harness varies.

WHAT THE A/B COLUMN IS FOR

Each mutation is run twice: once against Tests/FxMoveTest.cpp as it stands, and
once against a copy of it with this audit's two new sweeps switched off. A
mutation caught both ways was already covered and the new sweeps only guard it;
one caught only with them on is a gap they close. Printed as BOTH or NEW, so
the claim this audit makes for its own additions is a measurement rather than an
assertion. An audit that adds checks and reports only that everything passes has
not said whether the checks were worth adding.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, for the reason CLAUDE.md records: four deliberate breakages
of bounds checks elsewhere in this project looked like they survived, and every
one was an out of bounds read that the sanitized suite catches and a plain -O2
build does not.

WHAT IT FOUND, SO THE SCORE BELOW IS READ CORRECTLY

Three breakages survived the suite as #134 left it, and the tests in
Tests/FxMoveTest.cpp were extended until each was caught. So re-running this
file now reports 18 of 19 caught and that is the point of it: the number means
the gaps are closed, not that there were none.

  * 6, bounding Rack::isOccupied against the occupancy array rather than
    against the rack's own length.
  * 17, the same mistake in `within`'s range check on the destination slot.
  * 18, `across` range checking the destination slot against the SOURCE rack's
    length. The identical breakage in `copyTo` was already caught, because the
    copy's refusals pin a pair of racks of unequal length and the move's did
    not: the newer gesture closed the hole and the older one, which more of the
    studio reaches, was left open.

The one that still survives is 12, and it is a genuine no-op rather than a
gap: see EXPECTED_SURVIVORS.

The unmutated tree is built and run first, both ways, so that a result of
nothing but NO BUILD cannot be read as a harness that found no faults.

    python3 Research/fx-duplicate-audit-mutations.py            all of them
    python3 Research/fx-duplicate-audit-mutations.py 3 11       just those two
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

TEST = "FxMoveTest.cpp"

# The three sweeps this audit added, switched off by name for the B run. The
# calls are replaced rather than the functions removed, so the B build is the
# same file with three fewer properties asserted.
NEW_SWEEPS = """    sweepEngineAcceptsEveryPlan();
    sweepControlsTravelWithTheEffect();
    checkRackLengthIsRespected();
"""
NEW_SWEEPS_OFF = """    (void) sweepEngineAcceptsEveryPlan;
    (void) sweepControlsTravelWithTheEffect;
    (void) checkRackLengthIsRespected;
"""

FREE_COUNT = """            int n = 0;
            for (int i = 0; i < slots; ++i)
                if (! occupied[i])
                    ++n;
            return n;"""

IS_OCCUPIED = """            return slot >= 0 && slot < slots && occupied[slot];"""

BELOW_THEN_ABOVE = """            for (int slot = to + 1; slot < rack.slots; ++slot)
                if (! rack.occupied[slot])
                    return slot;

            for (int slot = to - 1; slot >= 0; --slot)
                if (! rack.occupied[slot])
                    return slot;

            return -1;"""

EMIT_DOWN = """            if (freeSlot > to)
                for (int slot = freeSlot - 1; slot >= to; --slot)
                    plan.shifts[plan.numShifts++] = { slot, slot + 1 };"""

REMAP_SHIFTS = """        if (address.insert == toInsert)
            for (int i = 0; i < plan.numShifts; ++i)
                if (plan.shifts[i].from == address.slot)
                    return { toInsert, plan.shifts[i].to };"""

MOVES_ANYTHING = """            return allowed && (kind == Kind::copy || ! sameRack || fromSlot != toSlot);"""

# (name, what it breaks for a user, header, old, new)
MUTATIONS = [
    ('freeCount reports one free slot too few',
     'the menu refuses to duplicate into a rack that has room',
     'FxMove.h', FREE_COUNT, FREE_COUNT.replace("return n;", "return n > 0 ? n - 1 : n;")),

    ('freeCount reports one free slot too many',
     'the menu offers a duplicate into a full rack, which then fails in a box',
     'FxMove.h', FREE_COUNT, FREE_COUNT.replace("return n;", "return n + 1;")),

    ('freeCount counts the occupied slots',
     'the menu is gated on the rack being empty rather than on it having room',
     'FxMove.h', FREE_COUNT, FREE_COUNT.replace("if (! occupied[i])", "if (occupied[i])")),

    ('freeCount stops one slot short',
     'the last slot of every rack is never counted as room',
     'FxMove.h', FREE_COUNT, FREE_COUNT.replace("i < slots;", "i < slots - 1;")),

    ('isOccupied drops its lower bound',
     'a negative slot reads the occupancy array before its start',
     'FxMove.h', IS_OCCUPIED, """            return slot < slots && occupied[slot];"""),

    ('isOccupied drops its upper bound',
     'a slot past the end of a rack reads past the end of its occupancy array',
     'FxMove.h', IS_OCCUPIED, """            return slot >= 0 && occupied[slot];"""),

    ('isOccupied bounds the slot against the array rather than the rack',
     'a slot past the end of a SHORT rack reads a stale entry and plans a move from it',
     'FxMove.h', IS_OCCUPIED,
     """            return slot >= 0 && slot < maxSlots && occupied[slot];"""),

    ('the free slot below is the furthest rather than the nearest',
     'the run that is slid to make room has a gap in it, so a shift moves an empty slot onto a full one',
     'FxMove.h', BELOW_THEN_ABOVE, """            int found = -1;
            for (int slot = to + 1; slot < rack.slots; ++slot)
                if (! rack.occupied[slot])
                    found = slot;
            if (found >= 0)
                return found;

            for (int slot = to - 1; slot >= 0; --slot)
                if (! rack.occupied[slot])
                    return slot;

            return -1;"""),

    ('the search below starts one slot late',
     'a gap immediately below the drop is stepped over and a longer run is moved',
     'FxMove.h', BELOW_THEN_ABOVE, BELOW_THEN_ABOVE.replace("int slot = to + 1;", "int slot = to + 2;")),

    ('the free slot above is the furthest rather than the nearest',
     'a drop into a rack with no room below drags every plugin above it along',
     'FxMove.h', BELOW_THEN_ABOVE, """            for (int slot = to + 1; slot < rack.slots; ++slot)
                if (! rack.occupied[slot])
                    return slot;

            int found = -1;
            for (int slot = to - 1; slot >= 0; --slot)
                if (! rack.occupied[slot])
                    found = slot;
            return found;"""),

    ('there is no upward fallback at all',
     'a duplicate into a rack whose only room is above the drop is refused as though it were full',
     'FxMove.h', BELOW_THEN_ABOVE, """            for (int slot = to + 1; slot < rack.slots; ++slot)
                if (! rack.occupied[slot])
                    return slot;

            return -1;"""),

    ('each downward step is emitted twice',
     'one slot is the source of two shifts, so the remap answers for the first and the rack ends at the second',
     'FxMove.h', EMIT_DOWN, """            if (freeSlot > to)
                for (int slot = freeSlot - 1; slot >= to; --slot)
                {
                    plan.shifts[plan.numShifts++] = { slot, slot + 1 };
                    plan.shifts[plan.numShifts++] = { slot, slot + 1 };
                }"""),

    ('the remap takes the last matching shift rather than the first',
     'nothing, while no slot is the source of two shifts: a no-op that rests on that invariant',
     'FxMove.h', REMAP_SHIFTS, """        if (address.insert == toInsert)
        {
            Address answer = address;
            for (int i = 0; i < plan.numShifts; ++i)
                if (plan.shifts[i].from == address.slot)
                    answer = { toInsert, plan.shifts[i].to };
            if (! (answer == address))
                return answer;
        }"""),

    ('the remap applies the shifts to every insert',
     'a lane on another insert is redirected because its slot number happened to match',
     'FxMove.h', REMAP_SHIFTS, """        {
            for (int i = 0; i < plan.numShifts; ++i)
                if (plan.shifts[i].from == address.slot)
                    return { toInsert, plan.shifts[i].to };
        }"""),

    ('a refused plan still remaps',
     'a duplicate that was refused for want of room moves the automation anyway',
     'FxMove.h', MOVES_ANYTHING,
     """            return (kind == Kind::copy || ! sameRack || fromSlot != toSlot);"""),

    ('a reorder makes room the way a move between racks does',
     'a downward drag slides the run away from the slot being vacated and the order does not change',
     'FxMove.h',
     """        const int freeSlot = detail::freeTowards (rack, to, from);
        detail::emitShifts (plan, to, freeSlot);""",
     """        const int freeSlot = detail::freeBelowThenAbove (rack, to);
        detail::emitShifts (plan, to, freeSlot);"""),
    ('freeCount counts the whole array rather than the rack',
     'a rack reports the eight slots it does not have as room',
     'FxMove.h', FREE_COUNT, FREE_COUNT.replace("i < slots;", "i < maxSlots;")),

    ('a reorder range checks the destination against the array',
     'a drop past the end of a rack is planned rather than refused, and the engine has to catch it',
     'FxMove.h',
     """        if (rack.slots <= 0 || rack.slots > maxSlots
            || ! rack.isOccupied (from)
            || to < 0 || to >= rack.slots)
            return plan;""",
     """        if (rack.slots <= 0 || rack.slots > maxSlots
            || ! rack.isOccupied (from)
            || to < 0 || to >= maxSlots)
            return plan;"""),

    ('a move between racks range checks the destination against the source',
     'a drop past the end of a SHORT destination rack is planned, which only two racks of unequal length can show',
     'FxMove.h',
     """        if (source.slots <= 0 || source.slots > maxSlots
            || dest.slots <= 0 || dest.slots > maxSlots
            || ! source.isOccupied (from)
            || to < 0 || to >= dest.slots)
            return plan;

        if (! dest.occupied[to])
        {
            plan.allowed  = true;
            plan.fromSlot = from;
            plan.toSlot   = to;
            return plan;
        }

        // -1 means the destination rack is full. Refused rather than displacing
        // whatever is at the far end out of the rack: see the header comment.""",
     """        if (source.slots <= 0 || source.slots > maxSlots
            || dest.slots <= 0 || dest.slots > maxSlots
            || ! source.isOccupied (from)
            || to < 0 || to >= source.slots)
            return plan;

        if (! dest.occupied[to])
        {
            plan.allowed  = true;
            plan.fromSlot = from;
            plan.toSlot   = to;
            return plan;
        }

        // -1 means the destination rack is full. Refused rather than displacing
        // whatever is at the far end out of the rack: see the header comment."""),
]

EXPECTED_SURVIVORS = {
    'the remap takes the last matching shift rather than the first':
        "no slot is ever the source of two shifts, which is the invariant this "
        "audit's checkNoSlotShiftsTwice now asserts over every plan all three "
        "builders produce. While it holds there is at most one matching shift, "
        "so first and last are the same shift and the two readings of the list "
        "cannot disagree. A genuine no-op, and recorded as one rather than as a "
        "gap, because the thing it rests on is now checked instead of assumed.",
}


def build_and_run(source_dir, tests_dir, work, tag):
    """Compiles and runs the test against `source_dir`. Returns (status,
    detail), where status is one of NO BUILD, CAUGHT, CLEAN."""
    env = dict(os.environ)
    env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
    env["UBSAN_OPTIONS"] = "print_stacktrace=1"

    binary = os.path.join(work, "FxMoveTest-" + tag)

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
                             timeout=900, env=env)
    except subprocess.TimeoutExpired:
        return ("CAUGHT", "did not finish")

    if ran.returncode != 0:
        lines = [l for l in ran.stdout.splitlines() if "FAIL" in l]
        return ("CAUGHT", lines[0].strip() if lines else "exited %d" % ran.returncode)

    return ("CLEAN", "")


def tests_without_the_new_sweeps(work):
    """A copy of Tests/ with this audit's two sweeps switched off, for the B
    run. Written once and shared, because nothing mutates it."""
    tests = os.path.join(work, "Tests")
    shutil.copytree(os.path.join(ROOT, "Tests"), tests)

    path = os.path.join(tests, TEST)
    text = open(path).read()
    if text.count(NEW_SWEEPS) != 1:
        return None
    open(path, "w").write(text.replace(NEW_SWEEPS, NEW_SWEEPS_OFF, 1))
    return tests


def run_one(args):
    index, without = args
    name, breaks, header, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # The whole of Source is copied and the mutation applied in the copy,
        # rather than putting one mutated header on an include path ahead of
        # the real tree: a quoted include resolves against the directory of the
        # file doing the including before it looks at any -I path. See the
        # comment carrying that mistake in Research/send-tap-mutations.py.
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

        bare, _ = build_and_run(source, without, work, "bare")

        if full == "CLEAN":
            return (index, name, breaks, "SURVIVED", "", "")

        reach = "BOTH" if bare == "CAUGHT" else "NEW"
        return (index, name, breaks, "CAUGHT", reach, detail)


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    holder = tempfile.mkdtemp()
    try:
        without = tests_without_the_new_sweeps(holder)
        if without is None:
            print("the new sweeps are no longer called the way this harness")
            print("switches them off, so the A/B column would be meaningless.")
            return 1

        for tag, tests in (("as it stands", os.path.join(ROOT, "Tests")),
                           ("with the new sweeps off", without)):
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
                print("%-10s %-5s %2d  %-56s  %s" % (verdict, reach, index, name, detail))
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
    print("%d of the %d were caught only with this audit's three sweeps switched on."
          % (len(only_new), len(caught)))
    for r in only_new:
        print("  closed by the new sweeps  %2d  %s" % (r[0], r[1]))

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
