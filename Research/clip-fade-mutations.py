#!/usr/bin/env python3
"""
Mutation testing for Source/ClipFade.h against Tests/ClipFadeTest.cpp.

The header is live: `AudioEngine.h` holds a `ClipFade::Window` per playlist
entry and `renderAudioClips` multiplies every sample of every audio clip by
`gainAt`, in playback and in the bounce alike. What goes wrong in it is a click
at a clip edge, a hole in a join that was continuous, or a dip in the middle of
a clip nobody asked to dip.

`ClipFadeTest.cpp` is 1284 lines and reads as thorough. That is exactly the
claim this file exists to check, because the only way to tell a thorough test
from a thorough looking one is to break the code under it and watch.

Each mutation is one deliberate, individually plausible mistake, aimed where
the header's own comments argue hardest, because those are the lines somebody
will one day read as redundant and simplify:

    "the clamp to the clip is dropped"      the header argues at length that
        each fade is clamped to the clip BEFORE the ratio is taken, and that
        taking the ratio of what was asked for instead loses the de-click fade
        at the other end
    "the abutting join takes the fade"      the fault the header calls "the
        difference between de-clicking and damage": two consecutive automatic
        ramps put a hole where the waveform was continuous
    "outStart is not raised to inEnd"       the header calls this load bearing
        rather than defensive, and names the case: a four beat clip forty
        minutes into a session at 128 bpm
    "the dead startBeat clamp is removed"   the header calls this one provably
        dead, so it had better survive, and a survivor here is the evidence
        for that claim rather than a gap

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, including -D_GLIBCXX_ASSERTIONS and float-cast-overflow.
`shapeFromId` exists to keep a saved id from being cast past the end of an
enum, and reading an enum outside its range is undefined behaviour that only
the sanitized build sees.

A mutation whose anchor text no longer appears exactly once in the header is
reported as a stale ANCHOR and fails the run. It is not counted as a survivor.
An unmutated file compiles clean and passes, which a harness with a stale
anchor would print as SURVIVED: the strongest possible result, from no mutation
at all.

    python3 Research/clip-fade-mutations.py          all of them
    python3 Research/clip-fade-mutations.py 4 9      just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "Source", "ClipFade.h")
TEST = os.path.join(ROOT, "Tests", "ClipFadeTest.cpp")

FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined,float-cast-overflow",
    "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

# Pulled out because several mutations share them and they are long.
AUTO_IN = """    if (std::isfinite (r.in) && r.in > 0.0)  { out.in  = r.in;  out.inShape  = r.inShape;  }
    else                                     { out.in  = r.autoIn ? autoLen : 0.0; out.inShape  = declickShape; }"""

AUTO_OUT = """    if (std::isfinite (r.out) && r.out > 0.0) { out.out = r.out; out.outShape = r.outShape; }
    else                                      { out.out = r.autoOut ? autoLen : 0.0; out.outShape = declickShape; }"""

CLAMP_BOTH = """    out.in  = std::min (out.in,  clipSeconds);
    out.out = std::min (out.out, clipSeconds);"""

SPLIT = """        out.in  = clipSeconds * (out.in / total);"""

DEGENERATE = """        w.inStart = w.inEnd = w.outStart = w.outEnd = startBeat;
        return w;"""

RAMPS = """    w.inEnd    = std::min (startBeat + r.in  * beatsPerSecond, endBeat);
    w.outStart = std::max (endBeat   - r.out * beatsPerSecond, startBeat);"""

GAIN_IN = """    if (beat < w.inEnd)
        return w.inEnd > w.inStart
             ? risingGain (w.inShape, (beat - w.inStart) / (w.inEnd - w.inStart))
             : 1.0;"""

GAIN_OUT = """    if (beat >= w.outStart)
        return w.outEnd > w.outStart
             ? risingGain (w.outShape, (w.outEnd - beat) / (w.outEnd - w.outStart))
             : 1.0;"""

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- risingGain: the three laws themselves -----------------------------

    ("equal power reads as a cosine",
     "the equal power fade in starts at unity and ends at nothing, so every fade in is a fade out",
     "        case Shape::equalPower:  return std::sin (x * 1.5707963267948966);           // x * pi/2",
     "        case Shape::equalPower:  return std::cos (x * 1.5707963267948966);           // x * pi/2"),

    ("equal power uses the whole cycle",
     "sin(x*pi) instead of sin(x*pi/2): 0 at both ends, so the fade rises and falls again inside itself",
     "        case Shape::equalPower:  return std::sin (x * 1.5707963267948966);           // x * pi/2",
     "        case Shape::equalPower:  return std::sin (x * 3.141592653589793);           // x * pi/2"),

    ("the raised cosine is inverted",
     "0.5*(1+cos) instead of 0.5*(1-cos): the de-click fade runs backwards",
     "        case Shape::sCurve:      return 0.5 * (1.0 - std::cos (x * 3.141592653589793));",
     "        case Shape::sCurve:      return 0.5 * (1.0 + std::cos (x * 3.141592653589793));"),

    ("the raised cosine is a quarter cycle",
     "x*pi/2 instead of x*pi: the shape ends at 0.5 rather than at unity, so every edge is 6 dB down",
     "        case Shape::sCurve:      return 0.5 * (1.0 - std::cos (x * 3.141592653589793));",
     "        case Shape::sCurve:      return 0.5 * (1.0 - std::cos (x * 1.5707963267948966));"),

    ("the raised cosine loses its half",
     "1 - cos(x*pi) reaches 2, so the de-click fade is 6 dB of boost at the inside end",
     "        case Shape::sCurve:      return 0.5 * (1.0 - std::cos (x * 3.141592653589793));",
     "        case Shape::sCurve:      return (1.0 - std::cos (x * 3.141592653589793));"),

    ("linear runs the wrong way",
     "the fall through returns 1 - x, so a linear fade in is a fade out",
     "    return x;\n}",
     "    return 1.0 - x;\n}"),

    ("the position clamp is dropped",
     "a position outside [0,1] is evaluated rather than clamped, so a read before a clip's start is a gain above unity or a negative one",
     "    x = std::clamp (x, 0.0, 1.0);",
     "    // clamp removed"),

    ("the clamp is one sided",
     "clamped at the top only, so a negative position sinks a linear fade below zero and inverts it",
     "    x = std::clamp (x, 0.0, 1.0);",
     "    x = std::min (x, 1.0);"),

    ("a non-finite position reads as unity",
     "a NaN position returns 1 rather than 0, which is the louder of the two ways to be wrong",
     "    if (! std::isfinite (x))\n        return 0.0;",
     "    if (! std::isfinite (x))\n        return 1.0;"),

    ("the non-finite guard is dropped",
     "a NaN position reaches std::clamp, whose result for a NaN is unspecified, and then the shape",
     "    if (! std::isfinite (x))\n        return 0.0;",
     "    // guard removed"),

    # ---- shapeFromId: the saved id, which is the one thing in a file -------

    ("a saved shape id may run one past the enum",
     "id == numShapes is cast to an enum value that does not exist, which is undefined and falls out of a switch with no default",
     "    return (id >= 0 && id < numShapes) ? (Shape) id : Shape::linear;",
     "    return (id >= 0 && id <= numShapes) ? (Shape) id : Shape::linear;"),

    ("a negative saved shape id is cast",
     "the lower bound is dropped, so a corrupt or absent id is cast to a negative enum value",
     "    return (id >= 0 && id < numShapes) ? (Shape) id : Shape::linear;",
     "    return (id < numShapes) ? (Shape) id : Shape::linear;"),

    ("the unrecognised shape falls back to the default",
     "an id nobody recognises resolves to equalPower rather than to the first entry, which is the discipline the header states",
     "    return (id >= 0 && id < numShapes) ? (Shape) id : Shape::linear;",
     "    return (id >= 0 && id < numShapes) ? (Shape) id : Shape::equalPower;"),

    ("the id of a shape is off by one",
     "idOfShape and shapeFromId stop being inverses, so every saved shape reloads as the next one along",
     "inline int idOfShape (Shape s) noexcept { return (int) s; }",
     "inline int idOfShape (Shape s) noexcept { return (int) s + 1; }"),

    ("the de-click shape is the project default",
     "declickShape becomes equalPower, which is 6 dB per octave worse at the silent end, where it matters most",
     "inline constexpr Shape declickShape = Shape::sCurve;",
     "inline constexpr Shape declickShape = Shape::equalPower;"),

    # ---- resolve: what the clip can carry ----------------------------------

    ("the clamp to the clip is dropped",
     "the ratio is taken between what was asked for instead of between what fits, so one absurd request swallows the de-click fade at the other end",
     CLAMP_BOTH,
     "    // clamped only by the split below"),

    ("only the fade in is clamped to the clip",
     "the asymmetry the header warns about, in one direction: a long fade out keeps its whole request in the ratio",
     CLAMP_BOTH,
     "    out.in  = std::min (out.in,  clipSeconds);"),

    ("the clamp to the clip is a maximum",
     "min becomes max, so a fade shorter than the clip is stretched to the whole of it",
     CLAMP_BOTH,
     """    out.in  = std::max (out.in,  clipSeconds);
    out.out = std::max (out.out, clipSeconds);"""),

    ("the split keeps the other proportion",
     "the second end is computed as a ratio rather than as the remainder, so the two meet to within two bits rather than one",
     "        out.out = clipSeconds - out.in;",
     "        out.out = clipSeconds * (out.out / total);"),

    ("the split runs when the two exactly fill the clip",
     "> becomes >=, so a pair that already fits is put through a division and a multiplication and comes back changed",
     "    if (total > clipSeconds)",
     "    if (total >= clipSeconds)"),

    ("the split is not taken when it is needed",
     "> becomes >, against the sum of the other end: the two fades overlap and multiply in the middle of the clip",
     "    if (total > clipSeconds)",
     "    if (total > clipSeconds * 2.0)"),

    ("the split divides the clip evenly",
     "the proportion is dropped for a half each, so an edge asking for four milliseconds is given half the clip",
     SPLIT,
     "        out.in  = clipSeconds * 0.5;"),

    ("the split is proportioned the wrong way round",
     "each end gets the share the other asked for",
     SPLIT,
     "        out.in  = clipSeconds * (out.out / total);"),

    ("an abutting join takes the automatic fade anyway",
     "autoIn is ignored, so two consecutive ramps put a hole through a join that was continuous",
     AUTO_IN,
     """    if (std::isfinite (r.in) && r.in > 0.0)  { out.in  = r.in;  out.inShape  = r.inShape;  }
    else                                     { out.in  = autoLen; out.inShape  = declickShape; }"""),

    ("an abutting join takes the automatic fade out anyway",
     "the same fault at the other edge, which is the one a split produces first",
     AUTO_OUT,
     """    if (std::isfinite (r.out) && r.out > 0.0) { out.out = r.out; out.outShape = r.outShape; }
    else                                      { out.out = autoLen; out.outShape = declickShape; }"""),

    ("an automatic fade keeps the drawn shape",
     "the de-click fade is given the shape stored for a fade nobody drew, so turning a fade handle off changes how the edge decays",
     AUTO_IN,
     """    if (std::isfinite (r.in) && r.in > 0.0)  { out.in  = r.in;  out.inShape  = r.inShape;  }
    else                                     { out.in  = r.autoIn ? autoLen : 0.0; out.inShape  = r.inShape; }"""),

    ("a drawn fade is overridden by the automatic length",
     "the two branches are swapped, so a fade somebody dragged is replaced by four milliseconds",
     AUTO_IN,
     """    if (std::isfinite (r.in) && r.in > 0.0)  { out.in  = r.autoIn ? autoLen : 0.0; out.inShape  = declickShape; }
    else                                     { out.in  = r.in;  out.inShape  = r.inShape;  }"""),

    ("a zero length fade counts as drawn",
     "> 0 becomes >= 0, so an edge with no fade of its own never gets the de-click fade",
     "    if (std::isfinite (r.in) && r.in > 0.0)  { out.in  = r.in;  out.inShape  = r.inShape;  }",
     "    if (std::isfinite (r.in) && r.in >= 0.0)  { out.in  = r.in;  out.inShape  = r.inShape;  }"),

    ("a negative automatic length is honoured",
     "autoSeconds <= 0 is meant to turn the automatic fade off, and a negative one instead becomes a negative ramp",
     "    const double autoLen = (std::isfinite (autoSeconds) && autoSeconds > 0.0) ? autoSeconds : 0.0;",
     "    const double autoLen = std::isfinite (autoSeconds) ? autoSeconds : 0.0;"),

    ("a clip of no length is resolved",
     "the degenerate guard lets a zero or negative length through to the division by total",
     "    if (! std::isfinite (clipSeconds) || clipSeconds <= 0.0)",
     "    if (! std::isfinite (clipSeconds) || clipSeconds < 0.0)"),

    ("a clip of infinite length is resolved",
     "the finiteness guard is dropped, so an infinite or NaN clip length reaches the clamps and the split",
     "    if (! std::isfinite (clipSeconds) || clipSeconds <= 0.0)",
     "    if (clipSeconds <= 0.0)"),

    # ---- windowFor: the conversion into the renderer's coordinate ----------

    ("the ramps are divided by the tempo",
     "seconds are divided by beats per second rather than multiplied, so every fade is the wrong length at every tempo but one",
     RAMPS,
     """    w.inEnd    = std::min (startBeat + r.in  / beatsPerSecond, endBeat);
    w.outStart = std::max (endBeat   - r.out / beatsPerSecond, startBeat);"""),

    ("the fade in may run past the clip",
     "the min against endBeat is dropped, so a fade longer than the span reads outside it",
     RAMPS,
     """    w.inEnd    = startBeat + r.in  * beatsPerSecond;
    w.outStart = std::max (endBeat   - r.out * beatsPerSecond, startBeat);"""),

    ("the dead startBeat clamp is removed",
     "the header calls this one provably dead, so a survivor is the evidence for that claim rather than a gap",
     RAMPS,
     """    w.inEnd    = std::min (startBeat + r.in  * beatsPerSecond, endBeat);
    w.outStart = endBeat   - r.out * beatsPerSecond;"""),

    ("outStart is not raised to inEnd",
     "the line the header calls load bearing: the pair lands one unit in the last place past the span on a few per cent of real positions, and the two ramps then overlap",
     "    w.outStart = std::max (w.outStart, w.inEnd);",
     "    // not raised"),

    ("outStart is lowered to inEnd instead",
     "max becomes min, so the fade out starts where the fade in ends and the whole clip is a ramp",
     "    w.outStart = std::max (w.outStart, w.inEnd);",
     "    w.outStart = std::min (w.outStart, w.inEnd);"),

    ("a degenerate span collapses onto its end",
     "the four bounds are set to endBeat rather than startBeat, which for a reversed span puts inEnd above outStart",
     DEGENERATE,
     """        w.inStart = w.inEnd = w.outStart = w.outEnd = endBeat;
        return w;"""),

    ("a reversed span is not degenerate",
     "<= becomes <, so a span whose end equals its start builds ramps from a zero length window",
     "        || endBeat <= startBeat || beatsPerSecond <= 0.0)",
     "        || endBeat < startBeat || beatsPerSecond <= 0.0)"),

    ("a stopped transport is not degenerate",
     "a tempo of zero reaches the arithmetic, where it collapses both ramps onto the clip's own edges",
     "        || endBeat <= startBeat || beatsPerSecond <= 0.0)",
     "        || endBeat <= startBeat)"),

    ("the degenerate span keeps its shapes but not its bounds",
     "the early return is dropped, so a degenerate span falls through to the ramp arithmetic it was guarded from",
     DEGENERATE,
     """        w.inStart = w.inEnd = w.outStart = w.outEnd = startBeat;"""),

    ("the window's two shapes are swapped",
     "the fade in is drawn with the shape stored for the fade out and the other way round",
     """    w.inShape  = r.inShape;
    w.outShape = r.outShape;""",
     """    w.inShape  = r.outShape;
    w.outShape = r.inShape;"""),

    # ---- gainAt: the one thing the renderer calls per sample ---------------

    ("the fade out is read forwards",
     "the fade out ramps up instead of down, so a clip ends at full level after dipping to nothing",
     GAIN_OUT,
     """    if (beat >= w.outStart)
        return w.outEnd > w.outStart
             ? risingGain (w.outShape, (beat - w.outStart) / (w.outEnd - w.outStart))
             : 1.0;"""),

    ("an empty fade in reads as silence",
     "a clip with no fade at its start is multiplied by zero rather than by one",
     GAIN_IN,
     """    if (beat < w.inEnd)
        return w.inEnd > w.inStart
             ? risingGain (w.inShape, (beat - w.inStart) / (w.inEnd - w.inStart))
             : 0.0;"""),

    ("an empty fade out reads as silence",
     "the same at the other end, where a degenerate window makes outEnd == outStart for every clip with no fades",
     GAIN_OUT,
     """    if (beat >= w.outStart)
        return w.outEnd > w.outStart
             ? risingGain (w.outShape, (w.outEnd - beat) / (w.outEnd - w.outStart))
             : 0.0;"""),

    ("the fade in is measured from the clip's end",
     "the ramp's position is taken against outEnd rather than inStart, so the fade in is full level everywhere on a long clip",
     GAIN_IN,
     """    if (beat < w.inEnd)
        return w.inEnd > w.inStart
             ? risingGain (w.inShape, (beat - w.outEnd) / (w.inEnd - w.inStart))
             : 1.0;"""),

    ("the middle of a clip is silent",
     "the fall through returns 0 rather than 1, so everything outside the two ramps is gone",
     "        return w.outEnd > w.outStart\n             ? risingGain (w.outShape, (w.outEnd - beat) / (w.outEnd - w.outStart))\n             : 1.0;\n\n    return 1.0;",
     "        return w.outEnd > w.outStart\n             ? risingGain (w.outShape, (w.outEnd - beat) / (w.outEnd - w.outStart))\n             : 1.0;\n\n    return 0.0;"),

    ("the fade in branch takes its own end inclusively",
     "< becomes <=, which at the instant the two ramps meet reads the fade in at exactly 1 instead of the fade out at exactly 1",
     "    if (beat < w.inEnd)",
     "    if (beat <= w.inEnd)"),

    ("the fade out branch starts one instant late",
     ">= becomes >, so the first sample of the fade out is read from the unity middle instead",
     "    if (beat >= w.outStart)",
     "    if (beat > w.outStart)"),

    ("the two ramps are read with each other's shape",
     "gainAt reads the window's shapes crosswise, which windowFor had right",
     """             ? risingGain (w.inShape, (beat - w.inStart) / (w.inEnd - w.inStart))""",
     """             ? risingGain (w.outShape, (beat - w.inStart) / (w.inEnd - w.inStart))"""),
]

# A breakage that survives on purpose, with the reason. Anything here that
# starts being caught means the reason has gone stale and this file is out of
# date, which the run reports in the other direction too.
#
# Every one of these was checked rather than assumed. Three of the five are
# bit identical to the shipped code, and the reason each is identical is an
# asserted property of something else, which is the only kind of no-op worth
# trusting: a no-op that depends on an unasserted coincidence is a gap waiting
# to open.
#
# One breakage that used to be here is not: collapsing the degenerate window
# onto `endBeat` rather than `startBeat` is a no-op through `gainAt`, since
# every bound takes one value either way, but `testNonPositiveTempo` now pins
# which value, so it is caught. That is the right way round. The choice is
# arbitrary as far as the gain goes and the header says so, and a choice nobody
# pins is a choice that drifts.
EXPECTED_SURVIVORS = {
    "the dead startBeat clamp is removed":
        "it is dead, as the header proves: for any non-negative length on a "
        "non-degenerate span, w.inEnd is at least startBeat, and the line below "
        "raises outStart to at least w.inEnd, so the startBeat term can never "
        "be the one that binds. Kept for symmetry with the line above it",

    "a reversed span is not degenerate":
        "at endBeat == startBeat the normal path arrives at the same window by "
        "itself: r.in and r.out are non-negative, so the min picks endBeat and "
        "the max picks startBeat, and the two are equal. Identical output, and "
        "resolve has already returned zeros for the matching clipSeconds",

    "the split keeps the other proportion":
        "both forms land within a couple of units in the last place of the clip "
        "length, measured over 1.7 million splits: the shipped remainder form "
        "overshoots by up to 7.1e-15 as well, because in + (clip - in) is not "
        "clip in floating point either. windowFor's max then absorbs whichever "
        "it is, which is what the header says it is there for",

    "the fade in branch takes its own end inclusively":
        "bit identical. At beat == inEnd the mutant returns risingGain (inShape, "
        "1.0), which testShapes pins as exactly 1.0, and the shipped code falls "
        "into the fade out branch, which returns either risingGain (outShape, "
        "1.0) or the guarded 1.0. The no-op rests on g(1) == 1 exactly, which "
        "is asserted",

    "the fade out branch starts one instant late":
        "bit identical, and for the same asserted reason in the other "
        "direction. At beat == outStart the shipped code returns risingGain "
        "(outShape, 1.0) == 1.0 and the mutant falls through to the unity "
        "return",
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

        open(os.path.join(include, "ClipFade.h"), "w").write(mutated)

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
            print("%-10s %2d  %-52s  %s" % (verdict, index, name, detail))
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
