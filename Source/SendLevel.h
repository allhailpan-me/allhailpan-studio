#pragma once
#include "FaderLaw.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

//==============================================================================
/** What a send's level means: the law its control travels under, the ends of
    that travel, and the text a reader sets it by.

    ## What was here before

    A send's level was a raw linear amplitude, dragged on a slider built with
    `setRange (0.0, 1.0, 0.001)`, clamped to unity in the engine, and shown
    nowhere at all. Three separate faults, and they are worth keeping apart
    because only the first is about the law:

    - **The taper.** Measured rather than described, because the obvious
      description of it is wrong and this header said it first. Linear in
      amplitude spends **half of its travel on the top 6 dB** (49.9 per cent,
      against 15.0 under the law) and leaves **one per cent for everything
      below -40 dB** (against 18.8). So a send at -45 dB, which is a whisper of
      plate on a drum bus, sat one pixel off the bottom of a ninety pixel
      slider, while half the slider did almost nothing audible.

      **What is not wrong with it**, said plainly because the first version of
      this comment and of the pull request claimed it and the test caught it:
      the -30 to -10 dB band a reverb send usually lives in gets **28.5 per
      cent** of a linear control's travel against **25.0** under the law. The
      linear control is slightly better there. The fault is at the two ends and
      in the feel, which is what a law is for: this one gives 40 dB per unit of
      travel at the top and 80, 160 and 480 below, so the whole scale moves at
      a comparable rate instead of one end carrying everything.
    - **The ceiling.** It stopped at unity, so a post fader send on a track
      pulled 10 dB down lost 10 dB of reverb with no way to put it back. That
      is the ordinary way to use a send, not an exotic case.
    - **The readout.** There was none, so a send could not be set to a figure,
      matched against another strip, or written down.

    ## What the references say

    Researched before anything was written, and the headline is that this was
    not a different convention: **no vendor documents a linear taper on a send
    control, and none has a ceiling at unity.**

    - **Ardour: -inf to +6.0206 dB, on the same law as the channel fader**, and
      that sharing is structural rather than incidental. A send's control is
      built as `Evoral::Parameter (BusSendLevel)` (`libs/ardour/send.cc:100`)
      and a route's as `GainAutomation` (`libs/ardour/route.cc:173`), and in
      `ParameterDescriptor`'s constructor
      (`libs/ardour/parameter_descriptor.cc:59`) `BusSendLevel` falls through
      into `GainAutomation`, so the two descriptors differ only in a flag that
      puts a mini fader in the processor box. The upper bound is
      `Config->get_max_gain()`, which ships at 2.0
      (`rc_configuration_vars.inc.h:230`). `to_interface` and `from_interface`
      send both types through `gain_to_slider_position_with_max`, while
      `TrimAutomation` and `MainOutVolume` a few lines below take a plain
      linear in decibels mapping instead: Ardour has two gain laws and a send
      is deliberately on the fader's one. `MixerStrip::show_send`
      (`gtk2_ardour/mixer_strip.cc:1695`) then hands a send's gain control to
      the same `GainMeter` widget a track fader uses.
    - **Studio One: -inf to +10 dB**, verbatim in PreSonus's reference manual:
      "Click-and-drag on the horizontal Level fader to adjust the send level
      between -inf and +10 dB."
    - **Mackie 1604-VLZ Pro, the hardware convention: +15 dB** on a channel aux
      send and +10 dB on the aux master, off fully down, unity at a centre
      detent.
    - **FL Studio does express levels as a linear amplitude percentage**, and
      Image-Line is explicit that 55 per cent is -5.2 dB and that +6 dB is 200
      per cent, so a 0 to 1 amplitude number is a real convention for a level.
      But Image-Line documents no taper for the send knob, and its own clip
      gain reaches 36 dB above unity.

    **Two figures are deliberately not quoted here.** Reaper and Pro Tools are
    widely said to allow +12 dB on a send; neither could be sourced from Cockos
    or Avid, and the Pro Tools figure appears only on Avid's user forum. They
    are left out rather than repeated, because this project keeps a record of
    what a present, plausible and unsourced number costs.

    ## The law this uses, and why it is not Ardour's

    **This project's own fader law, `FaderLaw.h`, unchanged.** Ardour's reason
    for sharing one gain law across a mixer is the right one, and importing
    Ardour's constants would break it here: that law puts unity at 0.7818 of
    the travel and its ceiling at +6.02 dB, while the fader next to this send
    puts unity at exactly three quarters and tops out at +10. Two gain laws in
    one mixer is the thing Ardour itself does not do.

    So the ceiling that follows is +10 dB, which coincides with PreSonus's
    documented send maximum and with Mackie's aux master. That is a coincidence
    worth naming rather than a citation: the figure comes from this studio's
    own fader.

    Everything below is a thin layer, and that is the point. The arithmetic
    lives in `FaderLaw.h` where it is already tested, and `SendLevelTest.cpp`
    asserts that a send's travel **is** the fader's travel by comparing their
    outputs rather than by trusting that the same function was called.

    ## What is stored, and what moves

    A send is stored in the project as a gain coefficient and still is. Nothing
    about the file format changes, so every saved project opens at exactly the
    level it was saved at, drawn in a different place along the travel. The
    only thing that was ever stored is a number in 0 .. 1, which is a legal
    gain under the new ceiling as well, so there is no migration here at all
    and no counterpart to `FaderLaw`'s legacy section.

    Forwards is worth one sentence too, because nothing else says it: a project
    saved by this build with a send above unity, opened by a build from before
    this change, comes back with that send at unity. The level is in the file
    and it is that build's clamp that takes it, so nothing is lost from the
    file, and the owner of a project is the newer build either way.

    ## What a send's readout is a readout of

    The send trim, not the level arriving at the destination. On a post fader
    send, a send reading -6.0 on a strip whose fader sits at -10 puts -16 dBFS
    into the bus. No manual states this; it follows from where the copy is
    taken, which is `SendTap.h`. It is written down because a reader comparing
    a send's figure against a destination's meter will otherwise think one of
    them is lying.
*/
namespace SendLevel
{
    /** The default for a send nobody has set: silence, exactly.

        Ardour (`libs/ardour/internal_send.cc:139`, where only a monitor send
        starts at unity) and Pro Tools ("When you create a new send, its output
        level is automatically set to -inf", *Pro Tools Reference Guide 5.3*,
        now the "Sends Default to -inf" preference) both do this, and both for
        the same reason: picking a destination must not already be feeding it.

        Studio One, Mixbus and Logic start a send at 0 dB instead, and Mixbus
        pairs that with a per send on/off switch that starts off, so a unity
        default cannot dump signal until the send is enabled. There is no such
        switch here, so silence is the only safe default of the two.

        **This studio already behaved this way**, by the slider and the stored
        level both beginning at zero rather than by anything that said so. The
        constant exists so that it is a decision with a reason attached, and so
        that the test has something to assert it against.
    */
    inline constexpr double defaultGain = 0.0;

    /** The loudest a send can be, as a gain coefficient.

        Computed from the law rather than written down, which matters more than
        it looks: the engine clamps to this figure and the interface draws unity
        from the same law, so a night that moves `FaderLaw::ceilingDb` must not
        be able to leave a clamp behind at the old ceiling. A function rather
        than a constant because `positionToGain` is not `constexpr`.
    */
    inline double maxGain() noexcept
    {
        return FaderLaw::positionToGain (FaderLaw::maxPosition);
    }

    /** The ceiling as the engine stores it, which is a float.

        Written as a literal and pinned by the test rather than computed,
        because the audio thread compares against it on every send of every
        block and `maxGain()` is a `pow`. The test asserts it is exactly
        `(double) (float) maxGain()`, so the figure cannot drift from the law.

        **Why a float ceiling and not the ceiling.** An insert's send level is a
        `std::atomic<float>`, and the nearest float to the ceiling sits just
        above it: 3.1622776985168457 against 3.1622776601683795. So a send
        pushed to the top of its travel is stored as a number larger than the
        ceiling, and anything downstream comparing it against the ceiling as a
        double refuses it. That is the fault this constant exists to prevent,
        and it would have been silence at the one position on the control that
        is easiest to reach.
    */
    inline constexpr double storedCeiling = 3.1622776985168457;

    /** Where unity sits on a send's travel, from the law rather than from the
        constant beside it.

        Both are the same number and the test says so. This is the one the
        interface uses for the double click, because the gesture means "put
        this at unity" and the figure should come from whatever unity is.

        That gesture is the single most consistent finding in the research:
        Ardour's `set_default_value`, Avid's "reset the Send to 0/unity",
        Apple's "resets the send level to 0 dB" and Harrison's "restore it to
        the default 0dB position" are four vendors agreeing on one thing.
    */
    inline double unityPosition() noexcept
    {
        return FaderLaw::gainToPosition (1.0);
    }

    /** A gain the engine can be given: nothing below silence, nothing above
        the ceiling, and a gain that is not a number read as silence.

        A NaN goes quiet rather than loud for the reason `FaderLaw` gives at
        `gainToPosition`: a control that has lost its value should not come
        back louder than the one next to it.
    */
    inline double clampGain (double gain) noexcept
    {
        if (std::isnan (gain))
            return 0.0;

        return std::min (std::max (gain, 0.0), maxGain());
    }

    /** The gain a position on the send's travel means. Position 0 is exact
        silence, by `FaderLaw`'s own branch rather than by arithmetic. */
    inline double positionToGain (double position) noexcept
    {
        return FaderLaw::positionToGain (position);
    }

    /** Where a stored gain sits on the travel. */
    inline double gainToPosition (double gain) noexcept
    {
        return FaderLaw::gainToPosition (gain);
    }

    //==========================================================================
    // The readout, and what it accepts.

    /** The text a position is shown as: decibels to one decimal place, and
        the literal `-inf` at the bottom of the travel.

        One decimal because Ardour disagrees with itself and one of its two
        answers is the one a user actually reads on a fader. Its generic value
        display prints two decimals and a " dB" suffix
        (`libs/ardour/ardour/value_as_string.h`) while the fader's own readout
        prints `"%.1f"` and the literal `-inf` (`gtk2_ardour/gain_meter.cc:568`),
        and a send goes through both widgets. One decimal also matches the
        decibel figure this studio's strips already print under every fader,
        and there is no sense in one mixer printing a level two ways.

        That last sentence is not yet entirely true and the gap is named rather
        than left to be found: the strip's own fader readout prints its figure
        with a plain `%.1f` and no negative zero guard, so a fader a few
        hundredths under unity still prints `-0.0` where a send prints `0.0`.
        An audit pointed out that this header cites a consistency the mixer
        does not have. It is left for the night that gives the fader, the pan
        and the trim a typed readout of their own, which is where that printing
        should come through here as well, rather than fixed in passing in a
        change about sends.

        No sign on a boost, for the same reason: Ardour prints none, and the
        shape of what somebody is reading is a fader scale rather than an
        offset.

        No unit suffix, because this lands in a text box about forty pixels
        wide in a mixer row. The tooltip says decibels, and `parsePosition`
        accepts the suffix from anybody who types it.

        Silence is tested against the gain being zero and not against a
        decibel figure, which is `FaderLaw`'s instruction at `positionToDb`:
        that function returns the floor rather than minus infinity precisely so
        that a decibel reading stays a drawable number, and it leaves the -inf
        to the gain, where it is exact.

        **A figure that rounds to zero prints as `0.0` and never as `-0.0`**,
        and that is a departure from the reference rather than a tidying up.
        Ardour's `"%.1f"` does print `-0.0` for a level a few hundredths of a
        decibel under unity. Two reasons not to copy it. A mixer showing `-0.0`
        on one strip and `0.0` on the next invites somebody to read a
        difference that is forty times finer than anything else the display
        says. And it is the one input that breaks the readout's own round trip:
        `-0.0` parses to zero decibels and would then print as `0.0`, so the
        figure a reader types back is not the figure they were shown. The
        rounding it hides is under 0.05 dB, which is the same rounding every
        other figure on the scale already gets.
    */
    inline std::string formatPosition (double position)
    {
        if (! (positionToGain (position) > 0.0))
            return "-inf";

        char buffer[32] = {};
        std::snprintf (buffer, sizeof (buffer), "%.1f", FaderLaw::positionToDb (position));

        // Tested on the printed digits rather than on the value, which is the
        // only place it can be tested: the decibel figure itself is never a
        // negative zero, because every branch of the law computes it as a
        // subtraction and a subtraction of two equal numbers rounds to a
        // positive zero. A guard on the value would be dead code, and the
        // first version of this function carried one.
        if (std::string (buffer) == "-0.0")
            return "0.0";

        return buffer;
    }

    /** The decibel figure a typed string means, or nothing if it is not one.

        Separated from `parsePosition` so the clamping, which is where the
        references actually say something, can be tested on its own.

        **Out of range clamps rather than failing.** Ardour does exactly this,
        in two places: `GainMeterBase::gain_activated` clamps with
        `min (f, accurate_coefficient_to_dB (Config->get_max_gain()))`
        (`gtk2_ardour/gain_meter.cc:530`) and the generic `string_as_value`
        clamps both ends. Somebody typing 20 into a control that stops at 10 is
        asking for as much as it has, not making a mistake.

        **Both decimal separators are accepted.** Ardour parses in the user's
        locale, so a comma is a decimal point to half of Europe. This header
        has no locale, so it takes either rather than rejecting a figure
        somebody typed correctly for where they live.

        **`inf` is a figure and not garbage**, because C's own `strtod` reads
        it as one: `-inf` is what this prints at the bottom of the travel, so
        it has to come back. Anything negative and infinite is silence and
        anything positive and infinite is the ceiling, which is what the clamps
        below do without a special case.

        **Trailing text is rejected, except the unit.** "6 dB" is the figure
        with its unit on it. "6k" is a typo, and reading it as 6 would set a
        send to a number nobody asked for, which is worse than refusing it and
        leaving the control where it was.

        **What `strtod` reads that this does not ask it to**, because an audit
        found this claim stated more broadly than it was true. `strtod` accepts
        hexadecimal, so "0x10" would have been 16 dB and then the ceiling, and
        that is refused here by hand: a number in a mixer is decimal, and the
        one thing a stray "x" can be is a typo. It also accepts an exponent, so
        "1e2" is a hundred decibels and clamps to the ceiling, and the spelled
        out "infinity" reads as the infinity "inf" already does. Those two are
        left alone: both are a figure somebody could mean, and the clamp is
        where an unreasonable figure is dealt with.

        **Space is allowed around the figure and in front of the unit, and
        nowhere else.** "-6 dB" is how anybody writes it, and so is "  -6 dB ";
        "+ 6" is a typo, and an earlier version stripped every space in the
        string, which read it as 6.
    */
    inline std::optional<double> parseDb (const std::string& text)
    {
        // The end only. Leading space needs no trimming, because `strtod` skips
        // it itself, and a line that does nothing is a line somebody later
        // trusts: this function already shipped one such guard and an audit
        // found it. The end does need it, so that "-6 dB " with a space after
        // the unit is the figure it looks like rather than a refusal.
        std::size_t last = text.size();

        while (last > 0 && (text[last - 1] == ' ' || text[last - 1] == '\t'))
            --last;

        std::string s = text.substr (0, last);

        for (char& c : s)
            if (c == ',')
                c = '.';

        if (s.empty())
            return std::nullopt;

        // Hexadecimal, which strtod would read and nobody types into a mixer.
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

        if (! (tail.empty() || tail == "db"))
            return std::nullopt;

        if (std::isnan (parsed))
            return std::nullopt;

        // The clamp is in decibels rather than in gain so that the ends of it
        // are the ends of the printed scale: a reader who types the number
        // their neighbour's strip shows gets that number.
        return std::min (std::max (parsed, FaderLaw::floorDb), FaderLaw::ceilingDb);
    }

    /** The position a typed string sets, or nothing if it is not a figure.

        At or below the floor this is the bottom of the travel, which is
        silence: `FaderLaw::dbToPosition` makes that decision and says why.

        **So the very bottom of the continuous travel prints a figure that does
        not come back.** A position a hair above silence reads as -90.0, and
        typing -90.0 sets silence, because the law sends anything at or below
        its floor to the bottom of the fader. The two differ by a gain of
        3.2e-5, which is a third of a least significant bit of a 16 bit file,
        and the alternative is a position that reads as silent and is not.
        `SendLevelTest.cpp` pins this rather than letting it look like an
        oversight.
    */
    inline std::optional<double> parsePosition (const std::string& text)
    {
        const auto db = parseDb (text);

        if (! db.has_value())
            return std::nullopt;

        return FaderLaw::dbToPosition (*db);
    }
}
