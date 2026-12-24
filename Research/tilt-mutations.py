#!/usr/bin/env python3
"""
Mutation testing for the spectral tilt: Source/Fx/Tilt.h against
Tests/TiltTest.cpp, and optionally against Tests/VoiceTest.cpp, which is the
only test in the suite that reaches this header through the thing that ships.

Each mutation is one deliberate, individually plausible mistake: a constant
nudged, a square root dropped, a branch inverted, a term left out of an
integrator, a normalisation taken at the wrong frequency. The kind of thing
somebody writes believing it.

Why this header needs it. Pink noise has a published definition, minus three
decibels an octave, and CLAUDE.md's research section is about exactly this
shape of failure: a number that is present, plausible and wrong. Every mistake
available in here produces a filter that still runs, still colours noise, and
still sounds like noise. A slope of 2.4 rather than 3 is not pink and nothing
about it announces itself. The header itself lists the three wrong things that
all look right from the code, and this script is the check that the test
telling those apart can actually tell them apart.

The three places a mistake hides differently:

  prepare()     where the poles and zeros go, which decides the slope and the
                ripple. A mistake here is a wrong slope at every setting.
  setSlope()    the power each section is raised to and the makeup gain. A
                mistake here is a wrong slope at some settings, or a tone
                control that is also a volume control.
  process()     the running difference equation. A mistake here contradicts
                the designed response the other two computed, and because
                magnitudeAt() is the design rather than a measurement, nothing
                that only asks the design can see it.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages of bounds
checks elsewhere in this project looked like they survived and every one was an
out of bounds read that the sanitized suite catches and a plain -O2 build does
not. A mutation harness weaker than the real test run reports gaps that are not
there and hides the ones that are.

The whole of Source is copied and the mutation applied in the copy, rather than
putting one mutated header on an include path ahead of the real tree: a quoted
include resolves against the directory of the including file before any -I path,
so a shadowed header is invisible to anything beside it.

    python3 Research/tilt-mutations.py              TiltTest, all mutations
    python3 Research/tilt-mutations.py 3 11         just those two
    VOICE=1 python3 Research/tilt-mutations.py 7    also through VoiceTest,
                                                    which costs about a minute
                                                    per mutation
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

TESTS = ["TiltTest.cpp"] + (["VoiceTest.cpp"] if os.environ.get("VOICE") else [])

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- prepare(): where the poles and zeros go --------------------------
    ('span starts an octave up', 'the designed band no longer covers the bottom',
     '        const double lowest = 10.0;',
     '        const double lowest = 20.0;'),

    ('span runs to Nyquist', 'the top pole prewarps towards infinity',
     '        const double highest = rate * 0.45;',
     '        const double highest = rate * 0.5;'),

    ('half as many sections', 'three octaves a section instead of one and a half',
     '        const int wanted = (int) std::ceil (octaves / 1.5);',
     '        const int wanted = (int) std::ceil (octaves / 3.0);'),

    ('twice as many sections', 'the staircase finer than the design calls for',
     '        const int wanted = (int) std::ceil (octaves / 1.5);',
     '        const int wanted = (int) std::ceil (octaves / 0.75);'),

    ('floor instead of ceil', 'the last section does not fit in the span',
     '        const int wanted = (int) std::ceil (octaves / 1.5);',
     '        const int wanted = (int) std::floor (octaves / 1.5);'),

    ('one fewer step in the spacing', 'the poles walk off the top of the span',
     '        const double step = std::pow (highest / lowest,\n'
     '                                      1.0 / (double) sections.size());',
     '        const double step = std::pow (highest / lowest,\n'
     '                                      1.0 / (double) (sections.size() - 1));'),

    ('zero at the next pole', 'each section falls for a whole span, not half',
     '            const double zero = pole * std::sqrt (step);',
     '            const double zero = pole * step;'),

    ('zero a tenth of the way off', 'the half span that averages six down to three',
     '            const double zero = pole * std::sqrt (step);',
     '            const double zero = pole * std::pow (step, 0.45);'),

    ('ratio upside down', 'the pole over the zero, which is what says it falls',
     '            section.ratio = pole / zero;        // below one: a fall',
     '            section.ratio = zero / pole;        // below one: a fall'),

    ('stepRoot is the whole step', 'the shift a rising slope is corrected by',
     '        stepRoot = std::sqrt (step);',
     '        stepRoot = step;'),

    ('normalised at the arithmetic middle', 'the one frequency a tilt leaves alone',
     '        centre = std::sqrt (lowest * highest);',
     '        centre = 0.5 * (lowest + highest);'),

    ('normalised at the bottom of the span', 'normalising at DC, which the header forbids',
     '        centre = std::sqrt (lowest * highest);',
     '        centre = lowest;'),

    ('prepare does not re-apply the slope', 'a sample rate change forgets the setting',
     '        setSlope (slopeDbPerOctave);\n        reset();',
     '        reset();'),

    ('prepare does not reset', 'state carried across a sample rate change',
     '        setSlope (slopeDbPerOctave);\n        reset();',
     '        setSlope (slopeDbPerOctave);'),

    # ---- setSlope(): the power, the shift and the makeup ------------------
    ('no clamp on the slope', 'twelve decibels an octave either way',
     '        slopeDbPerOctave = dbPerOctave < -12.0 ? -12.0\n'
     '                                               : (dbPerOctave > 12.0 ? 12.0\n'
     '                                                                     : dbPerOctave);',
     '        slopeDbPerOctave = dbPerOctave;'),

    ('clamp one sided', 'a rising slope unbounded',
     '                                               : (dbPerOctave > 12.0 ? 12.0\n'
     '                                                                     : dbPerOctave);',
     '                                               : dbPerOctave;'),

    ('power without its sign', 'a fall asked for and a rise delivered',
     '        power = -slopeDbPerOctave / 3.0;',
     '        power = slopeDbPerOctave / 3.0;'),

    ('power over six', 'the three decibels a section of power one averages',
     '        power = -slopeDbPerOctave / 3.0;',
     '        power = -slopeDbPerOctave / 6.0;'),

    ('power over three point three', 'ten per cent off the whole slope',
     '        power = -slopeDbPerOctave / 3.0;',
     '        power = -slopeDbPerOctave / 3.3;'),

    ('no shift on a rising slope', 'the correction the header measured 0.64 dB without',
     '        const double shift = power < 0.0 ? stepRoot : 1.0;',
     '        const double shift = 1.0;'),

    ('shift on every slope', 'the poles moved up where they were already right',
     '        const double shift = power < 0.0 ? stepRoot : 1.0;',
     '        const double shift = stepRoot;'),

    ('shift on the wrong direction', 'falling corrected, rising left wrong',
     '        const double shift = power < 0.0 ? stepRoot : 1.0;',
     '        const double shift = power > 0.0 ? stepRoot : 1.0;'),

    ('k the wrong way up', 'each section rises where it should fall',
     '            section.k = std::pow (section.ratio, power);',
     '            section.k = std::pow (section.ratio, -power);'),

    ('pole not prewarped', 'the tangent that keeps a pole where it was designed',
     '                section.g = std::tan (pi * section.poleHz * shift / rate);',
     '                section.g = pi * section.poleHz * shift / rate;'),

    ('prewarp with a factor of two', 'the half in the bilinear prewarp',
     '                section.g = std::tan (pi * section.poleHz * shift / rate);',
     '                section.g = std::tan (2.0 * pi * section.poleHz * shift / rate);'),

    ('no makeup gain', 'the level the slope is not supposed to move',
     '        makeup = 1.0 / magnitudeAt (centre);',
     '        makeup = 1.0;'),

    ('makeup not inverted', 'the normalisation applied upside down',
     '        makeup = 1.0 / magnitudeAt (centre);',
     '        makeup = magnitudeAt (centre);'),

    # ---- magnitudeAt(): the design the makeup is taken from ---------------
    ('magnitude reads the asked for pole', 'where the running filter really has it',
     '                section.poleWarped = std::atan (section.g) * rate / pi;',
     '                section.poleWarped = section.poleHz;'),

    ('k not squared in the magnitude', 'a magnitude is a root of a sum of squares',
     '            const double numerator = std::sqrt (1.0 + section.k * section.k\n'
     '                                                        * atPole * atPole);',
     '            const double numerator = std::sqrt (1.0 + section.k\n'
     '                                                        * atPole * atPole);'),

    ('magnitude upside down', 'the shelf reported as its own reciprocal',
     '            total *= numerator / denominator;',
     '            total *= denominator / numerator;'),

    ('magnitude loses its unity term', 'unity below the pole',
     '            const double denominator = std::sqrt (1.0 + atPole * atPole);',
     '            const double denominator = std::sqrt (atPole * atPole);'),

    # ---- process(): the running filter ------------------------------------
    ('integrator denominator flipped', 'the trapezoidal one pole',
     '            const double v = (value - section.state) * section.g / (1.0 + section.g);',
     '            const double v = (value - section.state) * section.g / (1.0 - section.g);'),

    ('low without its state', 'the integrator output',
     '            const double low = v + section.state;',
     '            const double low = v;'),

    ('state updated without the second half', 'the trapezoid, which needs two v',
     '            section.state = low + v;',
     '            section.state = low;'),

    ('state updated twice over', 'one v too many into the integrator',
     '            section.state = low + v;',
     '            section.state = low + 2.0 * v;'),

    ('the shelf scales the low side', 'which side of the corner the fall is on',
     '            value = section.k * (value - low) + low;',
     '            value = (value - low) + section.k * low;'),

    ('the shelf scales the whole input', 'the high side alone',
     '            value = section.k * (value - low) + low;',
     '            value = section.k * value + low;'),

    ('makeup not applied', 'the normalisation never reaching the output',
     '        return value * makeup;',
     '        return value;'),

    # ---- the guard on the pole design, added 2026-12-24 -------------------
    # A guard that skips work is a fault the moment it skips work that was
    # needed, so each way of getting it wrong is tried here. CLAUDE.md's note
    # on the voice's own caches is about exactly this: safe only if it is
    # forgotten at the right moments.
    ('the guard never notices a direction change',
     'the poles redesigned when the slope crosses zero',
     '        if (shift != appliedShift)',
     '        if (appliedShift != appliedShift)'),

    ('the guard is not forgotten on a re-prepare',
     'the poles redesigned for a new sample rate',
     '        appliedShift = std::numeric_limits<double>::quiet_NaN();',
     '        appliedShift = 1.0;'),

    ('the shift ignored in the held pole', 'where a shifted pole really sits',
     '                section.poleWarped = std::atan (section.g) * rate / pi;',
     '                section.poleWarped = section.poleHz * shift;'),

    ('k moved behind the guard', 'the one thing that does depend on the slope',
     '        for (auto& section : sections)\n'
     '            section.k = std::pow (section.ratio, power);',
     '        if (shift != appliedShift)\n'
     '            for (auto& section : sections)\n'
     '                section.k = std::pow (section.ratio, power);'),

    ('reset does nothing', 'the state a note start clears',
     '        for (auto& section : sections)\n            section.state = 0.0;',
     '        (void) 0;'),
]


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, "Fx", "Tilt.h")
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
                                     timeout=1800, env=env)
            except subprocess.TimeoutExpired:
                noticed.append(test.replace("Test.cpp", "") + " did not finish")
                continue

            if ran.returncode != 0:
                lines = [l for l in ran.stdout.splitlines() if "FAIL" in l]
                detail = lines[0].strip() if lines else "exited %d" % ran.returncode
                noticed.append("%s: %s" % (test.replace("Test.cpp", ""), detail[:110]))

        if noticed:
            return (index, name, breaks, "CAUGHT", " | ".join(noticed))

        return (index, name, breaks, "SURVIVED", "")


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    print("running %d mutation(s) against %s\n" % (len(wanted), ", ".join(TESTS)))

    results = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        for result in pool.map(run_one, wanted):
            results.append(result)
            index, name, breaks, verdict, detail = result
            print("%-10s %2d  %-40s  %s" % (verdict, index, name, detail))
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
            print("  %2d  %-40s  %s" % (index, name, detail))

    if survived:
        print("\nsurvivors, each of which is either a gap in the test or a"
              " genuine no-op:")
        for index, name, breaks, _, _ in survived:
            print("  %2d  %-40s  breaks: %s" % (index, name, breaks))

    return 1 if survived or anchor else 0


if __name__ == "__main__":
    sys.exit(main())
