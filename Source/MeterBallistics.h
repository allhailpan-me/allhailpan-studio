#pragma once

#include <algorithm>
#include <cmath>

/*
    THE LEVEL METER'S BEHAVIOUR OVER TIME: how fast it falls, what it holds,
    and when it says the signal went over.

    WHAT THIS EXISTS TO FIX. AudioEngine::publishMeter was two lines, and the
    fall in them was a constant factor per block:

        ctl.peakL.store (std::max (left, ctl.peakL.load() * 0.9f));

    So the fall rate was a function of the buffer size. At 64 samples and
    48 kHz a block is 1.33 ms, so 0.9 per block is -686 dB/s; at 1024 samples
    it is -43 dB/s. Sixteen times the rate for the same instrument, decided by
    a control in the audio preferences that has nothing to do with metering.
    Tracking is done at a small buffer and mixing at a large one, so both are
    met in ordinary use, and the one met while setting a record level is the
    one that falls too fast to read. It is also the shape of fault CLAUDE.md
    records over and over: the number was present, it was plausible, and it was
    wrong, and nothing about a meter falling quickly looks broken.

    The other half is what was missing rather than wrong. There was no peak
    hold, so the maximum of a take had to be caught by eye as it went past, and
    no over indicator, so a transient that went above full scale left nothing
    behind to say that it had. Those are the two questions a meter is asked
    while tracking, and the studio answered neither.

    THERE IS NO STANDARD FOR ANY OF THIS, and that is said first because it
    decides how everything below is cited. The Ardour manual says it in as many
    words: "There are conventions for fall-off-time and peak-hold, but no exact
    specifications." The standards that do specify a return time, IEC 60268-10's
    Types I, IIa and IIb and EBU Tech 3205, specify it for a quasi peak
    programme meter, which is a different instrument from a dBFS sample peak
    meter: a PPM has a specified integration time and a mechanical movement,
    this has neither. So the numbers here are borrowed from peak programme
    meter practice rather than mandated by anything, which is what CLAUDE.md
    asks for where a standard genuinely does not exist. Nothing in this header
    claims an authority it does not have.

    IEC 60268-10 and IEC TR 60268-18 are both paywalled and were not read,
    which leaves MeterTap.h's existing note standing. Every ballistic figure
    below comes from a free primary: Rec. ITU-R BS.645-2 Annex 2 Table 1, which
    tabulates each national instrument with its IEC type and its fall back, or
    EBU Tech 3205-E clause 3.10, which states the EBU instrument's return time
    directly. DIN 45406 was not obtained either, so the DIN ballistic is cited
    through IEC Type I via the ITU table and not from DIN itself.

        Instrument                         IEC type  fall back        dB/s
        German and OIRT max amplitude      Type I    20 dB in 1.7 s   11.765
        BBC peak programme meter           Type IIa  26 dB in 3 s      8.667
        EBU peak programme meter, normal   Type IIb  24 dB in 2.8 s    8.571
        EBU peak programme meter, slow     Type IIb  24 dB in 3.8 s    6.316

    THE UNIT IS dB PER SECOND, AND NOTHING MAKES IT A FUNCTION OF THE BUFFER
    SIZE. That is the whole fix and it is worth two citations because the bug
    was the absence of it. Reaper's user guide, section 22.7.8, says its meter
    decay is "measured in dB/sec". Ardour's constants carry the comment "These
    rates are db/sec" (libs/ardour/ardour/utils.h:106-117). Ardour then
    multiplies by nframes / sample_rate to reach a per block amount, in both of
    its two implementations: meter.cc:111 in the dB domain, and
    port_manager.cc:64-99 in the linear domain, which is the one this header
    follows because it is the one that drops into a linear peak.

    WHY 13.3 dB/s, AND WHOSE NUMBER IT IS. It is Ardour's shipped default,
    meter_falloff in libs/ardour/ardour/rc_configuration_vars.inc.h:195, and
    the only published default of any reference that could be found. It sits
    just above the fastest standardised PPM return, IEC Type I at 11.765 dB/s,
    so it cannot be called slower than any standard, and at that rate a 0 dBFS
    transient takes about 4.5 s to cross this studio's -60 to +6 dB scale,
    which is readable without being sticky.

    Two cautions came back with it and both change what is written here rather
    than what is computed. The label Ardour prints beside 13.3 credits an "EBU
    Digi PPM, IRT Digi PPM" figure of 20 dB in 1.5 s, and the document behind
    that could not be found, so the number is attributed to Ardour and not to
    the EBU or the IRT. And Ardour's slowest rate, 6.6 dB/s, is labelled "BBC
    standard" while no published BBC figure gives 6.6: the nearest published
    number anywhere is EBU Tech 3205's slow mode at 6.316 dB/s. So 6.6 is not
    reproduced here at all. Where a named list is offered one day, the rates
    with a citation behind them are 6.316, 8.571, 11.765 and 13.3, and 20 and
    32 are Ardour's own taste settings.

    THE OVER RULE, AND THE CONVENTION THAT WAS DELIBERATELY NOT FOLLOWED. This
    was going to be the three consecutive samples rule, and that would have
    been the right instrument's answer to the wrong question.

    The rule is real and it is published, by converter manufacturers. RME's
    M-32 AD manual: "Clipping is detected when three consecutive samples reach
    digital full scale (0 dBFS)." Apogee's Symphony I/O documentation: the Over
    indicator "lights when three or more consecutive full scale samples have
    occurred." Audacity's clipping analyser defaults to three as well.

    But it is not in AES17, whose body is paywalled and was not read and whose
    preview carries no over indicator at all, and the AES paper that discusses
    the practice gives no number, attributes it to nobody, and then demolishes
    it. Nielsen and Lund, "0dBFS+ Levels in Digital Mastering", AES 109th
    Convention: "Rules based only on the number of consecutive samples clipped
    are useless if we want to prevent 0dBFS+ levels from occurring", because
    "it is easy to subtract a few LSBs from the signal every time full scale is
    hit" and "LSB-cheating clearly does nothing to reduce neither level nor
    distortion."

    And not one studio uses it. Ardour has no consecutive sample rule anywhere:
    its strip indication is one comparison against a latching maximum,
    gtk2_ardour/level_meter.cc:145-148, with the threshold meter_peak defaulting
    to exactly 0.0 dBFS (gtk2_ardour/ui_config_vars.inc.h:107). Pro Tools,
    Logic, FL Studio and Reaper all describe a single sample over the threshold.

    The two are asking different questions. A converter asks "did my output
    stage actually clip", and three samples is a reasonable floor for that: it
    is a statement about a physical stage that has already been driven into its
    rail. A strip meter on a 32 bit float bus asks "is this signal too hot to
    send anywhere", and on that question one sample is a real answer and three
    is a converter's criterion applied to a bus with no converter on it. So the
    default run length is one, with six references behind it, and the three
    sample convention is written down here with its sources and its criticism
    so that nobody reinstates it believing it was overlooked.

    The run length is still carried across blocks even though the default makes
    that invisible, and that is deliberate: the count is one setting away, and a
    run split two samples and one across a block edge is exactly the fault that
    would ship looking correct. See scanForOver.

    IT IS AN OVER AND NOT A CLIP, which is a fact about this engine and not a
    hedge. The mixer here is 32 bit float, so a sample above full scale is
    perfectly representable and nothing has been clipped at the moment the
    indicator lights. What it means is that the signal will clip if it reaches a
    converter or a fixed point export at this level. The two places that
    actually happens are the device output and a 16 or 24 bit bounce, and the
    measurements that matter there are already in this studio: TruePeak.h for
    the inter sample peaks a converter will reconstruct, which is the figure a
    sample peak like this one cannot see, and Dither.h for what an export does
    to the bottom of the signal.

    Three references document the distinction and one encodes it in its
    interface. Avid: "Because Pro Tools uses 64-bit floating point calculations
    for the mixer there will never be any internal clipping in the mixer", and
    their indicator is two colours, red when "clipping at the audio interface
    input or output converters" and yellow when "the audio signal exceeds
    0 dBFS in the internal mixer". Image-Line say the same of their insert
    meters and add, in those words, "However, not all signals over 0 dB are
    bad." Ardour calls its setting a "Peak indicator threshold" and never says
    clipping on a strip. Pro Tools' two colours are the precedent if this ever
    wants to tell the two apart; one colour and an honest name is tonight's
    answer.

    WHERE IT READS. The over indicator reads whatever the strip's metering
    point reads, because it is the same reading: MeterTap.h chooses the tap and
    this header decides what happens to the number afterwards. That is Ardour's
    behaviour too, and by the same mechanism rather than by coincidence: a route
    has exactly one PeakMeter processor and set_meter_point_unlocked moves it
    along the chain (libs/ardour/route.cc:4622-4660), so the indicator cannot
    help following the point.

    It has a consequence worth stating plainly, because it is the limit of what
    this feature can tell you: an over seen at the output tap is not an over in
    the recorded file, since the fader and the pan are in front of it and the
    recorders are behind it. The position that answers for the file is the input
    tap, which is what MeterTap::resolve already selects on an armed strip.

    AND IT ANSWERS FOR ONE OF THE TWO RECORDERS, NOT BOTH, which is the
    qualification that paragraph needs and did not have until an audit asked.
    The input recorders tap the device, so the input position measures exactly
    the samples they write: Recorder::push copies them with no gain of any kind.
    The instrument recorder does not tap a socket at all. It taps a channel's
    own output inside the mixer, and MeterTap.h already says that no position
    meters that tap. So a channel output going over writes a clipped take while
    the strip reads its output tap with the fader in front of it, and nothing
    lights. There is no over indication for the instrument recorder, this change
    did not give it one, and implying otherwise here would be worse than the gap
    itself: an indicator that is silent about one of the two recorders without
    saying so is an indicator that cannot be trusted about either. The fourth
    metering position that MeterTap.h names as the obvious next thing in that
    corner is what this wants too.
    Ardour resolves the same tension by keeping a second, fixed meter on the
    backend input ports themselves, read straight off the device buffers in
    PortManager::run_input_meters (libs/ardour/port_manager.cc:2016-2027) and
    shown on its Recorder page. That is where the other half belongs here too,
    and it is deliberately not guessed at tonight.

    WHAT IS NOT CONFIGURABLE, as a decision rather than an omission. None of
    the four figures is a preference yet: the fall rate, the hold time, the
    threshold and the run length are the constants below with their sources
    beside them. Ardour and Reaper expose all four, Pro Tools and Logic expose
    none, so researched defaults are the majority behaviour as well as the
    finishable one. Config exists because the test drives every field of it,
    not in anticipation of a page that has not been built.
*/
namespace MeterBallistics
{
    // ---- the four figures, each with the reasoning above it ----

    /** The fall rate. Ardour's published default. See the header note: this is
        a convention and not a specification, and it is attributed to Ardour
        rather than to any standards body. */
    constexpr double defaultFallDbPerSecond = 13.3;

    /** How long the held peak stays put. Avid state it directly: "Pro Tools
        meters provide a 3 second Peak Hold indicator." The only published
        default from a full studio; Ardour's 4.0 s is the other. */
    constexpr double defaultHoldSeconds = 3.0;

    /** Full scale. Ardour's meter_peak default is exactly 0.0 dBFS, and RME and
        Apogee both key off "digital full scale (0 dBFS)".

        The references disagree with themselves here and it is recorded rather
        than resolved: Ardour's meter indicators use exactly 0 dBFS while its
        own waveform colouring defaults to about -0.1 dBFS, in the same
        application. The meter indicator convention is the one this is. */
    constexpr float defaultOverThreshold = 1.0f;

    // WHERE AN EXACT COMPARISON AGAINST FULL SCALE DOES NOT SURVIVE THE
    // DRIVER, measured by an audit and recorded here rather than worked
    // around. JUCE scales integer samples to float two different ways. The
    // ASIO backend divides by the maximum value, so both rails reach 1.0
    // exactly and this comparison is exact: that is the path an interface's
    // own driver takes and the one this studio's Windows builds are built for.
    // The AudioData converters that WASAPI and ALSA use divide by the maximum
    // plus one, so a positive full scale 24 bit sample arrives as 1 - 2^-23,
    // which is a millionth of a decibel under the threshold and does not trip,
    // while the negative rail arrives at exactly -1.0 and does.
    //
    // So on Windows Audio or on Linux ALSA with a packed 24 bit device, a
    // converter clipping only on its positive half, which is what an
    // asymmetric source such as a pick attack or a plosive does, lights nothing
    // at the input position. Deliberately not compensated for by lowering the
    // threshold: that would disagree with Ardour's meter_peak and with RME and
    // Apogee, all of which key off full scale, and it would trade a missed over
    // one least significant bit wide for a false one on every path where the
    // scaling is already exact.

    /** One sample. See the header note on why the three consecutive samples
        convention is a converter's rule and not a mixer's. */
    constexpr int defaultOverRunLength = 1;

    /** The incoming peak is clamped here before it can be held, which is
        Ardour's meter.cc:153 and its comment "cut off at +40dBFS for falloff".

        A float bus can hand over +200 dB from a plugin that has gone wrong, and
        at 13.3 dB/s the meter would then sit at the top of the scale for a
        quarter of a minute with the signal already back to normal: the meter
        would be reporting a number that was true a long time ago, which is
        indistinguishable from being broken. +40 dBFS takes 3.0 s to come back
        to 0 dBFS at the default rate.

        The clamp is on what the BAR AND THE HOLD may carry and deliberately not
        on the over detection, which compares raw samples: a sample at +200 dB
        is certainly over, and clamping before that comparison would be
        measuring the clamp. */
    constexpr float peakCeiling = 100.0f;

    /** Below this the bar is set to exactly zero rather than approaching it
        forever, which is Ardour's port_manager.cc:121-125.

        Without it the level crawls down through smaller and smaller
        denormalised floats indefinitely: arithmetic on denormals is slow on
        some processors, and this runs on the audio thread, so a meter left
        decaying in a silent session would be a small permanent cost with
        nothing on screen to show for it. 1e-10 is -200 dBFS, which is 140 dB
        below the bottom of this studio's meter scale. */
    constexpr float silenceFloor = 1.0e-10f;

    /** The four figures together, so the test can drive each one.

        A struct rather than four arguments at the call site, and worth being
        exact about what that does and does not buy: this is an aggregate, so it
        can still be built positionally and the two doubles can still be
        swapped silently that way. What the struct buys is that nothing has to
        be built that way, and nothing here is: every construction either
        default constructs it or names the field it sets, which is the
        discipline MeterTap::StripState states for its own pair of bools.

        An earlier version of this comment claimed the struct prevented the
        exchange. An audit showed it compiles clean under -Wall -Wextra and
        swaps the rate for the hold time without a word, so the claim is gone.
        The remedy for a pair that genuinely must not be exchangeable is a
        ladder over an enum, which is what monitorViewFor was fixed with, and
        that is heavier than this corner needs while every call site names its
        fields. */
    struct Config
    {
        double fallDbPerSecond = defaultFallDbPerSecond;
        double holdSeconds     = defaultHoldSeconds;
        float  overThreshold   = defaultOverThreshold;
        int    overRunLength   = defaultOverRunLength;
    };

    /** How much of the fall happens in one block: the factor the held level is
        multiplied by.

        THE WHOLE POINT OF THIS FUNCTION IS THAT blockSeconds IS A TIME. The
        rate is in dB per second and the block is a length of time, so the
        product is a number of decibels and the buffer size cannot reach the
        answer except through the time it represents. The bug this replaces was
        a factor with no time in it at all.

        10^(-rate * seconds / 20) because the factor multiplies an amplitude:
        20 log10 of the factor is -rate * seconds, which is the definition of a
        rate in dB per second. port_manager.cc:64-99 is the same expression.

        COMPUTED FRESH RATHER THAN CACHED, which is the one place this
        deliberately differs from Ardour. Ardour caches the factor and
        recomputes it when the rate, the block size or the sample rate changes,
        in a struct that exists only for that.

        The cost here is one std::pow per channel per insert per block. At
        seventeen inserts, two channels and a 64 sample buffer at 48 kHz that is
        about twenty five thousand a second, which is a little over half a
        millisecond of the second it is spread across. An earlier version of
        this paragraph said twelve thousand, having counted one call per insert
        rather than one per channel and sixteen inserts rather than seventeen,
        and an audit caught it: the conclusion was right and the number beside
        it was present, plausible and wrong, in the header whose first page is
        about exactly that.

        What a cache would buy is not worth what it would risk. A cached factor
        is a second place for the rate, the block size and the sample rate to
        live, and its fault is a stale coefficient for one block after a device
        change, which is precisely the shape CLAUDE.md keeps describing. Not
        having the cache means not being able to have that bug.

        A non positive blockSeconds returns 1, which is no fall at all. That is
        the device not being open yet, or a block of no samples, and holding the
        reading still is the only answer to it that is not an invention. */
    inline double fallPerBlock (double dbPerSecond, double blockSeconds) noexcept
    {
        if (! (blockSeconds > 0.0) || ! (dbPerSecond > 0.0))
            return 1.0;

        return std::pow (10.0, -dbPerSecond * blockSeconds / 20.0);
    }

    /** What one strip's meter is holding between blocks.

        All five of these are the audio thread's own working state, which is why
        they are plain members and not atomics: what the interface reads is
        published separately. See AudioEngine::publishMeter. */
    struct State
    {
        /** The bar: instant to rise, falling at the rate. */
        float level = 0.0f;

        /** The held maximum, which is a plateau and not a decay. */
        float hold = 0.0f;

        /** Seconds left on that plateau. */
        double holdRemaining = 0.0;

        /** How many samples in a row have been at or above the threshold,
            carried from one block to the next. See scanForOver. */
        int runLength = 0;

        /** Latched, until something clears it. */
        bool over = false;
    };

    /** A magnitude the rest of this can trust.

        A NaN arriving from a plugin that has gone wrong must not be able to
        latch into the meter for the rest of the session, and it would:
        std::max with a NaN returns whichever operand the comparison happens to
        favour, and once a NaN is in `level` every later reading is a NaN and
        the bar is drawn at an undefined height forever.

        Written as `! (peak >= 0)` rather than as a NaN test plus a sign test,
        because that one comparison is false for a NaN and false for a negative
        number, and both of those are things a magnitude must never be. An
        infinity passes it and is then caught by the ceiling. */
    inline float sanitised (float peak) noexcept
    {
        if (! (peak >= 0.0f))
            return 0.0f;

        return std::min (peak, peakCeiling);
    }

    /** One block of the bar and the hold.

        THE ATTACK IS INSTANT AND THE RELEASE IS THE RATE, which is what every
        reference does and what makes a peak meter a peak meter: the bar is the
        larger of this block's peak and the decayed previous reading, so no
        transient can be missed by a slow rise.

        THE HOLD IS A PLATEAU. While it is armed the held value is not touched
        at all, which is why the test can assert it is bit for bit identical
        across the whole hold rather than merely close. It is deliberately not
        made to fall at the meter's rate: nothing in any reference does that,
        and a marker that falls is indistinguishable from the bar it sits on.

        A NEW MAXIMUM REARMS THE WHOLE HOLD, which is Ardour's
        libs/widgets/fastmeter.cc:712-714, and is not the same thing as holding
        for three seconds from the first peak. The condition is also Ardour's
        exactly, a peak at or above the held value AND above zero: without the
        second half, silence rearms a hold of nothing on every block, which
        costs nothing but means the state no longer says what it looks like it
        says.

        WHAT HAPPENS WHEN THE HOLD EXPIRES IS NOT DOCUMENTED BY ANY REFERENCE,
        so the only authority is implementation, and Ardour's does two things.
        It snaps the marker to the current level, and then, because its counter
        has reached zero, it leaves the marker frozen there until the level
        rises above it again. The snap is kept. The freeze is not, and that is a
        deliberate departure rather than an oversight: a frozen marker shows a
        level that was true once and is not now, with nothing to say which, and
        that is the exact failure this whole header is a correction of. So once
        the hold has expired the marker tracks the bar down, where it is
        invisible because it sits on top of it, until a new peak arms it again.

        The expiry is counted in seconds, like the fall, so it cannot become a
        function of the buffer size either. */
    inline void advance (State& state, float blockPeak, double blockSeconds, const Config& config) noexcept
    {
        // FLOORED HERE, ONCE, SO THE BAR AND THE HOLD CANNOT DISAGREE ABOUT
        // WHAT SILENCE IS. The floor used to be applied to the bar alone,
        // after the maximum, and an audit found what that costs: a peak below
        // the floor left the bar at exactly zero and armed a full hold at a
        // level the bar had already given up on, so the marker was placed
        // under the bottom of the meter and held there for the whole hold
        // time. Reachable on the first blocks of any fade in from silence.
        //
        // Applied to the input instead, so every later line in this function
        // sees one answer: below the floor is nothing, and nothing arms
        // nothing. It also makes the two spellings of the arm equivalent,
        // `state.hold = peak` and `state.hold = state.level`, which above the
        // floor they always were by the invariant that the bar never exceeds
        // the marker.
        float peak = sanitised (blockPeak);

        if (peak < silenceFloor)
            peak = 0.0f;

        // THE COUNTDOWN AND THE FALL READ THE SAME LENGTH OF TIME, and it is
        // clamped once here rather than trusted from the caller. fallPerBlock
        // treats a non positive block as no fall at all and says so in its own
        // comment, which presents a non positive blockSeconds as a supported
        // input; the countdown below then subtracted it raw, so a negative one
        // would have lengthened the hold instead of shortening it, without
        // bound, while the bar it marks stood still. An audit pointed out that
        // the comment was inviting exactly the input the code did not handle.
        //
        // Not reachable from the engine, which computes numSamples/sampleRate
        // and passes 0 when either is unusable. Clamped anyway, because the
        // alternative is a header whose two halves disagree about what a block
        // of negative time means, and because it costs one comparison on a
        // path that already does a std::pow.
        const double elapsed = blockSeconds > 0.0 ? blockSeconds : 0.0;

        const auto fall = (float) fallPerBlock (config.fallDbPerSecond, elapsed);

        state.level = std::max (peak, state.level * fall);

        if (state.level < silenceFloor)
            state.level = 0.0f;

        if (peak > 0.0f && peak >= state.hold)
        {
            state.hold          = peak;
            state.holdRemaining = std::max (0.0, config.holdSeconds);
        }
        else if (state.holdRemaining > 0.0)
        {
            state.holdRemaining -= elapsed;

            // The snap, without the freeze. See the note above.
            if (state.holdRemaining <= 0.0)
            {
                state.holdRemaining = 0.0;
                state.hold          = state.level;
            }
        }
        else
        {
            // Expired and tracking the bar, so there is never a marker above
            // the signal that nothing is going to take away.
            state.hold = state.level;
        }
    }

    /** One block of the over detection, over one channel's samples.

        THE RUN LENGTH LIVES IN THE STATE AND NOT IN THIS FUNCTION, which is the
        whole reason this takes a State at all when the default run length of
        one would not need one. A run of three samples arriving as two at the
        end of one block and one at the start of the next is still a run of
        three, and a counter that starts at zero every block would miss it. That
        is a fault that would pass every test written against a signal whose
        runs happen to sit inside a block, and the test for this sweeps every
        placement against every boundary for exactly that reason.

        ON THE MAGNITUDE, so a run of negative samples counts. A one sided
        comparison is a real bug and not a theoretical one: an inverted kick
        drum goes over on the way down, and a detector watching only the
        positive side would call it clean.

        AT OR ABOVE, not above: a sample sitting exactly at full scale is the
        ordinary way for a clipped file to arrive, and every reference that
        states its comparison states it this way.

        NO BLOCK LEVEL SHORTCUT, and that is a decision. A cheap gate suggests
        itself, since the engine has already taken this block's magnitude: if
        that is below the threshold no sample in the block can be over, so the
        scan could be skipped. It would also have to reset the run length on the
        way past, because a block with nothing over it breaks a run, and a reset
        that lives only in a skip path is the kind of line that gets lost. The
        scan is one comparison per sample against a per sample gain chord in the
        same function, so the gate would be saving nothing worth that risk.

        A NaN is not over. fabs(NaN) >= threshold is false, so it breaks the run
        like any other sample below the threshold, which is the right answer: a
        NaN is a fault in the signal and not a statement about its level, and
        sanitised keeps it out of the bar. */
    inline bool scanForOver (State& state, const float* samples, int numSamples, const Config& config) noexcept
    {
        if (samples == nullptr || numSamples <= 0)
            return state.over;

        // At least one, so a configuration that says nothing means the default
        // rule rather than the absence of one.
        //
        // WHAT THE CLAMP DOES AND DOES NOT PREVENT, because the first version
        // of this comment claimed more than the line delivers and the mutation
        // testing caught it saying so. It does NOT stop every sample being an
        // over: the latch is only ever set inside the branch that a sample at
        // or above the threshold takes, so a needed of zero latches on the
        // first such sample and on no other, exactly as a needed of one does.
        // What the clamp buys is that the part run goes on meaning what its
        // name says. Unclamped at zero, `runLength < needed` is never true, so
        // the counter stops advancing and the state then carries a number that
        // is not counting anything, which is the same argument the arm
        // condition's `peak > 0.0f` half is made on above.
        //
        // Worth leaving in this shape rather than tightening it to a hard
        // precondition: a run length is a figure a preferences page will one
        // day hand over, and the rule this studio ships has to be what an
        // unset or spoiled one falls back to.
        const int needed = std::max (1, config.overRunLength);

        for (int i = 0; i < numSamples; ++i)
        {
            if (std::fabs (samples[i]) >= config.overThreshold)
            {
                // Stops counting once the rule is met, which is what keeps a
                // steadily clipping signal from running the counter up until it
                // overflows. Signed overflow is undefined behaviour, and the
                // suite halts on the first of it, so an hour of full scale in a
                // test would abort the run rather than report a meter fault.
                if (state.runLength < needed)
                    ++state.runLength;

                if (state.runLength >= needed)
                    state.over = true;
            }
            else
            {
                state.runLength = 0;
            }
        }

        return state.over;
    }

    /** Back to nothing: the bar, the hold, the part run and the latch.

        THE WHOLE STATE AND NOT A SUBSET, which is the one thing to get right
        here. Ardour has two clears and the shorter one is a trap worth knowing
        about: a left click on its meter calls clear_meters(false), which clears
        the hold and leaves the red highlight set, so the gesture that looks
        like "clear this meter" leaves half of it behind and the other half
        takes a different click in a different place. There is no room for two
        gestures on a meter ten pixels wide, so there is one here and it clears
        everything.

        Idempotent, and a clear mid hold leaves nothing stale behind: with
        holdRemaining at zero, advance's last branch puts the marker on the bar
        from the very next block.

        NOT CALLED BY THE TRANSPORT. The references genuinely disagree about
        resetting a held peak when playback starts, two of seven doing it:
        Bitwig always does and Reaper offers it, while Ardour, Pro Tools, Logic
        and Cubase do not. The majority is followed. For the latch the answer is
        not a majority but a unanimity: no reference resets a clip or over
        indicator on transport, and an over that cleared itself when you pressed
        play would be an indicator that cannot do its one job, which is to still
        be lit when you come back to look at it. */
    inline void clear (State& state) noexcept
    {
        state = State{};
    }
}
