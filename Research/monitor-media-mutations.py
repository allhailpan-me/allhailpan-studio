#!/usr/bin/env python3
"""
Mutation testing for the arrangement's gate under a monitored input:
Source/MonitorRule.h and Source/GainRamp.h against Tests/MonitorRuleTest.cpp
and Tests/GainRampTest.cpp.

Built on Research/monitor-override-mutations.py, which did the same job for the
override one night earlier, and extended in one way: a mutation here names the
file it applies to, because this change lives in two headers. The gate's
decision is in MonitorRule.h and the closed form read that the engine samples
it through is in GainRamp.h, and a mutation of either one ships a studio that
sounds wrong.

What the mutations are aimed at, which is three separate things:

  - THE SWITCH. Under `Media::silenced` the input and the arrangement must be
    exactly complementary. The sign error in that one line is the whole risk:
    written the wrong way round, the arrangement is heard exactly when the
    input is and silent the rest of the time, so a strip plays back only while
    somebody is recording it. Nothing errors and nothing crackles.
  - THE FALLBACK DIRECTION. `heard` is the value that changes nothing, so an
    unreadable stored number and an undefined cast both have to land there.
    The obvious way to write the function, switching on the value that gates,
    puts the fallback on the other side, and then a project file with a
    corrupted attribute silences a strip's playback with nothing on screen to
    say why.
  - THE LATCH, added on 12-08 with the fix for the artifact the second audit
    found. The gates travel while the transport is stopped, so the first block
    of playback starts from wherever a stopped transport left them, and the
    start of playback is not a gain change. If `latch` does nothing, or is
    exact at only one end of the travel, the arrangement fades in over five
    milliseconds at the top of every take and a downbeat at sample zero loses
    its attack. Mutations 31 to 38 are aimed at that, in both halves: the cells
    where the transport edge moves the gate at all, and what the ramp does with
    such a block. The indices are zero based, the way the existing reference to
    mutations 27 to 30 above is and the way the printed report is.

    HOW CLOSE IS NOT ENOUGH IS ITS OWN QUESTION, and the first version of the
    tests got the answer wrong in the direction that flatters them. A latch
    landing a thousandth short does NOT leave a fade: one step at 48 kHz is
    1/240, four times larger, so the first sample clamps to unity, and
    measured through the real header there are zero samples below unity at
    44.1, 48, 96 and 192 kHz. What that mutation really breaks is the exact
    comparison in `gatedGain`'s fast path and in `settled`, which is what lets
    a block that is not moving be one constant multiply. A fade needs an error
    of a whole step or more: a latch landing a tenth short gives 22 samples
    below unity at 44.1 kHz, 23 at 48 and 95 at 192. Both are mutations here,
    35 and 37, so the file carries the distinction rather than one number that
    has to stand for both.
  - THE CLOSED FORM. `valueAfter` is read once per sample per clip and has to
    agree with what `next` would have produced, because every other gain in
    this mixer is produced by `next`. An off by one there is a gain half a
    sample away from all of them, which is the kind of fault that has no
    symptom at all.

WHAT THIS CANNOT REACH, said plainly rather than left to be assumed. JUCE
cannot be compiled here, so the engine half of this change is not mutation
tested: the per block target computation in `AudioEngine::updateClipGateTargets`,
the per sample multiply in `renderAudioClips`, the ramp advance in
`advanceClipGates`, and the start of playback edge that latches them. Those are
covered by the `auditor` agent and by CI, not by this file. CLAUDE.md's
standard is that a measured number has to still run and has to say what it
measured, so the number this file reports is a number about
two headers and not about the feature.

THE FIRST VERSION OF THIS PARAGRAPH NAMED ONE MORE THING, and that is the whole
lesson of this night. It said the rule that a bounce is never gated was the
auditor's rather than this file's, and the auditor duly found that the bounce
WAS gated: the engine forced the ramp's target to one for a render and left the
read alone, so a gate frozen closed by live playback chopped every exported
clip at the block rate, 11.4 dB down and buzzing at 375 Hz on a 128 sample
buffer. The decision has since been moved into `GainRamp::Ramp::gatedGain`
where mutations 27 to 30 below reach it, and the sweep that pins it is
`checkABounceIsNeverGated`.

So the honest reading of the list above is not "these are covered elsewhere".
It is "these are the decisions still sitting in the engine, and this project's
own rule is that a decision moved back into the engine stops being testable".
Every one of them is a candidate for the same treatment.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages of bounds
checks elsewhere in this project looked like they survived and every one was an
out of bounds read that the sanitized suite catches and a plain -O2 build does
not.

    python3 Research/monitor-media-mutations.py          all of them
    python3 Research/monitor-media-mutations.py 4 17      just those two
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

# Both tests for every mutation, rather than the matching one. It costs a
# compile and it is what catches a mutation of one header that the other
# header's test turns out to be the only thing looking at, which is exactly the
# gap a per mutation test list would hide.
TESTS = ["MonitorRuleTest.cpp", "GainRampTest.cpp"]

GATE_GUARD = """        if (media != Media::silenced)
            return true;"""

GATE_RETURN = "        return ! inputAudible (choice, rule, transport, insert);"

VALUE_AFTER = """            const double travelled = step * (double) (n + 1);

            return value < target ? std::min (target, value + travelled)
                                  : std::max (target, value - travelled);"""

ADVANCE = "            value = valueAfter (target, step, n - 1);"

RENDER_EXEMPTION = """            if (rendering)
                return 1.0;"""

OPEN_GATE_FAST_PATH = """            if (value == 1.0 && target == 1.0)
                return 1.0;"""

LATCH = "        void latch (double target) noexcept { value = target; }"

WHILE_ARMED = "            case Rule::whileArmed:     return true;"

TAPE_MACHINE = "            case Rule::tapeMachine:    return beingRecorded || ! transport.rolling;"

MEDIA_TO_STORED = """        switch (media)
        {
            case Media::heard:    return 0;
            case Media::silenced: return 1;
        }"""

MEDIA_FROM_STORED = """        switch (stored)
        {
            case 0:  return Media::heard;
            case 1:  return Media::silenced;
            default: return defaultMedia;
        }"""

MEDIA_NAME = """        switch (media)
        {
            case Media::heard:    return "Play the arrangement under a monitored input";
            case Media::silenced: return "Silence the arrangement while monitoring this input";
        }"""

# (file, short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- the switch itself, which is the whole feature -------------------
    ("MonitorRule.h",
     'the gate is the wrong way round',
     'a strip plays its arrangement only while somebody is recording it, and is silent otherwise',
     GATE_RETURN,
     "        return inputAudible (choice, rule, transport, insert);"),

    ("MonitorRule.h",
     'the gate never opens again',
     'a strip set to silenced never plays its arrangement at all, which is a muted track',
     GATE_RETURN,
     "        return false;"),

    ("MonitorRule.h",
     'the gate never closes',
     'the control saves, loads, shows a tick and does nothing',
     GATE_RETURN,
     "        return true;"),

    # ---- the fallback direction ------------------------------------------
    ("MonitorRule.h",
     'heard and silenced swapped at the guard',
     'every project saved before this existed silences its arrangement under a monitored input',
     GATE_GUARD,
     """        if (media == Media::silenced)
            return true;"""),

    ("MonitorRule.h",
     'an undefined media value gates',
     'a corrupted attribute silences a strip, which is the wrong side for a fallback to fall on',
     GATE_GUARD,
     """        switch (media)
        {
            case Media::heard:    return true;
            case Media::silenced: break;
        }"""),

    ("MonitorRule.h",
     'the default is silenced',
     'a new project gates every strip it monitors, which nobody asked for',
     "    inline constexpr Media defaultMedia = Media::heard;",
     "    inline constexpr Media defaultMedia = Media::silenced;"),

    # ---- what the gate reads the decision with ---------------------------
    # Each of these leaves the gate complementary to SOMETHING, just not to
    # what is actually audible, which is the shape of fault that survives a
    # check written as "the two must differ".
    ("MonitorRule.h",
     'the gate ignores the transport',
     'under the tape machine rule the arrangement is gated during playback, when nothing is recording',
     GATE_RETURN,
     "        return ! inputAudible (choice, rule, Transport { .rolling = false }, insert);"),

    ("MonitorRule.h",
     'the gate ignores the project gate',
     'turning monitoring off up on the toolbar leaves the arrangement gated anyway',
     GATE_RETURN,
     "        return ! inputAudible (Choice::armed, rule, transport, insert);"),

    ("MonitorRule.h",
     'the gate ignores the override',
     'a strip told never to monitor still has its arrangement silenced',
     GATE_RETURN,
     """        return ! inputAudible (choice, rule, transport,
                               Insert { .hasInput = insert.hasInput,
                                        .capture  = insert.capture,
                                        .overrideChoice = Override::automatic });"""),

    ("MonitorRule.h",
     'the gate ignores the arm',
     'an idle strip with a microphone wired to it stops playing back',
     GATE_RETURN,
     """        return ! inputAudible (choice, rule, transport,
                               Insert { .hasInput = insert.hasInput,
                                        .capture  = Capture::recording,
                                        .overrideChoice = insert.overrideChoice });"""),

    ("MonitorRule.h",
     'the gate ignores whether anything is plugged in',
     'sixteen strips with nothing wired to them stop playing back',
     GATE_RETURN,
     """        return ! inputAudible (choice, rule, transport,
                               Insert { .hasInput = true,
                                        .capture  = insert.capture,
                                        .overrideChoice = insert.overrideChoice });"""),

    # ---- the file format -------------------------------------------------
    ("MonitorRule.h",
     'the stored numbers swapped',
     'every project already saved means the opposite of what it says',
     MEDIA_TO_STORED,
     """        switch (media)
        {
            case Media::heard:    return 1;
            case Media::silenced: return 0;
        }"""),

    ("MonitorRule.h",
     'the stored numbers swapped on the way back in',
     'a saved project loads as the other value, and saves itself back that way',
     MEDIA_FROM_STORED,
     """        switch (stored)
        {
            case 0:  return Media::silenced;
            case 1:  return Media::heard;
            default: return defaultMedia;
        }"""),

    ("MonitorRule.h",
     'an unreadable stored number lands on silenced',
     'a corrupted file, and every file older than version 14, silences a strip',
     MEDIA_FROM_STORED,
     """        switch (stored)
        {
            case 0:  return Media::heard;
            case 1:  return Media::silenced;
            default: return Media::silenced;
        }"""),

    ("MonitorRule.h",
     "mediaToStored's own fallback",
     'an undefined value is written to the file as the gating one',
     """        // The default's own number, written out rather than reached by
        // calling back into this function, for the reason `ruleToStored`
        // gives: a recursive fallback is one changed default away from not
        // terminating.
        return 0;
    }

    /** The media setting a stored number means""",
     """        return 1;
    }

    /** The media setting a stored number means"""),

    ("MonitorRule.h",
     'the menu offers one of the two',
     'the control cannot be turned on, or cannot be turned off, from the menu',
     "    inline constexpr int numMedia = 2;",
     "    inline constexpr int numMedia = 1;"),

    # ---- the words -------------------------------------------------------
    ("MonitorRule.h",
     'both names say the same thing',
     'two menu items that read identically, one of which silences a track',
     MEDIA_NAME,
     """        switch (media)
        {
            case Media::heard:    return "Play the arrangement under a monitored input";
            case Media::silenced: return "Play the arrangement under a monitored input";
        }"""),

    ("MonitorRule.h",
     'the names are swapped',
     'the item that silences the arrangement is the one that says it plays it',
     MEDIA_NAME,
     """        switch (media)
        {
            case Media::heard:    return "Silence the arrangement while monitoring this input";
            case Media::silenced: return "Play the arrangement under a monitored input";
        }"""),

    ("MonitorRule.h",
     'a name borrowed from the input items',
     'a third item saying "monitor" in a menu whose other three items mean the input',
     MEDIA_NAME,
     """        switch (media)
        {
            case Media::heard:    return "Monitor this input normally";
            case Media::silenced: return "Silence the arrangement while monitoring this input";
        }"""),

    # ---- the closed form read, in GainRamp.h -----------------------------
    ("GainRamp.h",
     'valueAfter is one sample behind',
     'every gated clip reads the gain the sample before its own, which is half a sample of disagreement with the rest of the mixer',
     VALUE_AFTER,
     """            const double travelled = step * (double) n;

            return value < target ? std::min (target, value + travelled)
                                  : std::max (target, value - travelled);"""),

    ("GainRamp.h",
     'valueAfter is one sample ahead',
     'the same fault in the other direction',
     VALUE_AFTER,
     """            const double travelled = step * (double) (n + 2);

            return value < target ? std::min (target, value + travelled)
                                  : std::max (target, value - travelled);"""),

    ("GainRamp.h",
     'valueAfter does not clamp',
     'a gate that overshoots past silence into an inverted gain and keeps going',
     VALUE_AFTER,
     """            const double travelled = step * (double) (n + 1);

            return value < target ? value + travelled
                                  : value - travelled;"""),

    ("GainRamp.h",
     'valueAfter travels the wrong way',
     'the gate moves away from its target, so a fade out gets louder',
     VALUE_AFTER,
     """            const double travelled = step * (double) (n + 1);

            return value < target ? std::min (target, value - travelled)
                                  : std::max (target, value + travelled);"""),

    ("GainRamp.h",
     'valueAfter clamps the wrong way round',
     'min and max exchanged, so the clamp is no clamp at all',
     VALUE_AFTER,
     """            const double travelled = step * (double) (n + 1);

            return value < target ? std::max (target, value + travelled)
                                  : std::min (target, value - travelled);"""),

    ("GainRamp.h",
     'advance is one sample short',
     'every block leaves the gate one step behind, so a 5 ms fade takes as long as the blocks are',
     ADVANCE,
     "            value = valueAfter (target, step, n - 2);"),

    ("GainRamp.h",
     'advance is one sample long',
     'the same drift in the other direction, and a zero sample block moves the ramp',
     ADVANCE,
     "            value = valueAfter (target, step, n);"),

    ("GainRamp.h",
     'advance does not move the ramp',
     'the gate is frozen wherever it started, so the fade never completes and never repeats',
     ADVANCE,
     "            value = valueAfter (target, step, -1);"),

    # ---- the bounce exemption, which is the fault this change shipped ----
    # The engine's own version of this was wrong and nothing could see it,
    # which is why the decision now lives in a header. These four are the
    # mutations that would have caught it.
    ("GainRamp.h",
     'a render is not exempt at all',
     'a bounce carries whatever the live gate was doing, so a strip being monitored is gated in the exported file',
     RENDER_EXEMPTION,
     """            if (false)
                return 1.0;"""),

    ("GainRamp.h",
     'a render forces the target rather than the gain',
     'the fault exactly as it shipped: nothing advances the ramp during a render, so every exported clip is chopped at the block rate',
     RENDER_EXEMPTION,
     """            if (rendering)
                return valueAfter (1.0, step, n);"""),

    ("GainRamp.h",
     'the exemption is inverted',
     'live playback is ungated and the bounce is gated, which is the two halves exchanged',
     RENDER_EXEMPTION,
     """            if (! rendering)
                return 1.0;"""),

    ("GainRamp.h",
     'the open gate fast path is not exact',
     'an ungated clip is multiplied by something near one rather than by one, so every mix is slightly not itself',
     OPEN_GATE_FAST_PATH,
     """            if (value == 1.0 && target == 1.0)
                return 0.999;"""),

    # ---- the latch, and the cells that make it necessary -----------------
    # Added 12-08. The first three are aimed at which cells the transport edge
    # moves the gate in, which is the half of this that decides whether the
    # engine's one line is in the right place at all. The rest are aimed at
    # what the ramp does with the block that edge produces.
    ("MonitorRule.h",
     'the tape machine stops reading the transport',
     'the gate no longer moves when the transport starts, so the latch answers for nothing and the rule is whileRecording under another name',
     TAPE_MACHINE,
     "            case Rule::tapeMachine:    return beingRecorded;"),

    ("MonitorRule.h",
     "the tape machine's transport term is inverted",
     'the gate closes when the transport starts instead of opening, so the arrangement fades out at the top of playback rather than in',
     TAPE_MACHINE,
     "            case Rule::tapeMachine:    return beingRecorded || transport.rolling;"),

    ("MonitorRule.h",
     'a second rule reads the transport',
     'a cell nobody reasoned about moves when the transport starts, which is the only way the latch can rot',
     WHILE_ARMED,
     "            case Rule::whileArmed:     return ! transport.rolling;"),

    ("GainRamp.h",
     'the latch does nothing',
     'every discontinuity becomes a fade: the arrangement fades in at the top of every take and a bounce taken after a fader move fades at the front of the file',
     LATCH,
     "        void latch (double target) noexcept { }"),

    ("GainRamp.h",
     'the latch lands a thousandth short',
     'no fade at any rate this studio offers, because a thousandth is a quarter of one step: what it costs is the exact comparison in the fast path and in settled, so every open gate pays a per sample read until the next advance',
     LATCH,
     "        void latch (double target) noexcept { value = target * 0.999; }"),

    ("GainRamp.h",
     'the latch is exact at one end of the travel only',
     'a gate latched shut is latched open instead, so the arrangement plays at full level under the input it was told to make way for',
     LATCH,
     "        void latch (double target) noexcept { value = 1.0; }"),

    ("GainRamp.h",
     'the latch lands a tenth short',
     'a whole step and more, so the fade is real: 22 samples below unity at 44.1 kHz, 23 at 48 and 95 at 192, which is the artifact the latch exists to remove in miniature',
     LATCH,
     "        void latch (double target) noexcept { value = target * 0.9; }"),

    ("GainRamp.h",
     'the open gate fast path is reached from either side',
     'a gate opening is open at once rather than travelling, so the ramp is bypassed on the way up and the fade this latch exists to remove was never there to measure',
     OPEN_GATE_FAST_PATH,
     """            if (value == 1.0 || target == 1.0)
                return 1.0;"""),
]

# A mutation that survives has to have a reason written here, and the harness
# fails if one of these is ever caught: a no-op that stops being a no-op means
# the reason beside it has gone stale, which is how a list of known gaps
# quietly becomes a lie.
EXPECTED_SURVIVORS = {
}


def run_one(index):
    filename, name, breaks, old, new = MUTATIONS[index]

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

        path = os.path.join(source, filename)
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times in %s"
                    % (text.count(old), filename))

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
                # also not evidence about the test, so it is reported as its
                # own verdict rather than counted as caught.
                first = [l for l in compiled.stderr.splitlines() if "error" in l]
                return (index, name, breaks, "NO BUILD",
                        first[0].strip() if first else "did not compile")

            try:
                ran = subprocess.run([binary], capture_output=True, text=True,
                                     timeout=1800, env=env)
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
    # reason written beside it has stopped being true, or the test has grown to
    # cover it, and either way this file is out of date.
    ran = {MUTATIONS[r[0]][1] for r in results}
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
