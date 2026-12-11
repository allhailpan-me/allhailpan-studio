#!/usr/bin/env python3
"""
Mutation testing for the meter's ballistics: Source/MeterBallistics.h against
Tests/MeterBallisticsTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a time dropped
from a product, a comparison widened, a counter reset in the wrong place, a
branch doing what the reference implementation does instead of what this header
says it does. The kind of thing somebody could write believing it, not a random
character swap.

WHY THIS HEADER NEEDS IT MORE THAN MOST. Every fault here is a number that is
present and plausible. A meter falling at the wrong rate still falls. A held
peak that is really a second decaying bar still looks like a marker. An over
indicator that misses a run split across a block edge still lights on the runs
that happen to sit inside one. Nothing errors, nothing crackles, and the header
exists because exactly one of those shipped: the fall was a constant factor per
block, so the rate was -686 dB/s at a 64 sample buffer and -43 dB/s at 1024, and
a record level set by it was set by a lie. Mutation 0 is that bug, put back.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. That is not a detail. CLAUDE.md records that four deliberate
breakages of bounds checks elsewhere in this project looked like they survived,
and every one of them was an out of bounds read that the sanitized suite catches
and a plain -O2 build does not. A mutation harness weaker than the real test run
reports gaps that are not there and hides the ones that are.

TWO MUTATIONS ARE CAUGHT BY THE SANITIZERS RATHER THAN BY AN ASSERTION, and the
harness does not distinguish, which is correct: the suite's exit code is what
matters. Removing the cap on the part run is signed overflow, and the test
presents a count already at INT_MAX for exactly that reason. Reaching that state
takes 2^31 consecutive samples over the threshold, which is about three hours of
a pinned full scale bus at 192 kHz: real, but not something a test can wait for,
so the state is presented directly and the increment is the thing under test.

ANCHOR AND NO-OP CHECKING, both of which are here because
Research/meter-tap-mutations.py was committed reporting a clean score while six
of its mutations had quietly stopped matching the header. A mutation whose
anchor has moved, or whose replacement is identical to what it replaces, is
reported as a broken mutation rather than as an uncaught one, because a no-op
compiles clean and the test passes, which is the strongest possible result and
is worth nothing at all.

    python3 Research/meter-ballistics-mutations.py            all of them
    python3 Research/meter-ballistics-mutations.py 0 14        just those two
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

# Every test that reads any of this. Nothing else does yet: the engine's side of
# it is a handful of calls in a file that cannot be compiled here, so this
# harness is the whole of the evidence and a gap in MeterBallisticsTest.cpp is a
# gap with nothing behind it. This list should grow the moment anything else
# includes the header.
TESTS = ["MeterBallisticsTest.cpp"]

GUARD = ('        if (! (blockSeconds > 0.0) || ! (dbPerSecond > 0.0))\n'
         '            return 1.0;')

EXPONENT = '        return std::pow (10.0, -dbPerSecond * blockSeconds / 20.0);'

SANITISE = ('        if (! (peak >= 0.0f))\n'
            '            return 0.0f;\n'
            '\n'
            '        return std::min (peak, peakCeiling);')

FALL_APPLIED = '        state.level = std::max (peak, state.level * fall);'

FLOOR = ('        if (state.level < silenceFloor)\n'
         '            state.level = 0.0f;')

# The same floor applied to the peak on the way in, which is the other half of
# it: the bar and the marker have to agree about what silence is. f4dc137 added
# this line and did not add a mutation for it, so the harness went on reporting
# a clean score while the test could not see it reverted at all. That is the
# failure this file's own docstring describes happening to
# meter-tap-mutations.py, one level out: a harness is only as honest as the
# anchors in it.
PEAK_FLOOR = ('        if (peak < silenceFloor)\n'
              '            peak = 0.0f;')

ELAPSED = '        const double elapsed = blockSeconds > 0.0 ? blockSeconds : 0.0;'

ARM = ('        if (peak > 0.0f && peak >= state.hold)\n'
       '        {\n'
       '            state.hold          = peak;\n'
       '            state.holdRemaining = std::max (0.0, config.holdSeconds);\n'
       '        }')

COUNTDOWN = '            state.holdRemaining -= elapsed;'

SNAP = ('            if (state.holdRemaining <= 0.0)\n'
        '            {\n'
        '                state.holdRemaining = 0.0;\n'
        '                state.hold          = state.level;\n'
        '            }')

TRACK = ('        else\n'
         '        {\n'
         '            // Expired and tracking the bar, so there is never a marker above\n'
         '            // the signal that nothing is going to take away.\n'
         '            state.hold = state.level;\n'
         '        }')

EMPTY_BLOCK = ('        if (samples == nullptr || numSamples <= 0)\n'
               '            return state.over;')

NEEDED = '        const int needed = std::max (1, config.overRunLength);'

COMPARE = '            if (std::fabs (samples[i]) >= config.overThreshold)'

CAP = ('                if (state.runLength < needed)\n'
       '                    ++state.runLength;')

LATCH = ('                if (state.runLength >= needed)\n'
         '                    state.over = true;')

BREAK_RUN = ('            else\n'
             '            {\n'
             '                state.runLength = 0;\n'
             '            }')

CLEAR = '        state = State{};'

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [

    # ---- the fall, and the bug this header replaces ----------------------
    ('THE ORIGINAL BUG: a constant factor per block',
     'the fall rate becomes a function of the buffer size, -686 dB/s at 64 samples and '
     '-43 dB/s at 1024, which is the fault the whole header exists to correct',
     FALL_APPLIED,
     '        state.level = std::max (peak, state.level * 0.9f);'),

    ('the block length is dropped from the product',
     'the rate becomes decibels per block rather than per second, so it is sixteen times '
     'faster at the buffer somebody sets a record level with',
     EXPONENT,
     '        return std::pow (10.0, -dbPerSecond / 20.0);'),

    ('the block length is a hard coded sample period',
     'the fall is right at 48 kHz and a quarter of the rate at 192, with nothing on screen '
     'to say the sample rate is in it',
     '        const auto fall = (float) fallPerBlock (config.fallDbPerSecond, elapsed);',
     '        const auto fall = (float) fallPerBlock (config.fallDbPerSecond, 1.0 / 48000.0);'),

    ('the configured rate is ignored for the default',
     'the rate control does nothing, which is invisible until somebody changes it',
     '        const auto fall = (float) fallPerBlock (config.fallDbPerSecond, elapsed);',
     '        const auto fall = (float) fallPerBlock (defaultFallDbPerSecond, elapsed);'),

    ('the sign of the exponent is flipped',
     'the bar rises on silence instead of falling, so a transient grows after it has gone',
     EXPONENT,
     '        return std::pow (10.0, dbPerSecond * blockSeconds / 20.0);'),

    ('twenty becomes ten in the exponent',
     'every rate is doubled: the shipped default becomes 26.6 dB/s, which is faster than '
     'any standardised return and too fast to read a take by',
     EXPONENT,
     '        return std::pow (10.0, -dbPerSecond * blockSeconds / 10.0);'),

    ('twenty becomes forty in the exponent',
     'every rate is halved, so the meter is sticky and the number beside it is wrong',
     EXPONENT,
     '        return std::pow (10.0, -dbPerSecond * blockSeconds / 40.0);'),

    ('the factor is a power of e rather than of ten',
     'the rate is in nepers rather than decibels, which is the same shape of curve at '
     '8.686 times the rate',
     EXPONENT,
     '        return std::exp (-dbPerSecond * blockSeconds / 20.0);'),

    ('the guard lets a NaN through',
     'a device that has not opened yet, or a NaN block length, puts a NaN into the bar for '
     'the rest of the session',
     GUARD,
     '        if (blockSeconds < 0.0 || dbPerSecond < 0.0)\n'
     '            return 1.0;'),

    ('a block of no time collapses the reading',
     'the first block after a device change reads nothing, so the meter blinks whenever '
     'anything is reconfigured',
     GUARD,
     '        if (! (blockSeconds > 0.0) || ! (dbPerSecond > 0.0))\n'
     '            return 0.0;'),

    ('the bar is the peak alone',
     'the release is instant, so a transient is on screen for one block and nothing can be '
     'read off the meter at all',
     FALL_APPLIED,
     '        state.level = peak;'),

    ('the bar never falls',
     'the meter latches at the loudest thing it ever saw',
     FALL_APPLIED,
     '        state.level = std::max (peak, state.level);'),

    ('the attack is not instant',
     'the bar takes the smaller of the peak and the decayed reading, so a transient shorter '
     'than the decay is simply not shown',
     FALL_APPLIED,
     '        state.level = std::min (peak, state.level * fall);'),

    # ---- the clamps ------------------------------------------------------
    ('the silence floor is removed',
     'the bar crawls down through denormalised floats for ever, which is slow arithmetic on '
     'the audio thread in a silent session with nothing on screen to show for it',
     FLOOR,
     '        if (state.level < 0.0f)\n'
     '            state.level = 0.0f;'),

    ('the silence floor is raised to -60 dBFS',
     'the bottom sixty decibels of the scale read as nothing, so a quiet take looks silent',
     '    constexpr float silenceFloor = 1.0e-10f;',
     '    constexpr float silenceFloor = 1.0e-3f;'),

    ('the ceiling is removed',
     'a plugin handing over +200 dB pins the meter at the top of the scale for a quarter of '
     'a minute after the signal is back to normal',
     SANITISE,
     '        if (! (peak >= 0.0f))\n'
     '            return 0.0f;\n'
     '\n'
     '        return peak;'),

    ('the ceiling is full scale',
     'the meter cannot show a signal going over at all, so the one reading that matters '
     'while tracking is clamped away',
     '    constexpr float peakCeiling = 100.0f;',
     '    constexpr float peakCeiling = 1.0f;'),

    ('the NaN guard is removed',
     'a NaN from a plugin that has gone wrong goes into the bar, and std::max with a NaN '
     'returns whichever operand the comparison happens to favour, so the bar is drawn at an '
     'undefined height',
     SANITISE,
     '        if (peak < 0.0f)\n'
     '            return 0.0f;\n'
     '\n'
     '        return std::min (peak, peakCeiling);'),

    ('a thing that is not a magnitude reads as the ceiling',
     'one bad block pins the strip at +40 dBFS for the rest of the session, and every '
     'finiteness check still passes',
     SANITISE,
     '        if (! (peak >= 0.0f))\n'
     '            return peakCeiling;\n'
     '\n'
     '        return std::min (peak, peakCeiling);'),

    # ---- the hold --------------------------------------------------------
    ('the marker falls at the meter rate',
     'the held peak is a second decaying bar rather than a marker, which is '
     'indistinguishable from the bar it sits on and is what nothing in any reference does',
     COUNTDOWN,
     '            state.holdRemaining -= elapsed;\n'
     '            state.hold = state.hold * fall;'),

    ('the hold counts down in blocks',
     'the hold is three blocks rather than three seconds: four hundredths of a second at a '
     '512 sample buffer, and a quarter of that at 2048',
     COUNTDOWN,
     '            state.holdRemaining -= 1.0;'),

    ('the hold counts down in samples',
     'the hold time becomes a sample count, so it is a hundred and forty four thousand '
     'seconds at 48 kHz and the marker never expires',
     COUNTDOWN,
     '            state.holdRemaining -= elapsed * 48000.0;'),

    ('the configured hold is ignored for the default',
     'the hold time control does nothing',
     ARM,
     ARM.replace('std::max (0.0, config.holdSeconds)', 'std::max (0.0, defaultHoldSeconds)')),

    ('a negative hold time is left on the countdown',
     'the state carries a negative time that nothing will ever bring to zero, so it no '
     'longer says what it looks like it says',
     ARM,
     ARM.replace('std::max (0.0, config.holdSeconds)', 'config.holdSeconds')),

    ('only the first peak arms the hold',
     'the marker shows the loudest thing in the three seconds after you started watching '
     'rather than the loudest thing in the last three seconds',
     ARM,
     ARM.replace('if (peak > 0.0f && peak >= state.hold)', 'if (peak > 0.0f && state.hold <= 0.0f)')),

    ('any peak at all rearms the hold',
     'a signal quieter than the marker keeps it alive for ever, so the marker shows a peak '
     'that happened minutes ago',
     ARM,
     ARM.replace('if (peak > 0.0f && peak >= state.hold)', 'if (peak > 0.0f)')),

    ('an equal peak does not rearm',
     'a sustained signal sitting at one level drops its own marker every three seconds and '
     'rearms it on the next block, which flickers',
     ARM,
     ARM.replace('peak >= state.hold', 'peak > state.hold')),

    ('silence rearms a hold of nothing',
     'the countdown is refilled on every silent block once the bar has reached zero. No '
     'reading changes, and the state stops meaning what it says, which is the header\'s own '
     'stated reason for the second half of the condition',
     ARM,
     ARM.replace('if (peak > 0.0f && peak >= state.hold)', 'if (peak >= state.hold)')),

    ("ARDOUR'S FREEZE after expiry",
     'the marker stays at the level it snapped to until the signal rises above it again, so '
     'the strip shows a level that was true once with nothing to say which. The header '
     'documents this as a deliberate departure, so a mutation back to it has to fail or the '
     'departure is not actually implemented',
     TRACK,
     TRACK.replace('            state.hold = state.level;',
                   '            state.hold = std::max (state.hold, state.level);')),

    ('the snap at expiry is dropped',
     'the marker stays on the old peak for one block past its hold and then catches up',
     SNAP,
     ('            if (state.holdRemaining <= 0.0)\n'
      '            {\n'
      '                state.holdRemaining = 0.0;\n'
      '            }')),

    ('the countdown is not stopped at zero',
     'holdRemaining runs negative for ever, and the branch that snaps the marker fires on '
     'every block rather than once',
     SNAP,
     ('            if (state.holdRemaining <= 0.0)\n'
      '            {\n'
      '                state.hold          = state.level;\n'
      '            }')),

    ('the expiry test is the wrong way round',
     'the marker snaps to the bar on the first block after a peak instead of after the hold, '
     'so there is no peak hold at all',
     SNAP,
     SNAP.replace('if (state.holdRemaining <= 0.0)', 'if (state.holdRemaining >= 0.0)')),

    # ---- the over detection ----------------------------------------------
    ('THE RUN LENGTH IS RESET AT THE TOP OF EACH BLOCK',
     'a run split across a block boundary is missed, which is the fault the header says it '
     'carries the count in the state to prevent, and which passes every test written '
     'against a signal whose runs sit inside one block',
     NEEDED,
     NEEDED + '\n        state.runLength = 0;'),

    ('the comparison is above rather than at or above',
     'a sample sitting exactly at full scale, which is the ordinary way a clipped file '
     'arrives, is called clean',
     COMPARE,
     '            if (std::fabs (samples[i]) > config.overThreshold)'),

    ('the magnitude is dropped',
     'the detector is one sided, so an inverted kick drum goes over on the way down and is '
     'called clean',
     COMPARE,
     '            if (samples[i] >= config.overThreshold)'),

    ('the configured threshold is ignored for the default',
     'a threshold below full scale does nothing, so the setting is a lie',
     COMPARE,
     '            if (std::fabs (samples[i]) >= defaultOverThreshold)'),

    ('the clamp on the run length is removed',
     'a run length of zero makes every sample an over, so a configuration that says nothing '
     'means the absence of a rule rather than the default rule',
     NEEDED,
     '        const int needed = config.overRunLength;'),

    ('the cap on the part run is removed',
     'a bus pinned at full scale runs the counter up until it overflows, which is undefined '
     'behaviour. 2^31 samples is about three hours at 192 kHz',
     CAP,
     '                ++state.runLength;'),

    ('the rule needs one more than it says',
     'every run length is off by one, so the default rule is two samples rather than one',
     LATCH,
     LATCH.replace('if (state.runLength >= needed)', 'if (state.runLength > needed)')),

    ('a sample below the threshold does not break the run',
     'samples over the threshold are counted rather than consecutive ones, so two runs of '
     'two with a quiet sample between them trip a rule of three',
     BREAK_RUN,
     ('            else\n'
      '            {\n'
      '            }')),

    ('a sample below the threshold decrements the run',
     'a run is only broken by as many quiet samples as it had loud ones, so a signal that '
     'hovers around the threshold trips a rule nothing in it meets',
     BREAK_RUN,
     ('            else\n'
      '            {\n'
      '                if (state.runLength > 0)\n'
      '                    --state.runLength;\n'
      '            }')),

    ('the over does not latch',
     'the indicator goes out on the next quiet block, so an over that happened while you '
     'were not looking leaves nothing behind, which is the one thing it exists to do',
     BREAK_RUN,
     ('            else\n'
      '            {\n'
      '                state.runLength = 0;\n'
      '                state.over = false;\n'
      '            }')),

    ('an empty block reports clean rather than the latch',
     'a block of no samples, which is what a device hands over when it is reconfiguring, '
     'reports the strip as clean while the state is still latched',
     EMPTY_BLOCK,
     ('        if (samples == nullptr || numSamples <= 0)\n'
      '            return false;')),

    ('the last sample of each block is not scanned',
     'one sample in every buffer is never looked at, so a transient that lands there is '
     'missed and a run that ends there is a sample short',
     '        for (int i = 0; i < numSamples; ++i)',
     '        for (int i = 0; i < numSamples - 1; ++i)'),

    # ---- clear -----------------------------------------------------------
    ("ARDOUR'S HALF CLEAR",
     'the gesture that looks like "clear this meter" clears the marker and leaves the over '
     'lit, so the red will not go away and there is nowhere on a ten pixel wide meter to put '
     'a second gesture',
     CLEAR,
     '        state.hold          = 0.0f;\n'
     '        state.holdRemaining = 0.0;'),

    ('clear leaves the part run',
     'a run that was half counted when the user cleared the meter completes itself '
     'afterwards, so clearing can be followed immediately by an over that nothing in the '
     'signal caused',
     CLEAR,
     '        state.level         = 0.0f;\n'
     '        state.hold          = 0.0f;\n'
     '        state.holdRemaining = 0.0;\n'
     '        state.over          = false;'),

    ('clear leaves the countdown',
     'the marker is held for the rest of its old hold after a clear, above a bar that has '
     'been cleared away',
     CLEAR,
     '        state.level         = 0.0f;\n'
     '        state.hold          = 0.0f;\n'
     '        state.runLength     = 0;\n'
     '        state.over          = false;'),

    # ---- the figures -----------------------------------------------------
    ("the fall rate becomes Ardour's uncited 6.6",
     'every meter in the studio falls at half the rate, and the figure has no published '
     'source behind it: the header records that no BBC document gives 6.6 and that the '
     'nearest published number is EBU Tech 3205 at 6.316',
     '    constexpr double defaultFallDbPerSecond = 13.3;',
     '    constexpr double defaultFallDbPerSecond = 6.6;'),

    ('the hold becomes four seconds',
     "Ardour's figure rather than the Pro Tools one the header cites directly",
     '    constexpr double defaultHoldSeconds = 3.0;',
     '    constexpr double defaultHoldSeconds = 4.0;'),

    ('the over rule becomes three consecutive samples',
     "a converter's criterion applied to a 32 bit float bus with no converter on it, which "
     'the header rejects with six references and the AES paper that demolishes it',
     '    constexpr int defaultOverRunLength = 1;',
     '    constexpr int defaultOverRunLength = 3;'),

    ('the threshold becomes -0.1 dBFS',
     "Ardour's waveform colouring default rather than its meter indicator default, which is "
     'the disagreement the header records rather than resolves',
     '    constexpr float defaultOverThreshold = 1.0f;',
     '    constexpr float defaultOverThreshold = 0.98855f;'),

    ('Config stops carrying the documented figures',
     'the defaults and what a default Config holds become two places for the same number, '
     'and every check in the test drives Config',
     '        double fallDbPerSecond = defaultFallDbPerSecond;',
     '        double fallDbPerSecond = 20.0;'),

    # ---- a second pass, aimed at what the first pass showed --------------
    ('the raw argument goes into the bar',
     'sanitised is computed and then not used, so an infinity or a NaN from a plugin reaches '
     'the bar after all. The kind of mistake that reads as correct because the sanitising '
     'line is right there above it',
     FALL_APPLIED,
     '        state.level = std::max (blockPeak, state.level * fall);'),

    ('the hold arms against the bar rather than the marker',
     'the marker is rearmed by any peak at or above the current bar, which after a few '
     'blocks of decay is almost anything, so the hold never expires while there is signal',
     ARM,
     ARM.replace('peak >= state.hold', 'peak >= state.level')),

    ('the snap goes to this block\'s peak rather than to the bar',
     'the marker drops to whatever the last block happened to contain, which on silence is '
     'zero: the marker falls below the bar it is supposed to be marking',
     SNAP,
     SNAP.replace('                state.hold          = state.level;',
                  '                state.hold          = peak;')),

    ('the first sample of each block is not scanned',
     'the mirror of the last sample fault, and the one a loop written from the end would '
     'make: a run starting exactly on a block boundary is a sample short',
     '        for (int i = 0; i < numSamples; ++i)',
     '        for (int i = 1; i < numSamples; ++i)'),

    ('clear does nothing at all',
     'the gesture that clears a meter leaves everything where it was, which on a latched '
     'over is the one thing a user actively needs to undo',
     CLEAR,
     '        (void) state;'),

    ('clear leaves the bar and the marker',
     'the over goes out and the levels stay, which is the half clear the other way round: '
     'the thing you could see yourself is reset and the thing you cannot is not',
     CLEAR,
     '        state.runLength     = 0;\n'
     '        state.over          = false;'),

    # ---- the floor the bar and the marker have to share ------------------
    ('the floor is not applied to the incoming peak',
     'the marker arms at a level the bar has already called silence, so a fade in from '
     'silence leaves a marker under the bottom of the meter with no bar under it: this is '
     'exactly the line f4dc137 added as a fix and then shipped with no mutation behind it',
     PEAK_FLOOR,
     ''),

    ('the floor on the incoming peak is a thousand times lower than the bar\'s',
     'the two floors disagree, so markers arm in the decade between them and the bar and '
     'the marker no longer mean the same thing by silence',
     PEAK_FLOOR,
     '        if (peak < silenceFloor * 1.0e-3f)\n'
     '            peak = 0.0f;'),

    # ---- the length of time the block represents -------------------------
    ('the block length is not clamped at zero',
     'a negative length is subtracted from the countdown raw, so a block of negative time '
     'lengthens the hold without bound while the bar it marks stands still',
     ELAPSED,
     '        const double elapsed = blockSeconds;'),

    ('the countdown reads the unclamped length',
     'the fall is clamped and the countdown is not, which is the two halves of the header '
     'disagreeing about what a block of negative time means',
     COUNTDOWN,
     '            state.holdRemaining -= blockSeconds;'),

]

# A survivor recorded here is a judgement that the mutation changes no property
# the code exists to produce. Anything not in here that survives is a gap in the
# test and the harness exits non-zero.
EXPECTED_SURVIVORS = {
}


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # THE WHOLE OF Source IS COPIED AND THE MUTATION APPLIED IN THE COPY,
        # rather than putting one mutated header on an include path ahead of the
        # real tree. Research/send-tap-mutations.py records why: a quoted
        # include resolves against the directory of the file doing the
        # including before it looks at any -I path, so a mutated header beside
        # the real tree is invisible to anything that reaches it through another
        # header, and the report comes back clean.
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, "MeterBallistics.h")
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times in MeterBallistics.h" % text.count(old))

        # A MUTATION THAT CHANGES NOTHING MUST NOT BE ABLE TO LOOK LIKE A
        # SURVIVOR. Several mutations above are built by calling .replace on a
        # shared anchor, and when a header's wording moves under them the inner
        # replace stops matching while the outer anchor still does. The file is
        # then compiled unmutated and the test passes, which reads as the
        # strongest possible result: a mutation nothing catches. That happened
        # on this project, to six mutations in one harness, and an audit found
        # it rather than the harness.
        if new == old:
            return (index, name, breaks, "ANCHOR",
                    "the mutation is a no-op: its replacement is identical to the text it "
                    "replaces, so nothing was changed and the pass below means nothing")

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

                if not lines and ran.stderr.strip():
                    # A sanitizer abort rather than a failed check, which is a
                    # catch and is worth saying so in the report.
                    first = [l for l in ran.stderr.splitlines()
                             if "runtime error" in l or "ERROR:" in l]
                    if first:
                        detail = "sanitizer: " + first[0].strip()[:140]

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
            print("%-10s %2d  %-52s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print()
    print("%d mutations: %d caught by the tests, %d would not compile, %d survived, "
          "%d anchors stale" % (len(results), caught, nobuild, len(survived), len(anchor)))

    unexpected = [r for r in survived if r[1] not in EXPECTED_SURVIVORS]

    for r in survived:
        if r[1] in EXPECTED_SURVIVORS:
            print("  expected survivor    %2d  %s" % (r[0], r[1]))
            print("                           because %s" % EXPECTED_SURVIVORS[r[1]])
        else:
            print("  UNEXPECTED SURVIVOR  %2d  %s (%s)" % (r[0], r[1], r[2]))

    # The other direction: an expected survivor that is now caught means the
    # reason written beside it has stopped being true, or a test has grown to
    # cover it, and either way this file is out of date.
    ran = {MUTATIONS[r[0]][0] for r in results}
    caught_names = {r[1] for r in results if r[3] == "CAUGHT"}

    now_caught = sorted(n for n in EXPECTED_SURVIVORS if n in ran and n in caught_names)

    for name in now_caught:
        print("  NO LONGER A NO-OP    %s" % name)
        print("                       it was expected to survive because %s"
              % EXPECTED_SURVIVORS[name])

    for r in anchor:
        print("  STALE ANCHOR         %2d  %s  %s" % (r[0], r[1], r[4]))

    if not unexpected and not anchor and not now_caught:
        print()
        print("Every mutation was caught, or survived for a reason this file records.")

    return 0 if not unexpected and not anchor and not now_caught else 1


if __name__ == "__main__":
    sys.exit(main())
