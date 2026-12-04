#!/usr/bin/env python3
"""
Mutation testing for the per insert monitor override: Source/MonitorRule.h
against Tests/MonitorRuleTest.cpp.

Why this file exists at all. #104 merged the override with "two independent
mutation passes with the sanitizers, 62 tried and 60 caught, both survivors
provable no-ops" in its own description, and nothing in the repository
reproduces that. Every other night that measured a score left its harness
behind: send-tap, spectrum, noise-shape, clip-resample, warp and
latency-calibration are all here. CLAUDE.md's rule about a measured number is
that the measurement has to still run, and the auditor's job description says
to check that a claimed figure came from something still in the tree. So this
is an independent pass with its own mutations rather than a transcription of a
list nobody kept, and the number it reports is this file's own.

The mutations are aimed at the two things this header is for, which are not the
same thing:

  - the table. Whether a player hears themselves, under a gate, a rule, a
    transport, an arm and now one strip's own answer. A cell transposed here
    does not error and does not crackle. It is heard once, as "I cannot hear
    myself", by somebody holding a guitar.
  - the implication between the two predicates. `inputAudible` is what the
    device callback asks per block; `mayBeAudible` is what
    AudioEngine::updateLatency asks under the graph lock to decide whether an
    insert is exempt from delay compensation. If the callback can open an input
    the graph did not exempt, the player hears themselves through the full
    compensation delay of whatever plugins are loaded elsewhere, with nothing
    on screen to say so. Several mutations below break one predicate and leave
    the other alone for exactly that reason: a mutation that breaks both the
    same way is the easy case.

And at the file format. The override is one attribute per INSERT in an .ahp, so
its stored numbers are fixed for ever: a mutation that swaps two of them turns
every project somebody has already saved into a different project, and the
direction that matters is the one where a strip saved as "never" comes back as
"always", which is a live microphone in somebody's headphones.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages of bounds
checks elsewhere in this project looked like they survived, and every one was
an out of bounds read that the sanitized suite catches and a plain -O2 build
does not.

    python3 Research/monitor-override-mutations.py          all of them
    python3 Research/monitor-override-mutations.py 4 17      just those two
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

TESTS = ["MonitorRuleTest.cpp"]

# The two override switches are textually identical apart from the `insert.`
# that one of them reads through, which is what makes them separately
# addressable. Written out here once so the mutations below stay readable.
AUDIBLE_SWITCH = """        switch (insert.overrideChoice)
        {
            case Override::never:  return false;
            case Override::always: return true;
            case Override::automatic: break;
        }"""

GRAPH_SWITCH = """        switch (overrideChoice)
        {
            case Override::never:  return false;
            case Override::always: return true;
            case Override::automatic: break;
        }"""

GATE_SWITCH = """        switch (choice)
        {
            case Choice::off:    return false;
            case Choice::always: return true;
            case Choice::armed:  break;
        }"""

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- where the override sits in the order ---------------------------
    ('override read after the gate',
     'Choice::off takes away a strip forced on, and the graph then disagrees with the callback',
     AUDIBLE_SWITCH + "\n\n        // A value this header does not define, which only a bad cast can",
     GATE_SWITCH + "\n\n        // A value this header does not define, which only a bad cast can"),

    # The first version of this mutation added `&& overrideChoice != always` to
    # the idle guard and reported as a survivor. It was a no-op of the harness
    # rather than of the header: the override switch returns above that line,
    # so under `always` the guard is never reached and the clause is dead code.
    # A harness mutation that cannot be reached tests nothing and reads exactly
    # like a gap in the test, which is the failure Tests/run.sh's own comment
    # warns about from the other direction. Written as the real reordering now.
    ('the override is read after the arm',
     'a strip forced on is silent until it is armed, which is the use Apple name for the control',
     AUDIBLE_SWITCH,
     """        switch (insert.overrideChoice)
        {
            case Override::never:  return false;
            case Override::always: break;
            case Override::automatic: break;
        }

        if (insert.overrideChoice == Override::always
            && insert.capture != Capture::idle)
            return true;"""),

    ('hasInput tested after the override',
     'a strip with nothing plugged in is monitored because somebody forced it on',
     "        if (! insert.hasInput)\n            return false;",
     "        if (! insert.hasInput && insert.overrideChoice != Override::always)\n            return false;"),

    ('hasInput dropped from the graph',
     'the graph exempts sixteen inserts with nothing plugged into them',
     "        // In front of everything, for the same reason as above.\n        if (! hasInput)\n            return false;",
     "        // In front of everything, for the same reason as above.\n        if (false)\n            return false;"),

    # ---- the override's own three values --------------------------------
    ('always and never swapped in the callback',
     'the reamp return is in the room and the microphone somebody wanted is not',
     AUDIBLE_SWITCH,
     """        switch (insert.overrideChoice)
        {
            case Override::never:  return true;
            case Override::always: return false;
            case Override::automatic: break;
        }"""),

    ('always and never swapped in the graph',
     'the exemption lands on the strip nobody can be heard through',
     GRAPH_SWITCH,
     """        switch (overrideChoice)
        {
            case Override::never:  return true;
            case Override::always: return false;
            case Override::automatic: break;
        }"""),

    ('never defers instead of deciding',
     'the talkback microphone is live whenever the project rule says so',
     AUDIBLE_SWITCH,
     """        switch (insert.overrideChoice)
        {
            case Override::never:  break;
            case Override::always: return true;
            case Override::automatic: break;
        }"""),

    ('always defers instead of deciding',
     'the whole purpose Apple state for the control does nothing',
     AUDIBLE_SWITCH,
     """        switch (insert.overrideChoice)
        {
            case Override::never:  return false;
            case Override::always: break;
            case Override::automatic: break;
        }"""),

    ('the override is not read by the callback at all',
     'the control saves, loads, draws and does nothing, and the graph exempts on it anyway',
     AUDIBLE_SWITCH,
     "        // the override, read nowhere"),

    ('the override is not read by the graph at all',
     'the pre-104 expression: a strip forced on with the gate off hears itself through the whole plugin delay',
     GRAPH_SWITCH,
     "        // the override, read nowhere"),

    ('an unrecognised override is silence in the callback',
     'the guard defeats the feature it guards: a bad cast takes a player input away',
     AUDIBLE_SWITCH,
     """        switch (insert.overrideChoice)
        {
            case Override::never:  return false;
            case Override::always: return true;
            case Override::automatic: break;
            default: return false;
        }"""),

    ('an unrecognised override is silence in the graph only',
     'the two predicates disagree about a value neither of them defines',
     GRAPH_SWITCH,
     """        switch (overrideChoice)
        {
            case Override::never:  return false;
            case Override::always: return true;
            case Override::automatic: break;
            default: return false;
        }"""),

    # ---- the graph's own predicate --------------------------------------
    ('the graph exempts anything with an input',
     'the useless predicate the header names: sound, and the saving never is for never happens',
     "        return choice != Choice::off;",
     "        return true;"),

    ('the graph reads the gate as always only',
     'an armed strip on Choice::armed is monitored and compensated at the same time',
     "        return choice != Choice::off;",
     "        return choice == Choice::always;"),

    ('the graph ignores the gate',
     'every wired strip stays exempt with monitoring switched off',
     "        return choice != Choice::off;",
     "        return choice != Choice::always;"),

    # ---- the rule table ------------------------------------------------
    ('the idle guard tests the wrong state',
     'an armed strip is silent and an unarmed one is live',
     "        if (insert.capture == Capture::idle)\n            return false;",
     "        if (insert.capture == Capture::armed)\n            return false;"),

    ('the idle guard is gone',
     'every wired strip is monitored under Choice::armed whether it is armed or not',
     "        if (insert.capture == Capture::idle)\n            return false;",
     "        if (false)\n            return false;"),

    ('being recorded means not idle',
     'whileRecording opens the input on an armed strip with no take running',
     "        const bool beingRecorded = insert.capture == Capture::recording;",
     "        const bool beingRecorded = insert.capture != Capture::idle;"),

    ('the tape machine rule takes both terms',
     'the one cell that separates it from whileRecording goes the other way: input while recording only',
     "            case Rule::tapeMachine:    return beingRecorded || ! transport.rolling;",
     "            case Rule::tapeMachine:    return beingRecorded && ! transport.rolling;"),

    ('the tape machine rule reads the transport the wrong way round',
     'the input is open during playback and shut when the transport is stopped, which is the opposite of the published rule',
     "            case Rule::tapeMachine:    return beingRecorded || ! transport.rolling;",
     "            case Rule::tapeMachine:    return beingRecorded || transport.rolling;"),

    ('whileRecording collapses onto whileArmed',
     'the menu offers three rules and two of them are one',
     "            case Rule::whileRecording: return beingRecorded;",
     "            case Rule::whileRecording: return true;"),

    ('whileArmed collapses onto whileRecording',
     'the rule this studio always had takes a player input away until a take runs',
     "            case Rule::whileArmed:     return true;",
     "            case Rule::whileArmed:     return beingRecorded;"),

    # This one was first written as an edit to the comment above the line
    # rather than to the line, so it changed nothing and reported as a
    # survivor. Recorded because it is the same mistake as the one above and
    # the pair of them is the argument for reading a mutation harness's own
    # survivors as suspect before reading them as findings.
    ('an unrecognised rule opens the input',
     'a rule nobody can name is monitored through whatever the player has in their ears',
     "        // loaded project never arrives here.\n        return false;",
     "        // loaded project never arrives here.\n        return true;"),

    # ---- the numbers an .ahp carries ------------------------------------
    ('always and never swap their stored numbers',
     'every strip somebody saved as never comes back as always: a live microphone they did not ask for',
     "            case Override::always:    return 1;\n            case Override::never:     return 2;",
     "            case Override::always:    return 2;\n            case Override::never:     return 1;"),

    ('an unreadable stored override becomes never',
     'a strip goes silent on load with nothing on screen to say why',
     "            case 0:  return Override::automatic;\n            case 1:  return Override::always;\n            case 2:  return Override::never;\n            default: return defaultOverride;",
     "            case 0:  return Override::automatic;\n            case 1:  return Override::always;\n            case 2:  return Override::never;\n            default: return Override::never;"),

    ('a stored zero loads as always',
     'every project saved before 13, and every strip nobody has touched, opens with its input live',
     "            case 0:  return Override::automatic;\n            case 1:  return Override::always;",
     "            case 0:  return Override::always;\n            case 1:  return Override::always;"),

    ('menu order is off by one',
     'the menu sets the value under the one it draws',
     "    inline constexpr Override overrideAt (int index) noexcept\n    {\n        return overrideFromStored (index);",
     "    inline constexpr Override overrideAt (int index) noexcept\n    {\n        return overrideFromStored (index + 1);"),

    ('a bad cast stores as always',
     'a value nobody recognises in memory becomes a live input on disk',
     "    inline constexpr int overrideToStored (Override o) noexcept\n    {\n        switch (o)\n        {\n            case Override::automatic: return 0;",
     "    inline constexpr int overrideToStored (Override o) noexcept\n    {\n        if ((int) o < 0 || (int) o > 2) return 1;\n        switch (o)\n        {\n            case Override::automatic: return 0;"),

    # ---- the defaults, which are what every old project loads as --------
    ('the default override forces every strip on',
     'every project made before this existed opens with sixteen live inputs',
     "    inline constexpr Override defaultOverride = Override::automatic;",
     "    inline constexpr Override defaultOverride = Override::always;"),

    ('an unfilled Insert forces itself on',
     'the member initialiser is the only part of the struct a call site can leave out',
     "        Override overrideChoice = Override::automatic;",
     "        Override overrideChoice = Override::always;"),

    ('numOverrides says two',
     'the third value is unreachable from the menu and from the strip button',
     "    inline constexpr int numOverrides = 3;",
     "    inline constexpr int numOverrides = 2;"),

    # ---- the words, which are the only report of a strip gone silent ----
    ('the menu names for automatic and never swapped',
     'the label says the opposite of what the strip does',
     '            case Override::automatic: return "Follow the project rule";\n            case Override::always:    return "Always monitor this input";\n            case Override::never:     return "Never monitor this input";',
     '            case Override::automatic: return "Never monitor this input";\n            case Override::always:    return "Always monitor this input";\n            case Override::never:     return "Follow the project rule";'),

    ('the strip word for never is "off"',
     'two offs in one feature, one global and one per insert, with nothing to say which is which',
     '            case Override::never:     return "none";',
     '            case Override::never:     return "off";'),

    ('the rule names for whileArmed and tapeMachine swapped',
     'the menu offers the tape machine rule and sets the one this studio always had',
     '            case Rule::whileArmed:     return "Monitor whenever a strip is armed";\n            case Rule::whileRecording: return "Monitor only while recording";\n            case Rule::tapeMachine:    return "Monitor like a tape machine: stopped and recording, not during playback";',
     '            case Rule::whileArmed:     return "Monitor like a tape machine: stopped and recording, not during playback";\n            case Rule::whileRecording: return "Monitor only while recording";\n            case Rule::tapeMachine:    return "Monitor whenever a strip is armed";'),

    ('the strip words for automatic and always swapped',
     'the strip reads live while it is following the project rule, and auto while it is forced open',
     '            case Override::automatic: return "auto";\n            case Override::always:    return "live";',
     '            case Override::automatic: return "live";\n            case Override::always:    return "auto";'),

    ('the strip words are no longer one width',
     'the widest state decides the fit on a 66 pixel strip and nobody chose it',
     '            case Override::automatic: return "auto";',
     '            case Override::automatic: return "project";'),
]

# A survivor that is here is one somebody has already thought about. A survivor
# that is not is a gap and the test is not finished.
EXPECTED_SURVIVORS = {
}


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # The whole of Source is copied and the mutation applied in the copy,
        # rather than putting one mutated header on an include path ahead of
        # the real tree. A quoted include resolves against the directory of the
        # file doing the including before it looks at any -I path, so a header
        # that includes a mutated neighbour would compile against the real one.
        # Research/send-tap-mutations.py records that getting this wrong once
        # produced a clean report over mutations nothing had seen.
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, "MonitorRule.h")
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
            print("%-10s %2d  %-46s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the test, %d would not compile, %d survived, "
          "%d anchors stale" % (len(results), caught, nobuild, len(survived), len(anchor)))

    unexpected = [r for r in survived if r[1] not in EXPECTED_SURVIVORS]

    for r in survived:
        if r[1] in EXPECTED_SURVIVORS:
            print("  expected survivor    %2d  %s" % (r[0], r[1]))
            print("                           because %s" % EXPECTED_SURVIVORS[r[1]])
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (r[0], r[1], r[2]))

    # The other direction: an expected survivor that is now caught means the
    # reason written beside it has stopped being true, or the test has grown to
    # cover it, and either way this file is out of date.
    ran = {MUTATIONS[r[0]][0] for r in results}
    caught_names = {r[1] for r in results if r[3] == "CAUGHT"}

    for name in sorted(n for n in EXPECTED_SURVIVORS if n in ran and n in caught_names):
        print("  NO LONGER A NO-OP    %s" % name)
        print("                       it was expected to survive because %s"
              % EXPECTED_SURVIVORS[name])

    for r in anchor:
        print("  STALE ANCHOR         %2d  %s  %s" % (r[0], r[1], r[4]))

    ok = not unexpected and not anchor and not [n for n in EXPECTED_SURVIVORS
                                                if n in ran and n in caught_names]

    if ok:
        print()
        print("Every mutation was caught, or survived for a reason this file records.")

    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
