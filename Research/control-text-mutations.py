#!/usr/bin/env python3
r"""
Mutation testing for the mixer's one printer and one parser: Source/ControlText.h
(plus the one line of Source/StripInput.h this header's test makes a claim
about) against Tests/ControlTextTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a side letter
the other way round, a special case dropped, floor where a round was meant, a
complementary pair rounded twice the way Ardour rounds it, a guard removed, a
clamp written with its bounds the wrong way round. The kind of thing somebody
could write believing it, not a syntax error.

Why it matters here. Text on a mixer strip cannot announce that it is wrong. A
pan field that reads "50" as the wrong side puts a track on the wrong side of a
mix; a readout that prints a figure which does not come back means the number
somebody typed is not the number they were shown; a trim that borrowed the
fader's taper because the function was already there is a gain law nobody chose.
None of it errors, none of it crackles, and every one of them looks exactly like
a mix decision from outside.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses. CLAUDE.md records that four deliberate breakages elsewhere in
this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. It
matters here as well, and not hypothetically: parsePan calls `s.front()` and
`s.back()` straight after the guard that proves the string is not empty, so
removing that guard is undefined behaviour on an empty field rather than a wrong
answer. A harness weaker than the real test run would report it as a survivor.

Every mutation is run against all three test programs that reach this header,
and the report says which one noticed. SendLevelTest is in there because
SendLevel.h now delegates its printer and its parser here: that header's tests
became tests of this code when the code moved, which is the whole argument for
the move, and running them proves the delegation rather than asserting it.

WHAT THIS HARNESS CANNOT REACH, said here rather than left to be inferred: the
call sites, which are all in Source/MixerComponent.h. They need JUCE and JUCE
cannot be compiled here. Passing a position where a gain was wanted at one of
them is a fault no test in this repository would catch, and it is named in the
pull request for the auditor.

An earlier version of this docstring also named Source/PreferencesWindow.h.
That file does not include this header and does not call it: it has two decibel
readouts of its own, parsed with getDoubleValue, which reads garbage as zero.
An audit caught the claim, which was sending the next reader to a call site
that is not one. It is left noted rather than deleted because those two
readouts are a real thing for a later night, and this harness covers neither.

And a second thing it cannot reach, which the same audit found by hand: JUCE
quantises a typed value to the slider's own interval AFTER the parser has
returned it, so a control whose step is finer than its readout's own quantum
discards part of what was typed. That is a property of the wiring rather than
of this header, and it is why the fader's step was removed.

    python3 Research/control-text-mutations.py            all of them
    python3 Research/control-text-mutations.py 3 11       just those two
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

TESTS = ["ControlTextTest.cpp", "SendLevelTest.cpp", "StripInputTest.cpp"]

# (short name, what it breaks, header, text to find, text to put there)
#
# The last two may each be a list instead of a string, for a mutation that needs
# more than one edit to be the mistake somebody would actually make rather than
# a compile error. They are paired positionally and every one of them has to
# match exactly once.
MUTATIONS = [
    ('the pan side letter is inverted',
     'every track reads as being on the opposite side of the mix from where it is',
     'ControlText.h',
     '        return (p < 0.0 ? "L" : "R") + std::to_string (percent);',
     '        return (p < 0.0 ? "R" : "L") + std::to_string (percent);'),

    ('the centre special case is dropped',
     'centre prints as R0, so one position has two spellings and the readout stops round tripping',
     'ControlText.h',
     '        if (percent == 0)\n            return "C";',
     '        if (false)\n            return "C";'),

    ('the per cent is floored rather than rounded',
     'every reading is up to a whole per cent low, and a knob just off centre reads as centre',
     'ControlText.h',
     '        const int percent = (int) std::lrint (100.0 * std::abs (p));',
     '        const int percent = (int) std::floor (100.0 * std::abs (p));'),

    ('the per cent comes from a complementary pair, the way Ardour computes it',
     'a position landing on an exact half rounds in two directions at once, so the text is no longer one rounding of one magnitude',
     'ControlText.h',
     '        const int percent = (int) std::lrint (100.0 * std::abs (p));',
     '        const int percent = 100 - (int) std::lrint (100.0 * (1.0 - std::abs (p)));'),

    ('the magnitude is not taken before the rounding',
     'a left position prints its number with a sign in it, and a signed zero picks a side by its bit pattern',
     'ControlText.h',
     '        const int percent = (int) std::lrint (100.0 * std::abs (p));',
     '        const int percent = (int) std::lrint (100.0 * p);'),

    ('the pan readout does not clamp',
     'a position from a corrupt project prints a figure off the end of the control',
     'ControlText.h',
     '        const double p = std::clamp (position, -1.0, 1.0);',
     '        const double p = position;'),

    ('a position that is not a number is printed rather than read as centre',
     'a corrupted project draws a position the engine is not using',
     'ControlText.h',
     '        if (! std::isfinite (position))\n            return "C";',
     '        if (false)\n            return "C";'),

    # ---- the shared printer ------------------------------------------------
    ('the printer gives two decimals',
     'the mixer prints a level two ways again, which is the fault this header exists to close',
     'ControlText.h',
     'withSign ? "%+.1f" : "%.1f"',
     'withSign ? "%+.2f" : "%.2f"'),

    ('the negative zero guard is dropped',
     'a level a hundredth under unity prints -0.0, which is the one input that breaks the readout\'s own round trip',
     'ControlText.h',
     '        if (text == "-0.0" || text == "+0.0")',
     '        if (false)'),

    ('only the negative half of the zero guard is kept',
     'a trim a hundredth above zero prints +0.0, which is the spelling a signed format adds and an unsigned one cannot have',
     'ControlText.h',
     '        if (text == "-0.0" || text == "+0.0")',
     '        if (text == "-0.0")'),

    ('only the positive half of the zero guard is kept',
     'a level a hundredth under unity prints -0.0 again',
     'ControlText.h',
     '        if (text == "-0.0" || text == "+0.0")',
     '        if (text == "+0.0")'),

    ('the printed figure is truncated by a buffer too small for it',
     'the bottom of a fader prints -90 and a trim prints +1 instead of +12.0',
     'ControlText.h',
     '        char buffer[32] = {};',
     '        char buffer[4] = {};'),

    # ---- the level readout -------------------------------------------------
    ('the -inf branch tests the position rather than the gain',
     'a position that is not on the travel prints the bottom of the scale instead of reading as silent',
     'ControlText.h',
     '        if (! (FaderLaw::positionToGain (position) > 0.0))',
     '        if (! (position > 0.0))'),

    ('silence is tested with a non-strict comparison',
     'every level prints -inf',
     'ControlText.h',
     '        if (! (FaderLaw::positionToGain (position) > 0.0))',
     '        if (! (FaderLaw::positionToGain (position) >= 0.0))'),

    ('the level readout prints the position rather than the level',
     'the figure is a fraction of the travel wearing a decibel sign',
     'ControlText.h',
     '        return formatDb (FaderLaw::positionToDb (position));',
     '        return formatDb (position);'),

    ('a typed level sets a decibel figure rather than a position',
     'typing -6 puts the fader six units past the top of its travel',
     'ControlText.h',
     '        return FaderLaw::dbToPosition (*db);',
     '        return *db;'),

    ('a typed level is read as a gain',
     'typing -6 sets the position that -6 means as a multiplier',
     'ControlText.h',
     '        return FaderLaw::dbToPosition (*db);',
     '        return FaderLaw::gainToPosition (*db);'),

    ('the level parser is given the law\'s ends the wrong way round',
     'every typed level comes back as the floor or the ceiling',
     'ControlText.h',
     '        return parseDb (text, FaderLaw::floorDb, FaderLaw::ceilingDb);',
     '        return parseDb (text, FaderLaw::ceilingDb, FaderLaw::floorDb);'),

    # ---- the shared parser's clamp -----------------------------------------
    ('the clamp has its bounds swapped',
     'every typed figure comes back as an end of the control',
     'ControlText.h',
     '        return std::min (std::max (parsed, floorDb), ceilingDb);',
     '        return std::max (std::min (parsed, floorDb), ceilingDb);'),

    ('the clamp has no ceiling',
     'a typed 20 is carried as 20 dB into whatever reads it next',
     'ControlText.h',
     '        return std::min (std::max (parsed, floorDb), ceilingDb);',
     '        return std::max (parsed, floorDb);'),

    ('the clamp has no floor',
     'a typed -500 is carried as -500 dB',
     'ControlText.h',
     '        return std::min (std::max (parsed, floorDb), ceilingDb);',
     '        return std::min (parsed, ceilingDb);'),

    # ---- what the shared parser takes --------------------------------------
    ('trailing text is accepted',
     'a typo sets a control to the figure in front of it',
     'ControlText.h',
     '        if (! (tail.empty() || tail == "db"))\n            return std::nullopt;',
     '        if (false)\n            return std::nullopt;'),

    ('the unit is only accepted in lower case',
     'a figure typed with the unit as anybody writes it is refused',
     'ControlText.h',
     "        for (char& c : tail)\n            if (c >= 'A' && c <= 'Z')\n                c = (char) (c - 'A' + 'a');",
     "        for (char& c : tail)\n            if (false)\n                c = (char) (c - 'A' + 'a');"),

    ('a comma is not a decimal point',
     'a figure typed correctly for half of Europe is refused',
     'ControlText.h',
     "        for (char& c : s)\n            if (c == ',')\n                c = '.';",
     "        for (char& c : s)\n            if (false)\n                c = '.';"),

    ('the end of the text is not trimmed',
     'a figure with a space after its unit is refused',
     'ControlText.h',
     "        while (last > 0 && (text[last - 1] == ' ' || text[last - 1] == '\\t'))\n            --last;",
     "        while (false)\n            --last;"),

    ('the space in front of the unit is not allowed',
     'the ordinary way to write a figure with its unit is refused',
     'ControlText.h',
     "        while (unitStart < tail.size() && (tail[unitStart] == ' ' || tail[unitStart] == '\\t'))\n            ++unitStart;",
     "        while (false)\n            ++unitStart;"),

    ('hexadecimal is accepted by the level parser',
     'a stray x makes strtod read 0x10 as 16 dB, a figure nobody typed',
     'ControlText.h',
     "        if (s.find ('x') != std::string::npos || s.find ('X') != std::string::npos)\n            return std::nullopt;",
     "        if (false)\n            return std::nullopt;"),

    ('a value that is not a number is taken as one',
     'typing nan sets a control to something nothing downstream can clamp',
     'ControlText.h',
     '        if (std::isnan (parsed))\n            return std::nullopt;',
     '        if (false)\n            return std::nullopt;'),

    ('text with no figure in it is taken as zero',
     'typing the unit on its own sets the control to unity',
     'ControlText.h',
     '        if (endOfNumber == begin)\n            return std::nullopt;\n\n        // What is left over',
     '        if (false)\n            return std::nullopt;\n\n        // What is left over'),

    # ---- what the pan parser takes -----------------------------------------
    ('a tail is accepted after the pan figure',
     "Ardour's L50R50, which is its DEAD CENTRE, is read as HALF LEFT",
     'ControlText.h',
     "        if (endOfNumber == begin || *endOfNumber != '\\0')",
     '        if (endOfNumber == begin)'),

    ('a side letter contradicted by a sign is accepted',
     'L-50 and L+50 are read as positions, and the two possible readings are on opposite sides of the mix',
     'ControlText.h',
     "            if (signAt < s.size() && (s[signAt] == '+' || s[signAt] == '-'))\n                return std::nullopt;",
     "            if (false)\n                return std::nullopt;"),

    ('only the minus is refused beside a side letter, which is what shipped to the audit',
     'L+50 is accepted as half left while a bare +50 is half right, so the contradiction the rule exists to refuse is resolved silently in favour of the letter',
     'ControlText.h',
     "            if (signAt < s.size() && (s[signAt] == '+' || s[signAt] == '-'))\n                return std::nullopt;",
     "            if (signAt < s.size() && s[signAt] == '-')\n                return std::nullopt;"),

    ('the sign guard reads the front of the string rather than past the space',
     'L +50 is accepted as half left, because strtod skips the space the guard stopped at: the same fault one character along',
     'ControlText.h',
     """            while (signAt < s.size()
                   && (s[signAt] == ' ' || s[signAt] == '\\t' || s[signAt] == '\\n'
                       || s[signAt] == '\\v' || s[signAt] == '\\f' || s[signAt] == '\\r'))
                ++signAt;""",
     '            while (false)\n                ++signAt;'),

    ('the per cent is taken off in front of the side letter only',
     '50%L is refused while L50% is accepted, which is the comment claiming both orders and the code keeping one',
     'ControlText.h',
     "        if (side != 0 && ! s.empty() && s.back() == '%')\n            s.pop_back();",
     "        if (false)\n            s.pop_back();"),

    ('the per cent is taken off behind the letter unconditionally',
     'two per cent signs are accepted, and a trailing space strip here would take 50 L as well, which this header refuses',
     'ControlText.h',
     "        if (side != 0 && ! s.empty() && s.back() == '%')\n            s.pop_back();",
     "        if (! s.empty() && s.back() == '%')\n            s.pop_back();"),

    ('the fader is given a step finer than the figure it prints',
     'JUCE snaps a typed value after the parser returns it and reprints the snapped figure, so part of what was typed is thrown away: the step the fader shipped with until an audit found it',
     'ControlText.h',
     '    static constexpr double levelStep  = 0.0;',
     '    static constexpr double levelStep  = 0.001;'),

    ('the pan is given a step coarser than the figure it prints',
     'a typed L33 comes back as L35, because the control cannot hold the position its own readout printed',
     'ControlText.h',
     '    static constexpr double panStep    = 0.01;',
     '    static constexpr double panStep    = 0.05;'),

    ('the trim is given a step coarser than the figure it prints',
     'a typed +6.5 comes back as +6.0',
     'ControlText.h',
     '    static constexpr double trimStepDb = 0.1;',
     '    static constexpr double trimStepDb = 0.5;'),

    ('the chevrons point the other way',
     "Pro Tools' <100, which is full left, is read as full right",
     'ControlText.h',
     "            if (c == 'l' || c == '<') return -1;\n            if (c == 'r' || c == '>') return  1;",
     "            if (c == 'l' || c == '>') return -1;\n            if (c == 'r' || c == '<') return  1;"),

    ('the side letters are swapped',
     'typing the readout back in puts the track on the other side',
     'ControlText.h',
     "            if (c == 'l' || c == '<') return -1;\n            if (c == 'r' || c == '>') return  1;",
     "            if (c == 'r' || c == '<') return -1;\n            if (c == 'l' || c == '>') return  1;"),

    ('a bare number reads as the left',
     "the one convention any vendor documents for an unsigned number is inverted, and 50 means half left",
     'ControlText.h',
     '        const bool left = side != 0 ? side < 0 : parsed < 0.0;',
     '        const bool left = side != 0 ? side < 0 : parsed > 0.0;'),

    ('a trailing side marker is looked for at the front',
     "Reaper's documented 25R is refused",
     'ControlText.h',
     '        else if (const int atBack = markerSide (s.back()); atBack != 0)',
     '        else if (const int atBack = markerSide (s.front()); atBack != 0)'),

    ('the pan parser does not clamp',
     'typing 200 sends a position off both ends of the control and past the hard zero the engine promises',
     'ControlText.h',
     '        const double magnitude = std::min (std::abs (parsed), 100.0) / 100.0;',
     '        const double magnitude = std::abs (parsed) / 100.0;'),

    ('a pan position is scaled by the wrong power of ten',
     'every typed pan is ten times too far across',
     'ControlText.h',
     '        const double magnitude = std::min (std::abs (parsed), 100.0) / 100.0;',
     '        const double magnitude = std::min (std::abs (parsed), 100.0) / 10.0;'),

    ('an infinity is accepted as a pan position',
     'inf in a pan field is read as hard right instead of as the typo it is',
     'ControlText.h',
     '        if (! std::isfinite (parsed))\n            return std::nullopt;',
     '        if (false)\n            return std::nullopt;'),

    ('hexadecimal is accepted by the pan parser',
     '0x10 is read as 16 per cent right',
     'ControlText.h',
     "        if (s.find ('x') != std::string::npos)\n            return std::nullopt;",
     '        if (false)\n            return std::nullopt;'),

    ('the negative zero guard in the pan parser is dropped',
     'L0 comes back as a negative zero, which carries a side the user did not choose',
     'ControlText.h',
     '        if (magnitude == 0.0)\n            return 0.0;   // never a negative zero',
     '        if (false)\n            return 0.0;   // never a negative zero'),

    ('the C spelling of centre is dropped',
     'the readout prints a string its own parser refuses',
     'ControlText.h',
     '        if (s == "c")\n            return 0.0;',
     '        if (false)\n            return 0.0;'),

    ('a trailing per cent sign is not stripped',
     'a figure somebody typed carefully is refused',
     'ControlText.h',
     "        if (! s.empty() && s.back() == '%')\n            s.pop_back();",
     "        if (false)\n            s.pop_back();"),

    ('the pan parser does not trim leading space',
     'a field whose text arrives with a space in front of it is refused',
     'ControlText.h',
     "        while (first < last && (text[first] == ' ' || text[first] == '\\t'))\n            ++first;",
     "        while (false)\n            ++first;"),

    ('the pan parser does not trim the space the per cent sign hides',
     '"50 %" is refused, because the space the per cent was sitting in front of is never taken off',
     'ControlText.h',
     """        if (! s.empty() && s.back() == '%')
            s.pop_back();

        while (! s.empty() && (s.back() == ' ' || s.back() == '\\t'))
            s.pop_back();

        if (s.empty())
            return std::nullopt;""",
     """        if (! s.empty() && s.back() == '%')
            s.pop_back();

        while (false)
            s.pop_back();

        if (s.empty())
            return std::nullopt;"""),

    ('the pan parser does not trim trailing space',
     'a field whose text arrives with a space after it is refused',
     'ControlText.h',
     "        while (last > first && (text[last - 1] == ' ' || text[last - 1] == '\\t'))\n            --last;",
     "        while (false)\n            --last;"),

    ('the guard before reading the first character is dropped',
     'an empty pan field, or one holding only a per cent sign, reads off the end of the string',
     'ControlText.h',
     '            s.pop_back();\n\n        if (s.empty())\n            return std::nullopt;\n\n        if (s == "c")',
     '            s.pop_back();\n\n        if (false)\n            return std::nullopt;\n\n        if (s == "c")'),

    # ---- the trim -----------------------------------------------------------
    ('the sign is dropped from the trim readout',
     'a trim prints like a fader, so which way it has been moved has to be read off the digits',
     'ControlText.h',
     '        return formatDb (db, true);',
     '        return formatDb (db, false);'),

    ('the trim parser clamps to the studio\'s own range rather than the one it was given',
     'a control with a different range silently gets this one, which is the whole reason the range is a parameter',
     'ControlText.h',
     '        return parseDb (text, -rangeDb, rangeDb);',
     '        return parseDb (text, -20.0, 20.0);'),

    ('the trim parser refuses a cut',
     'a trim can only be turned up',
     'ControlText.h',
     '        return parseDb (text, -rangeDb, rangeDb);',
     '        return parseDb (text, 0.0, rangeDb);'),

    ('the trim parser has its range the wrong way round',
     'every typed trim comes back at an end of the control',
     'ControlText.h',
     '        return parseDb (text, -rangeDb, rangeDb);',
     '        return parseDb (text, rangeDb, -rangeDb);'),

    # In StripInput.h rather than in ControlText.h, and that is the point: this
    # is the easiest wrong thing to write here, because FaderLaw was already in
    # the building. Ardour runs two gain laws and puts trim on the plain linear
    # in decibels one (parameter_descriptor.cc:439 against :441).
    ('the trim is routed through the fader law',
     'a trim gets the fader\'s taper, so its printed figure and its gain are different quantities',
     'StripInput.h',
     ['#include "GainRamp.h"',
      '        return std::pow (10.0, clamped / 20.0);'],
     ['#include "GainRamp.h"\n#include "FaderLaw.h"',
      '        return FaderLaw::positionToGain ((clamped + trimRangeDb) / (2.0 * trimRangeDb));']),

    ('the trim gain is a power ratio rather than an amplitude one',
     'every trim is half the decibels it says it is',
     'StripInput.h',
     '        return std::pow (10.0, clamped / 20.0);',
     '        return std::pow (10.0, clamped / 10.0);'),

    # ---- guards that may genuinely do nothing -------------------------------
    #
    # Kept in the list rather than left out, because a guard that cannot be
    # broken is worth knowing about: this header's own comment on parseDb says
    # "a line that does nothing is a line somebody later trusts: this function
    # already shipped one such guard and an audit found it". These two are the
    # same question asked of the two that are left.
    # ---- three mutations that were here, and the lines they broke ---------
    #
    # Three dead lines in ControlText.h survived the first run of this harness,
    # and each was argued here as a genuine no-op: a loop skipping the space
    # between a side letter and its number, which strtod skips itself over a
    # wider set of characters, and three guards against an empty string sitting
    # in front of code that only ever reaches the string through find, c_str
    # and strtod, which refuses an empty string by leaving its end pointer
    # where it started.
    #
    # The lines were then taken out of the header rather than left in with a
    # note, because that is what the header's own subject asks for: parseDb's
    # comment records having shipped exactly such a guard and having an audit
    # find it, and "a line that does nothing is a line somebody later trusts".
    # So these three mutations are deleted rather than kept as expected
    # survivors. There is nothing left for them to break.
    #
    # The guard that IS load bearing is the one before s.front(), and it is
    # still in this list. Removing it is an out of bounds read and no wrong
    # answer at all, which only the sanitized build catches, which is the whole
    # reason this harness compiles the way Tests/run.sh does.

]

# A survivor named here is a mutation this file argues is a genuine no-op rather
# than a gap in the test. Anything else surviving is a gap, and the harness
# exits non-zero.
EXPECTED_SURVIVORS: dict[str, str] = {
    # Empty, and the mechanism is kept rather than deleted so that the next
    # person who finds a genuine no-op has somewhere to write the argument for
    # it down. The three that were in here are described at the foot of
    # MUTATIONS: the lines they broke were removed from the header instead.
}


def as_edits(old, new):
    olds = old if isinstance(old, (list, tuple)) else [old]
    news = new if isinstance(new, (list, tuple)) else [new]
    assert len(olds) == len(news)
    return list(zip(olds, news))


def run_one(index):
    name, breaks, header, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        # The whole of Source is copied and the mutation applied in the copy,
        # rather than putting one mutated header ahead of the real tree on the
        # include path. A quoted include resolves against the directory of the
        # file doing the including before it looks at any -I path, which is the
        # same mechanism CLAUDE.md names for includes under Source, and it has
        # already made one harness in this directory report a clean result it
        # had not measured.
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, header)
        text = open(path).read()

        for find, put in as_edits(old, new):
            if text.count(find) != 1:
                return (index, name, breaks, "ANCHOR",
                        "a text to mutate appears %d times in %s" % (text.count(find), header))

            text = text.replace(find, put, 1)

        open(path, "w").write(text)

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
                                     timeout=240, env=env)
            except subprocess.TimeoutExpired:
                noticed.append(test.replace("Test.cpp", "") + " did not finish")
                continue

            if ran.returncode != 0:
                lines = [l for l in ran.stdout.splitlines() if "FAIL" in l]
                detail = lines[0].strip() if lines else "exited %d" % ran.returncode

                if not lines and ran.stderr.strip():
                    detail = (ran.stderr.strip().splitlines() or [""])[0][:110]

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
            print("%-10s %2d  %-62s  %s" % (verdict, index, name, detail))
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
