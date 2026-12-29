#pragma once

#include <algorithm>
#include <cmath>

#include "GainRamp.h"

//==============================================================================
/** How much of an effect slot is heard: the blend between what the plugin gave
    back and what went into it.

    A slot with a mix below the whole of the processed signal is how parallel
    compression is set up, how a saturator is blended in rather than switched
    on, and how a plugin that has no mix control of its own gets dialled back.
    Without it the only way to run something in parallel is a send to another
    insert, which costs a strip, a return and a routing, and which cannot be
    done at all on a plugin that has to sit in series with the rest of the
    chain.

    Where the behaviour comes from, since this is not invented here:

    - REAPER has it on every hosted plugin. The User Guide 7.26's section is
      headed "FX Wet/Dry mix and FX bypass" (p. 113) and says "The default is
      100% wet". The Effects Guide (p. 6) adds that "at 0%, only the dry signal
      is heard: this creates the same sound as setting the plug-in to bypass",
      and that "At 50%, the wet and dry signals are mixed together in equal
      proportions". It is one control and not two.
    - Image-Line document an "Effect mix level" on each mixer effect slot, with
      the advice "Normally leave this at 100% and control the Wet/Dry mix from
      within the plugin".
    - Bitwig and Ableton put a Mix or a Dry/Wet on their own devices and do not
      give one to a hosted plugin. Cubase, Logic, Pro Tools and Studio One have
      none at all: each of the first three documents every control the host
      puts around a plugin and a mix is not among them, and PreSonus document
      the Splitter inside an FX Chain as the route to parallel processing
      instead. Ardour and Mixbus have none either, and that one is provable
      rather than inferred: "wet" does not appear anywhere in `libs/ardour`.

    No JUCE, so the law, the arrival and the skip rule are all testable.

    STORED AS THE DRY PROPORTION, AND SHOWN AS THE MIX

    The control reads "Mix 100%" because that is what every reference calls it.
    What is stored, saved and handed to the audio thread is the opposite
    number: how much unprocessed signal is blended back, where nothing is the
    whole of the processed signal.

    That is not a gratuitous inversion. It is the discipline `InsertControls`
    already applies to its metering point and its send taps: a value
    initialised control has to come out as the default, because the same zero
    is what a fresh insert starts at, what a cleared mixer comes out as, and
    what an `.ahp` written before this existed means by saying nothing. Stored
    as the mix, zero would mean fully dry, so every one of those three would
    turn every effect in the studio into a bypass, and on a plugin that reports
    latency it would be worse than a bypass: the signal would come back
    unprocessed and late by the whole lookahead, which is 85 ms on a linear
    phase equaliser reporting 4096 samples at 48 kHz. Stored as the dry
    proportion, zero is exactly what this studio has always done.

    The conversion is here and nowhere else, and only the interface calls it.

    THE LAW IS LINEAR, AND THE ARGUMENT IS ARITHMETIC

    `wet * (1 - d) + dry * d`. Blending `a*x + b*y` gives a mean square of
    `a^2<x^2> + b^2<y^2> + 2ab<xy>`, and the cross term is what decides which
    law is right. On an effect slot the wet signal is a processed copy of the
    dry one, so for the plugins anybody reaches for a mix control for, a
    compressor, a saturator, an equaliser, a transient shaper, the two are
    strongly correlated and that term sits near its maximum. Linear is then
    exactly unity at every position on the travel. An equal power law, which is
    right for two decorrelated signals, lifts the middle of a correlated blend
    by 10*log10(2), which is 3.0103 dB, and lifts the quarter points by 2.7092.

    Both failures are real and they do not present alike, which is the second
    half of the argument. A reverb or a pitch shifter is decorrelated from its
    input, so under a linear law a half and half blend of one reads 3.0103 dB
    down: a reverb that got quieter, which anybody fixes by turning it up. A
    correlated blend under an equal power law reads 3.0103 dB up: the mix
    control makes an equaliser louder, every A/B against the untouched state
    reads better, and louder reads better. That is the present, plausible and
    wrong failure this project keeps meeting, and it is the one worth not
    shipping.

    It is also what the readable implementations do. Carla's host supplied
    dry/wet is linear (`CarlaPluginVST3.cpp:3261`), LMMS's is linear
    (`Effect.h:101-109`), Tracktion Engine sums two independent linear gains,
    and JUCE's own `dsp::DryWetMixer` enumerates seven rules and defaults to
    `linear` (`juce_DryWetMixer.h:131`). Ableton is the only manufacturer who
    documents a law at all, as a context menu option on Delay and Echo,
    "Dry/Wet - Equal-Loudness switches between linear and equal-loudness
    behavior for the output", and because it is opt in, linear is their default
    too.

    No manufacturer states the law for a slot mix in general, so the paragraphs
    above are this project's own reasoning and are written out rather than
    implying an authority that is not there. The two figures are measured by
    `SlotMixTest`, on both a correlated and a decorrelated wet, because each
    law satisfies one of those and only one satisfies both.

    THE DRY LEG IS DELAYED BY THE PLUGIN'S OWN LATENCY

    This is the half that cannot announce itself, so it is the half worth
    reading. A plugin reporting N samples of latency hands back a signal N
    samples late. Blending that against the input as it stands sums `x[n]` with
    `x[n-N]`, which is a comb filter: at equal gain it nulls completely at
    `(2k+1) * fs / (2N)`. A compressor reporting 64 samples at 48 kHz puts the
    first null at 375 Hz and a notch every 750 Hz above it. A linear phase
    equaliser reporting 4096 puts the first at 5.86 Hz and 1707 notches
    below 20 kHz, which is not a comb any more, it is a smear. The symptom is
    "the mix control sounds thin on this plugin and fine on that one", and
    nothing about it points at the mix control.

    So the unprocessed copy goes through a delay of the slot's own reported
    latency before it is blended, which `AudioEngine` does with `LatencyDelay`,
    the same integer delay every compensated path in the mixer already uses.
    Three things follow, and all three matter:

    - **The slot's latency does not depend on its mix.** It is the plugin's
      reported figure whenever the slot is live, at every position of the
      control. Anything else would make riding the control recompute the whole
      compensation graph, and `LatencyGraph::Insert::fxLatency` is one integer,
      "the sum of its unbypassed effects", which cannot express a slot with two
      arrival times on one output. Compensating inside the slot leaves that
      graph exactly as it was, which is also why the bounce gets this for free:
      `renderOffline` runs the same function.
    - **Bypass is the control that removes the latency, and the mix is not.** A
      mix of nothing still calls the plugin. Stopping it would jump a reverb
      tail or a compressor's envelope the moment the control came back, and it
      would make the slot's latency depend on its mix, which the point above
      refuses. REAPER, Bitwig and Ableton all document a mix of nothing as
      sounding like a bypass rather than as being one.
    - **The dry tap may only be skipped when it holds no state**, which is
      exactly a delay of zero. See `canSkipDryTap`.

    No manufacturer documents whether the dry leg of a per plugin mix is
    compensated. That was looked for: REAPER's own plugin delay compensation
    section (6.15), Ableton's delay compensation FAQ, Bitwig's device chapters,
    the Studio One manual and Image-Line's mixer pages all describe
    compensation as aligning tracks with each other and say nothing about this.
    What is established is what the readable implementations do, and they
    divide cleanly. JUCE's `dsp::DryWetMixer` exists for this case and says so,
    "where the wet signal may have additional latency", and carries
    `setWetLatency` (`juce_DryWetMixer.h:82-86`). Tracktion Engine inserts a
    `LatencyNode` on the dry branch and reports the blend's own latency as the
    greater of the two (`tracktion_RackReturnNode.cpp:44`, `55-75`). Ardour has
    no mix control but delays the un-processed path around a plugin by
    `plugin_latency()` (`plugin_insert.cc:899-914`, `1078-1086`), so the
    principle holds there too. Carla and LMMS do not compensate, and their per
    plugin mix combs on a latent plugin as described above.

    WHAT A LATENCY CHANGE DOES TO IT

    A plugin that changes its own reported latency, which a limiter switching
    on its lookahead does, moves this delay with everything else, and the line
    is cleared when it moves rather than replaying samples from the wrong
    offset. So the unprocessed leg of a partly blended slot restarts from
    silence over that plugin's own figure. Ardour says the only thing worth
    saying about this, beside its own fixed delay lines: "It may still 'click'
    though, since the fixed delaylines are not de-clicked. Then again
    plugin-latency changes are not click-free to begin with"
    (`plugin_insert.cc:903-905`). No manufacturer documents anything here, and
    REAPER's changelog is the only acknowledgement that it is a glitch source
    at all, at v5.16: "JSFX: fix PDC glitches on playback start/latency
    changes/wet-dry change".

    AND THE MOVE CAN BE DEFERRED, which is what makes this worth more than a
    paragraph about a click. `AudioEngine::serviceLatencyReports` refuses to
    recompute while a take or a bounce is running, deliberately, because a
    figure that moved partway through a capture would put a join in the middle
    of a performance. For `fxLatency` the cost of that refusal is a strip
    sitting a few milliseconds out of line, which is the documented trade. For
    this line the cost is different in kind: the dry leg stays at the old figure
    while the plugin hands back the new one, so the blend sums `x[n-N_old]`
    against a wet leg arriving at `N_new` and combs for the rest of the take.
    Tracking a vocal with a bus compressor at half blend, with its lookahead
    switched on mid-take from nothing to 64 samples, puts the first null at
    375 Hz and a notch every 750 Hz above it until the recording stops. That is
    the same comb this whole section exists to prevent, arriving through a
    deferral rather than through a missing delay. Written down because nothing
    said it anywhere, and because the deferral is right: the remedy is not to
    recompute during a take.

    THIS NO LONGER HAPPENS ON A RECOMPUTE, and the paragraph is kept because
    the figures in it are what the fault cost and what a real flush still costs.
    The clearing used to happen on any recompute of the compensation graph,
    which a bypass anywhere in the mixer causes, and the first version of this
    paragraph said that cost was already paid because every compensated path is
    cleared by the same event. An audit measured it and that was not true in one
    configuration, which is the configuration this control is most used in. A
    latent plugin on insert 0 and nothing else latent leaves every align in the
    mixer at a delay of zero, where `LatencyDelay::process` returns at once and
    flushing them is inaudible. This line is not at zero. So a mastering
    limiter reporting 4096 samples in a master slot at half blend dropped its
    dry leg to silence for 85 ms at 48 kHz when somebody clicked a bypass on
    another strip, which is the whole mix at half level for that long, on an
    action that was silent before this control existed.

    `LatencyDelay::prepare` was fixed instead: it returns without touching the
    ring when the room asked for is room it already has, so a recompute that
    arrives at the same delay for this leg leaves it exactly as it was. What
    still clears is `reset`, where the audio in a line belongs to a moment that
    is no longer being played, and `setDelay`, where the delay itself moves.

    One flush is 85 ms. A recompute arriving faster than the line refills is
    not, and that is the half an audit added: this line refills at one sample
    per sample, so a flush every 4800 samples leaves a 4096 sample leg silent
    for 85 per cent of a gesture, and a flush at or inside its own delay leaves
    it silent for all of one. `AudioEngine::setSend` used to recompute on a send
    LEVEL, and a send fader has no step, so dragging one was a flush per pixel.
    It recomputes only on a destination now, which is what the graph actually
    depends on. The figures are measured on the real line by
    `SlotMixDryLegTest`.

    The class of problem is genuinely older than this control and the fix
    belonged to every align at once, so it was made there rather than here:
    `LatencyDelay::prepare` no longer resets a line it has not had to grow, and
    it carries what is in flight across to the new allocation when it does. A
    recompute that arrives at the same delay for this leg now leaves it exactly
    as it was, which is the state every figure above was measured against. The
    figures are kept because they are what that fault cost and what a real
    flush still costs: `reset` is still called where the audio in a line belongs
    to a moment that is no longer being played, which is a device opening and
    either end of an offline render, and `setDelay` still clears when the delay
    itself moves.

    WHAT A PLUGIN THAT IS NOT TWO CHANNELS DOES TO IT

    Written down because the engine has an answer and nobody had stated it, and
    an unstated answer is how it changes without anybody noticing.

    The blend is two channels, because an insert's buffer is. The unprocessed
    copy is both of its channels as they stood. The processed side is whatever
    `AudioEngine::processInsert` left in that buffer, and for a plugin with one
    output that is the processed left in both channels, which is what a mono
    effect in a slot has always done to a strip. So a mono output plugin at a
    partial blend gives `(1-d) * f(L) + d * R` on the right, which is neither
    the effect nor an unprocessed strip but a blend of one channel's effect
    with the other channel's dry.

    That follows from where the mono fold already happens rather than from
    anything decided here, and it is the same arithmetic Carla settles with
    `isMono ? 0 : i`. It is left as it is on the grounds that the fold is the
    pre-existing behaviour and the blend should not be the control that fixes
    it: a strip collapsed to mono by a mono plugin is a thing to notice at the
    plugin, not at the mix knob. Stated here so that anybody who does change it
    changes it on purpose.

    Two traps in JUCE's class, noted so they are not copied. A default
    constructed `DryWetMixer` has a maximum wet latency of zero, so
    `setWetLatency` on it is silently a no-op. And its dry delay line is a
    Thiran allpass, a fractional delay, where a plugin's reported latency is a
    whole number of samples: an integer tap is exact, and the allpass only adds
    a settling transient every time the figure moves.
*/
namespace SlotMix
{
    /** The stored figure for a slot that is the whole of the processed signal,
        which is what every version of this studio up to now did to every slot.
        Zero, so that a value initialised control, a fresh insert, a cleared
        mixer and an older project all land on it. */
    inline constexpr float noDry = 0.0f;

    /** The far end: the whole of the unprocessed signal, which REAPER's guide
        describes as sounding like a bypass. */
    inline constexpr float allDry = 1.0f;

    /** The widest dry delay a slot will hold, which is a bound on what a
        plugin can ask the mixer to allocate rather than a statement about
        plugins.

        Twenty one seconds at 48 kHz, and the worst real figures are three
        orders of magnitude below it: a quarter of a second of lookahead is
        12000 samples. `AudioEngine::reportedLatency` clamps the bottom of what
        a plugin reports and not the top, and there is now one of these lines
        per slot rather than one figure sizing the whole mixer, so a plugin
        claiming a nonsense latency would ask for it 136 times and the arithmetic
        that sizes a line would overflow a signed int near the top of the range.
        A plugin over this ceiling gets a blend aligned to the ceiling, which is
        wrong, rather than an allocation sized to its claim, which is worse. */
    inline constexpr int maxDryDelay = 1 << 20;

    /** How long the blend takes to cross its whole travel.

        The same figure a fader uses, and for the same reason: this is a gain
        on a signal path, so the argument in `GainRamp.h` about what an
        unsmoothed gain change sounds like applies unchanged. Nobody publishes
        a figure for this one. JUCE's `dsp::DryWetMixer` smooths over 50 ms
        (`juce_DryWetMixer.h:134`), which is a framework default rather than a
        studio's, and REAPER's v4.0rc3 changelog has "FX: fixed zipper noises
        in wet/dry controls", which says only that it has to be smoothed at
        all. Taking the fader's figure means a mixer with one answer to the
        question rather than two.

        Smoothing the position and deriving both gains from it, rather than
        smoothing the two gains, which is the distinction `GainRamp.h` draws
        for a pan. Here the two are the same thing, because both gains are
        affine in the position under a linear law, so the blend stays exactly
        unity on a correlated wet for every sample of the move as well as at
        both ends of it. Under an equal power law they would not be, which is
        one more reason not to have one. */
    inline constexpr double blendSeconds = GainRamp::levelSeconds;

    /** A stored figure made safe to multiply by.

        Clamped, and anything that is not a number becomes the default rather
        than passing through. A NaN here would reach the audio thread as a gain
        and silence the insert from that slot down, with nothing to say which
        slot did it, and a project file is hand editable XML: `ProjectIO`
        already reads a figure typed into one. The default is the safe landing
        because it is what the slot did before anybody touched it. */
    inline double clampDry (double dry) noexcept
    {
        if (! std::isfinite (dry))
            return (double) noDry;

        return std::clamp (dry, (double) noDry, (double) allDry);
    }

    /** The mix the control shows, from the stored dry proportion: 1 is the
        whole of the processed signal. The one conversion between the two, and
        only the interface needs it. */
    inline double mixFromDry (double dry) noexcept { return 1.0 - clampDry (dry); }

    /** The stored dry proportion, from a mix the interface collected. */
    inline double dryFromMix (double mix) noexcept
    {
        if (! std::isfinite (mix))
            return (double) noDry;

        return clampDry (1.0 - std::clamp (mix, 0.0, 1.0));
    }

    /** The two gains a blend position means. */
    struct Gains
    {
        double wet = 1.0, dry = 0.0;
    };

    inline Gains gainsFor (double dry) noexcept
    {
        const double d = clampDry (dry);
        return { 1.0 - d, d };
    }

    /** Whether this slot is the whole of the processed signal and has finished
        arriving there, so the blend is arithmetically the identity: a multiply
        by one on the wet and by nothing on the dry.

        THIS IS THE GATE ON THE BLEND LOOP, and it is not the gate on the
        unprocessed copy. Keeping those two apart is the whole point of there
        being two functions here, and running them together is a fault this
        header shipped with.

        The copy may only be skipped where the delay line holds no state, which
        is `canSkipDryTap` below. The blend loop may be skipped wherever it is
        the identity, whatever the line is holding, and the first version of
        this comment said the opposite: that being the identity was "not on its
        own a reason to leave the blend out of a block". It is exactly that
        reason, for two measured facts that pull in the same direction.

        Skipping is EXACT rather than nearly exact. A float widened to a double,
        multiplied by one, added to nothing and narrowed back is the float it
        started as, every time, which is what lets `ProjectIO` say an older
        project mixes identically "exactly and not nearly" and mean it.
        `SlotMixDryLegTest` asserts bit equality rather than a tolerance,
        because a tolerance would accept a blend that had quietly become a
        rounding of the wet signal.

        And running it is not free of consequence, which is the half that cost
        something. Nothing times an infinity is a NaN, and so is nothing times a
        NaN. So a latent slot with its control untouched, where the copy is
        taken because the line holds state, was turning one non-finite sample
        from anywhere upstream into a non-finite sample on the strip's output,
        at a position where the control reads as doing nothing at all. The
        plugin in that slot might have absorbed it; the blend put it back. That
        is this project's own named shape with the arithmetic the right way
        round and the condition wrong, and the remedy is the gate rather than a
        test for finiteness in the loop, which would cost a branch a sample on
        every blend to repair one that should not be running. */
    inline bool blendIsIdentity (double dry, const GainRamp::Ramp& ramp) noexcept
    {
        return clampDry (dry) == (double) noDry && ramp.settled ((double) noDry);
    }

    /** Whether the unprocessed copy can be skipped for a block.

        Only when the dry delay holds no state, which is exactly a delay of
        zero, and the blend is the identity anyway.

        The first half is the one worth stating, because it is the obvious
        optimisation and it is wrong. Skipping the copy on a latent slot while
        the control sits at the whole of the processed signal leaves the delay
        line holding audio from whenever the control last moved, and the first
        block after it moves again blends that in: a fragment of the right
        strip from an arbitrary time ago, which is not a sound anybody could
        trace back to a mix control. It is the same fault as the stale
        antiderivative history in `Fx/Saturator.h`, and Carla's blend gates on
        exactly this condition, which is safe there only because Carla does not
        delay its dry leg at all.

        So a latent slot pays for one copy and one pass of a delay line in every
        block, whatever its mix says, and for a pass of the blend as well
        whenever the blend is doing something. It is two at the default and
        three while blended, and the count has now been wrong in both
        directions: the first version of this note claimed two when the engine
        ran all three, and an audit corrected it to three. The honest answer is
        that it depends on which of the two gates is being asked, which is why
        `blendIsIdentity` now says in its own note what it decides. The slots
        that are latent are the lookahead ones that cost far more than any of
        this in their own `processBlock`. */
    inline bool canSkipDryTap (double dry, const GainRamp::Ramp& ramp, int delaySamples) noexcept
    {
        return delaySamples <= 0 && blendIsIdentity (dry, ramp);
    }

    /** Blends one block, in place over the wet signal.

        `wet` is what the plugin gave back, which is where the result is left
        because that is the buffer the rest of the strip reads. `dry` is the
        unprocessed copy, already delayed by the slot's reported latency.

        The ramp advances once per sample and both channels get the same
        position, which is why this takes the pair rather than being called per
        channel: a blend is one control, and two ramps advanced independently
        would drift apart by a sample whenever one channel was shorter than the
        other. It also means a gesture is independent of the buffer size, which
        is the property `GainRamp.h` exists to protect, so a bounce is what was
        heard. */
    inline void blendBlock (float* const* wet, const float* const* dry,
                            int numChannels, int numSamples,
                            GainRamp::Ramp& ramp, double target, double step) noexcept
    {
        if (numChannels <= 0 || numSamples <= 0)
            return;

        const double to = clampDry (target);

        for (int i = 0; i < numSamples; ++i)
        {
            // Through gainsFor rather than written out again, so the law lives
            // in exactly one place and a test that exercises the pair is
            // exercising what the blend uses.
            const auto g = gainsFor (ramp.next (to, step));

            for (int c = 0; c < numChannels; ++c)
                wet[c][i] = (float) ((double) wet[c][i] * g.wet + (double) dry[c][i] * g.dry);
        }
    }
}

static_assert (SlotMix::noDry == 0.0f,
               "a value initialised slot mix must be the whole of the processed signal: it is "
               "what a fresh insert, a cleared mixer and an older project all come out as");
