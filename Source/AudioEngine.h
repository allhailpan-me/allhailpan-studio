#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdint>
#include <algorithm>
#include <atomic>
#include <limits>
#include <array>
#include "Project.h"
#include "Recorder.h"
#include "LatencyDelay.h"
#include "LoudnessMeter.h"
#include "LatencyGraph.h"
#include "AudioDefaults.h"
#include "InputSource.h"
#include "RecordAlign.h"
#include "PanLaw.h"
#include "FaderLaw.h"
#include "VcaGroup.h"
#include "ControlRoom.h"
#include "GainRamp.h"
#include "SoloGraph.h"
#include "SendPan.h"
#include "SendTap.h"
#include "SendEnable.h"
#include "StripInput.h"
#include "SlotMix.h"
#include "StereoWidth.h"
#include "TrackOffset.h"
#include "MeterTap.h"
#include "FxMove.h"
#include "MeterBallistics.h"
#include "MonitorRule.h"
#include "TransportSilence.h"
#include "HoldPedal.h"
#include "Tuner.h"
#include "ClipResampler.h"
#include "PluginLatencyWatch.h"
#include "SpectrumAnalyser.h"
#include "MidiRemote.h"

// ---------------------------------------------------------------------------
// The audio engine.
//
//   instrument channels (16) --+
//   playlist audio clips ------+--> mixer inserts 1..16 (8 FX each) --> master (8 FX) --> interface
//
// The message thread changes plugins and the arrangement under a spin lock,
// holding it only long enough to swap pointers. The audio thread only ever
// *tries* the lock, so it never waits.
// ---------------------------------------------------------------------------
class AudioEngine : public juce::AudioIODeviceCallback
{
public:
    AudioEngine();
    ~AudioEngine() override;

    juce::String start (const juce::XmlElement* savedDeviceState);

    juce::AudioDeviceManager& devices() noexcept   { return deviceManager; }

    /** What monitoring currently costs, in milliseconds, or zero if no device
        is open. The engine's own latency is not in this: monitoring skips
        delay compensation deliberately, so what a player feels is the
        device's round trip and nothing else. */
    double monitoringRoundTripMs() const;

    /** Looks for the fastest driver this machine has and moves to it, saving
        the result as a chosen device. The same thing the engine does by
        itself on a first run, asked for on purpose: somebody upgrading
        already has a device in their settings file, and overriding a choice
        the studio thinks they made would be worse than offering it.

        Message thread, and it blocks for a second or two per driver it tries,
        because switching one closes the device and waits for the operating
        system to let go of it. Returns a sentence about what happened, for
        showing to whoever asked. */
    juce::String findFastestDevice();

    /** What the last search tried and what each driver gave, as several lines
        meant to be read. Always carries at least the current figure; the list
        of what was tried is there once a search has run. */
    juce::String deviceSearchReport() const;

    /** Whether the device open right now is on a driver that holds the sound
        card, so the studio can say so rather than leaving somebody to find
        out when their browser goes quiet.

        Asked of the device manager every time rather than remembered. A
        remembered answer was wrong in both directions: stale after a failed
        switch, and unable to tell the studio's choice from the person's. */
    bool hasTakenTheDevice() const
    {
        return AudioDefaults::takesTheDevice (deviceManager.getCurrentAudioDeviceType().toStdString());
    }

    /** Whether the figure above is the driver's own or worked out from the
        buffer because the driver would not say. */
    bool monitoringLatencyIsEstimated() const;
    juce::MidiKeyboardState&  keyboard() noexcept  { return keyboardState; }

    // ---- transport ----
    void setPlaying (bool shouldPlay) noexcept   { playing.store (shouldPlay); }
    bool isPlaying() const noexcept              { return playing.load(); }
    void stopAndRewind() noexcept                { playing.store (false); rewind.store (true); cancelCountIn(); }
    void   setSongStart (double beat) noexcept   { songStart.store (std::max (0.0, beat)); }
    double getSongStart() const noexcept         { return songStart.load(); }
    void   locate (double beat) noexcept         { locateRequest.store (std::max (0.0, beat)); }

    // Count-in: the metronome counts the bars in while the song stays silent,
    // then playback and recording begin exactly at startBeat.
    void startWithCountIn (double startBeat, double countBeats) noexcept
    {
        countInEnd.store (countBeats > 0.0 ? startBeat : -1.0e9);
        countingIn.store (countBeats > 0.0);
        locateRequest.store (startBeat - countBeats);
        playing.store (true);
    }
    void cancelCountIn() noexcept   { countInEnd.store (-1.0e9); countingIn.store (false); }
    bool isCountingIn() const noexcept { return countingIn.load() && playing.load(); }
    double countInBeatsLeft() const noexcept { return std::max (0.0, countInEnd.load() - beatPosition.load()); }

    void   setBpm (double newBpm) noexcept       { bpm.store (juce::jlimit (20.0, 400.0, newBpm)); }
    double getBpm() const noexcept               { return bpm.load(); }

    /** The time signature, which the engine needs for two things and only two:
        where the metronome's accent falls, and what bar position to report to a
        hosted plugin. It changes nothing about how the transport moves, because
        the tempo counts quarter notes whatever the signature says. See Meter.h.

        Two independent atomics rather than one, because `Meter::Signature` is
        not lock free on every platform, and a lock here would be a lock on the
        audio thread for a pair of integers. The two halves are only ever read
        together at the top of a block, and what a read torn between them costs
        is one block: an accent in the wrong place, and a bar start reported to
        a hosted plugin that is a bar line of neither signature. Both halves
        are validated on the way in, so every torn pair is still a signature
        the studio accepts, which is why nothing downstream has to check.

        Changing the signature while the click is running also fires one click
        immediately, because the click index is in the old unit and the new one
        puts it somewhere else: at quarter 10.5, going from 4/4 to 1/1 takes it
        from 10 to 2. A click mid beat the moment somebody types a signature is
        the honest consequence of the index being a count rather than a time,
        and is not worth a block of state to suppress.

        Anything the studio does not accept is refused rather than stored, so
        the callback never has to check what it reads.
    */
    void setTimeSignature (const Meter::Signature& s) noexcept
    {
        if (! Meter::isValid (s))
            return;

        sigNumerator.store (s.numerator);
        sigDenominator.store (s.denominator);
    }

    Meter::Signature getTimeSignature() const noexcept
    {
        return Meter::validated ({ sigNumerator.load(), sigDenominator.load() });
    }
    void setMetronome (bool on) noexcept         { metronome.store (on); }
    bool isMetronomeOn() const noexcept          { return metronome.load(); }

    /** Linear gain for the click, zero being silent. One atomic store, read by
        the callback when it starts a click rather than per sample, so changing
        the level while the metronome is running cannot step on a click that is
        already decaying. */
    void setMetronomeGain (float g) noexcept     { clickGain.store (g); }

    double getBeatPosition() const noexcept      { return beatPosition.load(); }
    float  getInputLevel() const noexcept        { return inputLevel.load(); }
    double getSampleRate() const noexcept        { return sampleRate; }
    int    getBlockSize() const noexcept         { return blockSize; }

    // ---- mix analysis ----
    // Measured on the master, after every effect, so it is what actually
    // leaves the studio.
    struct MixReading
    {
        double integratedLufs = -200.0, shortTermLufs = -200.0, momentaryLufs = -200.0;
        double loudnessRange = 0.0;
        float  truePeak = 0.0f;
        float  correlation = 1.0f;   // +1 in phase, 0 wide, negative cancels in mono
        bool   measuring = false;
    };

    MixReading getMixReading() const;
    void resetMixAnalysis() { analysisReset.store (true); }

    /** How far the mixer runs behind the playhead because of look ahead
        plugins. Added to the interface's own round trip, this is the delay
        between a note being triggered and it leaving the outputs. */
    int    getPluginLatencySamples() const noexcept { return totalLatency.load(); }

    // ---- where a recorded take lands ----
    /** The correction to what the driver claims, in milliseconds, positive
        pulling takes earlier. A preference rather than something the studio
        can work out: see RecordAlign.h. */
    void setRecordTrimMs (double ms) noexcept    { recordTrimMs.store (ms); }

    /** Everything the record offset is made of, as the device and the mixer
        report it right now. */
    RecordAlign::Figures getRecordFigures() const;

    /** How far ahead of its arrival a frame of a capture belongs, which is
        what is taken off the front of every take. Here so that the audio
        settings can show the figure rather than leave somebody guessing
        whether anything is being applied at all. */
    int    getRecordOffsetSamples() const;

    // ---- instrument channels ----
    void setChannelPlugin (int channel, std::unique_ptr<juce::AudioPluginInstance>);
    juce::AudioPluginInstance* getChannelPlugin (int channel) const noexcept;
    void setChannelInsert (int channel, int insert);
    // Multi-output instruments (Microtonic Multi, drum plugins, samplers) put
    // their sounds on separate output buses. With this on, every output bus is
    // mixed down to the channel's stereo signal.
    void setChannelSumsOutputs (int channel, bool shouldSum) noexcept;
    bool getChannelSumsOutputs (int channel) const noexcept;

    /** Sends each output bus to its own insert, rather than folding them all
        into one. */
    void setChannelSplitsBuses (int channel, bool shouldSplit);
    bool getChannelSplitsBuses (int channel) const noexcept;

    /** Where one output bus goes. Insert 0 means follow the channel's own. */
    void setBusInsert (int channel, int bus, int insertIndex);
    int  getBusInsert (int channel, int bus) const noexcept;

    /** How a bus is laid out in the plugin's buffer, for naming it in the
        interface. */
    juce::String getBusName (int channel, int bus) const;
    int  getChannelOutputBuses (int channel) const noexcept;
    void setSelectedChannel (int channel) noexcept { selectedChannel.store (juce::jlimit (0, kNumChannels - 1, channel)); }
    // Stops every sounding note everywhere (the classic DAW panic button)
    void panic() noexcept { panicRequest.store (true); }
    // Rebuilds every instrument's audio state. Stops plugins that keep making
    // sound even after being told to stop. Settings and windows are untouched.
    void resetInstruments();
    int  getSelectedChannel() const noexcept       { return selectedChannel.load(); }

    // ---- mixer ----
    struct InsertControls
    {
        juce::String name;
        // A fader position, 0 at the bottom and 1 at the top, which
        // FaderLaw.h turns into gain. Unity is three quarters of the way up.
        //
        // It used to be stored over 0..1.25 with unity at 0.8, which is 0.640
        // of the travel, and the gain was (v / 0.8)^2 computed in the engine.
        // That put unity in a place no console puts it and gave the fader a
        // ceiling of +7.75 dB, which is 1.25 divided by 0.8 and then squared
        // rather than a figure anybody chose. A project saved under the old
        // range is translated on load, through gain: see FaderLaw.h.
        std::atomic<float> volume { (float) FaderLaw::unityPosition };
        std::atomic<float> pan    { 0.0f };     // -1..1

        // Which VCA master scales this strip, or Vca::none. See VcaGroup.h.
        //
        // One atomic rather than an index and a flag beside it, so the audio
        // thread reads the whole answer at once and cannot catch a strip half
        // assigned. Insert 0 never holds anything but none: the master is what
        // every other insert is summed into, so a VCA on it would move the
        // level of the whole mix, which is what its own fader already is.
        std::atomic<int> vca { Vca::none };

        // Whether that pan control is a balance control or a panner. Balance
        // is the default because it is what every version of this studio has
        // done, so no project already mixed in it moves. PanLaw.h has the
        // reasoning and the arithmetic.
        std::atomic<PanLaw::Mode> panMode { PanLaw::defaultMode };

        // How much of the difference between the two legs survives, from
        // nothing, which is mono, through one, which is unchanged, to two,
        // which is that difference doubled with the mid left alone.
        // **Not "the difference signal alone", which this said until an audit
        // found it**: the mid gain is exactly one at every width, which is the
        // property the whole design rests on, so the mid is gone at no setting.
        // The same sentence was withdrawn from StereoWidth.h's `maximum` and
        // survived here, on the declaration of the atomic itself, which is
        // where a reader of the engine meets it first. StereoWidth.h has the
        // matrix,
        // the convention it is written in, the two mechanisms the references
        // split into and why this is the one of them that is here.
        //
        // Unity, and exactly unity, because a project saved before widths
        // existed has to sound exactly as it did: this multiplies the mid
        // signal by one and the side signal by one, which is the identity and
        // not an approximation of it.
        //
        // Unlike the trim and the polarity above, this one **does** apply to
        // insert 0. Their reason for refusing the master is that it carries no
        // source to fix, and a width on a master is not fixing a source: it is
        // narrowing a summed image, which is an ordinary mastering move and
        // the one control that answers what the control room's mono button
        // reveals about the mix as a whole. See setInsertWidth.
        std::atomic<float> width { (float) StereoWidth::unity };

        // THE INPUT STAGE, which is in front of everything else on the strip:
        // before the effect slots, before the fader, before the sends and
        // before the meter. StripInput.h has why that is where it goes, which
        // is that every reference that publishes an order agrees, and the rest
        // of the arithmetic.
        //
        // The trim is in decibels rather than as a gain, because the control is
        // linear in decibels and a stored gain would make the file's number
        // mean something only through a law. The polarity is a bit per channel
        // packed into one integer, rather than two booleans, so the audio
        // thread reads the pair in one atomic and cannot catch a strip half
        // flipped.
        //
        // Neither applies to insert 0. See setInsertTrimDb.
        std::atomic<float>    trimDb   { 0.0f };
        std::atomic<unsigned> polarity { 0u };

        std::atomic<bool>  mute   { false };

        // Solo, and the exemption from somebody else's solo that Ardour calls
        // Solo Isolate, Pro Tools calls Solo Safe and Logic calls solo-safe.
        //
        // These two and the mute above are the user's own instructions and
        // nothing else: what they add up to is worked out by SoloGraph, which
        // is why none of the three is read directly by the mixing code any
        // more. They are set through AudioEngine::setMute, setSolo and
        // setSoloIsolate rather than through these atomics, because changing
        // one has to recompute the answer, and a store that skipped that
        // would be a button that did nothing until the next time somebody
        // happened to move a send.
        std::atomic<bool>  solo        { false };
        std::atomic<bool>  soloIsolate { false };

        std::atomic<float> peakL  { 0.0f }, peakR { 0.0f };

        // The held maximum and the latched over, which are the other two
        // things a meter has to say. MeterBallistics.h has the whole of what
        // they mean, where each figure comes from and which of them are
        // deliberate departures from the references.
        //
        // Published separately from the bar rather than derived from it,
        // because neither can be: a plateau is not a function of the current
        // reading, and a latch is a statement about a moment that has gone.
        std::atomic<float> holdL { 0.0f }, holdR { 0.0f };
        std::atomic<bool>  overL { false }, overR { false };

        // A request from the interface to put all five of those back to
        // nothing, consumed by the audio thread at the top of the next block.
        //
        // A REQUEST AND NOT A WRITE, which is the only way it can be done
        // safely. The ballistics state these are published from is the audio
        // thread's own, so the message thread cannot clear it: it would be
        // writing the hold and the latch while the audio thread was in the
        // middle of deciding them, and the next block would publish whatever
        // the half cleared state happened to produce. So the click sets a flag
        // and the audio thread does the clearing, which is also what makes the
        // gesture exact: everything goes at one instant, between two blocks.
        std::atomic<bool> meterClearRequested { false };

        // WHERE THOSE TWO ARE READ FROM, which used to be one place and could
        // not be moved. See MeterTap.h for the three positions, what each
        // reading carries, and why the last one is called output rather than
        // post fader.
        //
        // The fault it fixes is worth keeping next to the field: both
        // recorders are upstream of the strip, so on an armed, monitored
        // strip the meter showed the take after a trim, after eight effect
        // slots, after a fader and after a pan, and the file on disk carried
        // none of them. A fader at minus ten read minus ten quieter than the
        // take it was writing.
        //
        // Value initialised, which lands on MeterTap::Point{} and therefore
        // on zero. That has to be the default position and not merely the
        // first enumerator, because it is also what an .ahp written before
        // this existed means by saying nothing, what a fresh insert starts at
        // and what a cleared mixer comes out as, and all three have to be the
        // tap this studio has always had. The static_assert below is what
        // keeps those four facts from drifting apart, as SendTap's does.
        std::atomic<MeterTap::Point> meterPoint {};
        std::array<std::atomic<bool>, kNumFxSlots> bypass {};

        // How much of each slot is heard: the blend between what the plugin
        // gave back and what went into it, which is how parallel compression
        // and a blended saturator are set up and how a plugin with no mix
        // control of its own gets dialled back. SlotMix.h carries the law, the
        // sources, and why the dry leg has to be delayed by the plugin's own
        // reported latency.
        //
        // Stored as the DRY proportion rather than as the mix the control
        // shows, which is the same discipline meterPoint and sendTap apply two
        // paragraphs down and up: value initialised, this lands on
        // SlotMix::noDry, and that has to be the whole of the processed signal
        // because it is also what a fresh insert starts at, what a cleared
        // mixer comes out as, and what an .ahp written before this existed
        // means by saying nothing. Stored the other way round, the same zero
        // would turn every effect in the studio into a bypass. The
        // static_assert is in SlotMix.h, beside the figure.
        std::array<std::atomic<float>, kNumFxSlots> fxDry {};

        // Aux sends. sendTo is the destination insert, or 0 for off (sending
        // to the master is what the direct path already does). A send may only
        // feed a higher numbered insert, which is what keeps the mixer free of
        // feedback loops and lets one pass over the inserts resolve everything.
        std::array<std::atomic<int>,   kNumSends> sendTo {};
        std::array<std::atomic<float>, kNumSends> sendLevel {};

        // Where each send's copy is taken from: after the fader, the pan and
        // the cut, or after the effect slots and before all three. What the two
        // taps are, which studio's names they carry and why a tap point must
        // never reach the compensation graph are all in SendTap.h.
        //
        // Value initialised, which lands on SendTap::Tap{} and therefore on
        // zero. That has to be the default tap and not merely the first
        // enumerator, because it is also what an .ahp written before this
        // existed means by saying nothing, so the static_assert below is what
        // keeps those three facts from drifting apart.
        std::array<std::atomic<SendTap::Tap>, kNumSends> sendTap {};

        // Where each send sits in the stereo field, and whether it takes that
        // from the strip or from its own position. SendPan.h has the whole of
        // it: the four studios that spell the link four ways, why this engine
        // had to answer a question none of them asks, and the property the
        // design rests on.
        //
        // Stored as "has its own panner" rather than as "linked", because a
        // value initialised bool is false and false has to mean what every
        // saved project meant by saying nothing, which is following the strip.
        // The same discipline the tap above states for its own default, and the
        // static_assert below is what keeps it from drifting.
        std::array<std::atomic<float>, kNumSends> sendPan {};
        std::array<std::atomic<bool>,  kNumSends> sendPanOwn {};

        // Whether each send is delivering at all. SendEnable.h has what the
        // references call this, why it is a gain of zero rather than a route
        // removal, why it beats solo, and why it folds into the one ramped
        // target rather than becoming a second ramp multiplied by it.
        //
        // STORED AS "SWITCHED OFF" RATHER THAN AS THE SWITCH THE STRIP SHOWS,
        // which is the third place in this struct to do that and for the same
        // reason the other two give: a value initialised bool is false, and
        // false has to mean what an older project, a fresh insert and a
        // cleared mixer all mean, which is a send that delivers. Stored the
        // other way round, that same zero would open every project ever saved
        // with both sends of every insert switched off, which is a reverb that
        // has silently gone.
        //
        // It also survives kNumSends being raised, which is the next job on
        // this mixer: a brace initialised list of two would leave sends 2
        // upward switched off, and nothing would say so.
        std::array<std::atomic<bool>, kNumSends> sendOff {};

        // How far this strip's arrangement audio is shifted in time, in
        // milliseconds, positive for later. TrackOffset.h has what the
        // references call this, why it is stored as time rather than as a
        // sample count, why it reaches no live input and why the compensation
        // graph is never told about it.
        //
        // Stored as the figure the user typed rather than as the sample count
        // the audio thread uses, which is the opposite discipline to the three
        // inverted fields above and for a reason worth keeping beside the
        // field: a sample count means a different amount of time at every
        // sample rate, so a project written at 48 kHz and opened at 96 kHz
        // would have every offset in it halved with nothing on screen to say
        // so. The conversion happens once per block in renderAudioClips.
        //
        // Value initialised, which is TrackOffset::defaultMs and therefore no
        // offset at all, and that has to be what an .ahp written before this
        // existed means by saying nothing, what a fresh insert starts at and
        // what a cleared mixer comes out as. The static_assert below is what
        // keeps those three facts from drifting apart, as the three above it
        // do for their own defaults.
        std::atomic<float> timeOffsetMs { 0.0f };
    };

    static_assert (TrackOffset::defaultMs == 0.0,
                   "a value initialised timeOffsetMs must be no offset at all: it is what an "
                   "older project, a fresh insert and a cleared mixer all come out as, and all "
                   "three have to read exactly the positions this studio has always read");

    static_assert (SendEnable::defaultEnabled,
                   "sendOff stores the inverse of the switch so that a value initialised false "
                   "is a send that delivers, which is what an older project, a fresh insert "
                   "and a cleared mixer all have to come out as. If the default ever became "
                   "off, this storage would be the wrong way round rather than misnamed");

    static_assert (SendPan::Control{}.ownPanner == false
                     && SendPan::Control{}.position == SendPan::centre,
                   "a value initialised send pan must follow the strip from centre: it is what "
                   "an older project, a fresh insert and a cleared mixer all come out as, and "
                   "it is the one state that changes nothing about what a send has always done");

    static_assert (SendTap::Tap{} == SendTap::defaultTap,
                   "a value initialised sendTap must be the default tap: it is what an "
                   "older project, a fresh insert and a cleared mixer all come out as");

    static_assert (MeterTap::Point{} == MeterTap::defaultPoint,
                   "a value initialised meterPoint must be the default position: it is what "
                   "an older project, a fresh insert and a cleared mixer all come out as, and "
                   "all three have to be the tap the studio has always had");
    InsertControls& insert (int index) noexcept { return controls[(size_t) juce::jlimit (0, kNumInserts - 1, index)]; }

    /** How a panner turns a position into two gains.

        One law for the whole project, which is where Logic and Reaper both
        keep it. A law that varied per strip would make a session harder to
        reason about rather than easier, and the choice of whether a strip is
        panned or balanced is already per strip.

        It only reaches an insert whose pan mode is `pan`: a balance control
        takes no law, for the reason PanLaw.h gives.
    */
    void setPanLaw (PanLaw::Law law) noexcept { panLaw.store (law); }
    PanLaw::Law getPanLaw() const noexcept    { return panLaw.load(); }

    // ---- mute, solo and solo isolate ----
    //
    // All three go through the engine rather than through the atomics on
    // InsertControls, because each changes what SoloGraph answers for every
    // insert and not only for its own. See SoloGraph.h for the rule and for
    // what it was checked against.

    void setMute (int insert, bool shouldMute);
    void setSolo (int insert, bool shouldSolo);
    void setSoloIsolate (int insert, bool shouldIsolate);

    // ---- MIDI remote control ----
    //
    // A hardware knob, fader or footswitch reaching a strip. MidiRemote.h has
    // the mapping table, the conversions, the three takeover rules and all of
    // the sourcing; what is here is the part that needs JUCE.
    //
    // WHICH THREAD DOES WHAT, because this is the whole of the design:
    //
    // The matching happens on the audio thread, where the messages already
    // are, under a **tried** graph lock. A block that cannot get the lock
    // leaves its controller messages alone rather than waiting, which is
    // CLAUDE.md's rule for that lock, and the cost of it is one lost message
    // in the microseconds while somebody is learning or loading a mapping.
    // The alternative was a second MidiInputCallback on the MIDI thread, and
    // it was rejected because a matched message has to be removed from the
    // block, which can only be done where the block is.
    //
    // A fader or a pan is then applied there and then: both are plain atomics
    // that the automation already writes from this same thread.
    //
    // A mute or a solo is not. `setMute` and `applySoloGesture` take the
    // graph lock properly and recompute the whole solo closure, so the audio
    // thread hands them over through a lock free queue and `serviceRemote`
    // applies them on the message thread, through the very same calls the
    // button on the strip makes. That is deliberate: a solo from a footswitch
    // then honours the exclusive solo setting and the isolation exemptions
    // exactly as a clicked one does, rather than growing a second answer to
    // what solo means.
    //
    // A MATCHED MESSAGE IS CONSUMED and does not reach the instrument. Both
    // readable references keep the two streams apart, Ardour by registering
    // its own ports and Live by a per port Remote switch, and this studio has
    // one stream, so the choice is consume or deliver and nothing else. It is
    // consumed because the mapping is a statement that this controller
    // belongs to the mixer: a mod wheel wired to a fader should move the
    // fader, not move the fader and bend the synth. It is consumed even when
    // the takeover rule refuses to act on it, because a refused message is
    // still the mixer's.

    /** Arms learning: the next controller message on any channel is bound to
        this control. Message thread. Returns false if the control does not
        exist. One arming at a time, so a second call replaces the first. */
    bool learnRemote (MidiRemote::Target target, int insert);

    /** Disarms it, changing no mapping. Message thread. */
    void cancelRemoteLearn();

    /** What is armed, packed as `insert * numTargets + target`, or -1.

        Packed into one atomic so the audio thread reads the whole answer at
        once and cannot catch an arming half made, which is the same reason
        `vca` and `polarity` are packed. */
    int pendingRemoteLearn() const noexcept { return remoteLearn.load(); }

    /** Every mapping pointing at one control, forgotten. Message thread. */
    void forgetRemote (MidiRemote::Target target, int insert);

    /** The controller bound to a control, for the strip to put on the control
        and in its own menu. False when nothing is bound.
        **Lock free**, and that is not an optimisation. The mixer asks this
        four times per strip inside `Strip::refresh`, which is seventeen
        strips, and its own timer runs that refresh at 50 Hz while a hand is
        on a knob. Taking the graph lock here, which is what this did until an
        audit counted the acquisitions, was 68 blocking takes of it per
        refresh and about 3400 a second, against an audio thread that only
        tries that lock and outputs a block of silence when the try fails.
        CLAUDE.md's rule for this lock is that the message thread holds it
        "just long enough to swap pointers", and a repaint is not that. Every
        other getter the same refresh reaches is a plain atomic read, and this
        one is now too. */
    bool remoteMappingFor (MidiRemote::Target target, int insert,
                           int& channel, int& controller) const noexcept;

    /** How many mappings there are, which is what says whether this project
        has any at all. Message thread. */
    int numRemoteMappings();

    /** Reads one out for saving. False when `index` is past the end. */
    bool remoteMappingAt (int index, int& channel, int& controller,
                          MidiRemote::Target& target, int& insert);

    /** Puts one back, loading. Returns false and changes nothing when the
        mapping does not describe a control that exists, which is what drops
        a mapping whose target id nobody recognises. Message thread. */
    bool addRemoteMapping (int channel, int controller, MidiRemote::Target target, int insert);

    /** Every mapping gone, and the rule back to its default. This is the
        reset CLAUDE.md names as the one that survives testing and then leaks
        between projects: without it the mappings from the last song would
        still be live in a new one. Message thread. */
    void clearRemoteMappings();

    void setRemoteTakeover (MidiRemote::Takeover rule, int threshold);
    MidiRemote::Takeover getRemoteTakeover();
    int getRemoteThreshold();

    /** Bumped every time the remote moves anything, and every time an arming
        is taken.

        The interface has nothing else to go on. Nothing in this studio polls
        a control value into the mixer: the 60 Hz timer repaints meters and
        `Strip::refresh` only runs from an explicit edit, so a fader moved by
        hardware would sit still on screen with the mix changing underneath
        it. A counter rather than a flag, so the mixer cannot miss a move that
        happened between two of its own ticks and cannot mistake two moves for
        one. */
    int remoteMoveCount() const noexcept { return remoteMoved.load(); }

    /** The input stage of one strip: the trim in decibels, and the polarity of
        one channel of it.

        Through the engine rather than by writing the atomics, because both
        refuse insert 0 and a caller writing the atomic directly would not. The
        master is a different object in this mixer and is treated as one in four
        other places already: it is always a balance control rather than a
        panner, it never takes an input, it is never the monitored insert, and
        it is what every other insert is lined up to. A trim on it is a gain on
        the whole mix, which is what its fader already is, and a polarity invert
        on the whole mix is inaudible on its own while being exactly the kind of
        switch somebody leaves on and later cannot find. */
    void setInsertTrimDb (int insert, double db) noexcept;
    double getInsertTrimDb (int insert) const noexcept;

    void setInsertPolarity (int insert, int channel, bool shouldInvert) noexcept;
    StripInput::Polarity getInsertPolarity (int insert) const noexcept;

    /** The width of one strip's stereo image. See StereoWidth.h.

        Through the engine rather than by writing the atomic, for the same
        reason as the trim: this one resolves rather than trusts, and the
        project loader comes through here too. A file carrying a width outside
        the range, or one that is not a number at all, becomes a width this
        studio can mix rather than a NaN that silences the insert and
        everything summed into it.

        **Accepted on every insert including the master**, which is the one
        place this strip control differs from the trim and the polarity beside
        it. There is no graph lock and no `updateLatency` here, for the same
        reason there is none in `setInsertVca`: a matrix on a pair of legs
        moves no signal between inserts, adds no latency and changes nothing
        solo depends on. */
    void   setInsertWidth (int insert, double width) noexcept;
    double getInsertWidth (int insert) const noexcept;

    /** How far one strip's arrangement audio is shifted in time, in
        milliseconds, positive for later. See TrackOffset.h.

        Through the engine rather than by writing the atomic, for the same
        reason as the width beside it: this one resolves rather than trusts, so
        a file carrying a figure outside the travel, or one that is not a
        number at all, becomes an offset this studio can read rather than a NaN
        read position. What a NaN there actually does is in
        `TrackOffset::clampMs`, measured: every comparison against it is false,
        so the span tests accept it rather than refusing it, and it ends in an
        undefined cast to an int inside the clip read. Three earlier copies of
        this sentence, including this one, drew the opposite conclusion from
        the same true premise.

        **Accepted on every insert including the master**, which the trim and
        the polarity above are not, and the difference is the point rather than
        an oversight. Those two are a gain and a flip on everything summed into
        the master, which is the whole mix. This is not: a playlist track can
        be routed to the master insert, the studio draws that destination as
        "Master", and an offset there shifts exactly the clips routed there and
        nothing else. There is no asymmetry to protect against.

        **No graph lock and no `updateLatency`, and that is the heart of why
        this feature is cheap.** Nothing else in the project moves when one
        strip is offset, so there is nothing for `LatencyGraph` to recompute.
        `TrackOffsetTest` runs the real `compute` either side of every offset
        this control can produce and requires every figure back bit identical,
        which proves the graph is a pure function of its own `Setup` and does
        not prove that a later version could not put an offset into that
        `Setup`. The definition is in the test, including what it cannot
        reach. */
    void   setInsertTimeOffsetMs (int insert, double ms) noexcept;
    double getInsertTimeOffsetMs (int insert) const noexcept;

    /** The VCA masters: which one scales a strip, and where each one sits.

        A VCA is a second gain stage that multiplies what a strip's own fader
        is already doing, and never writes the strip's own control. What that
        means, which references it came from and why it is a VCA rather than a
        route group are all in VcaGroup.h.

        **None of these four functions takes the graph lock or calls
        updateLatency, and that is the heart of why this feature is cheap.** A
        VCA is not a bus: it has no inputs, no outputs, no inserts and no
        sends, so assigning one or moving one changes no signal route, adds no
        latency, and cannot make a bounce differ from what was heard. Avid
        state the same of their own VCA master, and Ardour's `VCA` class
        returns null for every one of those. The rule SendTap.h states for a
        send's tap point applies here word for word: a recompute that cannot
        change its own answer is work taken under the lock the audio thread is
        trying for.

        An assignment goes through `Vca::resolveAssignment` rather than being
        trusted, because the project loader comes through this function too, so
        a file naming a VCA this build does not have, or putting the master
        under one, loads as unassigned rather than reaching the audio thread.

        A VCA's position travels under the fader's own law, so the figure a
        reader sets it to means what the same figure means on the fader beside
        it. A mixer with one gain law is the point. */
    void setInsertVca (int insert, int vca) noexcept;
    int  getInsertVca (int insert) const noexcept;

    void   setVcaPosition (int vca, double position) noexcept;
    double getVcaPosition (int vca) const noexcept;

    /** A strip's own fader position and its VCA assignment, changed together
        as one thing the audio thread cannot see half done.

        **This exists because those two are read in one expression.**
        `insertTargets` multiplies the strip's own gain by its master's, so a
        caller that writes one and then the other leaves a window in which the
        audio thread latches the new fader position against the old master.
        Both orders are wrong and neither is wrong safely. Baking the fader
        before clearing the assignment applies the master twice, which is a dip
        reaching 50 dB. Clearing the assignment first drops the master's
        contribution for that block, which is a jump reaching 70 dB. Both
        figures are measured over the whole of both travels, for strips that
        were audible to begin with, by `Tests/VcaProbe.cpp`.

        The window is not hypothetical and it is widest where it does the most
        harm. Unassigning a strip whose composite was over the ceiling puts up
        an alert box between the two writes, and building a window takes longer
        than a block lasts, so there the intermediate is certain to be heard
        rather than merely possible. The probe's worked case: a strip at
        +0.5 dB under a master at +10 dB is heard at +10.5 dB, sits at +20 dB
        for as long as the box takes to appear, and settles at +10 dB, while
        the box says it lost 0.5 dB. That is 9.5 dB into the master chain on a
        strip already near full scale, with a dialog on screen stating the
        opposite. Resetting a strip to its defaults had six lock taking engine
        calls between the two writes, which guarantees the same thing on any
        buffer size.

        So the pair goes under `graphLock`, which is the engine's existing
        answer for a change the audio thread must see whole: the device
        callback only ever tries that lock and skips the block if it cannot
        have it, so a block either sees both writes or neither. It is held for
        two stores and one `Vca::bakeIn` at the call site, which is less work
        than `updateLatency` already does under it.

        `position` is clamped to the travel, like every other way into this
        atomic. `vca` is resolved rather than trusted, exactly as
        `setInsertVca` resolves it and for the same reason. */
    void setInsertVolumeAndVca (int insert, double position, int vca) noexcept;

    /** Where one strip's meter reads. See MeterTap.h.

        THIS MUST NEVER REACH THE COMPENSATION GRAPH, and it is the same rule
        SendTap.h states for a send's tap point: a meter is an observation, so
        moving one changes no signal, adds no latency and can make no bounce
        differ from what was heard. So this setter does not take the graph lock
        and does not call updateLatency, unlike every control that moves a
        signal path. Anything added here that did reach the graph would make a
        meter a mixing control, which is the one thing it must not be.

        Insert 0 is refused, for the reason resolve gives: the master has no
        input stage to read and takes no live input, so two of the three
        positions would be readings of a strip that does not exist there. The
        refusal is here rather than left to resolve so that the stored value
        and the live one cannot disagree, which would show as a menu with a
        tick beside a position the meter is not using. */
    void setInsertMeterPoint (int insert, MeterTap::Point point) noexcept;
    MeterTap::Point getInsertMeterPoint (int insert) const noexcept;

    /** The position actually being metered, which is not always the one above:
        while a strip is hearing its live input the meter follows the input
        whatever was chosen. See resolve in MeterTap.h for the references.

        Published by the audio thread once per block, so the strip can say
        which position is live rather than only which was picked. A meter
        reading somewhere other than where its control says is a meter
        somebody will stop trusting. */
    MeterTap::Point getInsertMeterPointInUse (int insert) const noexcept;

    /** Puts one strip's meter back to nothing: the bar, the held peak, the
        part run of samples over the threshold and the latched over.

        ONE GESTURE CLEARS ALL OF IT, which is a decision and not a
        simplification. Ardour has two clears and the shorter one is a trap:
        a left click on its meter calls clear_meters(false), which drops the
        held peak and leaves the red indicator lit, so the gesture that reads
        as "clear this meter" does half the job and the other half is a
        different click somewhere else. The meter here is ten pixels wide and
        has no room for two gestures, so it has one and it takes everything.

        Asynchronous, and the declaration says so because the caller can see
        it: this sets a flag and whichever thread is mixing clears the state
        between blocks. See InsertControls::meterClearRequested for why it
        cannot be done the other way round.

        HOW LONG THAT TAKES, stated honestly rather than as one buffer. While
        audio is flowing it is one block, which at any usable buffer size is
        less than a frame. It is longer whenever nothing is consuming the flag:
        the message thread holding the graph lock to load a plugin or recompute
        the compensation makes the mixer block skip, and a closed audio device
        means no block runs at all, so a meter clicked after closing the device
        in Preferences keeps its reading until a device opens again. The clear
        is never lost, which is the half that matters: a store of true against
        an exchange of false cannot drop in either interleaving. An earlier
        version of this paragraph claimed the one buffer bound unconditionally,
        and an audit found the closed device case behind it.

        NOT CALLED BY THE TRANSPORT. Whether a held peak resets when playback
        starts the references disagree about, two of seven doing it, and the
        majority is followed. For the over there is no disagreement at all:
        nothing resets a clip or over indicator on transport, and one that
        cleared itself when you pressed play could not do its one job, which
        is to still be lit when you come back to look at it. */
    void clearInsertMeter (int insert) noexcept;

    /** Every strip's meter at once, which is the modifier click. Pro Tools,
        Ardour and Reaper all offer the same pair of gestures. */
    void clearAllInsertMeters() noexcept;

    /** Both controls of one strip as the audio thread reads them, which is also
        what the save path writes and what the test asks about. */
    StripInput::Stage insertInputStage (int insert) const noexcept;

    bool isMuted (int insert) const noexcept
    {
        return juce::isPositiveAndBelow (insert, kNumInserts)
            && controls[(size_t) insert].mute.load();
    }

    bool isSoloed (int insert) const noexcept
    {
        return juce::isPositiveAndBelow (insert, kNumInserts)
            && controls[(size_t) insert].solo.load();
    }

    bool isSoloIsolated (int insert) const noexcept
    {
        return juce::isPositiveAndBelow (insert, kNumInserts)
            && controls[(size_t) insert].soloIsolate.load();
    }

    /** Applies a click on a solo button, preference and modifier together.

        One entry point for both, following Ardour, where a plain click under
        its exclusive-solo preference and a modified click without it reach
        the same code. The rule itself is in SoloGraph::gestureFor and is
        tested; this is the part that needs the engine. */
    void applySoloGesture (int insert, bool modifierHeld);

    /** Clears every solo. What the indicator's click does, and what a
        modified click on an already soloed strip does. */
    void clearAllSolos();

    /** Whether anything at all is soloed, which is what lights the indicator.
        Published rather than derived so the interface can read it sixty times
        a second without touching the graph lock, which during a bounce is
        held for the whole render. */
    bool isAnySoloed() const noexcept { return anySoloed.load(); }

    /** Audible because of somebody else's solo rather than its own, and
        silent only because something else is soloed. Both are needed by the
        strip and neither can be worked out from one insert's own flags:
        Ardour's solo button has three states and draws the mute button
        outlined on the second of these, and without them soloing a vocal
        lights nothing on the reverb bus and there is no way to tell why the
        reverb is still heard. */
    bool isSoloedByOthers (int insert) const noexcept
    {
        return juce::isPositiveAndBelow (insert, kNumInserts)
            && soloedByOthers[(size_t) insert].load();
    }

    bool isMutedByOthersSoloing (int insert) const noexcept
    {
        return juce::isPositiveAndBelow (insert, kNumInserts)
            && mutedByOthersSoloing[(size_t) insert].load();
    }

    /** The three settings that change what the arithmetic answers rather than
        what the user asked for. Application preferences, as they are in
        Ardour, so they arrive from Prefs rather than from a project. */
    void setSoloSettings (float soloMuteGain, bool soloOverridesMute, bool exclusive);

    void setFx (int insert, int slot, std::unique_ptr<juce::AudioPluginInstance>);

    /** Carries out a move worked out by `FxMove.h`: an effect to another slot
        in its own insert's rack, or to another insert's.

        The instance itself changes hands rather than being recreated, which is
        the whole reason this exists. Its settings, its open editor window and
        the parameter pointers automation writes through all survive a move,
        where the only way to reorder before this was to remove the effect and
        load it again, and loading it again gave back a plugin at its defaults.

        **The plan is made by the caller and not in here, and that is
        deliberate.** A slot can hold something this engine has no instance for:
        a plugin that is not installed on this computer leaves its saved state
        in `Project::missingFx` and nothing in `insertSlots`. As far as the
        project, the rack display and the file are concerned that slot is
        occupied, so a move has to shift it like any other, and only the caller
        can see it. Two views of which slots are full would be two plans, and a
        plan that disagreed with the one that was applied is an automation lane
        pointing at the wrong plugin.

        **And the caller owes the project the remap, and the engine the new
        arrangement.** `FxMove::remap` says where every `(insert, slot)` address
        went, and an automation curve and the missing plugin table both address
        a slot that way. Rewriting them is not enough on its own: this engine
        runs automation off a `Snapshot` holding copies of those addresses, so
        the move is only finished once the arrangement has been pushed again.
        `MixerComponent::moveFx` is the one caller and does all three.

        @returns false when nothing was done: a plan that was refused, an index
                 out of range, a plan that does not fit the rack this engine can
                 see, or a recorder running. Moving a plugin mid take is the one
                 restriction Avid documents on this gesture ("Plug-ins cannot be
                 moved or duplicated during recording"), and it protects what
                 `RecordAlign.h` latches its figure to protect: a compensation
                 figure that moved partway through a capture would put a join in
                 the middle of somebody's performance. True means the move
                 happened in full; there is no half of it to undo.
    */
    bool applyFxMove (const FxMove::Plan& plan, int fromInsert, int toInsert);

    /** Carries out a duplicate worked out by `FxMove::copyTo`: a second
        instance of an effect, carrying its settings, placed in a slot of its
        own insert's rack or of another's.

        **The instance arrives already made, and that is not an arbitrary
        split.** Instantiating a plugin reads a file, runs the plugin's own
        startup and allocates, and none of that may happen with the graph lock
        held, because the audio thread only ever *tries* that lock and every
        moment it is held is a block that can be dropped. So the caller makes
        the copy, hands its settings over, and this function does the part that
        has to be atomic: the shifts, the placement, and the recount. The
        engine still prepares it, for the sample rate and block size it is
        about to be played at, because that is this object's business and not
        the interface's.

        `bypassed` and `dryBlend` are the original's, which the caller reads
        before asking. **They travel with a duplicate for the same reason they
        travel with a move**, which `applyFxMove` states: they belong to the
        effect rather than to the slot it is sitting in. A duplicate of a
        saturator blended to a fifth that arrived at the whole of its processed
        signal would not be a duplicate of what was heard, and a duplicate of a
        bypassed effect that arrived switched on would change the sound of a
        chain nobody asked to change.

        What does NOT travel is the automation, and `FxMove.h` carries both the
        sources and the reason. The addresses of everything the duplicate
        displaced do travel, and that is the caller's half, exactly as it is
        for a move.

        @returns false when nothing was done: a plan that was refused or is not
                 a copy, an index out of range, no instance to place, a plan
                 that does not fit the rack this engine can see, or a recorder
                 running. Avid documents the last one for this gesture in the
                 same breath as for the move ("Plug-ins cannot be moved or
                 duplicated during recording") and it is a separate entry point,
                 so it carries its own guard. True means the duplicate is in and
                 playing; there is no half of it to undo.
    */
    bool applyFxCopy (const FxMove::Plan& plan, int fromInsert, int toInsert,
                      std::unique_ptr<juce::AudioPluginInstance> duplicate,
                      bool bypassed, float dryBlend);

    /** The occupancy of one insert's rack as this engine sees it, which is the
        plugins it actually holds. A caller that also knows about slots whose
        plugin is missing from this computer has to add those: see
        `applyFxMove`. Read without the graph lock, as `getFx` is, because the
        message thread is the only one that ever loads or moves an effect. */
    FxMove::Rack fxRack (int insert) const noexcept;

    /** Bypassing changes how long that insert's path is, so it goes through
        here rather than the atomic directly: delay compensation is recomputed
        straight afterwards. */
    void setFxBypass (int insert, int slot, bool shouldBypass);

    /** How much of a slot's unprocessed signal is blended back into it, where
        nothing is the whole of the processed signal.

        No graph update of any kind, and that is the point rather than a
        saving: a slot is latent whenever its plugin is unbypassed, at every
        position of this control, because the dry leg inside it is delayed to
        match. Anything else would recompute the whole compensation graph while
        somebody rides the control, and `LatencyGraph::Insert::fxLatency` is
        one integer that cannot express a slot with two arrival times on one
        output anyway. Bypass is the control that removes a latency; this one
        is not. See SlotMix.h. */
    void setFxDry (int insert, int slot, float dry) noexcept;

    /** What is stored, which is the dry proportion. `SlotMix::mixFromDry`
        turns it into the figure the control shows. */
    float getFxDry (int insert, int slot) const noexcept;

    /** Routes a portion of one insert into another. A send may only feed a
        higher numbered insert; anything else is treated as off. */
    void setSend (int insert, int sendIndex, int destination, float level);

    /** Where a send's copy is taken from. See SendTap.h.

        Unlike setSend this does **not** recompute the compensation graph, and
        that is the finding rather than an omission. A post FX pre fader tap and
        a post fader tap sit at the same point in the latency chain, because the
        only thing between them is one gain multiply, so no figure moves.
        Ardour reaches the same answer by accumulating from the send's real
        position (Route::update_signal_latency), and SendTap.h has the
        derivation and says which tap would break it. */
    void setSendTap (int insert, int sendIndex, SendTap::Tap tap) noexcept;

    /** Where a send sits in the stereo field, and whether it follows the strip.

        Neither of these recomputes the compensation graph, and that is the
        finding rather than an omission: a pair of gains is instantaneous. See
        SendPan.h, which confirms it negatively from the one reference that can
        be read, Ardour, where nothing in the whole panner family mentions
        latency and a send's own figure depends only on its delay lines. */
    void setSendPan (int insert, int sendIndex, float position) noexcept;
    void setSendPanOwn (int insert, int sendIndex, bool ownPanner) noexcept;

    /** Whether a send delivers, without disturbing what it would deliver.

        **This does not recompute the compensation graph, and that is a
        decision rather than an omission.** Ardour goes the other way: an
        inactive send reports no latency (`send.cc:151-161`), an inactive
        processor is left out of the route's latency sum (`route.cc:4849-4852`,
        with Ardour's own `// XXX` sitting on that line), and the toggle is
        wired straight to `Session::queue_latency_recompute`
        (`route.cc:3612`). What that moves is not the destination, which hands
        each feeding send its own alignment and so does not care whether a feed
        is on (`internal_return.cc:72-80`), but the sending route's own dry
        path, by the thru delay the send was holding.

        The switch here is a gain, so making it a topology change as well buys
        nothing audible and costs a realignment of this insert's dry path on
        every click of the button. So the switch is deliberately kept away from
        the one thing `LatencyGraph` reads, which is `sendTo`, and
        `updateLatency` is not called. See SendEnable.h. */
    void setSendEnabled (int insert, int sendIndex, bool enabled) noexcept;

    bool isSendEnabled (int insert, int sendIndex) const noexcept
    {
        if (! juce::isPositiveAndBelow (insert, kNumInserts)
            || ! juce::isPositiveAndBelow (sendIndex, kNumSends))
            return SendEnable::defaultEnabled;

        // The one place the stored sense is turned back into the control's,
        // which is why the storage can be the way round the value initialiser
        // needs without anything above this line having to know.
        return ! controls[(size_t) insert].sendOff[(size_t) sendIndex].load();
    }

    SendPan::Control getSendPan (int insert, int sendIndex) const noexcept
    {
        if (! juce::isPositiveAndBelow (insert, kNumInserts)
            || ! juce::isPositiveAndBelow (sendIndex, kNumSends))
            return {};

        const auto& ctl = controls[(size_t) insert];

        return { (double) ctl.sendPan[(size_t) sendIndex].load(),
                 ctl.sendPanOwn[(size_t) sendIndex].load() };
    }

    SendTap::Tap getSendTap (int insert, int sendIndex) const noexcept
    {
        if (! juce::isPositiveAndBelow (insert, kNumInserts)
            || ! juce::isPositiveAndBelow (sendIndex, kNumSends))
            return SendTap::defaultTap;

        return controls[(size_t) insert].sendTap[(size_t) sendIndex].load();
    }

    /** Whether a mute, or somebody else's solo, reaches an insert's pre fader
        sends. One setting for the project, and the reasoning for that and for
        its default is at SoloGraph::Settings::muteAffectsPreFaderSends. */
    void setMuteAffectsPreFaderSends (bool shouldAffect);

    bool getMuteAffectsPreFaderSends() const noexcept { return muteAffectsPreFaderSends.load(); }
    juce::AudioPluginInstance* getFx (int insert, int slot) const noexcept;

    /** Forgets what automation last wrote to an effect's parameters, so that
        every curve aiming at it writes again on the next block.

        Called after something outside the studio has moved a plugin's
        parameters underneath it, which today means one thing: a preset being
        loaded into it. Without this the change is silent and it is the worst
        kind of silent, because nothing errors and the plugin sounds right.

        `applyCurve` skips a write when the curve is within 1.0e-4 of what it
        wrote last block, which is what keeps a lane sitting still from writing
        the same value sixty times a second. A preset moves the parameter
        without moving that record, so a lane parked on a value it has already
        written stops driving the parameter altogether: the preset's value
        stays, the lane is still drawn on screen, and the two disagree until
        the curve happens to move more than 1.0e-4 away. Resetting to the same
        sentinel `setFx` uses makes the next block write unconditionally, and
        an automated parameter then goes back to its lane, which is what every
        reference does with a preset loaded under a curve.

        NOTHING IS DONE ABOUT MODULATION HERE BECAUSE THERE IS NOTHING TO DO.
        An earlier version of this said modulation heals itself on the next
        block, which is true of `applyModulation` and beside the point: it
        iterates `channelSlots` only and matches only
        `AutoTargetKind::channelParam`, and `FxSlot` carries no modulation
        members at all, so no modulator can reach an insert effect's parameters.
        The day one can, this comment is wrong and the reset belongs here.
        Corrected after an audit, and left stated rather than deleted, because a
        comment reasoning correctly about a mechanism that does not run is how
        the next person deletes the part that does.

        Under the graph lock because the audio thread is what reads this, and
        holding it for a fill of an existing vector allocates nothing, which is
        the rule that lock is kept under. */
    void forgetAutomationFor (int insert, int slot) noexcept;

    template <typename Fn> void forEachPlugin (Fn&& fn) const
    {
        for (auto& c : channelSlots) if (c.plugin) fn (*c.plugin);
        for (auto& i : insertSlots) for (auto& f : i.fx) if (f.plugin) fn (*f.plugin);
    }

    // ---- arrangement snapshot for the audio thread ----
    struct AudioClipRT
    {
        const SampleData* data = nullptr;
        int    insert = 1;
        double start = 0.0;         // beats
        double readOffset = 0.0;    // seconds into data
        double playLength = 0.0;    // output seconds
        double rate = 1.0;          // data seconds per output second
        float  gain = 1.0f;

        // A warped clip reads along a piecewise line instead of at one rate.
        // These index Snapshot::warp rather than pointing into it, so that
        // building the snapshot cannot leave a dangling pointer behind. Zero
        // segments means the single `rate` above governs the whole clip, which
        // is the case for every clip that is not warped and for every warped
        // one whose stretched copy has finished rendering.
        int warpFirst = 0, warpCount = 0;

        // The equal-power ramps at the two ends of a comp span, in absolute
        // beats. One take folder becomes one of these per comped stretch, so
        // the comp costs the render loop a gain shape and nothing else, and
        // the export path inherits it without a second implementation. Empty
        // windows, which is every clip that is not comped, cost two
        // comparisons per sample. See CompModel.h.
        CompFade fade;

        // The clip's own two edges, in absolute beats. One clip becomes one of
        // these per comped stretch, and every stretch carries the same window,
        // so the folder's outer edges fade while the crossfades at its
        // internal joins are left to `fade` above and the two multiply rather
        // than fight. A stretch wholly inside the clip is outside both ramps
        // and costs two comparisons per sample. See ClipFade.h.
        ClipFade::Window edgeFade;
    };
    struct NoteRT  { double on = 0.0, off = 0.0; int note = 60; juce::uint8 velocity = 100; };
    struct LaneRT
    {
        int paramIndex = 0;
        AutoLane lane;              // points in absolute beats
    };
    struct MidiClipRT
    {
        int    channel = 0;
        double start = 0.0, end = 0.0;
        std::vector<NoteRT> notes;
        std::vector<LaneRT> lanes;
    };
    // A curve that sits on the playlist in its own right, rather than inside a
    // pattern. Points are in absolute beats, as the lanes above are, so the
    // audio thread never has to know where the clip starts.
    struct AutoCurveRT
    {
        AutoTarget target;
        double start = 0.0, end = 0.0;         // the span of arrangement it governs
        std::vector<AutoCurvePoint> points;
    };
    struct Snapshot
    {
        std::vector<AudioClipRT> audio;
        std::vector<MidiClipRT>  midi;
        std::vector<AutoCurveRT> automation;   // playlist automation clips
        std::vector<Modulator>   modulators;   // copied whole; they are small
        std::vector<WarpSegment> warp;         // every warped clip's segments, end to end
        double songEnd = 0.0;
    };
    void setSnapshot (Snapshot&&);

    // ---- loop range ----
    // The span the transport repeats over. An empty range means none is set,
    // and playback then loops at the end of the last clip as it always has.
    // Unlike that one, this range loops while recording too: recording round
    // a loop is the whole point of setting one.
    void setLoopRange (double start, double end) noexcept
    {
        loopRangeStart.store (start);
        loopRangeEnd.store (end);
    }
    void clearLoopRange() noexcept { setLoopRange (0.0, 0.0); }
    bool hasLoopRange() const noexcept { return loopRangeEnd.load() - loopRangeStart.load() >= kMinLoopBeats; }

    /** How many times the transport has come back round since recording
        started. The recorder splits its audio on these, which is what turns
        one continuous pass of the input into one take per time round. */
    int getLoopPassCount() const noexcept { return recorder.passCount(); }

    // ---- browser preview ----
    void preview (std::shared_ptr<SampleData> sample);
    void stopPreview() { preview (nullptr); }

    // ---- recording ----
    // Records either the interface input (-1) or an instrument channel's own
    // output, which is the only way to capture plugins you play with the mouse.
    void setRecordSource (int channel) noexcept { recordSource.store (channel); }

    // ---- input monitoring ----
    // Hearing the input through the studio's own effects while playing. The
    // monitor path deliberately skips delay compensation: it exists for the
    // performer's ears, and every sample of delay there is felt directly.
    // Lining the take up with the arrangement is the recorder's job, and it
    // already does it.
    // The choice itself lives in MonitorRule.h, with the rest of the
    // decision, and is aliased back to its old name here. One enum rather
    // than two: a second copy of these three values would be a parallel
    // representation of the same idea, and the transport bar casts a combo
    // box id to it, so the values cannot move anyway.
    using Monitor = MonitorRule::Choice;

    /** Both of these change which insert skips delay compensation, so both
        have to recompute the latency graph rather than only store a value. */
    void setMonitorMode (Monitor m);
    Monitor getMonitorMode() const noexcept    { return monitorMode.load(); }

    /** What `armed` means while the transport is moving.

        A project setting, which is where Ardour keeps its own
        (`session_configuration_vars.inc.h:38`), and the reasons for each rule
        and for the default are all in MonitorRule.h.

        Deliberately **not** a reason to recompute the latency graph, and that
        is a finding rather than an omission. The compensation exemption is
        already not conditioned on the arm or the recorder, which is what
        makes every rule in there free of it. MonitorRule.h carries the
        derivation. */
    void setMonitorRule (MonitorRule::Rule r) noexcept { monitorRule.store (r); }
    MonitorRule::Rule getMonitorRule() const noexcept  { return monitorRule.load(); }

    /** The control room: what the speakers do with the mix, which is not the
        mix.

        The one thing in this engine that is deliberately on the playback path
        and not on the export path, and the exception is written here as well
        as at the one place it is applied, because CLAUDE.md's rule is that
        anything added to playback and not to the export makes a bounce sound
        different from what was heard. That rule is about the mixing loop.
        This is not in the mixing loop: it is after the master, after the
        preview and after the click, on the way to the speakers, and it is the
        definition of a control room section that it reaches the speaker feed
        and nothing else. Every reference confirms the shape: in Ardour the
        monitor section is a separate route and
        `Session::add_monitor_section` disconnects the master's output ports
        from the hardware to put it in between, while the export builds its
        channels from those same master output ports
        (`export_profile_manager.cc:566-580`) and so cannot see it. PreSonus
        states it for the hardware in the form easiest to test against, twice
        in the Monitor Station V2 manual: "the Mono button has no effect on
        the Main L/R Line Outputs".

        So `renderOffline` does not call this and must not, the loudness and
        true peak measurement is taken before it, and no recorder is anywhere
        near it.

        Read and written on the message thread, which is the only writer.
        A caller that wants to change one thing reads the state, changes it
        and sets it back, so there is one source of truth for it rather than
        a copy on the strip and a copy in the engine that can disagree. */
    void setControlRoom (ControlRoom::State s) noexcept;
    ControlRoom::State getControlRoom() const noexcept;

    /** How many speaker legs the open device gave the control room.

        The strip needs it, because three of the six controls have nothing to
        act on with one leg and the words on the strip have to be true of what
        is actually applied rather than of what was pressed. See
        `ControlRoom::asHeard`, which is where that reduction lives so that
        the arithmetic and the words cannot disagree about it. */
    int getControlRoomLegs() const noexcept { return controlRoomLegs.load(); }

    void setMonitorGain (float g) noexcept     { monitorGain.store (juce::jlimit (0.0f, 2.0f, g)); }
    float getMonitorGain() const noexcept      { return monitorGain.load(); }

    /** Which device input feeds a mixer insert, or nothing.

        One input per insert, which is how every studio that does this models
        it, and it is what makes recording several players at once possible:
        a microphone on insert 1, a guitar on insert 2, each with its own
        strip, its own effects and its own take.

        Packed into one atomic per insert so the audio thread reads each in a
        single go. Changing one needs a graph update, because an insert
        carrying a live input is exempt from delay compensation and one that
        has stopped carrying it is not. */
    void setInsertInput (int insertIndex, InputSource::Assignment assignment);

    InputSource::Assignment getInsertInput (int insertIndex) const noexcept
    {
        if (! juce::isPositiveAndBelow (insertIndex, kNumInserts))
            return {};

        return InputSource::assignmentFromStored (insertInput[(size_t) insertIndex].load());
    }

    /** This insert's own monitoring answer, which outranks everything else.

        Set from the strip rather than the toolbar, because it is the one
        monitoring decision that is about one strip. MonitorRule.h has the
        references for each value and the argument for there being three.

        **This does recompute the latency graph, and that is the opposite of
        `setMonitorRule` above.** The difference is not a matter of degree. A
        rule is a function of the transport and the arm, which the graph
        deliberately refuses to depend on, so a rule cannot move it. An
        override is per insert state that changes on the message thread and
        changes whether a live input can be heard at all, which makes it
        exactly like `setMonitorMode`.

        Both directions of it matter and only one is a saving. An insert
        forced on while the project wide choice is off has to become exempt,
        or the player hears themselves through the whole compensation delay,
        which is the state the exemption exists to prevent. An insert forced
        never can have its compensation back, because the exemption is
        otherwise granted for having an input wired at all.

        Insert 0 is refused, the way the input and the input stage are: the
        master takes no input, so there is nothing on it to monitor. */
    void setInsertMonitorOverride (int insertIndex, MonitorRule::Override o);

    MonitorRule::Override getInsertMonitorOverride (int insertIndex) const noexcept
    {
        if (! juce::isPositiveAndBelow (insertIndex, kNumInserts))
            return MonitorRule::defaultOverride;

        return insertMonitorOverride[(size_t) insertIndex].load();
    }

    /** Whether this insert's own arrangement is heard underneath its live
        input while that input is being monitored.

        The other half of monitoring, and until this existed the engine had
        only one answer: the input was added and the clips went on playing. So
        punching in meant hearing the previous take and the player at once.
        MonitorRule.h has the five references, which disagree, and why the
        default is the one that changes nothing.

        No `updateLatency` here, unlike `setInsertMonitorOverride` next door,
        and the reason is structural rather than a reading of the current
        table: the compensation exemption is about whether an **input** can be
        heard, and this setting cannot change that. `MonitorRule::playbackAudible`
        reads `inputAudible` and never the reverse, so nothing the graph asks
        can depend on it.

        Insert 0 is refused, the way the input, the input stage and the
        override are: the master takes no input, so there is never a monitored
        input on it for an arrangement to be gated under. */
    void setInsertMonitorMedia (int insertIndex, MonitorRule::Media media);

    MonitorRule::Media getInsertMonitorMedia (int insertIndex) const noexcept
    {
        if (! juce::isPositiveAndBelow (insertIndex, kNumInserts))
            return MonitorRule::defaultMedia;

        return insertMonitorMedia[(size_t) insertIndex].load();
    }

    /** Whether this insert's input is captured when recording starts.

        Image-Line's manual for FL Studio describes selecting an input as auto
        arming the track, and the reason is sound: wiring a socket to a strip
        and then not recording it is almost never what somebody meant. The
        caller does that; the engine only stores it. */
    void setInsertArmed (int insertIndex, bool armed);

    bool isInsertArmed (int insertIndex) const noexcept
    {
        return juce::isPositiveAndBelow (insertIndex, kNumInserts)
            && insertArmed[(size_t) insertIndex].load();
    }

    /** How many inserts have an input wired to them at all, armed or not. */
    int countWiredInputs() const noexcept
    {
        int wired = 0;

        for (int i = 1; i < kNumInserts; ++i)
            if (InputSource::assignmentFromStored (insertInput[(size_t) i].load()).assigned)
                ++wired;

        return wired;
    }

    /** How many inserts would record if the button were pressed now. */
    int countArmedInputs() const noexcept
    {
        int armed = 0;

        for (int i = 1; i < kNumInserts; ++i)
            if (insertArmed[(size_t) i].load()
                && InputSource::assignmentFromStored (insertInput[(size_t) i].load()).assigned)
                ++armed;

        return armed;
    }

    //=========================================================================
    // The tuner's tap on the input.
    //
    // One channel copied into a ring while the tuner is open, and nothing at
    // all while it is closed. The estimator itself costs about nine
    // milliseconds a reading, so it runs on whatever thread drives the tuner's
    // display and never here: all the audio thread does is hand the samples
    // over.

    /** Starts and stops the copy. Off whenever the tuner is not on screen,
        because a ring nobody reads is work for nothing. */
    void setTunerListening (bool shouldListen) noexcept { tunerListening.store (shouldListen); }
    bool isTunerListening() const noexcept              { return tunerListening.load(); }

    /** Which input the tuner reads.

        Unassigned is the default and does not mean input 1: it means follow
        the mixer, reading whatever the lowest numbered insert has wired. So
        somebody who has already put a guitar on a strip opens the tuner and it
        is listening to the guitar without being told. An explicit assignment
        overrides that, for the case where the thing being tuned is not the
        thing on the lowest strip.

        Stored by the same packing the inserts use, so nothing wired reads as
        zero. */
    void setTunerSource (InputSource::Assignment assignment) noexcept
    {
        tunerSource.store (InputSource::assignmentToStored (assignment));
    }

    InputSource::Assignment getTunerSource() const noexcept
    {
        return InputSource::assignmentFromStored (tunerSource.load());
    }

    /** Which device input channel the last block read while the tuner was
        listening, or -1 for none.

        Only written inside that test, so while the tuner is closed it keeps
        whatever it last saw rather than returning to -1. Nothing reads it
        then, and keeping it true in a state nobody observes would mean a store
        in the device callback on every block for the rest of the session.

        The display needs this rather than the assignment above: following the
        mixer means the answer depends on how the mixer is wired, and a choice
        that points past the end of a smaller device resolves to something
        else. Showing what was resolved is what stops the readout quietly
        meaning a different socket from the one it names. */
    int getTunerInputChannel() const noexcept { return tunerChannel.load(); }

    /** Where the tap puts the samples. Written by the audio thread, read by
        the tuner's analysis. */
    Tuner::InputRing& tunerInput() noexcept { return tunerRing; }

    //=========================================================================
    // The spectrum analyser's tap on the master.
    //
    // Two rings, one per leg, written from `measureMix`, which is where the
    // loudness and the true peak are already measured. So this reads THE MIX
    // AND NOT THE SPEAKER FEED. The control room's fold, dim, cuts and
    // polarity inversions are applied later and on the way out only, and a
    // display that says what the mix measures must not see them: pressing Mono
    // to check a fold must not change the spectrum of the thing being checked.
    // ControlRoom.h carries that contract and this is one of the places it has
    // to hold.
    //
    // The transform costs milliseconds, so it runs on whatever thread drives
    // the display. All the audio thread does here is copy.

    /** Starts and stops the copy. Off whenever the display is not on screen,
        because a ring nobody reads is work for nothing.

        Turning it on also marks everything already in the ring as stale, which
        matters more than it sounds. The ring's counter is cumulative and is
        never reset, so a read taken the moment the display comes back would
        succeed and hand over whatever was playing when it was last closed.
        The analyser seeds its ballistics on the first frame it is given, so
        that would be drawn at full confidence: ten minutes of silence on the
        output and a loud spectrum on screen until a whole window of fresh
        audio had arrived. */
    void setSpectrumListening (bool shouldListen) noexcept;
    bool isSpectrumListening() const noexcept { return spectrumListening.load(); }

    /** The most recent frame of the mix, newest last, one vector per leg.

        Both must already be sized to the frame wanted and both must be the
        same size.

        The two legs really are one frame, because the ring holds them
        interleaved and this takes one snapshot of it. That is the reason for
        the interleaving: with a ring each, a block arriving between the two
        reads leaves the legs a whole block apart, and the engine's own bound
        on a block is 8192 samples, which is four times the shortest frame this
        display asks for. So the two could have described entirely disjoint
        stretches of audio while a comment said they were one frame.

        Returns false if there is not that much FRESH audio yet, meaning
        written since the display was last turned on, or if the writer overtook
        the copy. On false the vectors must not be used, which is the contract
        `Tuner::InputRing::readLatest` states for its own destination.
    */
    bool readSpectrumFrame (std::vector<float>& left, std::vector<float>& right);

    /** The names the device gives its active inputs, in the order the audio
        callback hands them over.

        Only the enabled ones, because that is what the callback contains: the
        backends pack the array densely over active channels, so "the first
        input" means the first enabled one, which is not the first socket if
        somebody has unticked a channel. Showing these is what stops the menu
        quietly meaning something other than the label on the hardware. */
    juce::StringArray getActiveInputChannelNames() const
    {
        juce::StringArray names;

        if (auto* device = deviceManager.getCurrentAudioDevice())
        {
            const auto all    = device->getInputChannelNames();
            const auto active = device->getActiveInputChannels();

            for (int i = 0; i < all.size(); ++i)
                if (active[i])
                    names.add (all[i]);
        }

        return names;
    }

    /** How many inputs the open device actually has, for building the menu.
        Zero when nothing is open. */
    int getInputChannelCount() const
    {
        if (auto* device = deviceManager.getCurrentAudioDevice())
            return device->getActiveInputChannels().countNumberOfSetBits();

        return 0;
    }

    /** True while input is actually being passed through, so the interface can
        show it and warn about feedback. */
    bool isMonitoring() const noexcept         { return monitoring.load(); }
    int  getRecordSource() const noexcept       { return recordSource.load(); }
    /** What one insert captured. */
    struct CapturedInput
    {
        int insert = 0;
        std::vector<Recorder::Take> passes;
    };

    /** Starts the instrument recorder, or one recorder for every armed insert
        that has an input, which is how several players are recorded at once.

        Image-Line's manual puts it plainly for FL Studio: "It's possible to,
        simultaneously, record the full number of audio inputs on your audio
        device." That is the capability, and a studio without it cannot record
        a band. */
    void startAudioRecording();

    /** Every armed insert's passes, keyed by the insert they came from, so
        each lands on its own playlist track. Empty for an instrument
        recording, which comes back through stopInstrumentRecording. */
    std::vector<CapturedInput> stopAudioRecording();

    std::vector<Recorder::Take> stopInstrumentRecording() { return recorder.end(); }

    bool isRecordingAudio() const noexcept;

    void startMidiRecording (int channel);
    void stopMidiRecording()                           { midiRecording.store (false); }
    bool isRecordingMidi() const noexcept              { return midiRecording.load(); }
    int  getMidiRecordChannel() const noexcept         { return midiRecordChannel.load(); }
    double getMidiRecordStartBeat() const noexcept     { return midiRecordStart.load(); }
    // How many MIDI messages the recorded plugin sent back to us
    int  getPluginMidiCaptured() const noexcept        { return pluginMidiCaptured.load(); }

    struct RecordedMidi  { double beat = 0.0; juce::uint8 bytes[3] {}; int size = 0; };
    struct RecordedParam { double beat = 0.0; int index = 0; float value = 0.0f; };
    void drainRecordedMidi (std::vector<RecordedMidi>& out);
    void drainRecordedParams (std::vector<RecordedParam>& out);
    void pushRecordedParam (int index, float value);   // any thread

    // ---- offline export ----
    // Renders the arrangement faster than real time. The live audio goes quiet
    // while this runs. sink is called per block with -1 for the master mix, or
    // the insert number for a stem.
    using RenderSink = std::function<void (int insertOrMaster, const float* const* data, int numSamples)>;
    bool renderOffline (double fromBeat, double toBeat, double tailSeconds,
                        const std::vector<int>& stemInserts,
                        const RenderSink& sink,
                        const std::function<bool (double)>& progress);
    bool isRenderingOffline() const noexcept { return offlineActive.load(); }

    // ---- AudioIODeviceCallback ----
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    // Plugins with their own sequencers (drum machines, arpeggiators, loop
    // players) follow this, so it reports everything a host normally would.
    struct PlayHead : public juce::AudioPlayHead
    {
        double bpm = 128.0, ppq = 0.0, seconds = 0.0;
        juce::int64 samples = 0;
        bool playing = false, recording = false, looping = false;
        double loopStart = 0.0, loopEnd = 0.0;
        Meter::Signature signature = Meter::kDefault;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);

            // A default constructed juce::AudioPlayHead::TimeSignature is not
            // "unknown": its members are 4 and 4, so handing one over was a
            // positive assertion that the project is in 4/4. It has to carry
            // the real numbers.
            juce::AudioPlayHead::TimeSignature timeSignature;
            timeSignature.numerator   = signature.numerator;
            timeSignature.denominator = signature.denominator;
            info.setTimeSignature (timeSignature);

            info.setPpqPosition (ppq);

            // The bar start, which an arpeggiator or a bar synced loop player
            // reads. JUCE only raises VST 3's kBarPositionValid when this is
            // actually set, so leaving it out means every such plugin gets no
            // bar position at all and says nothing about it.
            const double bar = Meter::barLengthQuarters (signature);
            info.setPpqPositionOfLastBarStart (std::floor (ppq / bar) * bar);
            info.setTimeInSamples (samples);
            info.setTimeInSeconds (seconds);
            info.setIsPlaying (playing);
            info.setIsRecording (recording);
            info.setIsLooping (looping);
            if (looping)
                info.setLoopPoints (juce::AudioPlayHead::LoopPoints { loopStart, loopEnd });
            return info;
        }
    };

    struct FxSlot
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::AudioBuffer<float> scratch;
        int channels = 2;

        // The unprocessed copy this slot blends back in, and the delay that
        // makes it the same moment of the performance as what the plugin gave
        // back. Both live with the plugin rather than with the slot number, so
        // applyFxMove carries them along when an effect is dragged elsewhere.
        //
        // The delay is the plugin's own reported latency, set in
        // updateLatency, and it is the same integer delay every compensated
        // path in the mixer already runs through. Why a fractional one would
        // be worse, and what the comb sounds like without it, are in SlotMix.h.
        juce::AudioBuffer<float> dry;
        LatencyDelay   dryAlign;
        GainRamp::Ramp dryRamp;

        // What automation last wrote to each of this effect's parameters, so
        // that a curve sitting still does not write the same value every
        // block. The instrument channels keep the same thing in lastAuto.
        std::vector<float> lastAuto;
    };
    struct InsertSlot
    {
        std::array<FxSlot, kNumFxSlots> fx;
        juce::AudioBuffer<float> buffer;
        juce::AudioBuffer<float> sendScratch;              // one send's copy, mid flight
        LatencyDelay align;                                // levels this insert against the others
        std::array<LatencyDelay, kNumSends> sendAlign;     // levels each send against its destination's other inputs

        // Audio thread only: where each send's level has got to, and which
        // destination that level is currently feeding. Here beside sendAlign
        // rather than on InsertControls because InsertControls is the control
        // surface the interface reads and writes, and a ramp is the audio
        // thread's own working state. One per gain that is applied, which is
        // the discipline Ardour keeps by holding _current_gain in the Amp and
        // nothing at all in the GainControl: the mixing loop and this loop
        // read the same atomics and must not share a ramp.
        //
        // sendActiveTo starts at zero, which is "off", so the first block
        // after a destination is chosen fades the send in from nothing rather
        // than switching it on at full level.
        std::array<GainRamp::Ramp, kNumSends> sendRamp {};
        std::array<int, kNumSends>            sendActiveTo {};

        // The input stage's two moving gains, one per channel, seeded at unity
        // by StripInput::Ramps rather than by this declaration: a pair default
        // constructed at zero would feed every strip up from silence the first
        // time the stage ran. Audio thread only, and here beside the send ramps
        // for the reason their own comment gives, which is that a ramp is the
        // audio thread's working state and InsertControls is the surface the
        // interface writes.
        StripInput::Ramps inputRamps;

        // How many more samples the send has to keep running after its level
        // has reached silence, so that sendAlign gives up what it is still
        // holding instead of having the tail of the fade cut off inside it.
        // Without this a send on a compensated path would fade out at this end
        // and stop at the other, which is the click the ramp exists to remove
        // appearing at a distance.
        std::array<int, kNumSends>            sendFlush {};

        // The post FX, pre fader copy of this insert, taken in processInsert
        // between the effect slots and the one multiply that applies the fader,
        // the pan and the cut. One buffer rather than one per send, because
        // every pre fader send on an insert is taken from the same point.
        //
        // Only filled when at least one of this insert's sends is asking for
        // it, so an insert with no pre fader send pays nothing, and preFaderReady
        // says whether it was: a send that finds it absent is treated exactly
        // as one that finds no sendScratch, which is the case routeSends
        // already reasons about.
        juce::AudioBuffer<float> preFaderScratch;
        bool                     preFaderReady = false;

        // The post fader, pre pan copy, which is what a send at the post fader
        // tap reads now that the pan is a stage of the send's own. Refused on
        // the same terms as the pre fader copy above: a block that finds no copy
        // sends nothing rather than reading a buffer this block did not fill.
        // SendPan::prePanCopyWanted is the question, and it is asked in
        // SendPan.h rather than spelled here because nothing in this file can
        // be compiled where it was written.
        //
        // It is NOT taken on the same terms, and the difference is worth
        // stating rather than inheriting from the sentence above. The pre fader
        // copy is wanted almost never, the pre fader tap not being the default.
        // This one is wanted by every post fader send, which IS the default, so
        // without a further test every insert would pay for it on every block of
        // every project whether anything sends or not. That test is the
        // destination, and processInsert makes it.
        juce::AudioBuffer<float> prePanScratch;
        bool                     prePanReady = false;

        // One pan ramp per side per send, travelling at the same step the
        // strip's own pan ramps use.
        //
        // That shared step is what makes a send that follows the strip follow
        // it sample for sample rather than merely arrive where it did: the two
        // ramps chase the same target and move by the same amount, so from the
        // same pair they produce the same sequence. Starting from the same pair
        // is the clause that has to be kept true, and it is not free: these
        // advance only on a block that reaches the pan stage, while the strip's
        // advance on every block. The settlePan in routeSends is what keeps it,
        // by latching these wherever the send feeds nothing, and an audit found
        // the fault by asking exactly where that clause was false.
        //
        // A lag would be inaudible and would quietly make a linked send
        // something other than what SendPan.h says it is, which is the half of
        // that claim no test without JUCE can see.
        //
        // Latched by prepare rather than here, because a Ramp's own default is
        // zero and zero is silence: a braced list that fell one short of
        // kNumSends would leave the new send's pan at nothing. prepare then
        // hands them to latchGainRamps, which puts them on their real target,
        // so the unity they are given first stands for no block of audio.
        std::array<GainRamp::Ramp, kNumSends> sendPanLeft {};
        std::array<GainRamp::Ramp, kNumSends> sendPanRight {};

        // The pan the departing tap was at, held for the length of a tap
        // crossfade the way sendFadeGain holds its level, and for the same
        // reason: each side of that blend has to be a resolved steady state,
        // and for a send following the strip the pan is part of that state and
        // differs between the two taps. Latched with the ramps by prepare, so
        // that a value initialised zero, which is silence, is never what a fade
        // reads.
        std::array<double, kNumSends> sendFadePanL {};
        std::array<double, kNumSends> sendFadePanR {};

        // The pair each send's pan stage is travelling toward, resolved once
        // per block by processInsert and obeyed by routeSends.
        //
        // Latched for exactly the reason the tap beside it is: the two
        // functions must not be able to disagree about one send inside one
        // block. It also has to be resolved where the strip's own pan pair is
        // known, since that is what a send following the strip is travelling
        // to, and that pair is a product of the same insertTargets call the
        // strip's own ramps are latched from. Value initialised is unity,
        // because PanLaw::Gains is, so a send whose insert has not run yet is
        // transparent rather than silent.
        std::array<PanLaw::Gains, kNumSends> sendPanLatched {};

        // Audio thread only. Latched once per block in processInsert and read
        // in routeSends, rather than both functions reading the atomic.
        //
        // That is not a cache. The two functions run at different points in the
        // same block, so reading the atomic twice lets a click on the control
        // land between them: processInsert would decide no pre fader copy was
        // needed and routeSends would then go looking for one, and what it
        // would find is whatever that buffer last held, which is this insert's
        // audio from an earlier block. A few milliseconds of the right strip at
        // the wrong time is not a sound anybody could diagnose. Latching is the
        // same discipline the pan law already gets for the same reason.
        //
        // sendActiveTap is which tap this send is currently being taken at, and
        // it has two jobs. It is what routeSends compares the latched tap
        // against to notice a change at all, and it is what processInsert reads
        // to keep the pre fader copy being taken for the one block in which
        // routeSends has not yet noticed. The second of those is load bearing
        // for the crossfade below: without it the block that starts a fade off
        // the pre fader tap would have nothing to fade away from.
        std::array<SendTap::Tap, kNumSends> sendTapLatched {};
        std::array<SendTap::Tap, kNumSends> sendActiveTap {};

        // The crossfade between the two taps, as a figure counting down from 1
        // to 0 while it runs, so that zero initialised means "not fading" and
        // a slot that has never been touched needs nothing done to it.
        //
        // It exists because a tap change is the one discontinuity in this mixer
        // where both signals are available at once: processInsert leaves the pre
        // fader copy beside the post fader buffer in the same block, so the two
        // can be mixed rather than one being cut off and the other faded in
        // from nothing.
        //
        // sendFadeFrom is the tap being left, and it is also what keeps the pre
        // fader copy being taken for the few milliseconds after a send has
        // moved off it.
        //
        // sendFadeGain is the gain the send was running at when it left, held
        // for the length of the fade rather than tracked. That is what makes
        // each side of the fade a resolved steady state and the answer a convex
        // combination of the two, which is the whole reason the arithmetic is
        // in SendTap::fadeSample where a test can see it: the arrangement that
        // ramps the gain while the fade runs is not equivalent and puts a burst
        // on the bus exactly where the right answer is silence.
        std::array<double, kNumSends>       sendTapFade {};
        std::array<double, kNumSends>       sendFadeGain {};
        std::array<SendTap::Tap, kNumSends> sendFadeFrom {};
    };
    struct ChannelSlot
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::AudioBuffer<float> buffer;
        juce::AudioBuffer<float> mixdown;   // stereo fold of the instrument, before alignment
        juce::MidiBuffer midi;
        int channels = 2;
        std::atomic<int> insert { 1 };
        std::atomic<bool> sumOutputs { false };
        int outputBuses = 1;

        // Splitting sends each output bus to its own insert instead of folding
        // them together. Each bus then needs its own compensation, because the
        // inserts it lands on can run at different latencies.
        std::atomic<bool> splitBuses { false };
        std::array<std::atomic<int>, kMaxOutBuses> busInsert {};
        std::array<LatencyDelay, kMaxOutBuses>     busAlign;
        std::array<int, kMaxOutBuses>              busFirstChannel {};
        std::array<int, kMaxOutBuses>              busChannelCount {};
        std::vector<float> lastAuto;

        // Modulation rides on top of whatever the parameter is already set to.
        // modBase is that underlying value and modWritten is what was last
        // sent, so a knob moved by hand or by automation can be told apart
        // from the engine's own writing and becomes the new base.
        std::vector<float> modBase, modWritten;
        std::vector<bool>  modActive;
        LatencyDelay align;          // holds this instrument back to match the longest one
    };

    void preparePlugin (juce::AudioPluginInstance&);
    static int channelsFor (const juce::AudioPluginInstance&);
    int  bufferCapacity() const noexcept { return std::max (blockSize * 2, 8192); }
    void updateLatency();

    /** Drops whatever the compensation lines are holding, at a discontinuity
        that makes it belong to a moment that is no longer being played.

        One function rather than a loop at each site, because the set of lines
        is four kinds deep and "whoever adds a fifth has to find all of them"
        is how one of them gets forgotten. It exists at all because
        `LatencyDelay::prepare` stopped clearing: it used to clear every line
        on every recompute of the graph, which emptied the whole mixer on a
        bypass click, and the two or three places that genuinely do want the
        clearing were getting it as a side effect of that fault.

        `alsoSlotDryLegs` is the one real choice. A channel, insert, bus or
        send align lines one path up against other paths, so at a discontinuity
        what it holds belongs to nobody. A slot's dry leg lines up against its
        own plugin, and a hosted plugin is not flushed at a locate or around a
        render either, so dropping the dry leg alone leaves the two legs of one
        blend disagreeing for the length of that plugin's latency, which is a
        dip of the dry proportion. So it is true only where the plugins really
        were flushed, which is a device opening. */
    void resetAlignmentLines (bool alsoSlotDryLegs) noexcept;

    /** Recomputes which inserts are audible. Must be called with graphLock
        held, which is why it has no lock of its own. */
    void updateSolo();

    /** Where the four gains on one insert are going, under a given pan law.

        One place, read by the mixer and by the latch below, because the two
        reading it differently is a fault nothing here could catch: a render
        that latched the raw fader position while the mixer ramped toward the
        gain the law makes of it would start every bounce slewing from one to
        the other. Needs the graph lock or the audio thread, like everything
        that reads these atomics together. */
    /** `modeUsed`, where it is given, hands back the pan mode this call read.

        It exists because a send's pan has to be resolved under the same mode
        the strip's own pair was computed under. Reading the atomic a second
        time in the caller is the two opinions about one atomic inside one block
        that the latches in processInsert are all written to refuse, and an
        audit named it: a mode change landing between the two reads would have
        mixed one block with the strip under one mode and an unlinked send under
        the other. */
    GainRamp::Targets insertTargets (int index, PanLaw::Law law,
                                    PanLaw::Mode* modeUsed = nullptr) const noexcept;

    /** Puts every moving gain where it is going, so nothing fades. For the
        start of a render and for a device opening, where a ramp would be a
        fade on the front of a file or of the first block.

        Every one of them, not only solo: the fader, both pan gains and every
        send level hold their state across blocks for the reason GainRamp.h
        gives, and the other side of that is that a moment which is not a gain
        change has to be told so. A bounce taken straight after a fader move
        would otherwise open with a ramp from the old gain, and one taken
        before a device has ever opened would open with a fade in from silence.
        Ardour does the same thing in two places, disk_reader.cc:348-354 for
        its declick when exporting offline and amp.cc:409-428 for its gain
        whenever the transport is not where it expected to be.

        Takes the pan law rather than reading it, so that a render latches the
        same law it is about to mix the whole bounce under. */
    void latchGainRamps (PanLaw::Law law);
    void processInsert (int index, int numSamples, PanLaw::Law law);
    void routeSends (int index, int numSamples);
    void mixChannelOutput (ChannelSlot&, const juce::AudioBuffer<float>& view, int numSamples);
    // ---- first run device configuration, all message thread ----
    void chooseLowLatencyDevice();
    bool openDeviceType (const juce::String& typeName);
    void tightenBufferSize();
    void note (const juce::String& typeName, double roundTrip, const juce::String& why);

    juce::StringArray deviceSearch;

    // Whether the search moved off the driver it started on, which is what
    // tells "the studio took the sound card" apart from "you were already on
    // it". Not a record of what the device is now: that is read live.
    bool searchChangedTheDeviceType = false;

    void mixMonitorInput (const float* const* inputChannelData,
                          int numInputChannels, int numSamples);
    void measureMix (const juce::AudioBuffer<float>&, int numSamples, bool isRunning);
    void renderAudioClips (int numSamples);
    void scheduleMidi (int numSamples, TransportSilence::Event transportEvent, bool isRunning);
    void releaseStaleClipNotes (double beat);

    /** Release what the engine is holding on one slot, and lift the pedal
        with it if asked.

        The two are one call rather than two deliberately. Lifting the pedal
        releases every key it was holding up, so a lift in a call of its own
        ahead of this one leaves nothing here that needs a note off, and the
        individual offs the specification asks for are silently never sent.
        That is what the first version of this did. `liftPedal` is the
        caller's answer to a policy question: a stop, a jump, a panic and
        switching the live channel all lift it, and a loop wrap does not,
        because a wrap is a continuation. */
    void stopTrackedNotes (int slot, bool includeLive, bool includeClips, bool liftPedal);

    void trackLiveMessage (int slot, const juce::uint8* data, int numBytes);

    /** One receiver's worth of state: the keys and the pedal for one MIDI
        channel of one plugin. `midiChannel` is one to sixteen.

        The arrangement's own notes all go out on MIDI channel 1, so that is
        the only channel given a clip row. A pedal pressed there latches the
        arrangement's notes as well as the player's, because both reach one
        plugin through one cable, and that is the loop wrap fault in one
        sentence. */
    HoldPedal::Channel pedalChannel (int slot, int midiChannel) noexcept;


    void capturePluginMidi (int slot, const juce::MidiBuffer&, int numSamples);
    void applyAutomation (double beat);
    void applyCurve (const AutoCurveRT&, double beat);
    void applyModulation (double beat);
    void renderPreview (float* left, float* right, int numSamples);

    juce::AudioDeviceManager   deviceManager;
    juce::MidiKeyboardState    keyboardState;
    juce::MidiMessageCollector midiCollector;
    juce::MidiBuffer           liveMidi, fxMidi;

    // The block with the mapped controller messages taken out of it, swapped
    // into liveMidi when there were any. A member rather than a local because
    // this happens on the audio thread: the two buffers exchange their
    // storage on the swap, so after the first few blocks both are at the high
    // water mark and nothing allocates again.
    juce::MidiBuffer           remoteFiltered;

    // The mapping table. Written by BOTH threads: the message thread with the
    // graph lock held properly, and the audio thread with it tried, which
    // advances every mapping's takeover state and inserts one when a learn is
    // armed. An audit corrected this sentence, which used to say the audio
    // thread only read it, and the correction matters to anybody reasoning
    // about whether `numRemoteMappings()` can change underneath them: it can,
    // which is why `ProjectIO::save` reads each mapping back through
    // `remoteMappingAt` under the lock rather than iterating the table.
    MidiRemote::Table          remoteMap;

    /** The bindings, published for a reader that must not take the lock.
        One entry per control, `insert * numTargets + target`, holding
        `1 + channel * 128 + controller`.

        Offset by one so that **zero means nothing is bound**, which is what a
        value initialised array of atomics comes out as and therefore what a
        fresh engine and a cleared mixer both have to mean. Stored as the
        binding plus one rather than as the binding, for the same reason
        `sendOff` stores the inverse of the switch it shows: the default has
        to be the state everything starts in. Channel 0 controller 0 is a real
        binding and would otherwise be indistinguishable from none.

        Republished from the table, in one place, after every change to it, so
        there is one source of truth and a derived copy rather than two
        answers that can disagree. That is the shape `updateSolo` already uses
        for `soloGain` and `soloedByOthers`. */
    std::array<std::atomic<int>, (size_t) kNumInserts * MidiRemote::numTargets> remoteBinding {};

    /** Rebuilds the published bindings from the table. Call with the graph
        lock held, immediately after changing the table. */
    void republishRemoteBindings() noexcept;

    // What learning is armed at, packed as insert * numTargets + target, or
    // -1 for nothing. Written by the message thread, taken by the audio
    // thread when a controller message arrives.
    std::atomic<int>           remoteLearn { -1 };

    std::atomic<int>           remoteMoved { 0 };

    /** A mute or a solo the audio thread matched and the message thread has
        to apply. */
    struct RemoteToggle
    {
        int  insert = 0;
        bool solo   = false;
    };

    // Sized from the mapping table, so a block in which every mapping in the
    // project toggled would all but fit: AbstractFifo's own header says "the
    // maximum number of items managed by the FIFO is 1 less than the buffer
    // size", so this holds 63 of the 64 and the 64th press in one block is
    // dropped. Written down to the item because an audit found the sentence
    // here claiming all 64, and a capacity that is right to within one is the
    // kind of figure this project has been wrong about before. Nothing
    // reaches it: 64 presses inside twenty milliseconds is not a hand.
    //
    // One writer, the audio thread, and one reader, the service timer, which
    // is what AbstractFifo is for.
    static constexpr int       remoteToggleCapacity = MidiRemote::maxMappings;
    std::vector<RemoteToggle>  remoteToggleRing = std::vector<RemoteToggle> (remoteToggleCapacity);
    juce::AbstractFifo         remoteToggleFifo { remoteToggleCapacity };

    /** Audio thread. Matches the block's controller messages against the
        table, applies what it can, queues what it cannot, and takes the
        matched messages out of the block. */
    void applyMidiRemote();

    /** Message thread. Applies the queued mutes and solos. */
    void serviceRemote();

    /** What a control reads now, in its own units, which is what a takeover
        rule has to be told. Read rather than remembered: a copy would go
        stale the moment somebody moved the fader with the mouse, and a
        takeover rule working from a stale copy lets the knob through at the
        wrong moment. */
    double remoteControlValue (MidiRemote::Target target, int insert) const noexcept;
    PlayHead                   playHead;

    juce::SpinLock graphLock;
    std::array<ChannelSlot, kNumChannels>   channelSlots;
    std::array<InsertSlot,  kNumInserts>    insertSlots;
    std::array<InsertControls, kNumInserts> controls;
    Snapshot snapshot;
    int capacity = 0;

    // Delay compensation. Playlist audio has no plugin in front of it, so it
    // is held back to match whatever else arrives at the same insert: the
    // slowest instrument, or a send that lands there, whichever is later. Per
    // insert, because a send can make one bus run later than another, and for
    // insert 0 that figure is the whole mixer's, since the master is where
    // everything meets. totalLatency is what the mixer as a whole runs behind.
    std::array<std::atomic<int>, kNumInserts> clipDelaySamples {};

    // The same figures the user's control produces, resolved once at the top of
    // a render and used for the whole of it. See renderOffline, which writes
    // them, and renderAudioClips, which prefers them while a bounce is running.
    //
    // Not atomic, deliberately: renderOffline writes them and then calls
    // renderAudioClips itself, on its own thread, with the device callback
    // already fallen quiet and the graph lock held. An atomic here would claim
    // a race that cannot happen and would hide that this is a latch.
    std::array<int, kNumInserts> renderOffsetSamples {};

    /** EVERY CHANNEL'S NOTE READ SHIFT, LATCHED ONCE PER BLOCK, in samples and
        in beats, because the two are wanted in different places and converting
        twice is two copies of one decision.

        An instrument channel is generated rather than read, so the only way the
        time offset can reach it is for `scheduleMidi` to read its part at a
        shifted position. Which insert's offset governs which channel is
        `TrackOffset::notesInsert`, and it is resolved here once per block
        rather than once per clip because several clips land on one channel and
        the conversion from milliseconds to samples involves a rounding.

        Latched rather than read where it is used, and that is not only tidiness:
        `releaseStaleClipNotes` and `applyAutomation` both have to ask the same
        question about the same block, and a second read of the atomic between
        them is the two opinions about one control inside one block that every
        latch in `processInsert` is written to refuse. Here it would be worse
        than a gain glitch: the release decides whether a note hangs, so the two
        reads disagreeing is a drone.

        Plain arrays rather than atomics, like `renderOffsetSamples` beside
        them. They are written and read on whichever thread is inside
        `scheduleMidi`, which is the audio thread under the graph lock during
        playback and the render thread under the same lock during a bounce,
        with the device callback returning early while that runs. An atomic
        here would claim a race that cannot happen.

        The previous block's figure is what these hold when `scheduleMidi` next
        runs, which is how `TrackOffset::readMoved` can tell that the read has
        been spliced and that whatever the part no longer holds has to be let
        go of. Value initialised, which is no shift at all, so the first block
        of a project that has an offset reports a move and releases nothing,
        because nothing is sounding yet. */
    std::array<int, (size_t) kNumChannels>    noteShiftSamples {};
    std::array<double, (size_t) kNumChannels> noteShiftBeats {};
    std::atomic<int> totalLatency { 0 };

    // Reused by updateLatency rather than built each time. That function runs
    // with graphLock held and the audio thread only tries for that lock, so
    // an allocation in there is a chance of a dropped block every time
    // somebody clicks a bypass button. See LatencyGraph::compute.
    LatencyGraph::Setup  latencySetup;
    LatencyGraph::Result latencyGraph;

    // Reused for the same reason, and recomputed in the same place: see
    // updateSolo, which hangs off the end of updateLatency.
    SoloGraph::Setup  soloSetup;
    SoloGraph::Result soloResult;

    /** Per insert: what its output is multiplied by once mute and solo have
        both been taken into account. Unity, the solo mute cut, or zero.

        Written on the message thread under the graph lock, read on the audio
        thread, which holds that lock for the whole block. So a block cannot
        see half of an update, and unlike the pan law this does not have to be
        latched into a local at the top of the block: the lock is already what
        makes it one state for one block.

        Not default initialised, because the default for an atomic<float> is
        zero and zero here is silence. Set in the constructor. */
    std::array<std::atomic<float>, kNumInserts> soloGain;

    /** Where each VCA master's fader sits, as a position on the fader's own
        law. See VcaGroup.h.

        Unity, so a studio that has never touched a VCA is multiplying every
        strip by exactly one. That has to be exact rather than close: a default
        a fraction off would make every mix in every project quietly different
        from the day it was saved, with nothing anywhere to say why.

        Read on the audio thread once per block per insert, through
        `insertTargets`, which is also where the strip's own fader is read. No
        lock, because an assignment and a position are each one atomic and a
        VCA changes no routing: see setInsertVca. */
    std::array<std::atomic<float>, Vca::numVcas> vcaPositions;

    /** Per insert: where the width matrix's own ramp has got to.

        A width move is a gain move on the side signal, so an unramped one is a
        step on a signal component, which is the broadband click GainRamp.h is
        about, at whatever level the mix is sitting at.

        **The parameter is ramped, not the two coefficients**, and that is the
        difference between this and the pan ramp next to it. Smoothing a pair
        of law derived gains is not the same as smoothing the position they
        came from: the pan's pair dips 3.01 dB through the middle of a move,
        which is the whole reason its span is short. Here one scalar is slewed
        and the matrix is derived from it, so every intermediate value is an
        exact width, the mid gain stays exactly one throughout, and there is no
        dip to bound, which is what lets this take the level span of five
        milliseconds rather than the pan's millisecond and a half. Exactly one
        below unity and within two units in the last place above it, where
        `1 + w` begins to round: the test measures that and prints it, and an
        earlier version of this sentence claimed exactness over the whole
        range.

        Initialised to unity rather than left default constructed, which is not
        a detail: a `GainRamp::Ramp` starts at zero, zero is mono, and a studio
        opening with default constructed ramps would fold every strip and widen
        it back over the first five milliseconds of whatever was playing. Same
        hazard as `GainRamp::Strip`'s solo ramp and the same answer. The
        initialiser is here rather than in the constructor so it cannot be
        forgotten by a later one. */
    std::array<GainRamp::Ramp, kNumInserts> widthRamps = []
    {
        std::array<GainRamp::Ramp, kNumInserts> ramps;
        ramps.fill (GainRamp::Ramp { StereoWidth::unity });
        return ramps;
    }();

    /** Per insert: what a **pre fader** send's copy of it is multiplied by.

        A second figure because a pre fader send is taken before the multiply
        soloGain is applied in, so nothing has reached it yet. Either the same
        number as soloGain or exactly unity, and which it is depends on one
        setting: see SoloGraph::Settings::muteAffectsPreFaderSends.

        Not default initialised, for the same reason as soloGain: zero is
        silence. Set in the constructor. */
    std::array<std::atomic<float>, kNumInserts> preFaderSendGain;

    /** Audio thread only: the four gains on each insert on their way to where
        they are going.

        The fader and the pan are read once a block, and before these existed
        each was applied as one constant across the whole of it, so every fader
        move, every pan move and every block of a volume or pan automation
        curve stepped the gain between blocks. Solo was already ramped, and the
        argument above its ramp was the same argument, two lines from the fader
        it had never been applied to. GainRamp.h has what a stepped gain sounds
        like, how much of it this removes and how much it does not, and why the
        four live in one object rather than four.

        Latched to their targets rather than ramped at the start of a render
        and when a device opens. */
    std::array<GainRamp::Strip, kNumInserts> stripRamps {};

    // Published for the interface, which reads them without the graph lock
    // because that lock is held for the length of a bounce.
    std::array<std::atomic<bool>, kNumInserts> soloedByOthers {};
    std::array<std::atomic<bool>, kNumInserts> mutedByOthersSoloing {};
    std::atomic<bool>  anySoloed { false };
    std::atomic<float> soloMuteGain { 0.0f };
    std::atomic<bool>  soloOverridesMute { false };

    // Ardour's mute point for the pre fader tap, with the opposite default and
    // the reason written down at SoloGraph::Settings::muteAffectsPreFaderSends.
    // Read only by updateSolo, which folds it into preFaderSendGain, so the
    // audio thread never sees this flag itself.
    std::atomic<bool>  muteAffectsPreFaderSends { true };
    std::atomic<bool>  exclusiveSolo { false };

    // Modulators follow the song while it plays, so a project sounds the
    // same every time and matches its export. While stopped they run off
    // this free clock instead, so a sound can still be dialled in.
    double modFreeClock = 0.0;

    // The control room's six latches as one word, so a gesture that moves
    // two of them cannot half arrive at the audio thread, and so a block
    // reads one atomic rather than six. The dim amount is separate because it
    // is a number of decibels and not a latch.
    //
    // The pack and the unpack are in ControlRoom.h rather than here, and that
    // is deliberate: they are the one order convention in this feature, and a
    // transposed pair would swap the speakers under one button. In this file
    // no test could reach them. ControlRoom.h carries the argument and the
    // test states the round trip as a property.
    std::atomic<unsigned> controlRoomLatches { 0 };
    std::atomic<double>   controlRoomDimDb { ControlRoom::defaultDimDb };

    // How many legs the speaker feed has, which is how many output channels
    // the open device gave us. Two until a device says otherwise, which is
    // also what it is with no device at all: there is then no feed, and
    // describing the buttons is the least surprising thing to do with them.
    std::atomic<int>      controlRoomLegs { 2 };

    // One moving gain per coefficient, audio thread only, seeded where a
    // fresh engine already is: passing the mix through. Slewed rather than
    // switched because Ardour's own fold is not, and clicks for it
    // (monitor_processor.cc:325-361 switches instantly while the per channel
    // stage beside it ramps at line 319). The fifth is the one output channel
    // case, which has its own figure in ControlRoom.h.
    struct ControlRoomRamps
    {
        GainRamp::Ramp leftFromLeft   { 1.0 };
        GainRamp::Ramp leftFromRight  { 0.0 };
        GainRamp::Ramp rightFromLeft  { 0.0 };
        GainRamp::Ramp rightFromRight { 1.0 };
        GainRamp::Ramp oneChannel     { 1.0 };
    };

    ControlRoomRamps controlRoomRamps;

    /** Applies the control room to the speaker feed, in place.

        The last thing the callback does, and the only place any of this is
        applied. */
    void applyControlRoom (float* outL, float* outR, int numSamples) noexcept;

    std::atomic<Monitor> monitorMode { Monitor::off };
    std::atomic<MonitorRule::Rule> monitorRule { MonitorRule::defaultRule };
    std::atomic<float>   monitorGain { 1.0f };
    std::atomic<bool>    monitoring { false };
    // Per insert, index 0 unused: the master is where everything is summed,
    // so a live input there would run through the whole master chain.
    // Set only while a bounce is running, so the export is fully compensated
    // rather than inheriting the monitoring exemption. Message thread, under
    // the graph lock, which is also where updateLatency reads it.
    bool exportingFullyCompensated = false;

    std::array<std::atomic<int>,  kNumInserts> insertInput {};
    std::array<std::atomic<bool>, kNumInserts> insertArmed {};

    // This insert's own monitoring answer, which outranks the project wide
    // choice, the rule, the transport and the arm. MonitorRule.h has why it
    // is three values rather than two and whose behaviour each one is.
    //
    // Beside the input and the arm rather than in InsertControls, which is
    // where the fader, the pan and the input stage live, because this is the
    // third member of the same group: those three are what the monitoring and
    // recording decisions are made from, they are indexed the same way, and
    // they are saved and reset together.
    //
    // Default constructed to zero, which is Override::automatic by
    // construction: the first entry is the safe fallback and the value that
    // changes nothing, so a freshly built engine monitors as it always has.
    // Stored as the enum rather than as its file number, so nothing on the
    // audio thread has to map one to the other.
    std::array<std::atomic<MonitorRule::Override>, kNumInserts> insertMonitorOverride {};

    // Whether this insert's own clips are heard underneath a monitored input.
    // Beside the override for the same reason the override sits beside the
    // input and the arm: these four are what the monitoring and recording
    // decisions are made from, they are indexed the same way, and they are
    // saved, restored and reset together.
    //
    // Default constructed to zero, which is Media::heard by construction: the
    // first entry is the safe fallback and the value that changes nothing, so
    // a freshly built engine sums the arrangement and the input exactly as
    // every version before this one did.
    std::array<std::atomic<MonitorRule::Media>, kNumInserts> insertMonitorMedia {};

    // Audio thread only, per insert: the channels currently being heard
    // through it, which during a change lag the chosen ones until the fade
    // reaches silence, and the fade itself. Negative until the first block,
    // so the first choice is adopted without a fade.
    // Filled with -1 rather than left zeroed, because zero is a real channel
    // and "nothing adopted yet" has to be distinguishable from "reading input
    // one". A previous version of this comment claimed they were negative
    // while the code zeroed them, which made the guard below dead.
    std::array<int, kNumInserts>   monitorActiveLeft  = [] { std::array<int, kNumInserts> a; a.fill (-1); return a; }();
    std::array<int, kNumInserts>   monitorActiveRight = [] { std::array<int, kNumInserts> a; a.fill (-1); return a; }();
    std::array<GainRamp::Ramp, kNumInserts> monitorRamps {};

    // Audio thread only. The gain this insert's playlist clips are multiplied
    // by, which is one until something asks for the arrangement to be gated
    // under a monitored input, and the target it is travelling towards.
    //
    // Initialised at one rather than at zero, because a studio that has just
    // started must not fade the arrangement in: the ramp's own argument for
    // latch is that a block which begins a signal is not a gain change at
    // all, and the first block of playback is the same moment, which is what
    // clipGatesNeedLatch below is for.
    //
    // That covers construction and the start of playback, and deliberately not
    // a device re-open: latchGainRamps, which audioDeviceAboutToStart calls,
    // latches the strip, input and send ramps and not these. A device changed
    // mid travel therefore leaves its clip gates travelling, for the same
    // reason the monitor ramps next door are left travelling, and the window
    // is five milliseconds of a gate nothing reads unless the transport is
    // already rolling.
    //
    // The target is computed once per block by updateClipGateTargets, before
    // renderAudioClips reads it, because that loop runs over clips and then
    // over samples: several clips can land on one insert, so the ramp is read
    // through GainRamp::Ramp::gatedGain and advanced once afterwards, by
    // advanceClipGates, rather than being stepped inside a loop that would
    // step it once per clip.
    //
    // Advanced from the device callback rather than from renderAudioClips, so
    // that they keep travelling while the transport is stopped. The reason is
    // at advanceClipGates and it is an audit finding.
    std::array<GainRamp::Ramp, kNumInserts> clipGateRamps
        = [] { std::array<GainRamp::Ramp, kNumInserts> a; for (auto& r : a) r.value = 1.0; return a; }();
    std::array<double, kNumInserts> clipGateTarget
        = [] { std::array<double, kNumInserts> a; a.fill (1.0); return a; }();

    // Set on the start of playback edge and consumed inside the graph lock,
    // after that block's targets have been computed.
    //
    // Nothing reads these gates while the transport is stopped, because
    // renderAudioClips sits behind the `sequencing` test, but advanceClipGates
    // keeps them travelling anyway. So under Rule::tapeMachine an armed,
    // monitored strip's gate is sitting at silence when somebody presses play
    // and its target for that block is unity, and slewed from there the first
    // five milliseconds of the arrangement fade in: a downbeat at sample zero
    // loses its attack, every time the transport starts. An audit found it,
    // after the change that made these travel while stopped introduced it.
    //
    // A flag rather than the edge being acted on where it is found, for two
    // reasons. The targets it has to latch to are computed further down, and
    // latching to the ones left standing by a stopped transport latches the
    // opposite answer under exactly that rule. And it is sticky, so a block
    // the graph lock was not available for defers the latch rather than
    // dropping it.
    //
    // Precisely, it defers to the first block that TAKES THE GRAPH LOCK, which
    // is not always the first block that reads a clip: the first block of a
    // count in consumes it with the clips still silent, and a lock missed at
    // the edge can hand it to a block in which the transport has already
    // stopped again. Neither is audible, because nothing reads these gates in
    // a block that renders no clips, but the distinction is written down
    // because an audit asked for it and because reasoning about the block that
    // reads clips while the code tests the block that holds the lock is how
    // this project's faults usually start.
    //
    // Audio thread only, like the ramps it is about.
    bool clipGatesNeedLatch = false;

    // What one insert is doing about recording and monitoring, gathered from
    // the atomics the decision needs. One function rather than the same six
    // lines in mixMonitorInput and in updateClipGateTargets, because those
    // two have to agree: the input and the arrangement are complementary
    // under Media::silenced, and two copies of the gathering would be two
    // places for a cell to be read in a different order.
    //
    // What that buys is "computed the same way", not "cannot disagree", and
    // an audit was right to ask for the weaker word. This is called twice per
    // block, once here and once in mixMonitorInput, with renderAudioClips
    // between them, so an arm or a recorder that flips in that window is read
    // at two instants and the gate decides from the earlier one. The
    // consequence is bounded by one block of a five millisecond ramp, which
    // is why it is documented rather than latched.
    struct MonitorView
    {
        MonitorRule::Insert   state;   // what the decision in MonitorRule.h needs
        InputSource::Resolved pick;    // which device channels it resolved to
    };

    MonitorView monitorViewFor (int insertIndex, int numInputChannels) noexcept;

    void updateClipGateTargets (int numInputChannels) noexcept;

    void advanceClipGates (int numSamples) noexcept;

    // ---- where each strip's meter is reading this block ----
    //
    // Resolved once per block for every insert, before the inserts are
    // processed, from the same gatherer monitorViewFor is and by asking
    // MonitorRule the same question mixMonitorInput asks. That is deliberate
    // and it is the arrangement updateClipGateTargets already uses: the
    // gathering is shared so the two cannot drift about which inserts are
    // hearing an input, while each caller asks the question its own job needs.
    //
    // Published as an atomic because the mixer strip reads it too, to show
    // which position is live when the chosen one is being overridden.
    std::array<std::atomic<MeterTap::Point>, kNumInserts> meterPointLive {};

    // The input reading is not a tap on an insert's buffer and cannot be.
    // By the time processInsert runs, mixMonitorInput has already added the
    // live input into that buffer on top of the channel outputs and whatever
    // the arrangement is playing, so a magnitude taken there would be the
    // take plus the old take plus everything else on the strip. What the
    // recorders write is the device's own channels for this insert, which is
    // what this reads, before the monitor gain and before the input stage.
    // That is Ardour's MeterInput in substance as well as in name: it sits
    // ahead of its disk writer for the same reason.
    //
    // So the input position is published from here and the other two from
    // processInsert, and both go through publishMeter so there is one fall
    // and one place it is written.
    void updateMeterPoints (const float* const* inputChannelData,
                            int numInputChannels, int numSamples) noexcept;

    // The bar, the hold and the latch for one insert, as MeterBallistics.h
    // works them out. numSamples is here because the fall is a rate in decibels
    // per second and this is how it learns the length of the block: it used to
    // be a constant factor per block, so the fall rate was sixteen times
    // faster at a 64 sample buffer than at a 1024 sample one. Passing a block
    // length of zero holds the reading still, which is why renderOffline
    // passes its real one.
    void publishMeter (int index, InsertControls& ctl,
                       float left, float right, int numSamples) noexcept;

    // The over detection, which has to be a separate call from publishMeter
    // and cannot be folded into it. publishMeter is handed two magnitudes and
    // runs at the end of the block's work for an insert, while an over is a
    // statement about individual samples at the instant the meter reads, and
    // by the end of processInsert the buffer has had the fader and the pan
    // applied to it. So the scan happens where the reading is taken and the
    // ballistics afterwards, and the latch they share lives in the state
    // below rather than in either of them.
    void scanMeterOver (int index, InsertControls& ctl,
                        const float* left, const float* right, int numSamples) noexcept;

    // Each insert's meter state between blocks: the falling bar, the plateau,
    // the part run of samples over the threshold and the latch.
    //
    // Written only under the graph lock, by whichever thread is holding it,
    // which is the same statement updateLatency's own note makes about the
    // compensation graph and is the honest one here. It is not "the audio
    // thread's own": renderOffline drives updateMeterPoints, publishMeter and
    // scanMeterOver from the export thread, and that is safe because it holds
    // the graph lock for the whole render while the device callback only ever
    // tries it. An earlier version of this comment named one thread, which an
    // audit pointed out is the sentence that invites somebody to add a message
    // thread write here.
    //
    // Plain structs and not atomics for that reason. What the interface reads
    // is published into the atomics in InsertControls, and the only thing the
    // interface may do to these is ask for a clear through
    // meterClearRequested.
    std::array<MeterBallistics::State, kNumInserts> meterBallisticsL {};
    std::array<MeterBallistics::State, kNumInserts> meterBallisticsR {};


    // Mix analysis. Measured on the audio thread, read by the interface.
    LoudnessMeter      loudness;
    std::atomic<bool>  analysisReset { false };
    std::atomic<double> analysisIntegrated { -200.0 }, analysisShortTerm { -200.0 };
    std::atomic<double> analysisMomentary { -200.0 }, analysisRange { 0.0 };
    std::atomic<float>  analysisTruePeak { 0.0f }, analysisCorrelation { 1.0f };
    std::atomic<bool>   analysisRunning { false };
    double corrLR = 0.0, corrLL = 0.0, corrRR = 0.0;

    // How every audio clip is read when the read position is not a whole
    // sample, which is almost always. Built here, once, at construction: the
    // table is about 192 kB and the alternative is building it the first time
    // somebody drops a clip on the playlist, which is a pause in the middle of
    // their work. The same trade the instrument's wavetables make.
    //
    // One kernel shared by `renderAudioClips`, which both playback and
    // `renderOffline` call, and by `renderPreview`. It is read only once
    // built, so the audio thread holding a reference to it needs no lock. See
    // ClipResampler.h for the method, its sources and the measurements.
    ClipResampler::Kernel clipKernel;

    std::shared_ptr<SampleData> previewHold;
    const SampleData* previewData = nullptr;
    double previewPos = 0.0;
    juce::SpinLock previewLock;

    // The instrument tap, which records a channel's own output rather than a
    // socket, and one recorder per insert for the live inputs. A recorder
    // only reserves its take buffers in begin(), so the unarmed ones cost a
    // four second ring each and nothing more.
    Recorder recorder;
    std::array<Recorder, kNumInserts> inputRecorders;

    std::atomic<bool>   midiRecording { false };
    std::atomic<int>    midiRecordChannel { 0 };
    std::atomic<double> midiRecordStart { -1.0 };

    // Latched in startMidiRecording and read by the audio thread, so that one
    // take is written down under one figure however many plugins are loaded
    // while it is running.
    std::atomic<int>    midiCaptureOffset { 0 };

    // The same figure in beats, published once a block by the device callback
    // so that pushRecordedParam can use it: that runs on whichever thread a
    // plugin reports a knob move on, and has no tempo to convert with.
    std::atomic<double> midiCaptureOffsetBeats { 0.0 };
    std::atomic<int>    pluginMidiCaptured { 0 };
    static constexpr int recCapacity = 8192;
    std::vector<RecordedMidi>  midiRing  = std::vector<RecordedMidi> (recCapacity);
    juce::AbstractFifo         midiFifo { recCapacity };
    std::vector<RecordedParam> paramRing = std::vector<RecordedParam> (recCapacity);
    juce::AbstractFifo         paramFifo { recCapacity };
    juce::SpinLock             paramWriteLock;

    std::atomic<bool>   playing { false }, rewind { false }, metronome { true };
    std::atomic<bool>   panicRequest { false }, snapshotChanged { false }, countingIn { false };
    std::atomic<bool>   offlineActive { false };
    std::atomic<double> countInEnd { -1.0e9 };
    std::atomic<double> bpm { 128.0 }, beatPosition { 0.0 }, songStart { 0.0 }, locateRequest { -1.0e9 }, songEnd { 0.0 };
    std::atomic<int>    sigNumerator { 4 }, sigDenominator { 4 };
    std::atomic<double> loopRangeStart { 0.0 }, loopRangeEnd { 0.0 };
    std::atomic<float>  inputLevel { 0.0f };

    // The transport bar's "In" meter falls under the same ballistics as every
    // strip meter, through the same function rather than a second copy of the
    // arithmetic. It used to be its own constant factor per block, which is
    // the fault MeterBallistics.h exists to correct, in the one meter a record
    // level is actually set by.
    //
    // OWNED BY THE DEVICE CALLBACK ALONE, which is a different discipline from
    // the per insert state above and has to be said rather than assumed from
    // the two sitting near each other. It is advanced in
    // audioDeviceIOCallbackWithContext ahead of both the offlineActive early
    // return and the try-lock, so no lock protects it and none needs to: the
    // only other writer is audioDeviceAboutToStart, and JUCE does not run the
    // callback across a stop, prepare and start cycle. renderOffline must not
    // touch it, and deliberately does not: a render drives the per insert
    // ballistics and leaves this one alone, so there is no thread that writes
    // it while another is reading it.
    //
    // An audit asked for this paragraph, on the grounds that a member a reader
    // will assume is symmetric with the array above, with no note saying it is
    // not, is how the next person adds a message thread write to it.
    MeterBallistics::State inputMeterState {};
    std::atomic<bool>   tunerListening { false };
    std::atomic<int>    tunerSource { 0 };     // 0 is "follow the mixer", not "input 1"
    std::atomic<int>    tunerChannel { -1 };   // what the last block resolved to
    std::atomic<int>    selectedChannel { 0 }, recordSource { -1 };
    std::atomic<PanLaw::Law> panLaw { PanLaw::defaultLaw };

    // Sized once, in the constructor, rather than when a device opens. Half a
    // second at the highest rate the studio runs at is a third of a megabyte,
    // and resizing it would mean reallocating a buffer the audio thread writes
    // through: the ring is the one place here where the handover under the
    // graph lock does not help, because the tap runs before that lock is
    // taken. A fixed ring removes the question instead of answering it.
    Tuner::InputRing    tunerRing;

    std::atomic<bool>          spectrumListening { false };
    std::atomic<std::uint64_t> spectrumFreshFrom { 0 };
    // The two legs interleaved, left first, which is the order every other
    // pair in this engine uses. One ring so that a snapshot of it is one
    // frame of both legs.
    Tuner::InputRing           spectrumRing;
    // Sized once, in the constructor, because the audio thread writes through
    // it and must not allocate.
    std::vector<float>         spectrumInterleave;
    // The message thread's side of the same arrangement.
    std::vector<float>         spectrumSnapshot;

    double sampleRate = 44100.0;
    int    blockSize  = 512;

    // audio-thread-only: every note the engine has started, so none can hang.
    // The bytes are HoldPedal::Key rather than a flag, because a note off sent
    // while the pedal is down is deferred by the receiver and the note is
    // still sounding: see HoldPedal.h for the specification and for what
    // believing otherwise cost. Every read of these rows goes through
    // HoldPedal, which decides whether a key needs a note off sent for it
    // from what the release is doing with the pedal.
    static constexpr int midiChannels = 16;
    std::vector<juce::uint8> clipNotes = std::vector<juce::uint8> ((size_t) kNumChannels * 128);
    std::vector<juce::uint8> liveNotes = std::vector<juce::uint8> ((size_t) kNumChannels * midiChannels * 128);
    // Controller 64 per channel slot and MIDI channel. Nothing tracked this
    // before, which is why the rows above were wrong whenever a pedal was
    // down.
    std::vector<juce::uint8> livePedal = std::vector<juce::uint8> ((size_t) kNumChannels * midiChannels);
    int liveChannel = 0;
    // What we sent into the recorded plugin this block, so notes it echoes back
    // aren't recorded twice
    std::array<juce::uint32, 128> sentToPlugin {};
    int sentToPluginCount = 0;

    double position = 0.0;
    // The click index the metronome last sounded on, and a sentinel for "none
    // yet" that cannot be a click index. It was -1, which is a real index: one
    // click before the start of the song, which is exactly where a count-in
    // locates the transport. With a bar of one beat and a one bar count-in the
    // first click of the count was swallowed, and the narrowness of that is
    // the reason it survived. A click index is also no longer a quarter note
    // now that the click follows the denominator, so the name is the honest
    // one.
    static constexpr juce::int64 noClickYet = std::numeric_limits<juce::int64>::min();
    juce::int64 lastClickIndex = noClickYet;
    // Where the transport came back round inside the block being processed.
    // Audio-thread only, and fixed size: the loop range has a floor of a
    // sixteenth note, so more than one wrap in a block is already impossible
    // at any sane buffer size, and the few spare slots are insurance.
    std::array<Recorder::LoopWrap, 16> blockWraps {};
    bool   wasRunning = false;
    std::vector<double> blockBeats;
    std::vector<float>  clickBuffer, silence;
    int    clickSamplesLeft = 0;
    double clickPhase = 0.0, clickFreq = 1000.0, clickDecay = 0.999;
    float  clickAmp = 0.0f;

    // The level each click starts at. Was a constant 0.35 here, and the default
    // preference is still that to a tenth of a decibel, so nobody's metronome
    // changes level because it became adjustable.
    std::atomic<float> clickGain { 0.35f };

    // Read on the message thread when a take starts, so the alignment is
    // latched for the whole of that take rather than changing under it.
    std::atomic<double> recordTrimMs { 0.0 };


    //==========================================================================
    // A plugin that changes its own latency while it is loaded.
    //
    // Switching on oversampling in an equaliser, raising a lookahead, entering
    // a linear phase mode, or loading a preset that does any of those: all of
    // them are ordinary mixing actions and all of them can move the figure the
    // compensation was built from. VST3 defines the notification for it,
    // kLatencyChanged, and sanctions the consequence in getLatencySamples's own
    // comment: a runtime change "could lead to audio playback interruption
    // because the host has to recompute its internal mixer delay
    // compensation".
    //
    // Without this the studio never found out, because updateLatency only runs
    // when the studio itself changed something. The insert then held its audio
    // back by an amount the graph did not know about and that track played
    // late against every other track until something unrelated recomputed the
    // graph by accident. The decisions are in PluginLatencyWatch.h, which has
    // no JUCE and is tested; what is left here is the three things that need
    // JUCE: receiving the notification, hopping to the message thread, and
    // reading what the plugins report.

    /** What a plugin reports, clamped.

        One function, used by both updateLatency and the comparison, so the two
        cannot drift apart. If they ever disagreed, every report would look
        like a change, and every change clears every delay line in the mixer. */
    static int reportedLatency (const juce::AudioPluginInstance* p) noexcept
    {
        return p != nullptr ? std::max (0, p->getLatencySamples()) : 0;
    }

    // Where each plugin's figure sits in the record. The arithmetic is in
    // PluginLatencyWatch.h, where a test reaches it at every size: an index
    // collision would make two plugins share one figure, which looks like
    // nothing and misreports a latency for as long as the studio is open. An
    // audit asked for it to be moved here from this file, where nothing could
    // run it.
    static constexpr PluginLatency::Layout latencyLayout { kNumInserts, kNumFxSlots, kNumChannels };

    /** Message thread. True while a report is outstanding and could not be
        acted on yet. */
    bool serviceLatencyReports();

    // Why a timer rather than the AsyncUpdater JUCE's own documentation
    // prescribes for this callback.
    //
    // The first reason is the weaker one and an audit cut it down to size, so
    // it is stated at its real strength rather than at the strength that
    // sounds better. JUCE's listener documentation says the notification can
    // arrive on the audio thread, and triggerAsyncUpdate posts to the message
    // queue, which takes that queue's lock, and CLAUDE.md's first rule is that
    // the audio thread must not allocate, lock or log. But for VST3,
    // kLatencyChanged already goes through JUCE's own ComponentRestarter,
    // which marshals to the message thread itself, so by the time this studio
    // is called the hop has happened and the post was made inside JUCE either
    // way. The formats where it can genuinely arrive off the message thread
    // are AudioUnit, which PluginManager registers on macOS, and any plugin
    // that calls restartComponent from the wrong thread, which Ardour's 423a921
    // exists because of. So the defensive handler is worth having and is not
    // what pays for the timer.
    //
    // The second reason is the one that actually decides it: a report deferred
    // by a take or a bounce has to be collected later, and a take finishing is
    // not an event this object hears about. That needs a timer whatever the
    // notification path looks like. Having one mechanism rather than two is
    // worth more than a quarter of a second of latency on a control nobody is
    // timing, and it leaves the audio thread's whole share of this as one
    // atomic store, which cannot block anybody.

    struct LatencyWatcher : public juce::AudioProcessorListener,
                            private juce::Timer
    {
        explicit LatencyWatcher (AudioEngine& e) : engine (e) {}

        ~LatencyWatcher() override { stopTimer(); }

        /** Starts listening. Message thread, once, from the engine. */
        void begin() { startTimer (intervalMs); }

        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override;

        void timerCallback() override;

        AudioEngine& engine;

        // The hop. Stored on whatever thread the plugin notified from, and
        // read on the message thread, which is the only thread that reports to
        // the watch or decides anything with it. The figures inside the watch
        // are a separate matter and are protected by the graph lock; the note
        // on `outstanding` in PluginLatencyWatch.h has both halves.
        std::atomic<bool> reported { false };

        // A quarter of a second from a plugin's switch to the compensation
        // following it. Nobody can hear the difference between that and
        // instant: what they did was flip an oversampling control, and the
        // alternative on offer is staying misaligned until something unrelated
        // recomputes the graph.
        static constexpr int intervalMs = 250;
    };

    /** The hop that carries a mute or a solo from the audio thread to the
        thread allowed to apply it.

        A timer and not an AsyncUpdater, for the first of the two reasons
        written out above the latency watcher: `triggerAsyncUpdate` posts to
        the message queue and takes that queue's lock, and the audio thread
        must not lock. Here that reason is the whole of it, with no second
        one, because this notification really does come from the audio thread
        every time.

        Twenty milliseconds, which is a quarter of the latency watcher's
        interval and for a different reason: this one is under a finger. A
        mute pressed on a footswitch has to feel like a mute pressed on a
        button, and a quarter of a second does not. A fader and a pan do not
        come through here at all, so nothing continuous is waiting on it. */
    struct RemoteService : private juce::Timer
    {
        explicit RemoteService (AudioEngine& e) : engine (e) {}

        ~RemoteService() override { stopTimer(); }

        /** Message thread, once, from the engine. */
        void begin() { startTimer (intervalMs); }

        void timerCallback() override { engine.serviceRemote(); }

        AudioEngine& engine;

        static constexpr int intervalMs = 20;
    };

    PluginLatency::Watch latencyWatch;

    // Sized once in the constructor, because the comparison happens with the
    // graph lock held and the audio thread only ever tries that lock.
    std::vector<int> latencyReportScratch;

    // Declared last on purpose. Members are destroyed in reverse order, so
    // this one's destructor stops the timer before anything the timer would
    // have reached has gone.
    LatencyWatcher latencyWatcher { *this };

    // Declared here for the reason the line above gives: its destructor has to
    // stop its timer before anything the timer reaches has gone.
    RemoteService remoteService { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
