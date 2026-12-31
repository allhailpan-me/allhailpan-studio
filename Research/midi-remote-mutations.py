#!/usr/bin/env python3
"""
Mutation testing for Source/MidiRemote.h against Tests/MidiRemoteTest.cpp.

Every fault this header can have is silent. A knob that moves the wrong
control still moves something, a pan that cannot reach the middle still pans,
a footswitch that toggles twice per press still toggles, and a takeover rule
that lets the first message through still looks like it works right up until
somebody loads a project with the fader down and the knob up. So a passing
test says very little on its own, and this is the file that says whether it
says anything at all.

Each mutation is one deliberate, individually plausible mistake, aimed at the
places the header's own comments argue hardest about, because those are the
places somebody will one day read as redundant and simplify:

    "the bipolar map is written from intuition"   cc/127*2-1, which is what
        this gets written as by anybody who has not read the comment, and
        whose only symptom is a pan that cannot be returned to the middle
    "crossover drops its crossing test"           and
    "crossover drops its threshold test"         the two halves of Ardour's
        rule. A plausible implementation keeps one, and only one of the two
        failures shows up in casual use
    "a refused message is forgotten"             the state the header says is
        moved on whether or not the message was applied
    "a button is a level and not an edge"        the mute that buzzes
    "the channel nibble is lost"                 two surfaces merged into one,
        which passes every test that drives a single controller

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, including -D_GLIBCXX_ASSERTIONS and float-cast-overflow.
That is not a detail: the table is a std::array read by index, and several of
the mutations below move a bounds test by one, which is a read of the element
past the live count rather than a wrong answer. CLAUDE.md records a mutation
audit on this project being misled by exactly that, because a read one past
the end of a member array lands inside the next member and address sanitizer
has nothing to say about it. _GLIBCXX_ASSERTIONS is what sees those.

A mutation whose anchor text no longer appears exactly once in the header is
reported as a stale ANCHOR and fails the run. It is not counted as a survivor:
an unmutated file compiles clean and passes, which a harness with a stale
anchor would otherwise print as SURVIVED, the strongest possible result from
no mutation at all.

    python3 Research/midi-remote-mutations.py          all of them
    python3 Research/midi-remote-mutations.py 4 9      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "MidiRemote.h")
TEST = os.path.join(ROOT, "Tests", "MidiRemoteTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined,float-cast-overflow",
    "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

# Pulled out because several mutations share them and they are long.
# The return line alone, and not the two statements of the map together.
# Anchored that way because the pair had an eleven line comment inserted
# between them when the symmetry fault was fixed, which left three of these
# mutations matching nothing at all and the harness reporting a score it had
# not measured. An anchor that spans a comment is an anchor that rots.
BIPOLAR = """        return (v - 64.0) / 63.0;"""

CROSSED = """        const bool crossed = here >= std::min (from, to) && here <= std::max (from, to);"""

PICKUP = """        if (mode == Takeover::pickUp)
            return crossed;"""

CROSSOVER_RETURN = """        return crossed && std::abs (to - from) < std::clamp (threshold, minThreshold, maxThreshold);"""

IS_PRESS = """        return clampCc (incoming) >= pressThreshold
            && (lastCc < 0 || clampCc (lastCc) < pressThreshold);"""

RECEIVE_TAIL = """                if (accepts (takeover, m.lastCc, toCc (m.target, currentValue), cc, threshold))
                {
                    action.kind  = Action::Kind::setValue;
                    action.value = toControl (m.target, cc);
                }
            }
            else if (isPress (m.lastCc, cc))
            {
                action.kind = Action::Kind::toggle;
            }

            m.lastCc = cc;"""

LEARN_SLOT = """            const int existing = find (channel, controller);
            const int slot = existing >= 0 ? existing : count;"""

FIND_BODY = """                if (mappings[(size_t) i].channel == channel
                      && mappings[(size_t) i].controller == controller)"""

CLEAR_TAIL = """            takeover = Takeover{};
            threshold = defaultThreshold;"""

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- the 7 bit value and the centre it has not got ---------------------

    ("the bipolar map is written from intuition",
     "cc/127*2-1, which puts the centre at 63.5 so a pan can never be returned to the middle",
     BIPOLAR,
     # Written through `v` so the fold's local is still used and the mutant
     # compiles without a warning about it. For every CC the test's centre and
     # symmetry checks look at, this is cc/127*2-1 exactly: at CC 64 it reads
     # +0.00787402, which is the figure the test prints.
     "        return v / 127.0 * 2.0 - 1.0;"),

    ("the fold is dropped",
     "CC 0 reading below hard left, and 128 positions where the symmetry argument buys 127",
     "        const double v = (double) std::max (1, clampCc (cc));",
     "        const double v = (double) clampCc (cc);"),

    ("the bipolar map divides by 64",
     "the obvious denominator: 128 values means 64 either side, and then nothing lands on the centre",
     BIPOLAR,
     "        return (v - 64.0) / 64.0;"),

    # The map as it was first written, which is the fault this test found
    # before the change merged: algebraically the same number, and one extra
    # rounding, so 24 of the 63 pairs stop mirroring each other by up to half
    # an ulp of one. Kept as a mutation because it is the form anybody would
    # write from the sentence "CC 1 is hard left", and because an exact
    # symmetry assertion is the only thing between the two.
    ("the bipolar map is written from the bottom of the travel rather than the centre",
     "algebraically identical, one more rounding, and 24 of 63 mirror pairs disagree",
     BIPOLAR,
     "        return (v - 1.0) / 63.0 - 1.0;"),

    ("the bipolar inverse divides by 64",
     "the same mistake in the inverse alone, so the pair stop being inverses",
     "std::lround ((std::clamp (v, -1.0, 1.0) + 1.0) * 63.0) + 1)",
     "std::lround ((std::clamp (v, -1.0, 1.0) + 1.0) * 64.0) + 1)"),

    ("the bipolar inverse drops the fold's offset",
     "the + 1 that undoes the fold removed, so every pan reads one CC low",
     "std::lround ((std::clamp (v, -1.0, 1.0) + 1.0) * 63.0) + 1)",
     "std::lround ((std::clamp (v, -1.0, 1.0) + 1.0) * 63.0))"),

    ("the unipolar map divides by 128",
     "the count of values rather than the top of the travel, so a fader never reaches unity",
     "        return (double) clampCc (cc) / (double) maxCc;",
     "        return (double) clampCc (cc) / 128.0;"),

    ("the unipolar inverse truncates",
     "a cast where a round was wanted, which costs one CC on most of the travel",
     "        return clampCc ((int) std::lround (std::clamp (v, 0.0, 1.0) * (double) maxCc));",
     "        return clampCc ((int) (std::clamp (v, 0.0, 1.0) * (double) maxCc));"),

    ("the clamp is dropped",
     "a controller value outside 0..127, or a stale index, reaching the arithmetic unchecked",
     "        return std::clamp (cc, minCc, maxCc);",
     "        return cc;"),

    ("a non-finite control value is not caught",
     "a pan that is not a number resolving to whatever lround happens to give rather than to the centre",
     """        if (! std::isfinite (v))
            return 64;""",
     ""),

    ("a pan is read as a fader",
     "the bipolar map never reached, so a pan knob covers the right half of the strip only",
     "        return t == Target::pan ? ccToBipolar (cc) : ccToUnipolar (cc);",
     "        return ccToUnipolar (cc);"),

    # ---- takeover: the three rules and what separates them -----------------

    ("crossover drops its crossing test",
     "the half that makes it a crossing: any small step applied wherever the knob happens to be",
     CROSSOVER_RETURN,
     "        return std::abs (to - from) < std::clamp (threshold, minThreshold, maxThreshold);"),

    ("crossover drops its threshold test",
     "the half that makes it a speed limit: a knob put down and picked up across the strip applied in full",
     CROSSOVER_RETURN,
     "        return crossed;"),

    ("the crossover threshold is inclusive",
     "a step of exactly the threshold accepted, which is Ardour's constant read one out",
     CROSSOVER_RETURN,
     "        return crossed && std::abs (to - from) <= std::clamp (threshold, minThreshold, maxThreshold);"),

    ("the crossover threshold is not clamped",
     "a figure out of a project file reaching the comparison, where a negative one locks the surface out",
     CROSSOVER_RETURN,
     "        return crossed && std::abs (to - from) < threshold;"),

    ("pick-up accepts on equality only",
     "a knob whose steps do not land exactly on the control never picking it up at all",
     PICKUP,
     """        if (mode == Takeover::pickUp)
            return to == here;"""),

    ("the crossing test excludes its lower end",
     "the control exactly at the start of the knob's step read as not crossed",
     CROSSED,
     "        const bool crossed = here > std::min (from, to) && here <= std::max (from, to);"),

    ("the crossing test excludes its upper end",
     "the same from the other end, so every pick-up arrives one message late",
     CROSSED,
     "        const bool crossed = here >= std::min (from, to) && here < std::max (from, to);"),

    ("the crossing test compares against the wrong end",
     "the incoming value tested for being between the control and the last value, which is a different claim",
     CROSSED,
     "        const bool crossed = to >= std::min (from, here) && to <= std::max (from, here);"),

    ("jump is not short circuited",
     "the rule that exists to apply everything subjected to the other two",
     """        if (mode == Takeover::jump)
            return true;""",
     ""),

    ("an unseeded mapping is judged from the bottom",
     "a mapping loaded from a project judged against CC 0 rather than against the control itself",
     "        const int from = lastCc < 0 ? clampCc (softwareCc) : clampCc (lastCc);",
     "        const int from = clampCc (lastCc);"),

    ("a refused message is forgotten",
     "the takeover state moved on only when the message was applied, so one distant value strands the knob",
     RECEIVE_TAIL,
     """                if (accepts (takeover, m.lastCc, toCc (m.target, currentValue), cc, threshold))
                {
                    action.kind  = Action::Kind::setValue;
                    action.value = toControl (m.target, cc);
                    m.lastCc = cc;
                }
            }
            else if (isPress (m.lastCc, cc))
            {
                action.kind = Action::Kind::toggle;
                m.lastCc = cc;
            }"""),

    ("the incoming value is not clamped in receive",
     "a value outside the range stored as the takeover state and compared against next time",
     "            const int cc = clampCc (ccValue);",
     "            const int cc = ccValue;"),

    ("receive's index guard is off by one",
     "a message applied to the slot past the live count, which is a stale mapping or a dead one",
     """            if (index < 0 || index >= count)
                return action;""",
     """            if (index < 0 || index > count)
                return action;"""),

    ("the default threshold is not Ardour's",
     "a constant the header cites moved, which loosens the speed limit on every surface",
     "    inline constexpr int defaultThreshold = 10;",
     "    inline constexpr int defaultThreshold = 20;"),

    # ---- the button edge ---------------------------------------------------

    ("a button is a level and not an edge",
     "a knob swept through its travel toggling at every message above the midpoint: a mute that buzzes",
     IS_PRESS,
     "        return clampCc (incoming) >= pressThreshold;"),

    ("the press boundary is off by one",
     "CC 64, which is the first value of the upper half under this header's own centre, read as not pressed",
     IS_PRESS,
     """        return clampCc (incoming) > pressThreshold
            && (lastCc < 0 || clampCc (lastCc) < pressThreshold);"""),

    ("the edge is read backwards",
     "a press recognised only while the previous value was already a press",
     IS_PRESS,
     """        return clampCc (incoming) >= pressThreshold
            && (lastCc < 0 || clampCc (lastCc) >= pressThreshold);"""),

    ("the first message to a loaded mapping is not a press",
     "the footswitch under a freshly loaded project doing nothing until it has been released once",
     IS_PRESS,
     """        return clampCc (incoming) >= pressThreshold
            && lastCc >= 0 && clampCc (lastCc) < pressThreshold;"""),

    ("a mute is continuous",
     "a button put through the takeover rules and handed a value, so it is set rather than toggled",
     "        return t == Target::fader || t == Target::pan;",
     "        return t == Target::fader || t == Target::pan || t == Target::mute;"),

    # ---- the table ---------------------------------------------------------

    ("learn appends a duplicate",
     "a controller learned twice holding two mappings, of which the table only ever reaches the first",
     LEARN_SLOT,
     """            const int existing = -1;
            const int slot = count;"""),

    ("find ignores the channel",
     "two surfaces sending CC 7 on different channels merged into one mapping",
     FIND_BODY,
     "                if (mappings[(size_t) i].controller == controller)"),

    ("findTarget ignores the insert",
     "every strip's copy of a control answering for every other strip's",
     "                if (mappings[(size_t) i].target == t && mappings[(size_t) i].insert == insert)",
     "                if (mappings[(size_t) i].target == t)"),

    ("forget leaves the vacated slot behind",
     "half of a forgotten mapping inherited by whatever is learned next",
     """            mappings[(size_t) (count - 1)] = {};
            --count;""",
     "            --count;"),

    ("forget's shift stops one short",
     "the last mapping duplicated over the one that should have closed the gap",
     "            for (int i = index; i + 1 < count; ++i)",
     "            for (int i = index; i + 2 < count; ++i)"),

    ("forgetTarget removes only the first",
     "a control the strip says is clear with a second knob still moving it",
     """            for (int index = findTarget (t, insert); index >= 0; index = findTarget (t, insert))
                forget (index);""",
     "            forget (findTarget (t, insert));"),

    ("clear leaves the threshold alone",
     "one project's smoothing setting carried into the next, which is the reset case CLAUDE.md names",
     CLEAR_TAIL,
     "            takeover = Takeover{};"),

    ("clear leaves the takeover rule alone",
     "the same leak through the other setting, so a new project starts on the last one's rule",
     CLEAR_TAIL,
     "            threshold = defaultThreshold;"),

    ("clear leaves the mappings behind",
     "the count reset and the rows left, so the next learn lands on a half built mapping",
     """            mappings = {};
            count = 0;""",
     "            count = 0;"),

    ("a loaded mapping is seeded after all",
     "a mapping read out of a project believing the hand is at CC 0",
     """            mappings[(size_t) find (channel, controller)].lastCc = -1;
            return true;""",
     "            return true;"),

    ("a mapping starts seeded",
     "the same thing from the other end: the default that says a mapping does not know where the hand is",
     "        int    lastCc     = -1;",
     "        int    lastCc     = 0;"),

    ("the master has a solo",
     "a knob wired to the one button AudioEngine::setSolo refuses, which is a knob wired to nothing",
     "        return ! (insert == 0 && t == Target::solo);",
     "        return true;"),

    ("the insert bound is off by one",
     "a mapping to the insert past the last one, which no strip answers for",
     "        if (insert < 0 || insert >= numInserts)",
     "        if (insert < 0 || insert > numInserts)"),

    ("learn does not check the controller",
     "a mapping to a Channel Mode message, which is not a controller at all",
     """            if (controller < 0 || controller >= numControllers)
                return false;""",
     ""),

    ("learn does not check the channel",
     "a mapping on a channel the wire cannot carry, which nothing will ever match",
     """            if (channel < 0 || channel >= numChannels)
                return false;""",
     ""),

    # ---- stored ids --------------------------------------------------------

    ("an unknown target id resolves to the first entry",
     "the failure ModMatrix.h's rule exists to prevent: a mapping nobody recognises moving the fader",
     """                out = targetAt (i);
                return true;
            }

        return false;""",
     """                out = targetAt (i);
                return true;
            }

        out = Target::fader;
        return true;"""),

    ("an unknown takeover id is dropped",
     "the opposite rule applied to the setting that has no safe empty value",
     "        return Takeover{};",
     "        return Takeover::jump;"),

    ("two takeover ids are swapped",
     "every project that saved pick-up loading as jump, and every knob throwing its fader",
     """            case 1:  return Takeover::pickUp;
            case 2:  return Takeover::jump;""",
     """            case 1:  return Takeover::jump;
            case 2:  return Takeover::pickUp;"""),

    ("two target ids are swapped",
     "every saved pan mapping loading as a mute",
     """            case 1:  return Target::pan;
            case 2:  return Target::mute;""",
     """            case 1:  return Target::mute;
            case 2:  return Target::pan;"""),

    ("the first takeover entry is not the fallback",
     "the entry an unresolvable id and a zero initialised value land on moved off the rule that cannot throw a fader",
     """            case 1:  return Takeover::pickUp;
            case 2:  return Takeover::jump;
            default: return Takeover::crossover;""",
     """            case 1:  return Takeover::crossover;
            case 2:  return Takeover::jump;
            default: return Takeover::pickUp;"""),

    ("the first target entry is not the fallback",
     "the same from the target side: an index nobody recognises landing on the pan rather than the fader",
     """            case 1:  return Target::pan;
            case 2:  return Target::mute;
            case 3:  return Target::solo;
            default: return Target::fader;""",
     """            case 1:  return Target::fader;
            case 2:  return Target::mute;
            case 3:  return Target::solo;
            default: return Target::pan;"""),

    ("a target index is duplicated",
     "one of the four controls unreachable from a saved id, so every mapping to it is dropped on load",
     "            case 3:  return Target::solo;",
     "            case 3:  return Target::mute;"),
]

# A survivor that is a genuine no-op rather than a gap, with the reason. Named
# here so the run fails if one of them is ever caught, which would mean the
# reason has stopped being true.
EXPECTED_SURVIVORS = {
    "two takeover ids are swapped":
        "a genuine no-op, and the header's whole argument is the reason it is one. Nothing is "
        "saved by number: `takeoverToStored` switches on the enumerator and `takeoverFromStored` "
        "finds an id by walking `takeoverAt` and comparing the string it yields, so swapping two "
        "entries changes the order the walk visits them in and nothing else. The round trip still "
        "holds for every rule, the fallback is `Takeover{}` rather than `takeoverAt (0)`, and no "
        "stored project and no comparison anywhere reads the index. What the swap does change is "
        "the order the entries would appear in a menu, which is not a correctness property and is "
        "not the kind of thing a test should pin. The part of the ordering that IS load bearing, "
        "that index 0 is the enumerator a zero initialised value takes, is asserted by "
        "`theFirstEntryOfEachListIsTheSafeOne` and the mutation that moves it is caught. Kept as "
        "a mutation because the day somebody writes an index into an .ahp file this stops being a "
        "no-op, and then this entry turns into a NO LONGER A SURVIVOR line instead of silence.",

    "two target ids are swapped":
        "the same no-op on the target side, for the same reason: `targetFromStored` resolves by "
        "string and `targetToStored` switches on the enumerator, so neither depends on which index "
        "yields which control. The two properties of `targetAt` that are real, that it reaches "
        "every control exactly once and that index 0 is `Target{}`, are both asserted, and the "
        "mutations that break either of them are caught.",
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

        open(os.path.join(include, "MidiRemote.h"), "w").write(mutated)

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
