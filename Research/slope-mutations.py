#!/usr/bin/env python3
"""
Mutation testing for Source/Synth/Slope.h against Tests/SlopeTest.cpp.

Kept rather than reported and thrown away, so that the score can be rechecked
and the gaps this run closed can be shown still closed.

Why this header. It is one object that is honestly three: fired once it is an
envelope, left cycling it is an LFO, and cycled fast it is an oscillator, and
`Synth/Lfo.h` and `Synth/Voice.h` both build on it, so every PAN One patch with
an envelope or a sweep in it runs through this arithmetic. What goes wrong in
here is a time that is not the time the dial promises, which is the kind of
fault that is heard as the instrument being slightly wrong and never as
anything breaking.

The mutations are aimed at the two places the header argues hardest, because
those are the places a later reader will see as redundant and simplify:

    "the leftover is carried as it stands"      THE REAL FAULT THIS RUN FOUND.
        One line: subtract one from the position and go on, reading a fraction
        of the rise as a fraction of the fall. Measured on a slope
        rising in 0.3 ms and falling in 0.35 s at 44.1 kHz: a period 5.81 per
        cent short, which is 6.17 per cent fast in the rate the test prints
    "the conversion is upside down"             the same line written with the
        ratio the other way up, which is what somebody reconstructing it from
        memory has an even chance of writing
    "the floor is asked about the wrong way"    the NaN hole: every comparison
        against a NaN is false, so `seconds < floor` lets one through where
        `! (seconds > floor)` catches it
    "the increments start at zero"              the unconfigured section: a
        slope that reports itself running and produces silence
    "a retrigger starts from the bottom"        the click the header's trigger
        comment exists to prevent

The broken copies are compiled WITH THE SANITIZERS, with the flags
Tests/run.sh uses, including float-cast-overflow, which GCC leaves out of
-fsanitize=undefined and which this project has been bitten by before.

A mutation whose anchor text no longer appears exactly once is reported as a
stale ANCHOR and fails the run, rather than being counted as a survivor: an
unmutated file passes, so a stale anchor would otherwise print as the
strongest possible result from no mutation at all.

    python3 Research/slope-mutations.py          all of them
    python3 Research/slope-mutations.py 4 9      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "Synth", "Slope.h")
TEST = os.path.join(ROOT, "Tests", "SlopeTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined,float-cast-overflow",
    "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

CONVERSION = """            position = finishing > 0.0 ? leftover * (starting / finishing) : 0.0;"""

ADVANCE = """        position += falling ? fallIncrement : riseIncrement;"""

OUTPUT = """        output = falling ? 1.0 - travelled : travelled;"""

FINISH = """                if (! cycling)
                {
                    running = false;
                    position = 0.0;
                    output = 0.0;
                    return output;
                }"""

INCREMENTS = """        riseIncrement = 1.0 / (rise * sampleRate);
        fallIncrement = 1.0 / (fall * sampleRate);"""

DEFAULTS = """    double riseIncrement = 1.0 / (rise * sampleRate);
    double fallIncrement = 1.0 / (fall * sampleRate);"""

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- the segment boundary: the fault this run found --------------------

    ("the leftover is carried as it stands",
     "THE REAL FAULT: a fraction of the finished segment read as a fraction of the next one",
     CONVERSION,
     "            position = leftover;"),

    ("the conversion is upside down",
     "the ratio the other way up, which overshoots the new segment by as much as dropping it undershoots",
     CONVERSION,
     "            position = finishing > 0.0 ? leftover * (finishing / starting) : 0.0;"),

    ("the leftover is thrown away",
     "every segment starting exactly at zero, so each one is rounded up to a whole sample and the period drifts long",
     CONVERSION,
     "            position = 0.0;"),

    ("the subtraction is forgotten",
     "the whole position carried across rather than the part past the end, so the next segment starts past its own end",
     "            const double leftover  = position - 1.0;",
     "            const double leftover  = position;"),

    ("the leftover is read after the flip",
     "the finishing segment's increment read once the direction has already changed, so the ratio is always one",
     "            const double finishing = falling ? fallIncrement : riseIncrement;",
     "            const double finishing = falling ? riseIncrement : fallIncrement;"),

    ("one crossing a sample",
     "a while that only goes round once, so a segment shorter than a sample cannot be got through",
     "        while (position >= 1.0)",
     "        if (position >= 1.0)"),

    ("the crossing is strict",
     "a position of exactly one left in the finished segment rather than moved into the next",
     "        while (position >= 1.0)",
     "        while (position > 1.0)"),

    # ---- which way the two segments run ------------------------------------

    ("the output is inverted",
     "the rise falling and the fall rising, which is a slope upside down",
     OUTPUT,
     "        output = falling ? travelled : 1.0 - travelled;"),

    ("the fall runs at the rise's rate",
     "one time doing the work of both, so the fall dial does nothing",
     ADVANCE,
     "        position += riseIncrement;"),

    ("the two increments are swapped",
     "the rise taking the fall's time and the fall the rise's",
     INCREMENTS,
     "        riseIncrement = 1.0 / (fall * sampleRate);\n        fallIncrement = 1.0 / (rise * sampleRate);"),

    ("a one shot never stops",
     "an envelope that cycles, so a note allocated to it is never reported finished",
     FINISH,
     "                if (false)\n                {\n                    running = false;\n                    position = 0.0;\n                    output = 0.0;\n                    return output;\n                }"),

    ("a one shot stops at the top",
     "the fall skipped: the envelope finishing at the end of its rise",
     "            if (! falling)\n            {\n                falling = true;\n            }",
     "            if (! falling)\n            {\n                falling = true;\n                if (! cycling)\n                {\n                    running = false;\n                    position = 0.0;\n                    output = 0.0;\n                    return output;\n                }\n            }"),

    # ---- the shape -----------------------------------------------------------

    ("the shape is inverted",
     "logarithmic and exponential swapped, so every dial in every patch bends the other way",
     "        const double power = std::pow (3.0, shape);",
     "        const double power = std::pow (3.0, -shape);"),

    ("the bend's ends are three halves",
     "a gentler curve than the header specifies, which is a different dial with the same markings",
     "        const double power = std::pow (3.0, shape);",
     "        const double power = std::pow (1.5, shape);"),

    ("the bend is applied as its own reciprocal",
     "the same inversion arriving at the other end of the expression",
     "        return std::pow (x, power);",
     "        return std::pow (x, 1.0 / power);"),

    ("the straight centre is not straight",
     "a shape control whose middle is nearly linear, which the header says is the thing nobody notices and everybody works around",
     "        const double power = std::pow (3.0, shape);",
     "        const double power = std::pow (3.0, shape) + 0.02;"),

    ("the bend's floor is dropped",
     "a negative position raised to a fractional power, which is not a number",
     "        if (x <= 0.0) return 0.0;",
     "        if (x < -1.0) return 0.0;"),

    ("the bend's ceiling is dropped",
     "a position past the end raised to a power rather than held at the top",
     "        if (x >= 1.0) return 1.0;\n",
     ""),

    ("the straight short circuit is dropped",
     "the shape of nothing going through the power rather than round it",
     "        if (shape == 0.0)\n            return x;\n\n        // Three at the ends",
     "        // Three at the ends"),

    # ---- the retrigger -------------------------------------------------------

    ("a retrigger starts from the bottom",
     "the click the header's trigger comment exists to prevent: a fall at 0.8 stepping to nothing",
     "        position = positionForOutput (output);",
     "        position = 0.0;"),

    ("the retrigger inverse is not an inverse",
     "the bend applied again instead of undone, so a retrigger on a bent shape steps",
     "        return std::pow (value, 1.0 / std::pow (3.0, shape));",
     "        return std::pow (value, std::pow (3.0, shape));"),

    ("the retrigger ignores the shape",
     "the height read off a straight line whatever the shape, so the step grows with the bend",
     "        return std::pow (value, 1.0 / std::pow (3.0, shape));",
     "        return value;"),

    ("a retrigger does not turn it round",
     "a retrigger during a fall picking up at the right height and carrying on downward",
     "        falling = false;\n        running = true;",
     "        running = true;"),

    # ---- the guards ----------------------------------------------------------

    ("the floor is asked about the wrong way",
     "THE NaN HOLE: a time that is not a number falling through both comparisons and poisoning the slope for good",
     "        if (! (seconds > 0.00025)) return 0.00025;",
     "        if (seconds < 0.00025) return 0.00025;"),

    ("the floor is ten times too high",
     "the top of where this is an oscillator taken away, so the fastest it will go is four hundred cycles a second",
     "        if (! (seconds > 0.00025)) return 0.00025;",
     "        if (! (seconds > 0.0025)) return 0.0025;"),

    ("the ceiling is a tenth of what it was",
     "the longest sweep cut from ten minutes to one",
     "        if (seconds > 600.0)       return 600.0;",
     "        if (seconds > 60.0)       return 60.0;"),

    ("the rate guard is dropped",
     "a sample rate of nothing dividing, and a negative one running the slope backwards",
     "        sampleRate = newRate > 0.0 ? newRate : 44100.0;",
     "        sampleRate = newRate;"),

    ("the increments start at zero",
     "THE UNCONFIGURED SECTION: a slope nobody configured reporting itself running and producing silence",
     DEFAULTS,
     "    double riseIncrement = 0.0;\n    double fallIncrement = 0.0;"),

    # ---- what it says about itself -------------------------------------------

    ("the rate is one over the rise",
     "cyclesPerSecond answering with one of the two numbers it was set rather than the one it is asked for",
     "    double cyclesPerSecond() const noexcept { return 1.0 / (rise + fall); }",
     "    double cyclesPerSecond() const noexcept { return 1.0 / rise; }"),

    ("the rate is taken off the increments",
     "the same figure recomputed from the sample rate, which is right until the sample rate is not what it was",
     "    double cyclesPerSecond() const noexcept { return 1.0 / (rise + fall); }",
     "    double cyclesPerSecond() const noexcept { return riseIncrement + fallIncrement; }"),

    ("a reset leaves a cycling slope stopped",
     "an LFO that needs a note before it will run, where the whole point of cycling is that it does not",
     "        running = cycling;",
     "        running = false;"),

    ("a reset leaves the output where it was",
     "a slope that starts its next life part way up, so a retrigger after a reset is not a retrigger from nothing",
     "        position = 0.0;\n        output = 0.0;\n        falling = false;",
     "        position = 0.0;\n        falling = false;"),

    # ---- the pair ------------------------------------------------------------
    #
    # Mutations 5 and 17 each survive, and the reason is that each is caught by
    # the other's guard: the `while` is what keeps a position of one or more
    # from ever reaching `bend`, and `bend`'s ceiling is what holds such a
    # position at the top if one ever does. Removing either alone changes no
    # output. Removing both is the case they jointly exclude, and it is in here
    # so that neither can be read as dead code and taken out.

    # ---- the guards an audit found unreachable, now that they are reachable --

    ("a reset leaves the direction where it was",
     "a cycling slope coming out of a reset at the top and walking down, where it should come out at nothing",
     "        position = 0.0;\n        output = 0.0;\n        falling = false;",
     "        position = 0.0;\n        output = 0.0;"),

    ("the conversion's guard is dropped",
     "nothing times infinity at a segment boundary when an increment has underflowed to zero",
     CONVERSION,
     "            position = leftover * (starting / finishing);"),

    ("the increments restate a wrong time",
     "the unconfigured defaults disagreeing with the times they are supposed to come from",
     "    double riseIncrement = 1.0 / (rise * sampleRate);",
     "    double riseIncrement = 1.0 / (0.5 * sampleRate);"),

    ("the increments restate a wrong rate",
     "the same, at a rate no device is opening at",
     "    double riseIncrement = 1.0 / (rise * sampleRate);\n    double fallIncrement = 1.0 / (fall * sampleRate);",
     "    double riseIncrement = 1.0 / (rise * 8000.0);\n    double fallIncrement = 1.0 / (fall * 8000.0);"),

    ("the shape clamp is one sided",
     "a shape past the logarithmic end, which underflows the power to nothing and makes the rise an instant step",
     "        shape = amount < -1.0 ? -1.0 : (amount > 1.0 ? 1.0 : amount);",
     "        shape = amount > 1.0 ? 1.0 : amount;"),

    ("the shape's range is twice what it says",
     "a control that goes half as far again as the header declares in both directions",
     "        shape = amount < -1.0 ? -1.0 : (amount > 1.0 ? 1.0 : amount);",
     "        shape = amount < -2.0 ? -2.0 : (amount > 2.0 ? 2.0 : amount);"),

    ("the shape's NaN falls through",
     "the same hole clampTime had, in the one setter a reset cannot recover from",
     "        if (std::isnan (amount))\n        {\n            shape = 0.0;\n            return;\n        }\n\n",
     ""),

    ("a lost shape lands on an end",
     "a shape nobody recognises becoming the most bent curve the control offers rather than the plainest one",
     "            shape = 0.0;\n            return;",
     "            shape = -1.0;\n            return;"),

    ("both the loop and the ceiling",
     "a position past the end of its segment raised to a power, so the output leaves zero to one",
     [("        while (position >= 1.0)", "        if (position >= 1.0)"),
      ("        if (x >= 1.0) return 1.0;\n", "")],
     None),
]

# A survivor that is a genuine no-op rather than a gap, with the reason. Named
# here so the run fails if one of them is ever caught, which would mean the
# reason has stopped being true.
EXPECTED_SURVIVORS = {
    "one crossing a sample":
        "a genuine no-op, because the OTHER guard covers it, which is the whole finding "
        "here. At every rate the studio opens at, one turn of the loop is all that is ever "
        "wanted: a segment is at least a quarter of a millisecond, which is 11 samples at "
        "44.1 kHz, and the converted leftover is at most the arriving segment's own "
        "increment, so the position is always brought under one by a single subtraction. "
        "Below about 4 kHz, which `setSampleRate` accepts and which the out of range sweep "
        "now includes, a segment IS shorter than a sample and the `if` leaves the position "
        "far past the end of one; `bend`'s ceiling then holds the output at the top, so the "
        "waveform is wrong and still inside zero to one, and what is wrong about it is a "
        "slope cycling hundreds of times above Nyquist, which is nothing anybody can hear "
        "or ask for. Take BOTH guards away and the output leaves zero to one at -0.4422, "
        "which is mutation 32. So the loop and the ceiling are one mechanism with two "
        "halves, each individually unobservable and jointly load bearing, and that is "
        "exactly the shape of thing a later reader deletes as redundant.",

    "the crossing is strict":
        "a gap of one sample, deliberately not closed. A position lands on exactly 1.0 only "
        "where the time divides the sample rate exactly, and then `>` holds the top for one "
        "extra sample and hands the next segment a leftover of one increment instead of "
        "nothing, so that cycle is one sample long. The checks here are set at half a "
        "sample on an average and two samples on a single pass, and the correct code "
        "already uses 0.76 of that second figure: tightening to catch this would leave a "
        "third of a sample of headroom on a check that has to pass on three platforms. One "
        "sample of hold at the top of an envelope is not a fault anybody can hear, so the "
        "tolerance is the right thing to keep and this is recorded rather than chased.",

    "the bend's floor is dropped":
        "a genuine no-op, and mutation 26 is what proves it. `position` is only ever at or "
        "above nothing: it starts at nothing or at a converted leftover, and it is advanced "
        "by increments that are positive because `setSampleRate` refuses a rate that is not "
        "above zero. Drop that rate guard instead, which is mutation 26, and the test "
        "reports the output leaving zero to one. So the floor in `bend` is the second of "
        "two guards on one thing rather than the only one, and the first is the one with "
        "teeth.",

    "the bend's ceiling is dropped":
        "a genuine no-op on its own, for the mirror of the reason given for mutation 5: "
        "`bend` is called with `position` only after the `while` has brought it under one, "
        "so a position past the end cannot reach the power. Each of these two guards makes "
        "the other unobservable, which is exactly how a pair of them gets read as one too "
        "many and simplified. The pair mutation `both the loop and the ceiling` removes "
        "both and is caught, which is the evidence that neither is spare.",

    "the straight short circuit is dropped":
        "a genuine no-op, and the header's own claim is what makes it one. At a shape of "
        "nothing the power is std::pow (3.0, 0.0), which is exactly 1.0 on any conforming "
        "library, and std::pow (x, 1.0) is exactly x. So the branch and the power arrive "
        "at the same bits, which is why `theShapeMovesThePathAndNotTheEnds` reads the "
        "straight shape halfway up its rise at 0.49999999999997652, which is 2.35e-14 from "
        "a straight line's half, identically with the short circuit and without it. The short circuit is "
        "worth keeping for what it costs, not for what it changes: it takes two library "
        "calls a sample off every slope in every patch that has not bent its shape, which "
        "is most of them. Kept as a mutation because if a library ever returns 0.9999... "
        "for pow (3.0, 0.0) this turns into a NO LONGER A SURVIVOR line rather than "
        "silence.",
}


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        include = os.path.join(work, "include", "Synth")
        os.makedirs(include)

        source = open(HEADER).read()

        # A mutation is normally one edit. Where it is a list of them it is a
        # PAIR: two changes that are each harmless on their own because the
        # other guard catches them, made together to show that the pair is one
        # mechanism rather than two pieces of dead code.
        edits = old if isinstance(old, list) else [(old, new)]
        mutated = source

        for find, put in edits:
            if mutated.count(find) != 1:
                return (index, name, breaks, "ANCHOR",
                        "the text to mutate appears %d times" % mutated.count(find))

            mutated = mutated.replace(find, put, 1)

        if mutated == source:
            return (index, name, breaks, "ANCHOR", "the replacement is identical")

        open(os.path.join(include, "Slope.h"), "w").write(mutated)

        # The mutated header first, the real Source second, so everything else
        # the test includes is the real thing.
        binary = os.path.join(work, "mutant")
        compile_result = subprocess.run(
            [os.environ.get("CXX", "g++")] + FLAGS
            + ["-I", os.path.join(work, "include"), "-I", os.path.join(ROOT, "Source"),
               "-o", binary, TEST],
            capture_output=True, text=True)

        if compile_result.returncode != 0:
            last = compile_result.stderr.strip().splitlines()[-1:] or [""]
            return (index, name, breaks, "NO BUILD", last[0])

        env = dict(os.environ)
        env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1"

        try:
            run_result = subprocess.run([binary], capture_output=True, text=True,
                                        timeout=60, env=env)
        except subprocess.TimeoutExpired:
            # Sixty seconds against a test that takes a fifth of a second.
            # Two of the mutations below leave `position` at or above one
            # after the conversion, so the `while` that walks segment
            # boundaries never terminates: an unterminating loop is caught,
            # but waiting fifteen minutes to say so made the sweep useless.
            return (index, name, breaks, "CAUGHT", "the test did not finish")

        if run_result.returncode != 0:
            first = [line for line in run_result.stdout.splitlines() if "FAIL" in line]
            if first:
                detail = first[0].strip()
            elif "runtime error" in run_result.stderr or "ERROR: AddressSanitizer" in run_result.stderr:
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
        print()
        if r[1] in EXPECTED_SURVIVORS:
            print("SURVIVED (expected)  %s: %s" % (r[1], EXPECTED_SURVIVORS[r[1]]))
        else:
            print("SURVIVED (a gap)     %s  breaks: %s" % (r[1], r[2]))

    for name, reason in EXPECTED_SURVIVORS.items():
        if any(r[1] == name and r[3] == "CAUGHT" for r in results):
            print()
            print("NO LONGER A SURVIVOR  %s. The reason recorded for it has stopped being "
                  "true, so either the test or this note needs changing." % name)
            unexpected.append(name)

    if anchor:
        print()
        for r in anchor:
            print("STALE ANCHOR  %s: %s" % (r[1], r[4]))

    return 1 if (unexpected or anchor) else 0


if __name__ == "__main__":
    sys.exit(main())
