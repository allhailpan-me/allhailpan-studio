#!/usr/bin/env python3
"""
Mutation testing for the low frequency oscillator: Source/Synth/Lfo.h against
Tests/LfoTest.cpp, and optionally against Tests/VoiceTest.cpp, which is the only
test in the suite that reaches this header through the thing that ships.

Each mutation is one deliberate, individually plausible mistake: a sign, a
dropped term, a window a sample too wide, two lines swapped, a correction added
where it should be subtracted, the low bits of a generator taken instead of the
high ones. The kind of thing somebody writes believing it.

Why this header needs it. Four of these drive whatever a patch points them at,
and the matrix gives each six octaves of rate modulation, which takes one from a
sweep to an audio rate tone. So the antialiasing is load bearing rather than
decorative, and every mistake available in it produces an LFO that still runs,
still cycles at the right rate and still looks like the right waveform on a
plot. A PolyBLEP residual with one branch negated makes the discontinuity worse
than no correction at all, and nothing about it errors.

The four places a mistake hides differently:

  blep()        the residual itself. A mistake here is aliasing, which is only
                visible in a spectrum, and only above a few hundred hertz.
  shapeAt()     which waveform, and which correction it gets. A mistake here is
                the wrong harmonic series, or a correction pointing the wrong
                way on one shape out of eight.
  pulseAt()     two edges, one rising and one falling, corrected in opposite
                directions. The place where a sign is easiest to get wrong and
                hardest to see.
  advance(),
  recalculate() the phase, the once a cycle random draw, and the fade. A
                mistake here is a rate or a fade that does not mean what the
                dial says.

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

    python3 Research/lfo-mutations.py              LfoTest, all mutations
    python3 Research/lfo-mutations.py 3 11         just those two
    VOICE=1 python3 Research/lfo-mutations.py 7    also through VoiceTest,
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

TESTS = ["LfoTest.cpp"] + (["VoiceTest.cpp"] if os.environ.get("VOICE") else [])

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- blep(): the residual every corrected edge is built from ----------
    ('residual gone', 'no correction at all, which is the naive waveform',
     '        if (t < increment)\n'
     '        {\n'
     '            const double x = t / increment;\n'
     '            return 2.0 * x - x * x - 1.0;\n'
     '        }',
     '        if (false)\n'
     '        {\n'
     '            const double x = t / increment;\n'
     '            return 2.0 * x - x * x - 1.0;\n'
     '        }'),

    ('after the jump negated', 'the correction doubles the step instead of removing it',
     '            return 2.0 * x - x * x - 1.0;',
     '            return x * x - 2.0 * x + 1.0;'),

    ('after the jump loses its constant', 'the residual starts at nothing, not minus one',
     '            return 2.0 * x - x * x - 1.0;',
     '            return 2.0 * x - x * x;'),

    ('after the jump is linear', 'a ramp where the integrated step is a parabola',
     '            return 2.0 * x - x * x - 1.0;',
     '            return x - 1.0;'),

    ('before the jump negated', 'one branch of two pointing the wrong way',
     '            return x * x + 2.0 * x + 1.0;',
     '            return -(x * x + 2.0 * x + 1.0);'),

    ('before the jump loses its constant', 'the residual ends at nothing, not plus one',
     '            return x * x + 2.0 * x + 1.0;',
     '            return x * x + 2.0 * x;'),

    ('before the jump is linear', 'a ramp where the integrated step is a parabola',
     '            return x * x + 2.0 * x + 1.0;',
     '            return x + 1.0;'),

    ('the two branches swapped', 'each window given the other window polynomial',
     '            const double x = t / increment;\n'
     '            return 2.0 * x - x * x - 1.0;',
     '            const double x = t / increment;\n'
     '            return x * x + 2.0 * x + 1.0;'),

    ('x before the jump flipped', 'the distance to the wrap measured backwards',
     '            const double x = (t - 1.0) / increment;',
     '            const double x = (1.0 - t) / increment;'),

    ('window before the jump twice as wide', 'two samples corrected where one crossed',
     '        if (t > 1.0 - increment)',
     '        if (t > 1.0 - 2.0 * increment)'),

    ('window after the jump twice as wide', 'two samples corrected where one crossed',
     '        if (t < increment)',
     '        if (t < 2.0 * increment)'),

    ('window measured against the rate', 'a window in hertz where the phase is a fraction',
     '            const double x = t / increment;',
     '            const double x = t / rateHz;'),

    # ---- shapeAt(): which waveform, and which correction it gets ----------
    ('triangle folded the wrong way', 'a sawtooth wearing a triangle name',
     '                return 4.0 * (t < 0.5 ? t : 1.0 - t) - 1.0;',
     '                return 4.0 * (t < 0.5 ? t : t - 1.0) - 1.0;'),

    ('triangle half amplitude', 'a modulator that travels half as far as the dial says',
     '                return 4.0 * (t < 0.5 ? t : 1.0 - t) - 1.0;',
     '                return 2.0 * (t < 0.5 ? t : 1.0 - t) - 1.0;'),

    ('triangle corrected as if it stepped', 'a correction where there is no discontinuity',
     '                return 4.0 * (t < 0.5 ? t : 1.0 - t) - 1.0;',
     '                return 4.0 * (t < 0.5 ? t : 1.0 - t) - 1.0 - blep (t);'),

    ('sine corrected', 'a correction where there is no discontinuity',
     '                return std::sin (2.0 * pi * t);',
     '                return std::sin (2.0 * pi * t) - blep (t);'),

    ('sine at half a cycle', 'the rate dial means half what it says on one shape',
     '                return std::sin (2.0 * pi * t);',
     '                return std::sin (pi * t);'),

    ('saw up adds its correction', 'the step doubled rather than removed',
     '                return (2.0 * t - 1.0) - blep (t);',
     '                return (2.0 * t - 1.0) + blep (t);'),

    ('saw up uncorrected', 'the naive ramp, which is what the header exists to avoid',
     '                return (2.0 * t - 1.0) - blep (t);',
     '                return (2.0 * t - 1.0);'),

    ('saw down negates only the ramp', 'the correction left pointing the old way',
     '                return -((2.0 * t - 1.0) - blep (t));',
     '                return -(2.0 * t - 1.0) - blep (t);'),

    ('saw down is saw up', 'two shapes that are meant to be opposites agreeing',
     '                return -((2.0 * t - 1.0) - blep (t));',
     '                return ((2.0 * t - 1.0) - blep (t));'),

    ('sample and hold reads the old value', 'every held value a cycle late',
     '            case Shape::sampleAndHold:\n'
     '                return held;',
     '            case Shape::sampleAndHold:\n'
     '                return previousHeld;'),

    ('smooth random eased over a whole cycle', 'a path that returns to where it started',
     '                const double eased = 0.5 - 0.5 * std::cos (pi * t);',
     '                const double eased = 0.5 - 0.5 * std::cos (2.0 * pi * t);'),

    ('smooth random eased linearly', 'a corner at every join, which is the tick',
     '                const double eased = 0.5 - 0.5 * std::cos (pi * t);',
     '                const double eased = t;'),

    ('smooth random runs backwards', 'the path from this value to the last one',
     '                return previousHeld + (held - previousHeld) * eased;',
     '                return held + (previousHeld - held) * eased;'),

    ('smooth random does not move', 'the two random shapes made into one',
     '                return previousHeld + (held - previousHeld) * eased;',
     '                return held;'),

    # ---- pulseAt(): two edges corrected in opposite directions ------------
    ('rising edge corrected downwards', 'the edge at the start of the cycle made worse',
     '        value += blep (t);',
     '        value -= blep (t);'),

    ('falling edge corrected upwards', 'the edge at the width made worse',
     '        value -= blep (shifted);',
     '        value += blep (shifted);'),

    ('falling edge not corrected', 'one of the two edges of every pulse left naive',
     '        value -= blep (shifted);',
     '        value -= 0.0 * blep (shifted);'),

    ('the width edge is not wrapped', 'a negative phase handed to the residual',
     '        if (shifted < 0.0)\n'
     '            shifted += 1.0;',
     '        if (false)\n'
     '            shifted += 1.0;'),

    ('the second edge measured forwards', 'the falling edge looked for at one plus the width',
     '        double shifted = t - width;',
     '        double shifted = t + width;'),

    ('the pulse is upside down', 'the duty cycle inverted against the width dial',
     '        double value = t < width ? 1.0 : -1.0;',
     '        double value = t < width ? -1.0 : 1.0;'),

    ('square follows the width dial', 'a square that is only square at one setting',
     '                return pulseAt (t, 0.5);',
     '                return pulseAt (t, pulseWidth);'),

    ('pulse is always square', 'the width dial reaching nothing',
     '                return pulseAt (t, pulseWidth);',
     '                return pulseAt (t, 0.5);'),

    # ---- advance(): the phase and the once a cycle draw -------------------
    ('phase wrapped by subtracting one', 'floor replaced by the one case it can take',
     '            phase -= std::floor (phase);',
     '            phase -= 1.0;'),

    ('the wrap misses the exact turn', 'a phase landing on one is not a new cycle',
     '        if (phase >= 1.0)',
     '        if (phase > 1.0)'),

    ('the draw overwrites what it should keep', 'both random values equal at every cycle',
     '            previousHeld = held;\n'
     '            held = nextRandom();\n'
     '        }\n'
     '    }',
     '            held = nextRandom();\n'
     '            previousHeld = held;\n'
     '        }\n'
     '    }'),

    ('no draw at the wrap', 'one random value for the whole life of the voice',
     '            previousHeld = held;\n'
     '            held = nextRandom();\n'
     '        }\n'
     '    }',
     '        }\n'
     '    }'),

    ('advanced before it is read', 'every sample taken a step late',
     '        const double value = shapeAt (phase);\n'
     '\n'
     '        advance();',
     '        advance();\n'
     '\n'
     '        const double value = shapeAt (phase);'),

    # ---- recalculate(): the rate and the fade -----------------------------
    ('increment not clamped', 'a whole cycle inside one sample',
     '        if (increment > 0.45)\n'
     '            increment = 0.45;',
     '        if (false)\n'
     '            increment = 0.45;'),

    ('increment clamped at a whole cycle', 'a step of one, where the waveform stands still',
     '        if (increment > 0.45)\n'
     '            increment = 0.45;',
     '        if (increment > 1.0)\n'
     '            increment = 1.0;'),

    ('the rate is the increment', 'the sample rate left out of the phase step',
     '        increment = rateHz / sampleRate;',
     '        increment = rateHz;'),

    ('no fade means no output', 'the common setting turned into silence',
     '        fadeIncrement = fadeSeconds > 0.0 ? 1.0 / (fadeSeconds * sampleRate) : 2.0;',
     '        fadeIncrement = fadeSeconds > 0.0 ? 1.0 / (fadeSeconds * sampleRate) : 0.0;'),

    ('the fade is in samples not seconds', 'a one second fade taking a sample rate of them',
     '        fadeIncrement = fadeSeconds > 0.0 ? 1.0 / (fadeSeconds * sampleRate) : 2.0;',
     '        fadeIncrement = fadeSeconds > 0.0 ? 1.0 / fadeSeconds : 2.0;'),

    # ---- the dials: what each one clamps to -------------------------------
    ('rate ceiling at Nyquist', 'an increment of a half, where a cycle is two samples',
     '        const double highest = sampleRate * 0.45;',
     '        const double highest = sampleRate * 0.5;'),

    ('rate floor at nothing', 'a rate of zero, where the phase never moves',
     '        rateHz = hz < 0.004 ? 0.004 : (hz > highest ? highest : hz);',
     '        rateHz = hz < 0.004 ? 0.0 : (hz > highest ? highest : hz);'),

    ('phase offset not wrapped', 'a starting phase past the end of a cycle',
     '        phaseOffset = offset - std::floor (offset);',
     '        phaseOffset = offset;'),

    ('pulse width not clamped', 'a width of nothing, where both edges are the same edge',
     '        pulseWidth = width < 0.02 ? 0.02 : (width > 0.98 ? 0.98 : width);',
     '        pulseWidth = width;'),

    # ---- the fade, the retrigger and the reset ----------------------------
    ('the fade is not applied', 'an LFO that is there from the first sample',
     '        output = value * faded;',
     '        output = value;'),

    ('the fade shortcut removed', 'the settled branch taken out, leaving the ramp',
     '        if (fadeIncrement >= 1.0)\n'
     '            faded = 1.0;\n'
     '        else if (faded < 1.0)',
     '        if (false)\n'
     '            faded = 1.0;\n'
     '        else if (faded < 1.0)'),

    ('the fade is read before it moves', 'the arrival a sample later than the dial says',
     '        if (fadeIncrement >= 1.0)\n'
     '            faded = 1.0;\n'
     '        else if (faded < 1.0)\n'
     '            faded = faded + fadeIncrement > 1.0 ? 1.0 : faded + fadeIncrement;\n'
     '\n'
     '        output = value * faded;',
     '        output = value * faded;\n'
     '\n'
     '        if (fadeIncrement >= 1.0)\n'
     '            faded = 1.0;\n'
     '        else if (faded < 1.0)\n'
     '            faded = faded + fadeIncrement > 1.0 ? 1.0 : faded + fadeIncrement;'),

    ('a new note does not restart the fade', 'the second note of a phrase arriving already there',
     '        faded = 0.0;\n'
     '    }\n'
     '\n'
     '    double getOutput',
     '    }\n'
     '\n'
     '    double getOutput'),

    ('only a retriggered note refades', 'the free running setting losing its fade',
     '            previousHeld = held;\n'
     '            held = nextRandom();\n'
     '        }\n'
     '\n'
     '        // The fade restarts whatever the retrigger setting is. A free\n'
     '        // running LFO is about where the movement sits in time, not about\n'
     '        // whether a new note should hear it arrive.\n'
     '        faded = 0.0;',
     '            previousHeld = held;\n'
     '            held = nextRandom();\n'
     '            faded = 0.0;\n'
     '        }'),

    ('reset ignores the phase offset', 'two LFOs told to sit apart starting together',
     '        phase = phaseOffset;\n'
     '        faded = 0.0;',
     '        phase = 0.0;\n'
     '        faded = 0.0;'),

    ('a retrigger ignores the phase offset', 'the offset honoured once and never again',
     '            phase = phaseOffset;\n'
     '            previousHeld = held;',
     '            phase = 0.0;\n'
     '            previousHeld = held;'),

    ('reset leaves the two random values apart', 'a jump in the first cycle after a reset',
     '        held = nextRandom();\n'
     '        previousHeld = held;',
     '        previousHeld = nextRandom();\n'
     '        held = nextRandom();'),

    # ---- the generator ----------------------------------------------------
    ('the low bits of the generator', 'the bottom bits of a linear congruential sequence',
     '        return (double) ((randomState >> 33) & 0x7fffff) / (double) 0x7fffff * 2.0 - 1.0;',
     '        return (double) (randomState & 0x7fffff) / (double) 0x7fffff * 2.0 - 1.0;'),

    ('the random is unipolar', 'a modulator that only ever pushes one way',
     '        return (double) ((randomState >> 33) & 0x7fffff) / (double) 0x7fffff * 2.0 - 1.0;',
     '        return (double) ((randomState >> 33) & 0x7fffff) / (double) 0x7fffff * 2.0;'),

    ('the generator does not advance', 'one number for the life of the object',
     '        randomState = randomState * 6364136223846793005ull + 1442695040888963407ull;\n'
     '\n'
     '        return (double)',
     '        return (double)'),

    ('the seed is ignored', 'four LFOs in a voice drawing the same sequence',
     '        randomState = seed * 6364136223846793005ull + 1442695040888963407ull;',
     '        randomState = 0x853c49e6748fea9bull;'),

    # ---- added after an auditor pass over the first sixty ----------------
    ('the fade takes twice as long', 'a dial marked in seconds that means two of them',
     '        fadeIncrement = fadeSeconds > 0.0 ? 1.0 / (fadeSeconds * sampleRate) : 2.0;',
     '        fadeIncrement = fadeSeconds > 0.0 ? 1.0 / (2.0 * fadeSeconds * sampleRate) : 2.0;'),

    ('the width clamp eats the dial ends', 'a fifth of the width dial swallowed at each end',
     '        pulseWidth = width < 0.02 ? 0.02 : (width > 0.98 ? 0.98 : width);',
     '        pulseWidth = width < 0.1 ? 0.1 : (width > 0.9 ? 0.9 : width);'),

    ('the rate floor is a hundred times up', 'the bottom of the dial, where a cycle is minutes',
     '        rateHz = hz < 0.004 ? 0.004 : (hz > highest ? highest : hz);',
     '        rateHz = hz < 0.4 ? 0.4 : (hz > highest ? highest : hz);'),
]


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, "Synth", "Lfo.h")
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

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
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
