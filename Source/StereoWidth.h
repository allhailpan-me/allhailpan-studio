#pragma once

#include <algorithm>
#include <cmath>

#include "ControlRoom.h"

//==============================================================================
/** The width of a stereo image on a mixer strip: how much of the difference
    between the two legs survives.

    No JUCE, so the whole of it is tested. That matters here for the usual
    reason: a width control a few decibels out does not error, does not
    crackle, and looks entirely normal on a meter. It sounds like the mix.

    WHY THIS EXISTS AT ALL. `ControlRoom.h` can already fold the monitor path
    to mono, invert a leg and solo the difference signal, so this studio can
    tell somebody that their stereo material disappears when it is summed. And
    until this header there was nothing anywhere that could do anything about
    it: there is no built in effect here other than the instrument, so no
    utility, no imager, no mid/side plugin and nothing in the strip touched the
    image. A studio that shows a fault and offers no control that reaches it is
    worse than one that does neither.

    ---

    ## There is no specification for this, and that is said plainly

    No standards body defines a width control. What exists is one published
    theoretical treatment, one readable reference implementation, and a set of
    manufacturers' manuals that agree about the endpoints and disagree about
    almost everything else. `Research/BACKLOG.md` under 2026-12-20 carries the
    full survey with what each one could and could not be made to say.

    The theory is Michael Gerzon, "Stereo Shuffling: New Approach, Old
    Technique", Studio Sound, July 1986, which is where the operation is
    defined: take the "sum signal M (= L+R) and a difference signal S (=L-R)",
    change "the gain of the S signal relative to M before recovering the left
    and right signals", and recover with "2L=M+S and 2R=M-S". Everything below
    is that, in this studio's own convention.

    ## The convention is the one already in the tree

    `M = (L + R) / 2` and `S = (L - R) / 2`, inverse `L = M + S` and
    `R = M - S`, which is `ControlRoom.h`'s, chosen there over the orthonormal
    `1/sqrt(2)` form with reasons that are not repeated here. Scaling S by a
    width `w` and recovering gives the whole of this header:

        outL = ((1 + w) / 2) * L + ((1 - w) / 2) * R
        outR = ((1 - w) / 2) * L + ((1 + w) / 2) * R

    one coefficient on a leg's own signal and one on the other's, the matrix
    symmetric for every width.

    ## The decision that was available here, and the 3.0206 dB it turns on

    The references split into two mechanisms that are **not** equivalent, and
    this is the single most useful thing the research found.

    Ardour and Cubase build width out of two pan positions rather than out of a
    matrix. Ardour's `Panner2in2out` derives two positions from a centre and a
    width and pans each input leg through a quadratic constant power law
    (`libs/panners/2in2out/panner_2in2out.cc:167-208` at tag 9.9, with
    `scale = -0.831783138`, which is exactly `2 - 4 * 10^(-3/20)`). Reducing
    that matrix to mid and side terms is exact rather than approximate: the
    side gain is the width, and the mid gain is

        1.415891569 - 0.415891569 * w^2

    So **Ardour's stereo panner is this header's matrix plus a mid boost,
    rising from 0 dB at unity to +3.0206 dB at mono.** Cubase's manual states
    the same consequence in words without the figure: setting its two panner
    handles to one position sums the channels, and "note that this increases
    the volume of the signal".

    **What the other references do here is not published, and saying otherwise
    was this project's own inference wearing their names.** PreSonus names the
    mechanism class for Studio One's Binaural Pan and stops there: it "employs
    mid/side processing to manipulate the perceived width of stereo signals",
    with no equation, no mid gain and no side gain. Apple names middle and side
    only for the Direction Mixer's MS input mode, which is a decoder rather
    than a width control. Ableton names mid/side only for Utility's separate
    Mid/Side control and says nothing whatever about what Width does. So "they
    take the matrix, with no compensation" is withdrawn: the absence of a
    sentence about compensation is not a statement that there is none. Ardour
    is the only reference whose mechanism is known, and it is known because
    Ardour alone ships the source.

    **This takes the matrix, and the reason is already written down next door.**
    `ControlRoom.h` refused BS.775's 0.7071 downmix row because on a stereo
    speaker feed it "puts a correlated full scale mix 3.01 dB into clipping,
    which is a control room button that distorts the thing it is there to let
    you judge". Ardour's mechanism is that same 3 dB moved onto the strip.
    Three properties follow, and each is worth more than the choice itself:

    - **A width of nothing is exactly the control room's mono fold**, per leg,
      coefficient for coefficient. `coefficients (minimum)` is
      `{ 0.5, 0.5 }` and `ControlRoom::foldPerLeg` is 0.5, so the strip control
      and the monitor button cannot drift apart. The test asserts it against
      that constant rather than against a written 0.5, which is why this header
      includes `ControlRoom.h` for one number.
    - **The mono fold is invariant in width**, because the mid is multiplied
      by one. On the coefficients that is exact: `same + cross` is 1.0 bit for
      bit for every `|w| <= 1`, over three million draws, which is the
      structural half and the half that carries the property. Over signals it
      is not bit exact, because `apply` rounds two products before summing
      them: about a fifth of random pairs differ, by at most four units in the
      last place, and beyond unity the coefficient sum itself can land two
      units low once `1 + w` begins to round. Ardour's panner fails the
      property by its mid term, by a factor of up to 1.2477 rather than by a
      last bit, so this one property is simultaneously the correctness check
      and the discriminator between the two mechanisms.
    - **A mono source is a no-op at every width**, including nothing and
      including the negative widths this header does not offer, because its
      difference signal is identically zero. **Bit for bit at the sample the
      engine stores**, which is where the claim is worth making and where the
      test pins it: the engine reads floats, runs the matrix in double and
      stores floats back, and the last bit of a double sits twenty nine bits
      below the last bit of the float it came from, so none of the rounding
      survives the store. In double it is out by up to four units in the last
      place, for the same reason as the fold above, which an earlier version of
      this comment denied in bold. It is exact in double only where the
      coefficients are exactly representable, which is nothing, unity and minus
      one.

    ## The range, and what it costs

    Nothing to two, unchanged at one. **One reference publishes that range,
    not the three an earlier version of this claimed.** PreSonus does: Binaural
    Pan is "Variable from 0 (mono) to 200% (double stereo width)". Ableton
    publishes the endpoints with no limit on them, "0% yields a mono signal
    whereas values above 100% create a widened stereo panorama". Apple
    publishes no bounds for Spread at all and names 0, 1 and 2 only as
    reference values, its L/R input case reading "A value of 0 produces a
    summed mono signal" and, above one, the stereo base "extended out to an
    imaginary point beyond the spatial limits of the speakers". So the top of
    the range is corroborated by one manufacturer and chosen here, rather than
    being a standard.

    Ardour clamps its width to one and so **cannot widen at all**, which is the
    largest single divergence in the survey. Widening is most of what the
    control is for, so Ardour loses this one.

    **Above unity a leg can exceed full scale, and the figure is here rather
    than discovered later.** The bound on a leg, for inputs inside full scale,
    is `|1 + w| / 2 + |1 - w| / 2`, which is `bound` below:

    - For `|w| <= 1` it is exactly 1. Narrowing cannot overflow, for the same
      structural reason the mono fold cannot: two non negative coefficients
      summing to one.
    - For `|w| > 1` it is `|w|`, to within two units in the last place. The
      worst case is a full scale anticorrelated pair, `L = +1` and `R = -1`,
      which at the top of the range gives exactly +2.0 and -2.0, a magnitude of
      2.0 on each leg and **+6.0206 dB over full scale with both inputs inside
      one.**

    That is not a pathological signal. A wide pad, a Haas doubled guitar or any
    track carrying one leg's polarity inverted looks like that at its peaks. It
    is offered anyway, because withholding the top half of the range would be
    withholding the half that widens, and because the strip already has a trim
    that can overflow and a fader with a +10 dB ceiling above it. The true peak
    meter and the strip's over indicator are what say it happened.

    ## What this does not fix, which belongs here and not in a sales line

    Ardour's manual is the only reference that publishes the limit, and it is
    kept at length because somebody reaching for this control to fix what the
    mono button revealed will sometimes be reaching for the wrong tool. The
    stereo panner "assumes that the signals to distribute are either
    uncorrelated (i.e. totally independent), or that they contain a stereo
    image which is mono-compatible, such as a co-incident microphone recording,
    or a sound stage that has been created with pan pots", and on material with
    a time difference between the legs, "such as A/B, ORTF or NOS microphone
    recordings, or delay-panned mixes", reducing the width sums two highly
    correlated signals with a delay between them, "which will cause comb
    filtering". With the perceptual half, which is the part worth reading
    twice: "our hearing system is very good at eliminating comb filters in the
    real world, where their component signals are spatially separated. But once
    they are combined inside a signal chain, this spatial separation is lost
    and the brain will no longer be able to sort out the timbral mess."

    So: **narrowing fixes amplitude difference stereo, and on time difference
    stereo it trades a cancellation for a comb filter.** `StereoWidthTest`
    demonstrates that case as well as the ones that work, using a delay of 350
    microseconds between the legs. **That figure is this project's own and
    Ardour publishes no number**, which an earlier version of this sentence
    implied it did by calling it "Ardour's own ORTF figure": the Ardour text
    quoted above names the configurations and gives no delay at all. It is
    representative rather than definitive, and it is deliberately not the
    configuration's widest: ORTF spaces its capsules 17 cm apart, which is 496
    microseconds at 343 m/s for a source hard to one side, so 350 microseconds
    is a source part way off centre. Any delay combs; the test asserts the
    notch lands where that delay puts it rather than at a figure worth
    citing.

    And **mono compatibility has no standardised metric.** Reported as absent
    rather than as unfound: EBU Tech 3343 discusses downmix at length and gives
    no criterion, and there is nothing in ITU-R BS.775-4 or BS.1770 either.
    What a meter beside a mono button should show is not the correlation but
    the fold loss it implies, `10 * log10 ((1 + r) / 2)` dB, because that
    answers how much of the mix disappears. Nothing here computes it yet.

    ## Where it sits, and the one part of that which is a decision

    In the strip: input stage, effect slots, pre fader tap, **width**, then the
    fader, the pan and solo as one multiply, then the post fader tap and the
    output meter.

    Against the fader it is not a decision at all. The fader, solo and the VCA
    are one scalar applied to both legs, and a scalar commutes with this matrix
    algebraically, so only the order against the **pan** is a choice. That one
    is audible and the worked case settles it: anticorrelated content balanced
    half right and then narrowed to mono survives the collapse at -12.04 dB,
    while narrowing first and then balancing gives silence, because a balance
    control has already broken the symmetry that made the cancellation exact.
    If width is the cure for what the monitor path's mono button reveals, it
    has to sit where that fold will see it the same way. Ardour and Cubase fuse
    width and pan into a single two parameter operation and so make neither
    choice; this departs from the only two references that publish an order,
    which is why it is argued here rather than asserted.

    A consequence worth stating because somebody will meet it: a **pre** fader
    send does not carry the width and a **post** fader send does. That is not a
    special case, it is where the two taps already are, and it agrees with
    Ardour, which puts every send ahead of its panner. A pre fader send is a
    cue mix for somebody playing, and mix decisions are the thing it is for
    being free of.

    ## Negative width is a channel swap, and is deliberately not offered

    Ardour allows -100% and it is exactly a swap, at unity, with no polarity
    change anywhere: with the mid untouched, `M - S = R` and `M + S = L`. So
    "invert the side" and "exchange the legs" are not two behaviours to choose
    between, they are one, which is worth knowing. `coefficients` handles
    negative widths correctly and the test pins the swap, so the arithmetic is
    there; the control's range stops at nothing. No reference publishes a
    purpose for a negative width and none of the ranges found goes below zero,
    which is a weaker statement than the "Live, Logic and Studio One all manage
    without one" this used to make, since two of those three publish no range
    at all. A reversed stereo file is in any case a wiring fault, which on this
    strip belongs to the input stage rather than to an image control.

    ## A mono source gets the control turned off

    Arithmetically it needs none: the no-op above is exact at every setting,
    and a knob that does nothing is the thing this project likes least. Every
    reference researched hides or disables it on a mono source. Ardour's mono
    to stereo panner has no width parameter in it at all, Studio One's Binaural
    Pan prints "MONO CHANNEL", Cubase offers its panner only on channels with
    stereo in and out, and Live disables its Width control too, though for a
    different trigger than this one: Live's "the Width and Mid/Side controls
    have no function, and are therefore disabled" is about its Channel Mode
    being set to Left or Right, which is the device told to copy one input
    channel to both outputs, and not about a mono source on a stereo channel.
    Quoted here with its real trigger because the first version of this comment
    gave it the wrong one.

    This disables the control rather than hiding it, for a reason that
    is about the strip rather than about the arithmetic: hiding the row would
    give a mono strip a fader 52 pixels longer than the strip beside it, and
    two faders of different travel in one mixer is a worse thing to look at
    than a control that is plainly turned off. Which strips count as mono here
    is `PanLaw::Mode`, which the user has already chosen per insert for exactly
    this distinction. That it follows the pan mode is a choice and nothing in
    any reference endorses it.
*/
namespace StereoWidth
{

/** Mono. Both legs become the mid signal, which is this studio's mono fold. */
inline constexpr double minimum = 0.0;

/** Unchanged, and the default everywhere: a project that says nothing about a
    width must sound exactly as it did before widths existed. */
inline constexpr double unity = 1.0;

/** The widest the range goes: the side signal doubled, the mid untouched.

    **Not "side only", which an earlier version of this comment claimed and
    which this matrix cannot do.** At two the output is `M + 2S` and `M - 2S`,
    so the mid is still there at exactly the gain it has everywhere, a mono
    source passes through unchanged rather than being silenced, and the two
    legs are not each other's inverse. The one published phrase that bears on
    the top of a width control's range agrees with the doubling: Studio One's
    Binaural Pan is "Variable from 0 (mono) to 200% (double stereo width)".

    What went in first was Apple's "at a value of 2, you hear only the side
    signal", which is verbatim and is about the **MS input mode** of Logic's
    Direction Mixer, where the two input channels already are the mid and the
    side and the plugin is a decoder. Reattached to an L/R input it describes a
    different curve, side gain one with a mid gain of `2 - w`, and that curve
    is not this one. `StereoWidthTest` asserts the mid gain at two is exactly
    one and the side gain exactly two, which is the measurement that tells the
    two curves apart, and so is the test that stops the sentence coming back. */
inline constexpr double maximum = 2.0;

//==============================================================================
/** The two numbers a width means: the gain on a leg's own signal, and the gain
    on the other leg's. */
struct Coefficients
{
    double same  = 1.0;
    double cross = 0.0;
};

/** The matrix for a width.

    One function, so there is one place the convention lives. A second
    expression of it somewhere else is how a `1/sqrt(2)` creeps in later, and
    the difference between the two conventions is 3.01 dB on everything.
*/
inline constexpr Coefficients coefficients (double width) noexcept
{
    return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };
}

/** The tie to the monitor path, written as an assertion rather than as a
    sentence, which is why this header includes `ControlRoom.h` for one number.

    A width of nothing must be exactly what the control room's mono button
    does to a leg. The test measures the same thing over signals, but a
    sentence in a comment is the thing that goes stale: if either constant ever
    moves, this stops compiling, and whoever moved it has to say why the strip
    and the monitor button are allowed to disagree.
*/
static_assert (coefficients (minimum).same  == ControlRoom::foldPerLeg
            && coefficients (minimum).cross == ControlRoom::foldPerLeg,
               "a width of nothing must be exactly the control room's mono fold");

//==============================================================================
/** One pair of samples, after the matrix. */
struct Pair
{
    double left  = 0.0;
    double right = 0.0;
};

/** The matrix applied to one pair of samples.

    Takes coefficients rather than a width, because the engine computes them
    once per block when nothing is moving and once per sample when something
    is, and a version that took the width would hide which of those was
    happening.
*/
inline constexpr Pair apply (const Coefficients& c, double left, double right) noexcept
{
    return { c.same * left + c.cross * right,
             c.cross * left + c.same * right };
}

//==============================================================================
/** Whether a width leaves the signal alone.

    At unity the coefficients are exactly 1 and exactly 0, so skipping the
    matrix is not an approximation of applying it: `1 * l + 0 * r` is `l` for
    every finite sample. The engine skips on this, which is worth the branch
    because every strip sits here until somebody moves one, and the matrix is
    four multiplies and two adds per sample on each of sixteen strips.
*/
inline bool isUnity (double width) noexcept
{
    return width == unity;
}

/** How far a leg can get from full scale, with both inputs inside it.

    `ControlRoom.h`'s `leftBound` and `rightBound` in the same shape and for
    the same purpose: the sum of the magnitudes of the coefficients on one
    output is the worst case gain, reached by the input whose signs match them.
    Exactly 1 for every `|w| <= 1`, which is the load bearing half because it
    is what says narrowing can never overflow, and `|w|` to within two units in
    the last place beyond that.

    Used by the test rather than by the engine, which is also true of the
    control room's bounds, and is the point: the claim the header makes about
    overflow is written as arithmetic so it can be checked, instead of as a
    sentence that nothing can contradict.
*/
inline double bound (double width) noexcept
{
    const auto c = coefficients (width);

    return std::abs (c.same) + std::abs (c.cross);
}

//==============================================================================
/** A width read from a project file, made safe.

    A project file is not a control. It outlives upgrades and downgrades and it
    can be edited by hand. Zero is a real width here, and it is mono, so an
    attribute that fails to parse must NOT arrive as zero: `unity` is what a
    file written before widths existed means, and so is what an unreadable one
    has to mean, or an editor that blanked an attribute folds that strip and
    nothing says so.

    **This function cannot tell those apart on its own, and an earlier version
    of this comment thought it could.** It claimed a non numeric attribute
    "reads back as zero or as a NaN depending on which way it is not a number",
    and so that the NaN test below was the defence. It is not: JUCE's
    `String::getDoubleValue` returns a quiet NaN only for text beginning
    literally `nan`, and 0.0 for every other kind of nonsense, so `width="wide"`
    arrives here as a perfectly ordinary mono. The parse therefore happens at
    the call site, in `ProjectIO`'s `numericAttribute`, which is what knows
    whether the attribute was absent, present and readable, or present and not
    a number. This function's job is the range, and the NaN test stays because
    it is cheap and because a NaN reaching the matrix makes both coefficients
    NaN, which silences the insert and everything summed into it with nothing
    to say where it came from.

    The NaN test is first and is not decoration: every comparison against a NaN
    is false, so a clamp hands it straight back. Same hazard `Preferences.h`
    sets out for a settings file, and the same answer.
*/
inline double resolve (double stored) noexcept
{
    if (std::isnan (stored))
        return unity;

    return std::clamp (stored, minimum, maximum);
}

} // namespace StereoWidth
