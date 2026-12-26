#pragma once
#include "FaderLaw.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

//==============================================================================
/** The text every level and position on a mixer strip is shown as, and the
    text a reader may set one by.

    ## Why this is one header rather than four

    Before this, one mixer printed a level four ways. The send had
    `SendLevel.h`, written the night before this one and the only one of the
    four with a parser at all. The fader was drawn in `MixerComponent::paint`
    with a plain `juce::String (db, 1)` and a hand written `-inf`. The trim
    printed its own `juce::String (db, 1) + " dB"` into a tooltip. The pan
    printed nothing anywhere: not on the knob, not in its tooltip, which named
    the mode and the law and never the position.

    Four printers is not a tidiness complaint. `SendLevel.h` guards a figure
    that rounds to zero so that it prints `0.0` and never `-0.0`, with a
    documented reason: a mixer showing `-0.0` on one strip and `0.0` on the
    next invites somebody to read a difference forty times finer than anything
    else on the display, and `-0.0` is the one input that breaks the readout's
    own round trip. The fader next to it had no such guard, so it did show
    `-0.0`. That header cites a consistency this mixer did not have, says so
    itself because an audit caught it claiming otherwise, and leaves the fix
    for the night that gives the fader, the pan and the trim a readout of
    their own. This is that night, and the fix is that there is now one
    printer and one parser.

    So `SendLevel.h` delegates here rather than keeping a copy. Its tests
    become tests of this code, which is the point: two parsers in one mixer
    drift, and the drift is invisible until somebody types a figure into one
    control that another control would have read differently.

    ## What the references say about pan text, which is: four different things

    Researched before anything was written. Ardour was read as source at tag
    9.11, with every cited file verified byte identical between the tag and
    HEAD; the others from the manufacturers' own manuals. **The references
    disagree on every axis**, and that disagreement is the finding rather than
    an inconvenience.

    | Reference | Hard left | Centre | Half left | Form |
    |---|---|---|---|---|
    | Ardour (source) | `L100R0` | `L50R50` | `L75R25` | two numbers summing to 100, side in letters |
    | Pro Tools (Avid's hosted help) | `<100` | not sourced | not sourced | one unsigned number, side in an outward chevron |
    | Reaper (typed input only) | not sourced | not sourced | not sourced | one unsigned number, trailing letter: `25R` |
    | Steinberg (Dorico) | `-100` | `0` | `-50` | one signed number, no letter |
    | Logic | not sourced | `0` | not sourced | centre is 0, and nothing else sourced |

    - **Ardour**, `Panner1in2out::value_as_string`
      (`libs/panners/1in2out/panner_1in2out.cc:341`), formats
      `string_compose (_("L%1R%2"), rint (100 * (1 - val)), rint (100 * val))`
      and its own comment says "This is pretty weird, but its the way audio
      engineers expect it." Its widget draws no digits at all
      (`gtk2_ardour/mono_panner.cc:204`); the number is a hover tooltip,
      `_("L:%3d R:%3d")` at `:104`.
    - **Pro Tools**, Avid's Pro Tools First Help 12.0, Pan Indicator: "Pan
      values range from <100 (full left) to 100> (full right)."
    - **Reaper**, Cockos's user guide v5.70d, section 2.6: "You can enter
      values as dB for volume (e.g. -6) and as percentages for pan (e.g., 25R
      for 25% right)."
    - **Steinberg** documents a range only for Dorico, the same company's
      mixer: "The available pan range is -100 to 100."
    - **Logic**, Apple's own guide: "Option-click the Pan or Balance control to
      reset it to the centered (0) position."

    **The sharp end is what a bare unsigned number means, and nothing agrees.**
    Under Steinberg's documented `-100 to 100`, `50` is half right. In Ardour's
    two pan dialogs it is **dead centre**, in both of them:
    `MonoPannerEditor::left_changed` is `v = 1 - _left.get_value () / 100`
    (`gtk2_ardour/mono_panner_editor.cc:100`) over a range set to 0 .. 100 at
    `:59`, so 100 in that box is hard left, 75 is half left and 50 is the
    middle, which is the `L75R25` scale of the table above; and
    `StereoPannerEditor::position_changed` is `v = _position.get_value() / 100`
    (`stereo_panner_editor.cc:106`) on the same azimuth, so 50 is the middle
    there too.

    **The first version of this header said something else**, and it is left
    here rather than quietly replaced because the correction is the useful
    part. It said Ardour's "Left" box read `50` as half left and that Ardour's
    two dialogs therefore disagreed with each other. An audit read the source:
    they agree exactly, and differ only in which end they count from. So the
    two documented readings of a bare `50` are not two sides of the mix, they
    are "half right" and **"do not move this at all"**, which is a worse
    disagreement than the one that was described, and it is the same one this
    header refuses `L50R50` for.

    A field that guesses at it moves a track and nothing on screen says so,
    which is the exact shape of failure this project keeps a record of. What
    follows from that is in `parsePan`, which chooses one reading and says what
    it costs.

    **Three citable absences, which are worth more than gaps:**

    - **No reference prints a different pan text for a balance control than
      for a panner.** Ardour ships a separate panner per source type, and
      `Pannerbalance::value_as_string`
      (`libs/panners/stereobalance/panner_balance.cc:274`) is byte for byte
      identical to the mono panner's, comment included, while `PannerUI`
      builds the same `MonoPanner` widget for both
      (`gtk2_ardour/panner_ui.cc:278`). It distinguishes the law and the name,
      not the readout. This studio has exactly that distinction in `PanLaw.h`,
      so **`formatPan` deliberately takes no mode**: there is no parameter to
      get wrong, which is the only way to pin an absence in code.
    - **No reference prints a leading `+` on a level.** Ardour prints none in
      either of its two printers.
    - **Ardour has no single field typed entry for pan at all.**
      `string_as_value` matches no branch for `PanAzimuthAutomation` and falls
      through to `legal = false`
      (`libs/ardour/ardour/value_as_string.h:172`), and its only caller does
      nothing when that is false. Its pan entry is two linked spin boxes in a
      dialog reached from a context menu.

    That last one matters for what follows. **There is no readable reference
    implementation of a single field pan text**, so Ardour's pair form cannot
    be copied into one box honestly: writing `L50R50` into a forty pixel field
    with a parser Ardour does not have would look sourced and would not be.
    Ardour's own comment gives explicit leave to depart: "Dedicated panner GUIs
    can do their own version of this if they need something less compact."

    ## What could not be sourced

    Recorded so that a later night does not pick these up from this file as
    though they were citations, which is the habit this project's backlog
    exists to keep:

    - **What Pro Tools shows at pan centre.** The `<0>` that circulates is in
      nothing Avid hosts.
    - **Logic's pan range.** The famous plus or minus 64 is in nothing Apple
      publishes that could be reached. Only "centre is 0" is sourced.
    - **Reaper's, Cubase's and FL Studio's pan display formats.** Each
      documents a gesture or a typed form and never the text.
    - **Any vendor printing `-oo`, an empty field at the bottom of a fader, or
      a leading sign on a level.**
    - Cockos's own host refused every request from the sandbox the research ran
      in, so the Reaper quotes come from a copy of Cockos's guide on a
      university host, at v5.70d, which is several majors old.
*/
namespace ControlText
{
    //==========================================================================
    /** The step each of these controls is given, which belongs here with the
        printer rather than beside the slider, because it is the printer that
        decides what it may be.

        A JUCE slider quantises a typed value to its own interval **after** the
        parser has returned it, and then reprints the quantised figure, so an
        interval finer than the readout's own quantum silently replaces what
        somebody typed with something else. An audit found exactly that: the
        fader carried a 0.001 step from the days when it had no text box, and
        351 of the 1001 figures its readout can print came back changed, by up
        to 0.24 dB, because `FaderLaw` is piecewise linear in decibels and
        0.001 of travel is 0.48 dB in the bottom segment. Typing -72.0 showed
        -71.8.

        So the rule is a property rather than three numbers: **a control's step
        must not be finer than the quantum of the figure it prints**, and
        `ControlTextTest.cpp` asserts it by snapping every printable figure to
        these and checking the text does not move. A step at or coarser than
        the quantum is harmless, and zero, which is the fader's, means no
        quantising at all.
    */
    static constexpr double levelStep  = 0.0;   // the readout is in decibels and the control is in travel, so no step can match it
    static constexpr double panStep    = 0.01;  // exactly the one per cent the readout prints
    static constexpr double trimStepDb = 0.1;   // exactly the one decimal the readout prints

    /** The step the time offset control moves in, in milliseconds, and exactly
        the two decimals its readout prints.

        A hundredth of a millisecond is half a sample at 48 kHz, which is below
        what the studio can act on: the offset is quantised to whole samples on
        the way to the audio thread, and TrackOffset.h says so rather than
        implying a continuous control. It is this fine because the thing being
        corrected is not: a tenth of a millisecond between two microphones on
        one cabinet still puts a comb filter null at 5 kHz, which is in the
        middle of the instrument. */
    static constexpr double offsetStepMs = 0.01;

    //==========================================================================
    // The printer and the parser every level here shares.

    //==========================================================================
    /** A printed figure with exactly one spelling of zero.

        Tested on the printed digits rather than on the value, which is the only
        place it can be tested: a guard on the value cannot see the rounding
        that produces this, because -0.04 is a perfectly ordinary negative
        number that prints as a negative zero. A signed format has two ways to
        spell it and an unsigned one has one, so both are handled.

        Shared rather than written at each printer, and the sharing is the
        point: the decibel printer needed it at one decimal place and the time
        offset printer needs it at two, so a guard written per printer would be
        two chances to forget the one that is easy to miss, which is the
        positive. Every digit is tested rather than the string being compared
        against a literal, so adding a printer at any precision inherits it. */
    inline std::string oneSpellingOfZero (const std::string& text)
    {
        std::size_t digits = 0;

        for (const char c : text)
        {
            if (c == '+' || c == '-' || c == '.')
                continue;

            if (c < '0' || c > '9')
                return text;        // not a plain printed figure: leave it alone

            if (c != '0')
                return text;

            ++digits;
        }

        if (digits == 0)
            return text;

        // The sign is what comes off, and nothing else: the digits and the
        // point are already a correct spelling of zero at whatever precision
        // the caller printed at.
        return text[0] == '+' || text[0] == '-' ? text.substr (1) : text;
    }

    /** A level in decibels to one decimal place, with no unit and no sign on a
        boost.

        One decimal because Ardour disagrees with itself and one of its two
        answers is the one a user actually reads on a fader: its generic value
        display prints two decimals and a " dB" suffix
        (`libs/ardour/ardour/value_as_string.h:67`) while the fader's own
        readout prints `"%.1f"` (`gtk2_ardour/gain_meter.cc:580`). One decimal
        is also the only sourced increment on a trim anywhere, Studio One's
        0.1 dB.

        No unit suffix, because these land in text boxes about forty pixels
        wide in a mixer strip. The tooltips say decibels, and the parser
        accepts the suffix from anybody who types it.

        **A figure that rounds to zero prints `0.0` and never `-0.0`**, which
        is a departure from Ardour rather than a tidying up: its `"%.1f"` does
        print `-0.0` for a level a few hundredths under unity. Two reasons not
        to copy it, both from `SendLevel.h` where this guard started. A mixer
        showing `-0.0` on one strip and `0.0` on the next invites somebody to
        read a difference forty times finer than anything else the display
        says. And it is the one input that breaks the readout's own round trip,
        because `-0.0` parses to zero and would print back as `0.0`, so the
        figure a reader types is not the figure they were shown. The rounding
        it hides is under 0.05 dB, which every other figure on the scale
        already gets.

        `signed` prints a sign in both directions, for a control that is an
        offset about zero rather than a position on a scale. See
        `formatTrimDb`, which is the only caller that asks for it and which
        carries the argument for and against.
    */
    inline std::string formatDb (double db, bool withSign = false)
    {
        char buffer[32] = {};
        std::snprintf (buffer, sizeof (buffer), withSign ? "%+.1f" : "%.1f", db);

        return oneSpellingOfZero (buffer);
    }

    /** The decibel figure a typed string means, clamped to the control's own
        ends, or nothing if it is not a figure.

        **Out of range clamps rather than failing.** Ardour does exactly this:
        `GainMeterBase::gain_activated` clamps with
        `f = min (f, accurate_coefficient_to_dB (Config->get_max_gain()))`
        (`gtk2_ardour/gain_meter.cc:542`), and the generic `string_as_value`
        clamps both ends (`value_as_string.h:152`). Somebody typing 20 into a
        control that stops at 10 is asking for as much as it has, not making a
        mistake.

        Note that Ardour's two paths differ and the first is an upper clamp
        only: its floor comes from `dB_to_coefficient` returning exact zero
        below -318.8 dB (`libs/ardour/ardour/dB.h:32`) rather than from a
        clamp. `SendLevel.h` ran the two together and said both clamp both
        ends. Corrected here with the change that moved this code.

        **Both decimal separators are accepted.** Ardour parses in the user's
        locale, so a comma is a decimal point to half of Europe. This header
        has no locale, so it takes either rather than refusing a figure
        somebody typed correctly for where they live.

        **`inf` is a figure and not garbage**, because C's own `strtod` reads
        it as one, and `-inf` is what a closed fader prints, so it has to come
        back. Anything infinite lands on an end through the clamp below with no
        special case. `parsePan` is the one caller that refuses it, and says
        why.

        **Trailing text is rejected, except the unit.** "6 dB" is the figure
        with its unit on. "6k" is a typo, and reading it as 6 would set a level
        nobody asked for, which is worse than refusing it and leaving the
        control where it was.

        **Hexadecimal is refused by hand**, because `strtod` accepts it and
        "0x10" would be 16 dB: a number in a mixer is decimal, and the one
        thing a stray x can be is a typo. An exponent is left alone, so "1e2"
        is a hundred decibels and clamps, because that is a figure somebody
        could mean and the clamp is where an unreasonable one is dealt with.

        **Space is allowed around the figure and in front of the unit, and
        nowhere else.** "-6 dB" is how anybody writes it, and so is "  -6 dB ";
        "+ 6" is a typo. An earlier version of this stripped every space in the
        string, which read "+ 6" as 6.
    */
    inline std::optional<double> parseFigure (const std::string& text,
                                              const std::string& unit,
                                              double floorValue,
                                              double ceilingValue)
    {
        // The end only. Leading space needs no trimming, because `strtod`
        // skips it itself, and a line that does nothing is a line somebody
        // later trusts: this function already shipped one such guard and an
        // audit found it. The end does need it, so that "-6 dB " is the figure
        // it looks like rather than a refusal.
        std::size_t last = text.size();

        while (last > 0 && (text[last - 1] == ' ' || text[last - 1] == '\t'))
            --last;

        std::string s = text.substr (0, last);

        for (char& c : s)
            if (c == ',')
                c = '.';

        // No guard on an empty string. `strtod` refuses one by leaving its end
        // pointer where it started, which is checked below, and the two lines
        // between here and there read the string only through `find` and
        // `c_str`. The first version of this function had the guard and a
        // mutation run could not make it matter: see `parsePan`, which lost
        // the same dead line and the comment that credited it.
        if (s.find ('x') != std::string::npos || s.find ('X') != std::string::npos)
            return std::nullopt;

        const char* begin = s.c_str();
        char* endOfNumber = nullptr;
        const double parsed = std::strtod (begin, &endOfNumber);

        if (endOfNumber == begin)
            return std::nullopt;

        // What is left over, which may only be the unit, with the space
        // somebody would put in front of it. The space is allowed here and not
        // inside the figure, which is the difference between "-6 dB", the
        // ordinary way to write it, and "+ 6", which is a typo.
        std::string tail (endOfNumber);

        std::size_t unitStart = 0;

        while (unitStart < tail.size() && (tail[unitStart] == ' ' || tail[unitStart] == '\t'))
            ++unitStart;

        tail = tail.substr (unitStart);

        for (char& c : tail)
            if (c >= 'A' && c <= 'Z')
                c = (char) (c - 'A' + 'a');

        if (! (tail.empty() || tail == unit))
            return std::nullopt;

        if (std::isnan (parsed))
            return std::nullopt;

        // The clamp is in the printed quantity rather than in whatever the
        // engine stores, so that the ends of it are the ends of the printed
        // scale: a reader who types the number their neighbour's strip shows
        // gets that number.
        return std::min (std::max (parsed, floorValue), ceilingValue);
    }

    /** The decibel figure a typed string means. The unit it accepts is `dB`;
        everything else about it is in the comment above.

        A delegation rather than the parser itself, because the time offset
        needs the same reader with a different unit and a second copy of this
        would be a second place for the hexadecimal refusal, the comma, the
        `inf` and the space rules to drift. */
    inline std::optional<double> parseDb (const std::string& text,
                                          double floorDb,
                                          double ceilingDb)
    {
        return parseFigure (text, "db", floorDb, ceilingDb);
    }

    //==========================================================================
    // A level on the fader's travel: the fader itself, and a send.

    /** The text a position on the fader's law is shown as, with the literal
        `-inf` at the bottom.

        `-inf` is the only one of the three candidates any reference sources.
        Ardour prints that literal in both its printers
        (`gtk2_ardour/gain_meter.cc:578`, and under `PLATFORM_WINDOWS` at
        `value_as_string.h:60`). Neither `-oo` nor an empty field is sourced
        from anybody.

        Silence is tested against the gain being zero and not against a
        decibel figure, which is `FaderLaw`'s own instruction at
        `positionToDb`: that function returns the floor rather than minus
        infinity precisely so a decibel reading stays a drawable number, and it
        leaves the -inf to the gain where it is exact.

        **This is a departure from the reference and the first version of
        `SendLevel.h` read as though it matched it.** Ardour tests its own
        `-inf` on the slider position (`gain_meter.cc:577`), not on the gain.
        Testing the gain is right here because `FaderLaw`'s bottom of travel is
        exactly the gain being zero, which Ardour's taper does not promise.
    */
    inline std::string formatLevel (double position)
    {
        if (! (FaderLaw::positionToGain (position) > 0.0))
            return "-inf";

        return formatDb (FaderLaw::positionToDb (position));
    }

    /** The decibel figure a typed level means, clamped to the fader's ends. */
    inline std::optional<double> parseLevelDb (const std::string& text)
    {
        return parseDb (text, FaderLaw::floorDb, FaderLaw::ceilingDb);
    }

    /** The position on the travel a typed level sets, or nothing if it is not
        a figure.

        **So the very bottom of the continuous travel prints a figure that does
        not come back.** A position a hair above silence reads as -90.0, and
        typing -90.0 sets silence, because the law sends anything at or below
        its floor to the bottom of the fader. The two differ by a gain of
        3.1623e-5, which is **1.036 least significant bits of a 16 bit file**,
        not a third of one: `FaderLaw.h` states the figure correctly at its own
        floor, and an audit caught this header and its test copying the wrong
        version of a number that file already records having had wrong once,
        "in the direction that flattered it". One bit at the bottom of a 16 bit
        file is below what any converter resolves, so the argument survives
        being stated correctly, which is the only form it is worth having. The
        alternative is a position that reads as silent and is not. `-inf`
        itself round trips exactly. Both are pinned by the tests rather than
        left to look like an oversight.
    */
    inline std::optional<double> parseLevel (const std::string& text)
    {
        const auto db = parseLevelDb (text);

        if (! db.has_value())
            return std::nullopt;

        return FaderLaw::dbToPosition (*db);
    }

    //==========================================================================
    // A pan position.

    /** The text a pan position is shown as: `C` at centre, `L` or `R` and the
        whole number of per cent off centre everywhere else.

        So `L100`, `L50`, `C`, `R50`, `R100`, with the position running -1 hard
        left to 1 hard right, which is what `PanLaw::gains` takes.

        **One number rather than Ardour's two**, because the second carries no
        information when the pair always sums to 100, and because this lands in
        a text box about forty pixels wide under a 30 pixel knob, which is the
        same constraint `SendLevel.h` cites for dropping the unit. Ardour needs
        the pair because the same string goes to control surfaces; it drops to
        one number itself the moment it has a dialog, where its two spin boxes
        are locked complementary and one of them is redundant by construction.

        **The side letters are the best sourced part of this.** `L` and `R`
        carry the side in Ardour's compact string, in Ardour's tooltip, on the
        faces Ardour draws on the widget itself, and in Reaper's documented
        typed form `25R`. A chevron is Pro Tools alone and a bare sign is
        Steinberg alone.

        **`C` at centre is not sourced from any vendor.** No reference prints
        it. It is chosen because `L0` and `R0` would be two spellings of one
        position, which is the round trip break this header already documents
        for `-0.0`: a knob a hair left of centre and a knob a hair right of it
        would read differently while sounding identical and while the engine
        gave both of them exactly the same pair of gains. The sourced
        alternative is `0`, which both Logic and Steinberg label centre, and it
        was not taken only because a letter reads faster next to `L` and `R`
        than a bare digit does.

        **The per cent is taken off the distance from centre rather than from a
        complementary pair, and that makes the mirror exact.** Ardour computes
        `rint (100 * (1 - val))` and `rint (100 * val)` separately, so its two
        numbers round independently and a position landing on an exact half
        rounds half to even in two directions at once. Here there is one
        rounding of one magnitude, so `format (-p)` is `format (p)` with the
        letter exchanged for every position there is, which the test asserts
        bit for bit. `PanLaw::gains` already guarantees the *gains* are exact
        mirrors and says why; the text could have broken independently of it.

        **A position that is not a number reads as centre**, which is what
        `PanLaw::gains` does with one at `PanLaw.h:200`. A corrupted project
        must not draw a position the engine is not using.

        No mode parameter. See the absence this header records above: Ardour's
        balance panner and mono panner print byte identical text, and the way
        to keep that true here is to have nothing to pass.
    */
    inline std::string formatPan (double position)
    {
        if (! std::isfinite (position))
            return "C";

        const double p = std::clamp (position, -1.0, 1.0);

        // std::abs first, so a negative zero and a position that rounds to
        // nothing both land on centre rather than on a signed zero that would
        // pick a side by its bit pattern.
        const int percent = (int) std::lrint (100.0 * std::abs (p));

        if (percent == 0)
            return "C";

        return (p < 0.0 ? "L" : "R") + std::to_string (percent);
    }

    /** The pan position a typed string means, or nothing if it is not one.

        **Every form the references document is accepted**, because they
        disagree and a reader arriving from any of them types what that one
        taught them:

        | Typed | Read as | Source |
        |---|---|---|
        | `L50`, `50L` | half left | the display's own form; Reaper's documented `25R` is the trailing one |
        | `R50`, `50R` | half right | the same |
        | `<50`, `50<` | half left | Pro Tools' chevron, which reads as the side it points to |
        | `>50`, `50>` | half right | the same |
        | `-50` | half left | Steinberg's documented `-100 to 100` |
        | `+50`, `50` | half right | the same |
        | `C`, `0`, `-0`, `L0` | centre | several spellings on input, one on output |
        | `L200`, `200` | hard left, hard right | clamped, matching Ardour's gain entry |
        | `50%`, `L50%`, `50%L` | half right, half left, half left | a courtesy, see below |

        **A bare unsigned number reads as the right**, and this is the one
        place in this header where a convention is chosen over a conflict
        rather than a consensus reported. Steinberg's signed range is the only
        convention any vendor documents for a bare number, and it is the only
        reading that makes `0` mean centre.

        **What it costs, stated correctly at the second attempt.** This
        paragraph used to say that somebody arriving from Ardour's "Left" box
        would expect `50` to mean half left. They will not: they will expect it
        to mean **centre**, because that box runs 0 to 100 across the whole
        field rather than off centre, and this field will put their track half
        right instead. So the residual risk is not a side error, it is a track
        moved by a string that meant it should not move, which is exactly what
        `L50R50` is refused for below. The reading was corrected against the
        Ardour source after an audit; the decision was not changed with it, and
        that is a judgement rather than an oversight:

        - Steinberg documents a bare figure for a pan position and Ardour does
          not. Those two spin boxes are labelled "Left" and "Right" with a per
          cent sign beside each, and neither is a position field.
        - The tooltip on the knob says what a figure means and names the
          forms, so the convention is on screen beside the control rather than
          in this file only.
        - Refusing a bare figure outright is the other defensible answer, and
          `Research/BACKLOG.md` carries it as an open option with this
          argument, so a later night can take it without doing the reading
          again. What is not defensible is keeping the convention and
          justifying it with the claim that was checked and found false.

        **The chevron reads as the side it points to, at either end.** Pro
        Tools only ever prints `<100` and `100>`, so `>50` and `50<` are a
        superset of what is sourced. They are accepted because the direction a
        chevron points is unambiguous wherever it sits, and refusing a form
        that has exactly one possible meaning is a refusal somebody has to
        learn.

        **A per cent sign is accepted on either side of the letter and never
        printed.** No reference prints a `%` inside a pan value; Ardour and
        Reaper both put it outside, in a label beside the field. Accepting it
        costs nothing and matches how the decibel controls accept a unit nobody
        shows. One of them, though: `50%%` is a typo and is refused.

        **Ardour's pair form `L50R50` is refused**, and that is written down
        because it is a trap rather than an oversight. It begins with `L50`, so
        a parser that read a side letter and a number and ignored whatever
        followed would read Ardour's dead centre as half left: a track moved
        halfway across a mix by a string that meant it should not move at all.
        The whole remainder has to be the number, which is what refuses it.

        **A sign together with a side letter is refused**, in either direction,
        because `L-50` and `L+50` each contradict themselves and the two
        possible readings are on opposite sides of the mix. `+50` is half right
        by the bare number rule below and `L` is left, so there is no reading
        of `L+50` that does not throw one of the two away. An audit caught this
        rule half implemented, refusing the negative and accepting the positive
        as half left, with nothing in the test pinning either direction.

        **`inf` and `nan` are refused here**, where `parseDb` lets them clamp.
        A level has a bottom of travel that `-inf` is the printed name of, so
        it has to come back; a pan has no such name, and "inf" in a pan field
        is a typo rather than a figure somebody could mean.
    */
    inline std::optional<double> parsePan (const std::string& text)
    {
        std::string s;

        // Both ends, unlike `parseDb`, because a side letter can sit in front
        // of the number and `strtod` is no longer the thing that sees the
        // start of the string.
        std::size_t first = 0;
        std::size_t last  = text.size();

        while (first < last && (text[first] == ' ' || text[first] == '\t'))
            ++first;

        while (last > first && (text[last - 1] == ' ' || text[last - 1] == '\t'))
            --last;

        s = text.substr (first, last - first);

        for (char& c : s)
        {
            if (c >= 'A' && c <= 'Z')
                c = (char) (c - 'A' + 'a');

            if (c == ',')
                c = '.';
        }

        // The unit, such as it is. Taken off here so that "50%" and "c%" read
        // as the figures they look like, and again after the side markers
        // below so that "50%l" does too.
        if (! s.empty() && s.back() == '%')
            s.pop_back();

        while (! s.empty() && (s.back() == ' ' || s.back() == '\t'))
            s.pop_back();

        if (s.empty())
            return std::nullopt;

        if (s == "c")
            return 0.0;

        // -1 left, 1 right, 0 for a string that names no side and leaves the
        // sign of the number to say.
        int side = 0;

        auto markerSide = [] (char c) -> int
        {
            if (c == 'l' || c == '<') return -1;
            if (c == 'r' || c == '>') return  1;
            return 0;
        };

        if (const int atFront = markerSide (s.front()); atFront != 0)
        {
            side = atFront;
            s.erase (s.begin());
        }
        else if (const int atBack = markerSide (s.back()); atBack != 0)
        {
            side = atBack;
            s.pop_back();
        }

        // And again behind the marker, which is where "50%l" leaves it. An
        // audit found this stripping the per cent on one side of the letter
        // only, while the comment claimed both: before the markers, "l50%"
        // worked and "50%l" did not, because in that one the last character is
        // the letter, so the `%` survived into the number and the whole
        // remainder then failed to be one. Both are somebody being careful.
        //
        // Only when a marker came off, so that one per cent sign is accepted
        // and never two: "50%%" is a typo and stays refused.
        //
        // The per cent sign only, and no space behind it. A trailing space
        // strip here would accept "50 L", which this header refuses and the
        // table pins as refused: a space is allowed between a marker and its
        // number, because `strtod` skips it, and nowhere else.
        if (side != 0 && ! s.empty() && s.back() == '%')
            s.pop_back();

        // A side letter and an explicit sign are two ways of saying the same
        // thing, so a string carrying both is refused whichever sign it
        // carries. Checked on the character rather than on the parsed value,
        // which an audit found this change getting half right: the test was
        // `parsed < 0.0` further down, so "L-50" was refused and "L+50" was
        // accepted as half left, while the header's own table makes a bare
        // `+50` half right. That is the contradiction this rule exists to
        // refuse, and it was being resolved silently in favour of the letter.
        // A negative zero would have slipped the value test as well, since
        // -0.0 is not less than 0.0, so "l-0" was read as centre.
        //
        // Past the leading whitespace rather than at the front of the string,
        // because `strtod` skips that whitespace itself and "L 50" is a form
        // this header accepts for exactly that reason. A check on `s.front()`
        // alone would have read "L +50" as half left, which is the same fault
        // one space along. The set is C's own, since `strtod` is what the
        // check has to agree with.
        if (side != 0)
        {
            std::size_t signAt = 0;

            while (signAt < s.size()
                   && (s[signAt] == ' ' || s[signAt] == '\t' || s[signAt] == '\n'
                       || s[signAt] == '\v' || s[signAt] == '\f' || s[signAt] == '\r'))
                ++signAt;

            if (signAt < s.size() && (s[signAt] == '+' || s[signAt] == '-'))
                return std::nullopt;
        }

        // No guard on an empty string and no skipping of the space between a
        // marker and its number, which is what "L 50" is. `strtod` skips
        // leading whitespace itself, over a wider set of characters than a
        // hand written loop here did, and it refuses an empty string by
        // leaving its end pointer where it started, which is already checked
        // below. The first version of this function had both, and the mutation
        // run that followed it could not make either one matter. That is the
        // fault `parseDb`'s own comment above records having shipped and had
        // an audit find: a line that does nothing is a line somebody later
        // trusts. The empty guard before `s.front()` is a different thing and
        // is load bearing, because reading the front of an empty string is an
        // out of bounds read rather than a wrong answer.
        if (s.find ('x') != std::string::npos)
            return std::nullopt;

        const char* begin = s.c_str();
        char* endOfNumber = nullptr;
        const double parsed = std::strtod (begin, &endOfNumber);

        // The whole of what is left has to be the number. This is what refuses
        // Ardour's `L50R50`, and it is the only thing standing between that
        // string and a track halfway across the mix.
        if (endOfNumber == begin || *endOfNumber != '\0')
            return std::nullopt;

        if (! std::isfinite (parsed))
            return std::nullopt;

        const double magnitude = std::min (std::abs (parsed), 100.0) / 100.0;

        if (magnitude == 0.0)
            return 0.0;   // never a negative zero, which would carry a side

        const bool left = side != 0 ? side < 0 : parsed < 0.0;

        return left ? -magnitude : magnitude;
    }

    //==========================================================================
    // An input trim.

    /** The text an input trim is shown as: a signed figure to one decimal
        place, so `+6.0`, `0.0`, `-6.0`.

        **The leading sign is not sourced and is this studio's choice.** Ardour
        prints none: gain, send level and trim all go through one branch
        printing `"%.2f dB"` (`libs/ardour/ardour/value_as_string.h:57`), and
        its trim reads "Trim: -3.00 dB" on hover with no number shown the rest
        of the time (`gtk2_ardour/mixer_strip.cc:306`). Studio One's manual
        writes "-24.0 dB to +24.0 dB in increments of 0.1 dB", which is a range
        in prose and not a quoted readout.

        The argument for printing it anyway is `SendLevel.h`'s own argument for
        declining one, read the other way round. That header prints no sign on
        a boost because "the shape of what somebody is reading is a fader scale
        rather than an offset". A trim **is** an offset: symmetric about zero,
        with zero the place it costs nothing, which Ardour itself draws with
        `ArcToZero` so the arc grows out of the centre rather than up from the
        bottom. A reader of a trim wants to know which way it has been moved
        before they want to know how far.

        The argument against is this header's own first paragraph, that one
        mixer should not print a level two ways. It is answered rather than
        ignored: a trim and a fader are not the same quantity. If a later night
        disagrees, the thing to change is this one call and not a printer.

        **One decimal rather than Ardour's two**, for the reason the printer
        gives, and it happens to match the only sourced trim increment
        anywhere.

        **Exactly one spelling of zero.** `0.0`, never `+0.0`, never `-0.0`.
        The negative zero guard was already needed for an unsigned format; a
        signed one has two ways to spell it, and the one that would have been
        missed is the positive.
    */
    inline std::string formatTrimDb (double db)
    {
        return formatDb (db, true);
    }

    /** The trim a typed string means, clamped to the control's own symmetric
        range, or nothing if it is not a figure.

        The range is passed in rather than read from `StripInput.h` so that
        this header stays what it says it is, a text layer, and so that the
        test can sweep ranges the studio does not currently ship.

        **Not routed through `FaderLaw`**, and that is sourced rather than
        incidental: Ardour runs two gain laws, and trim is deliberately on the
        plain linear in decibels one. `ParameterDescriptor::to_interface`
        sends `GainAutomation` through `gain_to_slider_position_with_max`
        (`libs/ardour/parameter_descriptor.cc:439`) and `TrimAutomation`
        through `(dB (val) - dB (lower)) / range` a few lines below at `:441`.
        A trim that borrowed the fader's taper because the function was
        already there would be the easiest wrong thing to write here, so the
        test asserts the gain against `pow (10, db / 20)` directly rather than
        against anything in this project.
    */
    inline std::optional<double> parseTrimDb (const std::string& text, double rangeDb)
    {
        return parseDb (text, -rangeDb, rangeDb);
    }

    //==========================================================================
    // A time offset on one strip, in milliseconds. See TrackOffset.h for what
    // the control means and where the behaviour came from.

    /** The offset shown to two decimal places, always signed, with exactly one
        spelling of zero.

        **Signed always**, like the trim and unlike the fader, because the sign
        is the whole of what a reader needs from it: a strip that is late and a
        strip that is early are opposite instructions and the figure has to say
        which at a glance. A leading plus is how Pro Tools labels its own field,
        which it calls the "User Offset (+/-)".

        **Two decimals**, which is `offsetStepMs` and is half a sample at
        48 kHz. The constant carries the argument. */
    inline std::string formatOffsetMs (double ms)
    {
        char buffer[32] = {};
        std::snprintf (buffer, sizeof (buffer), "%+.2f", ms);

        return oneSpellingOfZero (buffer);
    }

    /** The offset a typed string means, clamped to the control's own symmetric
        travel, or nothing if it is not a figure.

        The travel is passed in rather than read from `TrackOffset.h` so that
        this header stays what it says it is, a text layer, and so that the
        test can sweep travels the studio does not currently ship. That is the
        same arrangement `parseTrimDb` has with `StripInput.h`.

        **The unit it accepts is `ms`,** so "12.5 ms" is the figure with its
        unit on and "12.5 s" is refused rather than read as 12.5 of something
        else. Refusing leaves the control where it was, which is the right
        answer for a figure nobody can be sure of: reading "12.5 s" as 12.5 ms
        would be a thousandth of what somebody asked for, and reading it as
        12500 ms would be a control that clamps to its end for a typo. */
    inline std::optional<double> parseOffsetMs (const std::string& text, double travelMs)
    {
        return parseFigure (text, "ms", -travelMs, travelMs);
    }
}
