#!/usr/bin/env python3
"""
Mutation testing for duplicating an effect: FxMove::copyTo and the fork in
FxMove::remap, in Source/FxMove.h, against Tests/FxMoveTest.cpp.

Shaped after Research/fx-move-mutations.py, which covers the move, and kept
separate from it for one reason: the two gestures share the arithmetic that
makes room and differ in two decisions, so a harness aimed at the copy can say
which of those two decisions each breakage reaches. Each mutation here is one
deliberate, individually plausible mistake: a rack read instead of its
neighbour, a guard that believes a reorder's rule, a kind dropped. Several are
what a copy written as a variation of the move would do on the first try.

Why it matters here. A copy that goes wrong is quieter than a move that goes
wrong. The rack still comes out full of effects that all process audio, and if
the arithmetic reused the move's answer for the dragged plugin's address, every
automation lane on the original jumps onto the duplicate: the plugin that is
still in the chain has no automation left and the new one drives curves nobody
aimed at it. Nothing errors. The project still loads and still plays.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages of bounds
checks elsewhere in this project looked like they survived, and every one was
an out of bounds read that the sanitized suite catches and a plain -O2 build
does not. A harness weaker than the real test run reports gaps that are not
there and hides the ones that are. Measured here rather than assumed: of the 23
below, exactly one survives a plain -O2 build and is caught only by the
sanitizers, which is 'a rack longer than a plan is accepted for a copy'. It
reads an occupancy array past its end, and that array is a member of a `Rack`,
so on an ordinary build the read lands inside the object and nothing complains.
Two more, the two that leave the free slot at -1, abort in the hardened
subscript before the test can print anything, so the harness reports them as a
signal rather than as a failure line. Those two the test catches on its own.

The unmutated tree is built and run first. A header that does not compile
would otherwise report every mutation as NO BUILD, which reads like a harness
that found nothing wrong rather than like a tree that was already broken, and
this header has shipped in that state once.

    python3 Research/fx-copy-mutations.py            all of them
    python3 Research/fx-copy-mutations.py 3 11       just those two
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

# `copyTo` and `across` are nearly the same text, so several anchors below
# start at the line that only one of them has. An anchor that matched both
# would be rejected by the count check in run_one rather than silently
# mutating whichever came first.
COPY_HEAD = """        plan.kind     = Kind::copy;
        plan.sameRack = sourceAndDestAreOneRack;

        if (source.slots <= 0 || source.slots > maxSlots
            || dest.slots <= 0 || dest.slots > maxSlots
            || ! source.isOccupied (from)
            || to < 0 || to >= dest.slots)
            return plan;

        if (! dest.occupied[to])
"""

COPY_REFUSAL = """        // -1 means the destination rack is full, and for a copy that is the
        // only way to be refused. Refused rather than displacing whatever is at
        // the far end out of the rack: see the header comment.
        const int freeSlot = detail::freeBelowThenAbove (dest, to);
        if (freeSlot < 0)
            return plan;
"""

# (short name, what it breaks, header, text to find, text to put there)
MUTATIONS = [
    # ---- the fork: where the dragged plugin's automation goes ------------
    ('a copy remaps the dragged plugin like a move',
     'every lane on the original jumps onto the duplicate the moment it is made',
     'FxMove.h',
     '        if (plan.kind == Kind::move\n'
     '            && address.insert == fromInsert && address.slot == plan.fromSlot)\n'
     '            return { toInsert, plan.toSlot };',
     '        if (address.insert == fromInsert && address.slot == plan.fromSlot)\n'
     '            return { toInsert, plan.toSlot };'),

    ('the kind test in the remap is inverted',
     'a copy forks nothing and a move leaves its lanes behind, both at once',
     'FxMove.h',
     '        if (plan.kind == Kind::move\n',
     '        if (plan.kind == Kind::copy\n'),

    ('a copy is planned as a move',
     'the plan carries the wrong gesture, so the remap answers the move question',
     'FxMove.h',
     '        plan.kind     = Kind::copy;',
     '        plan.kind     = Kind::move;'),

    ('a plan defaults to copy',
     'a move stops relocating its own automation, which is the fork in reverse',
     'FxMove.h',
     '        Kind kind = Kind::move;',
     '        Kind kind = Kind::copy;'),

    ('the plan forgets which rack it is in',
     'the caller applies the shifts to the wrong insert',
     'FxMove.h',
     '        plan.sameRack = sourceAndDestAreOneRack;',
     '        plan.sameRack = false;'),

    # ---- the room has to be real ----------------------------------------
    ('a copy into its own rack borrows the slot it came from',
     'the duplicate is written over the original it was made from',
     'FxMove.h',
     COPY_REFUSAL,
     '        const int freeSlot = sourceAndDestAreOneRack\n'
     '                               ? detail::freeTowards (dest, to, from)\n'
     '                               : detail::freeBelowThenAbove (dest, to);\n'
     '        if (freeSlot < 0)\n'
     '            return plan;\n'),

    ('a copy always borrows the slot it came from',
     'the first version written as a variation of the reorder',
     'FxMove.h',
     COPY_REFUSAL,
     '        const int freeSlot = detail::freeTowards (dest, to, from);\n'
     '        if (freeSlot < 0)\n'
     '            return plan;\n'),

    ('the refusal is skipped inside one rack',
     'believing a copy into its own rack can never fail, the way a reorder cannot',
     'FxMove.h',
     COPY_REFUSAL,
     COPY_REFUSAL.replace('        if (freeSlot < 0)\n',
                          '        if (freeSlot < 0 && ! sourceAndDestAreOneRack)\n')),

    ('a full rack is not refused for a copy',
     'a plugin is displaced off the end of the destination rack',
     'FxMove.h',
     COPY_REFUSAL,
     COPY_REFUSAL.replace('            return plan;\n', '            plan.allowed = true;\n')),

    ('the refusal is off by one',
     'a rack whose only free slot is its first is called full',
     'FxMove.h',
     COPY_REFUSAL,
     COPY_REFUSAL.replace('        if (freeSlot < 0)\n', '        if (freeSlot <= 0)\n')),

    # ---- which rack is read ----------------------------------------------
    ('the copy reads the source rack to decide the destination',
     'the duplicate lands on top of whatever the destination slot already held',
     'FxMove.h',
     COPY_HEAD,
     COPY_HEAD.replace('        if (! dest.occupied[to])\n',
                       '        if (! source.occupied[to])\n')),

    ('the free slot is searched for in the source rack',
     'the run that makes room is the wrong rack\'s run',
     'FxMove.h',
     COPY_REFUSAL,
     COPY_REFUSAL.replace('detail::freeBelowThenAbove (dest, to)',
                          'detail::freeBelowThenAbove (source, to)')),

    ('the slot being copied is checked in the destination rack',
     'a copy is taken from a slot that holds nothing, or refused where it holds something',
     'FxMove.h',
     COPY_HEAD,
     COPY_HEAD.replace('            || ! source.isOccupied (from)\n',
                       '            || ! dest.isOccupied (from)\n')),

    ('the destination slot is range checked against the source rack',
     'a copy names a slot the destination rack does not have',
     'FxMove.h',
     COPY_HEAD,
     COPY_HEAD.replace('            || to < 0 || to >= dest.slots)\n',
                       '            || to < 0 || to >= source.slots)\n')),

    # ---- what is allowed -------------------------------------------------
    ('an empty slot can be duplicated',
     'a plugin is displaced to make room for nothing',
     'FxMove.h',
     COPY_HEAD,
     COPY_HEAD.replace('            || ! source.isOccupied (from)\n', '')),

    ('a rack longer than a plan is accepted for a copy',
     'a shift is written past the end of the plan',
     'FxMove.h',
     COPY_HEAD,
     COPY_HEAD.replace('            || dest.slots <= 0 || dest.slots > maxSlots\n',
                       '            || dest.slots <= 0\n')),

    ('a copy into a gap still shifts',
     'a plugin nobody touched is moved to make room that was already there',
     'FxMove.h',
     COPY_HEAD + """        {
            plan.allowed  = true;
            plan.fromSlot = from;
            plan.toSlot   = to;
            return plan;
        }
""",
     COPY_HEAD.replace('        if (! dest.occupied[to])\n', '        if (false)\n')
     + """        {
            plan.allowed  = true;
            plan.fromSlot = from;
            plan.toSlot   = to;
            return plan;
        }
"""),

    ('the destination occupancy is read the wrong way round',
     'a copy onto a plugin replaces it and a copy into a gap shifts a run',
     'FxMove.h',
     COPY_HEAD,
     COPY_HEAD.replace('        if (! dest.occupied[to])\n',
                       '        if (dest.occupied[to])\n')),

    # ---- where the duplicate goes ----------------------------------------
    ('the duplicate lands on the slot that was free',
     'the duplicate appears where room was made rather than where it was dropped',
     'FxMove.h',
     '        plan.allowed  = true;\n'
     '        plan.fromSlot = from;\n'
     '        plan.toSlot   = to;\n'
     '        detail::emitShifts (plan, to, freeSlot);\n'
     '        return plan;\n'
     '    }\n'
     '\n'
     '    /** Where an address ends up once the plan has been applied.',
     '        plan.allowed  = true;\n'
     '        plan.fromSlot = from;\n'
     '        plan.toSlot   = freeSlot;\n'
     '        detail::emitShifts (plan, to, freeSlot);\n'
     '        return plan;\n'
     '    }\n'
     '\n'
     '    /** Where an address ends up once the plan has been applied.'),

    ('the copy slides the run the wrong way',
     'the run moves toward the duplicate rather than away from it',
     'FxMove.h',
     '        detail::emitShifts (plan, to, freeSlot);\n'
     '        return plan;\n'
     '    }\n'
     '\n'
     '    /** Where an address ends up once the plan has been applied.',
     '        detail::emitShifts (plan, freeSlot, to);\n'
     '        return plan;\n'
     '    }\n'
     '\n'
     '    /** Where an address ends up once the plan has been applied.'),

    # ---- whether a copy does anything ------------------------------------
    ('a copy onto its own slot is a no-op',
     'the drop a user is most likely to try is the one drop that silently does nothing',
     'FxMove.h',
     '            return allowed && (kind == Kind::copy || ! sameRack || fromSlot != toSlot);',
     '            return allowed && (! sameRack || fromSlot != toSlot);'),

    ('every copy does something, allowed or not',
     'a refused copy is applied, and its slots are -1',
     'FxMove.h',
     '            return allowed && (kind == Kind::copy || ! sameRack || fromSlot != toSlot);',
     '            return kind == Kind::copy || (allowed && (! sameRack || fromSlot != toSlot));'),

    # ---- the search both gestures share, pinned by the copy too ----------
    ('a copy pushes up before it pushes down',
     'the destination occupant goes the way no manual documents',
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
]

# A survivor recorded here is a judgement that the mutation changes no property
# the code exists to produce. Anything not in here that survives is a gap in
# the test and the harness exits non-zero.
EXPECTED_SURVIVORS = {
}


def build_and_run(source_dir, work):
    """Compiles and runs every test against `source_dir`. Returns (status,
    detail), where status is one of NO BUILD, CAUGHT, CLEAN."""
    env = dict(os.environ)
    env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
    env["UBSAN_OPTIONS"] = "print_stacktrace=1"

    noticed = []

    for test in TESTS:
        binary = os.path.join(work, test.replace(".cpp", ""))

        compiled = subprocess.run(
            [os.environ.get("CXX", "g++")] + FLAGS
            + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
               "-I", source_dir,
               "-o", binary, os.path.join(ROOT, "Tests", test)],
            capture_output=True, text=True)

        if compiled.returncode != 0:
            # A mutation that will not compile could never ship, but it is
            # recorded separately because the test is not what noticed.
            return ("NO BUILD", (compiled.stderr.strip().splitlines() or [""])[-1])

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
        return ("CAUGHT", " | ".join(noticed))

    return ("CLEAN", "")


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

        status, detail = build_and_run(source, work)
        if status == "CLEAN":
            return (index, name, breaks, "SURVIVED", "")
        return (index, name, breaks, status, detail)


def baseline():
    """The unmutated tree, so that a result of nothing but NO BUILD cannot be
    read as a harness that found no faults."""
    with tempfile.TemporaryDirectory() as work:
        status, detail = build_and_run(os.path.join(ROOT, "Source"), work)
        if status != "CLEAN":
            print("the unmutated tree is already %s: %s" % (status, detail))
            print("nothing below would mean anything until that is fixed.")
            return False
        return True


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    if not baseline():
        return 1

    results = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for result in pool.map(run_one, wanted):
            results.append(result)
            index, name, breaks, verdict, detail = result
            print("%-10s %2d  %-52s  %s" % (verdict, index, name, detail))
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
