#!/usr/bin/env python3
"""
Mutation testing for the effect chain arithmetic: Source/FxChain.h against
Tests/FxChainTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a landing
compacted instead of kept, a clear dropped, a refusal turned into taking what
fits, a bound weakened by one, a default moved to the middle. The kind of thing
somebody writes believing it, and in two cases the kind of thing somebody
writes because it is what the obvious reading of the feature says.

Why this header needs it. Every claim it makes fails quietly. A chain that
lands one slot off still fills a rack with plugins that all process audio. A
chain that compacts around an effect this computer does not have still loads,
still plays, and is a chain: the de-esser is simply where the compressor was.
A blend defaulted to the wrong end recalls with every effect inaudible or every
effect at half, and both look like a chain that loaded. An add that uses a gap
in front of the rack changes how the effects already there sound while leaving
every assignment among them untouched, which is the difference between "the
existing chain is unaffected" and "the existing slots are unaffected". None of
those announces itself, so the only evidence the test can see them is a run
where they are put there on purpose.

THE FAULT THIS FILE IS REALLY ABOUT CANNOT BE MUTATED HERE AT ALL, and that is
worth saying rather than implying otherwise. Dropping a slot whose plugin will
not start is the one fault every reference documents a remedy for, and it is one
line of C++ that everybody writes, `if (! plugin) continue;`. It cannot appear
in the plan, because the plan is made before any plugin is asked to start: that
ordering is the design. So the test simulates the apply path with an arbitrary
subset of a chain failing to resolve, and what the mutations below break is the
arithmetic that ordering rests on. Mutation 0, a replace that compacts the
chain, is the nearest thing to it that the plan can express.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, float-cast-overflow and _GLIBCXX_ASSERTIONS included.
CLAUDE.md records that four deliberate breakages of bounds checks elsewhere in
this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. A
mutation harness weaker than the real test run reports gaps that are not there
and hides the ones that are.

The whole of Source is copied and the mutation applied in the copy, rather than
putting one mutated header on an include path ahead of the real tree: a quoted
include resolves against the directory of the including file before any -I
path, so a shadowed header is invisible to anything beside it.

    python3 Research/fx-chain-mutations.py          all mutations
    python3 Research/fx-chain-mutations.py 3 11     just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Exactly Tests/run.sh's flags. float-cast-overflow is named separately there
# because GCC leaves it out of -fsanitize=undefined, and _GLIBCXX_ASSERTIONS is
# what catches a subscript one past the end of a std::array that is a member of
# an object, which address sanitizer cannot see.
FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined,float-cast-overflow",
    "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

TESTS = ["FxChainTest.cpp"]

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- replace: the rack becomes the file's rack ------------------------
    ('a replace compacts the chain', 'the saved slot as the landing, which is the whole of a replace',
     '            for (int i = 0; i < chain.count; ++i)\n'
     '                out.landing[i] = chain.entries[i].slot;',
     '            for (int i = 0; i < chain.count; ++i)\n'
     '                out.landing[i] = i;'),

    ('a replace lands one slot late', 'the landing, off by one',
     '                out.landing[i] = chain.entries[i].slot;',
     '                out.landing[i] = chain.entries[i].slot + 1;'),

    ('a replace leaves the old rack in place', 'the clear, entirely',
     '            for (int slot = 0; slot < rack.slots && slot < FxMove::maxSlots; ++slot)\n'
     '                out.clear[slot] = rack.occupied[slot];',
     '            (void) rack;'),

    ('a replace only empties what it lands on', 'the slots the file does not mention',
     '            for (int slot = 0; slot < rack.slots && slot < FxMove::maxSlots; ++slot)\n'
     '                out.clear[slot] = rack.occupied[slot];',
     '            for (int i = 0; i < chain.count; ++i)\n'
     '                out.clear[chain.entries[i].slot] = rack.occupied[chain.entries[i].slot];'),

    ('a replace empties slots that hold nothing', 'the occupancy test on the clear',
     '                out.clear[slot] = rack.occupied[slot];',
     '                out.clear[slot] = true;'),

    ('a replace stops one slot short of the rack', 'the last slot of the rack, which keeps its occupant',
     '            for (int slot = 0; slot < rack.slots && slot < FxMove::maxSlots; ++slot)\n'
     '                out.clear[slot] = rack.occupied[slot];',
     '            for (int slot = 0; slot + 1 < rack.slots && slot < FxMove::maxSlots; ++slot)\n'
     '                out.clear[slot] = rack.occupied[slot];'),

    # ---- add: after everything, in order, refused rather than trimmed ------
    ('an add uses the first free slot', 'after the rack, which is what add means',
     '        for (int slot = 0; slot < rack.slots && slot < FxMove::maxSlots; ++slot)\n'
     '            if (rack.occupied[slot])\n'
     '                after = slot + 1;\n'
     '\n'
     '        return after;',
     '        for (int slot = 0; slot < rack.slots && slot < FxMove::maxSlots; ++slot)\n'
     '            if (! rack.occupied[slot])\n'
     '                return slot;\n'
     '\n'
     '        return after;'),

    ('an add starts on the last occupied slot', 'the slot after, off by one',
     '                after = slot + 1;',
     '                after = slot;'),

    ('an add stacks every entry on one slot', 'the running landing',
     '            for (int i = 0; i < chain.count; ++i)\n'
     '                out.landing[i] = first + i;',
     '            for (int i = 0; i < chain.count; ++i)\n'
     '                out.landing[i] = first;'),

    ('an add reverses the chain', 'the order, which is the signal order',
     '            for (int i = 0; i < chain.count; ++i)\n'
     '                out.landing[i] = first + i;',
     '            for (int i = 0; i < chain.count; ++i)\n'
     '                out.landing[i] = first + (chain.count - 1 - i);'),

    ('an add keeps the saved gaps', 'the compaction an add does',
     '            for (int i = 0; i < chain.count; ++i)\n'
     '                out.landing[i] = first + i;',
     '            for (int i = 0; i < chain.count; ++i)\n'
     '                out.landing[i] = first + chain.entries[i].slot;'),

    ('an add takes what fits', 'the refusal, replaced by the reference reader\'s clamp',
     '            if (first + chain.count > rack.slots)\n'
     '            {\n'
     '                out.problem = Problem::notEnoughRoom;',
     '            if (false)\n'
     '            {\n'
     '                out.problem = Problem::notEnoughRoom;'),

    ('an add fits one more than it has room for', 'the room test, off by one',
     '            if (first + chain.count > rack.slots)',
     '            if (first + chain.count > rack.slots + 1)'),

    ('an add refuses a chain that exactly fits', 'a chain filling the rack to its last slot',
     '            if (first + chain.count > rack.slots)',
     '            if (first + chain.count >= rack.slots)'),

    ('a refused add still clears', 'the promise that a refused plan does nothing',
     '                out.problem = Problem::notEnoughRoom;\n'
     '\n'
     '                // Landings are already -1 and nothing is cleared, so a refused\n'
     '                // plan carried out by a caller that ignored `ok()` does\n'
     '                // nothing at all rather than half of something.\n'
     '                return out;',
     '                out.problem = Problem::notEnoughRoom;\n'
     '\n'
     '                for (int slot = 0; slot < rack.slots && slot < FxMove::maxSlots; ++slot)\n'
     '                    out.clear[slot] = rack.occupied[slot];\n'
     '\n'
     '                return out;'),

    ('a refused add still lands what fits', 'the same promise, from the other side',
     '                out.problem = Problem::notEnoughRoom;\n'
     '\n'
     '                // Landings are already -1 and nothing is cleared, so a refused\n'
     '                // plan carried out by a caller that ignored `ok()` does\n'
     '                // nothing at all rather than half of something.\n'
     '                return out;',
     '                out.problem = Problem::notEnoughRoom;\n'
     '\n'
     '                for (int i = 0; i < chain.count && first + i < rack.slots; ++i)\n'
     '                    out.landing[i] = first + i;\n'
     '\n'
     '                return out;'),

    # ---- the plan's own bookkeeping ---------------------------------------
    ('the landings are not reset', 'the -1 that says an entry lands nowhere',
     '        for (int i = 0; i < kMaxEntries; ++i)\n'
     '            out.landing[i] = -1;',
     '        (void) 0;'),

    ('the plan forgets how many entries it has', 'the count, left at zero',
     '        out.count = chain.count;\n'
     '        return out;',
     '        return out;'),

    ('the plan claims a full rack of entries', 'the count, overstated',
     '        out.count = chain.count;',
     '        out.count = kMaxEntries;'),

    # ---- validation: a file somebody edited by hand ------------------------
    ('a chain of nothing is accepted', 'the empty check',
     '        if (chain.count <= 0)\n'
     '            return Problem::noSlots;',
     '        if (chain.count < 0)\n'
     '            return Problem::noSlots;'),

    ('more entries than slots is accepted', 'the cap, which is what keeps the loop in the array',
     '        if (chain.count > kMaxEntries)\n'
     '            return Problem::tooManySlots;',
     '        if (chain.count > kMaxEntries + 1)\n'
     '            return Problem::tooManySlots;'),

    ('a negative slot is accepted', 'the lower bound, which is a read before the array',
     '            if (slot < 0 || slot >= FxMove::maxSlots)\n'
     '                return Problem::slotOutOfRange;',
     '            if (slot >= FxMove::maxSlots)\n'
     '                return Problem::slotOutOfRange;'),

    ('a slot past every rack is accepted', 'the upper bound, which is a read past the array',
     '            if (slot < 0 || slot >= FxMove::maxSlots)\n'
     '                return Problem::slotOutOfRange;',
     '            if (slot < 0)\n'
     '                return Problem::slotOutOfRange;'),

    ('slot 0 is refused', 'the lower bound, off by one',
     '            if (slot < 0 || slot >= FxMove::maxSlots)',
     '            if (slot <= 0 || slot >= FxMove::maxSlots)'),

    ('two entries may claim one slot', 'the duplicate check, which is an effect silently gone',
     '            if (seen[slot])\n'
     '                return Problem::duplicateSlot;\n'
     '\n'
     '            seen[slot] = true;',
     '            seen[slot] = true;'),

    ('slots may descend', 'the ascending rule, so a hand edited file reverses the chain',
     "            if (i > 0 && slot <= chain.entries[i - 1].slot)\n"
     "                return Problem::unsortedSlots;",
     "            (void) 0;"),

    ('the first pair is not checked for order', 'the ascending rule, off by one',
     "            if (i > 0 && slot <= chain.entries[i - 1].slot)",
     "            if (i > 1 && slot <= chain.entries[i - 1].slot)"),

    ('the order rule is the wrong way round', 'the comparison, which then refuses every real chain',
     "            if (i > 0 && slot <= chain.entries[i - 1].slot)",
     "            if (i > 0 && slot >= chain.entries[i - 1].slot)"),

    ('the order rule looks at the next entry', 'the neighbour, which is a read past the count',
     "            if (i > 0 && slot <= chain.entries[i - 1].slot)",
     "            if (slot <= chain.entries[i + 1].slot)"),

    ('a deeper rack\'s chain is accepted', 'the check that every slot is in this rack',
     '            if (slot >= rackSlots)\n'
     '                return Problem::slotPastRack;',
     '            if (slot > rackSlots)\n'
     '                return Problem::slotPastRack;'),

    ('the rack mismatch is reported before the nonsense', 'which of two true things somebody is told',
     '            if (slot < 0 || slot >= FxMove::maxSlots)\n'
     '                return Problem::slotOutOfRange;',
     '            if (slot >= rackSlots)\n'
     '                return Problem::slotPastRack;\n'
     '            if (slot < 0 || slot >= FxMove::maxSlots)\n'
     '                return Problem::slotOutOfRange;'),

    ('a rack of no slots takes a chain', 'the guard on the destination',
     '        if (rackSlots <= 0 || rackSlots > FxMove::maxSlots)\n'
     '            return Problem::notEnoughRoom;',
     '        if (rackSlots > FxMove::maxSlots)\n'
     '            return Problem::notEnoughRoom;'),

    # ---- the blend ---------------------------------------------------------
    ('the absent blend is half', 'the default, moved to the middle',
     '    inline constexpr float defaultDry() noexcept { return SlotMix::noDry; }',
     '    inline constexpr float defaultDry() noexcept { return 0.5f; }'),

    ('the absent blend is all dry', 'the default, moved to the other end, which is silence',
     '    inline constexpr float defaultDry() noexcept { return SlotMix::noDry; }',
     '    inline constexpr float defaultDry() noexcept { return 1.0f; }'),

    ('a blend out of a file is not clamped', 'the clamp, which is what a hand edited figure meets',
     '        return (float) SlotMix::clampDry (dry);',
     '        return (float) dry;'),

    # ---- the two problems nobody would notice were the same -----------------
    ('two refusals share their words', 'the distinct wording each refusal needs',
     '            case Problem::slotPastRack:   return "it was saved from a rack with more slots than this one";',
     '            case Problem::slotPastRack:   return "there aren\'t enough free slots for it";'),
]


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, "FxChain.h")
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times" % text.count(old))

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
                if not lines:
                    # A sanitizer abort prints to stderr and never reaches a
                    # check at all, which is a catch and is worth saying so.
                    lines = [l for l in ran.stderr.splitlines()
                             if "runtime error" in l or "ERROR: " in l or "Assertion" in l]
                detail = lines[0].strip() if lines else "exited %d" % ran.returncode
                noticed.append("%s: %s" % (test.replace("Test.cpp", ""), detail[:120]))

        if noticed:
            return (index, name, breaks, "CAUGHT", " | ".join(noticed))

        return (index, name, breaks, "SURVIVED", "")


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    print("running %d mutation(s) against %s\n" % (len(wanted), ", ".join(TESTS)))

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

    print("\n%d tried, %d caught, %d did not build, %d survived"
          % (len(results), caught, nobuild, len(survived)))

    if anchor:
        print("\n%d anchor(s) no longer match the header:" % len(anchor))
        for index, name, breaks, _, detail in anchor:
            print("  %2d  %-46s  %s" % (index, name, detail))

    if survived:
        print("\nsurvivors, each of which is either a gap in the test or a"
              " genuine no-op:")
        for index, name, breaks, _, _ in survived:
            print("  %2d  %-46s  breaks: %s" % (index, name, breaks))

    return 1 if survived or anchor else 0


if __name__ == "__main__":
    sys.exit(main())
