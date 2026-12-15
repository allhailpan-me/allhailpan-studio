#!/usr/bin/env python3
"""
Mutation testing for Source/PluginLatencyWatch.h against
Tests/PluginLatencyWatchTest.cpp.

Each mutation is one deliberate, individually plausible mistake: the kind of
thing somebody could write believing it, not a random character swap. The
header makes three decisions and every one of them has an obvious wrong
version that still compiles, still runs, and still answers something:

    "a wait forgets the report"     the fault the header's longest comment
        argues against. A latency change that arrived during a take is
        discarded and the studio is stale for the rest of the session
    "no comparison: every report recomputes"     the flag lies routinely, and
        every lie would then punch a hole in the whole mix
    "a wait recomputes anyway"      the figure moves partway through a
        capture, which puts a join in the middle of a performance

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, and that is not a detail here. Six of the mutations below
are a bounds guard removed or moved by one, and every one of those is an out
of bounds read or write of a std::vector rather than a wrong number: ASAN sees
the ones that leave the allocation and -D_GLIBCXX_ASSERTIONS sees the ones
that do not. CLAUDE.md records four breakages elsewhere in this project that
looked like survivors under a plain -O2 build and were all of exactly this
shape, so a harness weaker than the real test run reports gaps that are not
there and hides the ones that are.

A mutation whose anchor text no longer appears exactly once in the header is
reported as a stale ANCHOR and fails the run. It is not counted as a survivor.
An unmutated file compiles clean and passes, which a harness with a stale
anchor prints as SURVIVED: the strongest possible result, from no mutation at
all.

    python3 Research/plugin-latency-watch-mutations.py          all of them
    python3 Research/plugin-latency-watch-mutations.py 4 9      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "PluginLatencyWatch.h")
TEST = os.path.join(ROOT, "Tests", "PluginLatencyWatchTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

# Pulled out because four mutations share them and they are long.
WAIT_GUARD = """        if (state.mustWait())
            return Action::wait;"""

CONSUME = """        outstanding = false;

        return differs (reported, count) ? Action::recompute : Action::nothing;"""

RECORD_BODY = """        if (index < latencies.size())
            latencies[index] = latency;"""

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- State::mustWait: which conditions are not a safe moment -----------

    ("nothing is ever a bad moment",
     "a report acted on in the middle of a take and in the middle of a bounce",
     "    bool mustWait() const noexcept { return takeInProgress || rendering; }",
     "    bool mustWait() const noexcept { return false; }"),

    ("the safe moment is inverted",
     "recomputing exactly when the studio is busy and deferring when it is idle",
     "    bool mustWait() const noexcept { return takeInProgress || rendering; }",
     "    bool mustWait() const noexcept { return ! (takeInProgress || rendering); }"),

    ("only a take is a bad moment",
     "a bounce recomputed through, which clears every delay line partway into the exported file",
     "    bool mustWait() const noexcept { return takeInProgress || rendering; }",
     "    bool mustWait() const noexcept { return takeInProgress; }"),

    ("only a bounce is a bad moment",
     "the capture offset moved partway through a take, which is a join in the middle of a performance",
     "    bool mustWait() const noexcept { return takeInProgress || rendering; }",
     "    bool mustWait() const noexcept { return rendering; }"),

    ("both conditions must hold",
     "an or read as an and, so either one on its own recomputes",
     "    bool mustWait() const noexcept { return takeInProgress || rendering; }",
     "    bool mustWait() const noexcept { return takeInProgress && rendering; }"),

    # ---- decide: the wait branch ------------------------------------------

    ("the wait guard dropped",
     "the busy check gone entirely, so a take and a bounce are ordinary moments",
     WAIT_GUARD,
     ""),

    ("the wait guard inverted",
     "waiting when idle and acting when busy, which is the guard pointing backwards",
     "        if (state.mustWait())",
     "        if (! state.mustWait())"),

    ("a wait forgets the report",
     "the failure the header's longest comment is about: the report dropped because it could not be acted on",
     WAIT_GUARD,
     """        if (state.mustWait())
        {
            outstanding = false;
            return Action::wait;
        }"""),

    ("a wait is answered nothing",
     "the caller told there is nothing to come back for, so it never asks again",
     WAIT_GUARD,
     """        if (state.mustWait())
            return Action::nothing;"""),

    ("a wait recomputes anyway",
     "the deferral replaced by the thing it defers, in the middle of a capture",
     WAIT_GUARD,
     """        if (state.mustWait())
            return Action::recompute;"""),

    # ---- decide: when the report is consumed -------------------------------

    ("the report is never consumed",
     "the flag left set for the rest of the session, so isOutstanding stops meaning anything",
     CONSUME,
     "        return differs (reported, count) ? Action::recompute : Action::nothing;"),

    ("the report is consumed after the recompute, not before",
     "the ordering the header argues for, reversed: the flag held while the caller recomputes",
     CONSUME,
     """        if (! differs (reported, count))
        {
            outstanding = false;
            return Action::nothing;
        }

        return Action::recompute;"""),

    ("the outstanding guard dropped",
     "a poll with nothing outstanding falling through into the busy check and the comparison",
     """        if (! outstanding)
            return Action::nothing;""",
     ""),

    # ---- decide: what a difference means -----------------------------------

    ("the two answers are swapped",
     "a real change answered nothing and a report that moved nothing answered recompute",
     "        return differs (reported, count) ? Action::recompute : Action::nothing;",
     "        return differs (reported, count) ? Action::nothing : Action::recompute;"),

    ("no comparison: every report recomputes",
     "the optimisation reading that the header rejects: a preset load drops a block out of the whole mix",
     "        return differs (reported, count) ? Action::recompute : Action::nothing;",
     "        return Action::recompute;"),

    ("no comparison: no report recomputes",
     "the whole feature off, which is the behaviour before this header existed",
     "        return differs (reported, count) ? Action::recompute : Action::nothing;",
     "        return Action::nothing;"),

    # ---- report: the cheap half --------------------------------------------

    ("a report records nothing",
     "the notification reaching the watch and leaving no trace",
     "    void report() noexcept { outstanding = true; }",
     "    void report() noexcept {}"),

    ("a report clears instead of setting",
     "true and false the wrong way round in the one line that cannot be wrong",
     "    void report() noexcept { outstanding = true; }",
     "    void report() noexcept { outstanding = false; }"),

    # ---- record: what the graph was built from ------------------------------

    ("record is a no-op",
     "the record never written, so the comparison is always against zero",
     RECORD_BODY,
     """        (void) index;
        (void) latency;"""),

    ("record's bounds guard dropped",
     "a write past the end of the record, which is a heap write and not a wrong number",
     RECORD_BODY,
     "        latencies[index] = latency;"),

    ("record's bound is off by one",
     "index <= size, so one slot past the end is written",
     "        if (index < latencies.size())",
     "        if (index <= latencies.size())"),

    ("record writes the mirror slot",
     "the index reversed, which looks like nothing at all on a symmetric record",
     "            latencies[index] = latency;",
     "            latencies[latencies.size() - 1 - index] = latency;"),

    # ---- recorded ------------------------------------------------------------

    ("recorded's bounds guard dropped",
     "a read past the end of the record",
     "        return index < latencies.size() ? latencies[index] : 0;",
     "        return latencies[index];"),

    ("recorded's bound is off by one",
     "index <= size, so one slot past the end is read",
     "        return index < latencies.size() ? latencies[index] : 0;",
     "        return index <= latencies.size() ? latencies[index] : 0;"),

    # ---- prepare --------------------------------------------------------------

    ("prepare resizes rather than assigns",
     "the header's own reason undone: a re-prepare keeps figures for sources that may now hold something else",
     "        latencies.assign (numSources, 0);",
     "        latencies.resize (numSources, 0);"),

    ("prepare seeds the record with a sentinel",
     "a figure no plugin can report, so the first comparison on a fresh graph is a difference",
     "        latencies.assign (numSources, 0);",
     "        latencies.assign (numSources, -1);"),

    # ---- differs ----------------------------------------------------------------

    ("a count mismatch is compared as a prefix",
     "the record and the mixer disagreeing about how many places a plugin can sit, resolved by ignoring it",
     """        if (count != latencies.size())
            return true;""",
     ""),

    ("differs ignores the last source",
     "the loop bound one short, so the last insert in the mixer can drift unnoticed",
     "        for (std::size_t i = 0; i < count; ++i)",
     "        for (std::size_t i = 0; i + 1 < count; ++i)"),

    ("differs ignores the first source",
     "the loop started one in, so the master's own slot can drift unnoticed",
     "        for (std::size_t i = 0; i < count; ++i)",
     "        for (std::size_t i = 1; i < count; ++i)"),

    ("differs reads one past the count",
     "a half open range read as inclusive, which is a read past both arrays",
     "        for (std::size_t i = 0; i < count; ++i)",
     "        for (std::size_t i = 0; i <= count; ++i)"),

    ("differs compares the mirror slot",
     "each report compared against the record for a different source",
     "            if (reported[i] != latencies[i])",
     "            if (reported[i] != latencies[count - 1 - i])"),

    ("differs stops at the first agreement",
     "the loop returning on the wrong condition, so one unchanged source hides every changed one behind it",
     """            if (reported[i] != latencies[i])
                return true;""",
     """            if (reported[i] == latencies[i])
                return false;"""),

    ("a count mismatch is compared as the shorter prefix",
     "the same mistake written so it cannot fault: the overlap compared and the disagreement ignored",
     """        if (count != latencies.size())
            return true;

        for (std::size_t i = 0; i < count; ++i)""",
     "        for (std::size_t i = 0; i < count && i < latencies.size(); ++i)"),

    ("the busy check comes before the outstanding check",
     "the two guards in the wrong order, so an idle poll during a take is answered wait with nothing outstanding",
     """        if (! outstanding)
            return Action::nothing;""",
     """        if (state.mustWait())
            return Action::wait;

        if (! outstanding)
            return Action::nothing;"""),

    ("the layout multiplies the insert by the wrong dimension",
     "two plugins come to share one figure, so a change in one is compared against the other",
     """        return (std::size_t) insert * (std::size_t) fxSlots + (std::size_t) slot;""",
     """        return (std::size_t) insert * (std::size_t) inserts + (std::size_t) slot;"""),

    ("the channels start one entry early",
     "the last effect slot and the first instrument channel share a figure",
     """        return (std::size_t) inserts * (std::size_t) fxSlots + (std::size_t) index;""",
     """        return (std::size_t) inserts * (std::size_t) fxSlots - 1 + (std::size_t) index;"""),

    ("the record is sized without the channels",
     "every instrument channel writes past the end of the record",
     """    constexpr std::size_t size() const noexcept { return channel (channels); }""",
     """    constexpr std::size_t size() const noexcept { return channel (0); }"""),

    ("a null reading consumes the report",
     "an unreadable reading falls through to the comparison, consuming a report nothing compared",
     """        if (reported == nullptr && count != 0)
            return Action::wait;""",
     """        if (false)
            return Action::wait;"""),

    ("a null reading is a difference",
     "nothing to compare treated as everything having changed, so an unreadable reading recomputes",
     """        if (reported == nullptr)
            return false;""",
     """        if (reported == nullptr)
            return true;"""),
]

# A survivor recorded here is a judgement, not a pass mark: the mutation
# changes no behaviour the header is responsible for. The reason has to say
# why, and the run fails if one of these starts being caught, because that
# means the reason has gone stale.
EXPECTED_SURVIVORS = {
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

        open(os.path.join(include, "PluginLatencyWatch.h"), "w").write(mutated)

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
