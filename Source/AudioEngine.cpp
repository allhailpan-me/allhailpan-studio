#include "AudioEngine.h"
#include "AudioDefaults.h"
#include "LatencyGraph.h"
#include "SoloGraph.h"
#include "SendLevel.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

AudioEngine::AudioEngine()
{
    for (int i = 0; i < kNumInserts; ++i)
        controls[(size_t) i].name = i == 0 ? juce::String ("Master") : "Insert " + juce::String (i);
    for (int c = 0; c < kNumChannels; ++c)
        channelSlots[(size_t) c].insert.store (c + 1);

    // Sized once, here, because the deferred handler compares against this
    // with the graph lock held and nothing may allocate there.
    latencyWatch.prepare (latencyLayout.size());
    latencyReportScratch.assign (latencyLayout.size(), 0);

    // Started here rather than in the watcher's own constructor so that it is
    // one visible line on the message thread, which is where a timer has to be
    // started from.
    latencyWatcher.begin();

    // Same reason, same place: a timer is started from the message thread and
    // this is the one line of the construction that is unambiguously on it.
    remoteService.begin();

    // An atomic<float> default constructs to zero and zero here is silence,
    // so this is not tidiness: without it the mixer would be mute until the
    // first graph update, and the first graph update happens when the device
    // opens, which is after this.
    for (auto& g : soloGain)
        g.store (1.0f);

    // Same argument, and the same consequence if it is left out: a pre fader
    // send would be silent until the first graph update, which is when the
    // device opens.
    for (auto& g : preFaderSendGain)
        g.store (1.0f);

    // The VCA masters start at unity, which is a factor of exactly one, so a
    // studio that has never touched one is mixing exactly as it did before
    // they existed. Not for the reason above: an atomic<float> of zero would
    // make this silence too, but the default that matters here is the musical
    // one. Every project saved before this version loads with no strip
    // assigned and every master at unity, so no mix anybody already has moves
    // by so much as a fraction of a decibel.
    for (auto& p : vcaPositions)
        p.store ((float) Vca::unityPosition);

    // Derived in Tuner.h rather than written down here, because the ring's
    // capacity requirement is a correctness requirement and the two numbers it
    // relates used to meet in this file, which no test can compile. It comes
    // out at about half a second at 192 kHz, the longest half second the
    // studio can be asked for, so the ring never has to be resized once the
    // audio thread may be writing to it.
    // The block bound goes with it, because the tear check subtracts the block
    // the write counter is published too late to describe. The same constant
    // the capacity is derived from, so the two cannot drift apart here the way
    // the capacity and the requirement once did.
    tunerRing.setSize (Tuner::studioRingCapacity(), Tuner::largestStudioBlockSamples);

    // The same discipline for the spectrum's ring, and for the same reason:
    // the capacity and the requirement it comes from are both in
    // SpectrumAnalyser.h, where a test can compile them together. The block
    // bound is the tuner's, because it is a property of the device callback
    // rather than of either display, doubled because this ring holds the two
    // legs interleaved.
    spectrumRing.setSize (Spectrum::interleavedRingCapacity (Tuner::largestStudioBlockSamples),
                          2 * Tuner::largestStudioBlockSamples);

    // Sized here and never again, because the audio thread interleaves through
    // it on every block and must not allocate.
    spectrumInterleave.assign ((std::size_t) (2 * Tuner::largestStudioBlockSamples), 0.0f);
}

AudioEngine::~AudioEngine()
{
    deviceManager.removeMidiInputDeviceCallback ({}, &midiCollector);
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();
    forEachPlugin ([this] (juce::AudioPluginInstance& p)
    {
        // Detached after the device is closed rather than before. JUCE guards
        // its own listener list with a lock either way, so this is belt and
        // braces rather than a requirement, and an audit said so: the ordering
        // is kept because a plugin is allowed to report from its own audio
        // callback and there is nothing to gain from doing it the other way.
        //
        // Not done in audioDeviceStopped, which runs the same release over the
        // same plugins: that is a device going away, the plugins stay loaded,
        // and a latency change while the device is shut is still worth
        // recording for when it opens again.
        p.removeListener (&latencyWatcher);
        p.releaseResources();
    });
}

juce::String AudioEngine::start (const juce::XmlElement* savedDeviceState)
{
    auto error = deviceManager.initialise (8, 8, savedDeviceState, true);

    if (savedDeviceState == nullptr)
    {
        // First run only. After this the saved state is either the user's own
        // choice or the choice made here on a previous launch, and overriding
        // it every time would mean a setting that will not stay set.
        chooseLowLatencyDevice();

        // A reconfiguration may have opened a device where the first attempt
        // could not, so what initialise said about it is out of date.
        if (deviceManager.getCurrentAudioDevice() != nullptr)
            error.clear();

        for (auto& d : juce::MidiInput::getAvailableDevices())
            deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
    }

    deviceManager.addMidiInputDeviceCallback ({}, &midiCollector);
    deviceManager.addAudioCallback (this);
    return error;
}

double AudioEngine::monitoringRoundTripMs() const
{
    auto* device = deviceManager.getCurrentAudioDevice();

    if (device == nullptr)
        return 0.0;

    // Estimated from the buffer when the driver reports nothing, rather than
    // read as zero. See AudioDefaults::roundTripOrEstimate: an ASIO driver
    // whose getLatencies call fails leaves both figures at zero, and zero is
    // the best possible score.
    return AudioDefaults::roundTripOrEstimate (device->getInputLatencyInSamples(),
                                               device->getOutputLatencyInSamples(),
                                               device->getCurrentBufferSizeSamples(),
                                               device->getCurrentSampleRate());
}

bool AudioEngine::monitoringLatencyIsEstimated() const
{
    auto* device = deviceManager.getCurrentAudioDevice();

    // Through the same bound as the figure this sits beside, and not a second
    // raw addition of the same two integers. An audit found the two reading
    // the pair differently: on a driver reporting a negative figure on one
    // side, monitoringRoundTripMs returns what the other side honestly said
    // while this returned true, so the report printed a real reported latency
    // and then called it estimated from the buffer size. Reading the pair in
    // one place is also what keeps the addition bounded.
    return device != nullptr
        && AudioDefaults::reportedLatencySamples (device->getInputLatencyInSamples(),
                                                  device->getOutputLatencyInSamples()) <= 0;
}

namespace
{
    /** Whether ASIO was compiled in.

        Worth being able to say out loud. When it is not, JUCE does not
        register the type at all, so a search for it looks exactly like a
        machine that has no ASIO driver installed. Those are completely
        different problems with completely different answers, and telling them
        apart from the outside is impossible, which is how an interface's own
        driver can sit unused on somebody's machine for days while the studio
        reports that it looked and found nothing. */
    bool builtWithAsio() noexcept
    {
       #if JUCE_ASIO
        return true;
       #else
        return false;
       #endif
    }
}

juce::String AudioEngine::findFastestDevice()
{
    chooseLowLatencyDevice();

    if (deviceManager.getCurrentAudioDevice() == nullptr)
        return "No audio device would open. Pick one above.";

    return deviceSearchReport();
}

/** What the search tried and what each one gave.

    This exists because the last three attempts at this problem were all made
    without knowing what the machine had actually done. The studio reported
    one number, that number was wrong or irrelevant, and the next change was a
    guess. A list of what was tried turns "still slow" into something that can
    be read off a screenshot in one go, which is the difference between
    diagnosing this and iterating at it.
*/
juce::String AudioEngine::deviceSearchReport() const
{
    const juce::String now = deviceManager.getCurrentAudioDeviceType();

    juce::String report;
    report << "Monitoring is " << juce::String (monitoringRoundTripMs(), 1)
           << " ms round trip on " << now << ".";

    if (monitoringLatencyIsEstimated())
        report << " That is estimated from the buffer size, because this driver does not "
                  "report its own latency.";

    if (hasTakenTheDevice())
    {
        report << "\nThe sound card is held by the studio, so other applications will not "
                  "play through it while this is open.";

        if (searchChangedTheDeviceType)
            report << " Nothing that shares it was fast enough.";

        report << " Change Audio device type above to undo that.";
    }

   #if JUCE_WINDOWS
    // Said whether or not a search has run, because it is the first thing
    // worth knowing on a machine with an audio interface: without ASIO the
    // studio cannot reach the interface's own driver at all, whatever else it
    // tries.
    report << (builtWithAsio()
                 ? "\nThis build includes ASIO, so an interface's own driver can be used."
                 : "\nThis build has no ASIO, so an interface's own driver cannot be used.");
   #endif

    if (deviceSearch.isEmpty())
        return report;

    report << "\n\nWhat was tried:";

    for (const auto& line : deviceSearch)
        report << "\n  " << line;

    return report;
}

// ---------------------------------------------------------------------------
// Choosing a driver and a buffer size on first run.
//
// This is here because of a bug report that was not a settings problem: a
// guitarist turned on monitoring, could not play through the delay, and had
// no reason to know that the answer was a driver dropdown two menus away.
// Whatever the operating system hands out by default is tuned for playing
// back a video without glitching, not for hearing yourself in time, and on
// Windows the gap between the two is tens of milliseconds.
//
// The order of operations matters. Nothing is touched unless the default is
// actually too slow to play through, because on a machine that is already
// fast, changing the device is all risk and no gain. Switching driver type
// costs a second and a half inside JUCE, which closes the device and waits
// for the operating system to let go of it, so each attempt stops as soon as
// it has an answer rather than measuring them all.

void AudioEngine::chooseLowLatencyDevice()
{
    deviceSearch.clear();
    searchChangedTheDeviceType = false;

    // The buffer size is worth tightening whatever driver we are on, and it
    // is the cheap half: no device switch, so no wait.
    tightenBufferSize();

    const juce::String fallbackType = deviceManager.getCurrentAudioDeviceType();

    if (deviceManager.getCurrentAudioDevice() != nullptr)
    {
        const double current = monitoringRoundTripMs();

        note (fallbackType, current, "where the system had it");

        if (AudioDefaults::playable (current))
            return;
    }

    double       bestRoundTrip = deviceManager.getCurrentAudioDevice() != nullptr
                                   ? monitoringRoundTripMs()
                                   : std::numeric_limits<double>::max();
    juce::String bestType      = fallbackType;
    bool         bestTakesIt   = AudioDefaults::takesTheDevice (fallbackType.toStdString());

    for (const auto& candidate : AudioDefaults::searchOrder())
    {
        const juce::String typeName (candidate.name);

        // Where the search started. Measured above when a device was open, and
        // reached again by the fallback at the end when one was not, so there
        // is nothing to gain from closing and reopening it here.
        if (typeName == fallbackType)
            continue;

        // Only types the machine actually has, and only ones with a device on
        // them: an empty type would be switched to and then fail to open,
        // which costs the wait for nothing.
        const bool present = [this, &typeName]
        {
            for (auto* type : deviceManager.getAvailableDeviceTypes())
                if (type->getTypeName() == typeName)
                    return ! type->getDeviceNames (false).isEmpty()
                        || ! type->getDeviceNames (true).isEmpty();

            return false;
        }();

        if (! present)
        {
           #if JUCE_WINDOWS
            const bool missingFromBuild = typeName == "ASIO" && ! builtWithAsio();
           #else
            // ASIO is a Windows interface. Saying "not compiled in" on a Mac
            // would imply a build option that does not exist.
            const bool missingFromBuild = false;
           #endif

            note (typeName, -1.0, missingFromBuild ? "not compiled into this build"
                                                   : "not on this machine");
            continue;
        }

        if (! openDeviceType (typeName))
        {
            note (typeName, -1.0, "would not open");
            continue;
        }

        tightenBufferSize();

        const double roundTrip = monitoringRoundTripMs();

        note (typeName, roundTrip, candidate.takesTheDevice ? "takes the sound card" : "");

        // A driver that holds the device only wins if it is playable and
        // nothing which shares the device was. Being merely faster is not
        // enough to pay that price: the loop reaches these last, so anything
        // already found was both sharing and not good enough.
        const bool worthTaking = ! candidate.takesTheDevice
                               || AudioDefaults::playable (roundTrip);

        if (roundTrip > 0.0 && roundTrip < bestRoundTrip && worthTaking)
        {
            bestRoundTrip = roundTrip;
            bestType      = typeName;
            bestTakesIt   = candidate.takesTheDevice;
        }

        if (AudioDefaults::playable (roundTrip))
            break;                     // good enough: stop paying for attempts
    }

    // Settle on whichever was least bad, which can be the driver we started
    // on, in which case the machine simply does not go faster and the report
    // says so in milliseconds.
    if (deviceManager.getCurrentAudioDeviceType() != bestType
        || deviceManager.getCurrentAudioDevice() == nullptr)
    {
        openDeviceType (bestType);
        tightenBufferSize();
    }

    // Whatever happened above, the studio must not be left without a device.
    if (deviceManager.getCurrentAudioDevice() == nullptr)
    {
        openDeviceType (fallbackType);
        bestTakesIt = AudioDefaults::takesTheDevice (fallbackType.toStdString());

        if (deviceManager.getCurrentAudioDevice() == nullptr)
            deviceManager.initialise (8, 8, nullptr, true);
    }

    // Deliberately read back off the device manager rather than carried along
    // in bestTakesIt, which an audit found could be false while the studio was
    // in fact holding the sound card: setCurrentAudioDeviceType does nothing
    // at all when handed a name it does not recognise, so the last type the
    // loop opened can still be the live one. Being wrong in that direction is
    // the one that hurts, because then nothing tells the person why the rest
    // of their machine went quiet.
    searchChangedTheDeviceType = deviceManager.getCurrentAudioDeviceType() != fallbackType;
    juce::ignoreUnused (bestTakesIt);
}

/** One line of the record of what was tried. A round trip below zero means it
    was never measured, and the reason says why. */
void AudioEngine::note (const juce::String& typeName, double roundTrip, const juce::String& why)
{
    juce::String line;
    line << typeName << ": ";

    if (roundTrip < 0.0)
        line << why;
    else
        line << juce::String (roundTrip, 1) << " ms"
             << (why.isNotEmpty() ? ", " + why : juce::String());

    deviceSearch.add (line);
}

bool AudioEngine::openDeviceType (const juce::String& typeName)
{
    if (deviceManager.getCurrentAudioDeviceType() != typeName)
        deviceManager.setCurrentAudioDeviceType (typeName, true);

    // setCurrentAudioDeviceType does nothing at all when the name it is given
    // is already the current one, and it reports nothing when the device it
    // then tries to open fails. Both of those leave the type selected with no
    // device behind it, and initialise is the only public call that fills in
    // default device names for the current type and opens them.
    if (deviceManager.getCurrentAudioDevice() == nullptr)
        deviceManager.initialise (8, 8, nullptr, true);

    return deviceManager.getCurrentAudioDeviceType() == typeName
        && deviceManager.getCurrentAudioDevice() != nullptr;
}

void AudioEngine::tightenBufferSize()
{
    auto* device = deviceManager.getCurrentAudioDevice();

    if (device == nullptr)
        return;

    const double rate = device->getCurrentSampleRate();

    if (rate <= 0.0)
        return;

    std::vector<int> sizes;

    for (int size : device->getAvailableBufferSizes())
        sizes.push_back (size);

    const int wanted = AudioDefaults::chooseBufferSize (sizes, rate);

    if (wanted == 0 || wanted == device->getCurrentBufferSizeSamples())
        return;

    const auto previous = deviceManager.getAudioDeviceSetup();
    auto       tighter  = previous;
    tighter.bufferSize  = wanted;

    // A driver can list a size and then refuse it. Putting the working setup
    // back is better than leaving the device closed over a buffer size.
    if (deviceManager.setAudioDeviceSetup (tighter, true).isNotEmpty()
        || deviceManager.getCurrentAudioDevice() == nullptr)
        deviceManager.setAudioDeviceSetup (previous, true);
}

RecordAlign::Figures AudioEngine::getRecordFigures() const
{
    RecordAlign::Figures f;
    f.engineLatency = totalLatency.load();
    f.trimMs        = recordTrimMs.load();
    f.sampleRate    = sampleRate;

    if (auto* d = deviceManager.getCurrentAudioDevice())
    {
        f.inputLatency  = d->getInputLatencyInSamples();
        f.outputLatency = d->getOutputLatencyInSamples();
        f.bufferSize    = d->getCurrentBufferSizeSamples();

        if (d->getCurrentSampleRate() > 0.0)
            f.sampleRate = d->getCurrentSampleRate();
    }

    return f;
}

int AudioEngine::getRecordOffsetSamples() const
{
    return RecordAlign::captureOffsetSamples (getRecordFigures());
}


// ---------------------------------------------------------------------------
// Delay compensation
//
// The arithmetic is in LatencyGraph.h, which carries no JUCE and has its own
// test. It was here, and that was the wrong place for it: this is the
// calculation in the studio least able to announce that it is wrong. Nothing
// errors and nothing crackles, tracks just sit a few milliseconds apart by an
// amount that depends on which plugins are loaded. The bug that moved it out
// had a comment above it claiming the opposite of what the code did.
//
// So what is left here is only the three things that genuinely need JUCE:
// reading each plugin's reported latency, reading the routing out of the
// atomics, and pushing the answers into the delay lines. No decisions.
//
// Must be called with graphLock held.
// ---------------------------------------------------------------------------
void AudioEngine::updateLatency()
{
    // reportedLatency rather than a lambda of its own, because the deferred
    // handler compares against what this function records and the two have to
    // be the same figure. See its note in the header.
    //
    // Each plugin's figure is recorded into latencyWatch as it is read here,
    // rather than snapshotted beside this function. That is what makes the
    // watch unable to drift: what it holds is by construction what the graph
    // was computed from, and not a second read of the same plugin that could
    // disagree with it.

    // latencySetup and latencyGraph are members, reused. Everything below is
    // resize or assign on vectors that are already the right size after the
    // first call, so nothing here allocates while graphLock is held.
    auto& setup = latencySetup;

    setup.inserts.resize ((size_t) kNumInserts);
    setup.channels.resize ((size_t) kNumChannels);

    for (int i = 0; i < kNumInserts; ++i)
    {
        auto& entry = setup.inserts[(size_t) i];

        int sum = 0;
        for (int k = 0; k < kNumFxSlots; ++k)
        {
            const int reported = reportedLatency (insertSlots[(size_t) i].fx[(size_t) k].plugin.get());

            // Recorded whatever the bypass says, and summed only when the slot
            // is live. The watch's question is whether a plugin has changed
            // what it reports, which bypassing it does not alter, and every
            // path that changes a bypass already recomputes this graph itself.
            // Recording a bypassed slot as zero would make switching the
            // bypass back off look like a latency change, which clears every
            // delay line in the mixer a second time for nothing.
            latencyWatch.record (latencyLayout.fx (i, k), reported);

            const bool live = ! controls[(size_t) i].bypass[(size_t) k].load();

            if (live)
                sum += reported;

            // THE DRY LEG OF THIS SLOT'S OWN MIX, which is the one delay in the
            // mixer that is not in the graph at all.
            //
            // It lines the unprocessed copy up with what the plugin gave back,
            // inside the slot, so that the slot's output is uniformly late by
            // this plugin's figure at every position of the mix control and
            // `fxLatency` above stays exactly what it was. Without it a partly
            // dry slot is a comb filter whose nulls depend on which plugin is
            // loaded: see SlotMix.h for what that sounds like and why no other
            // arrangement is representable here.
            //
            // Sized to this plugin's own figure rather than to `graph.widest`,
            // which is what every other delay in this function uses, and the
            // configuration that makes the difference is named exactly because
            // the first version of this comment named the wrong one and an
            // audit measured it. It said a mixer whose inserts all report the
            // same latency leaves `widest` at zero. The first half is true,
            // every `insertDelay` is then zero, and the conclusion does not
            // follow: `widest` is the greater of `masterIn` and the slowest
            // instrument, and `masterIn` is the largest `outLat` over the
            // inserts, so with every insert reporting 4096 `widest` is 4096.
            //
            // The configuration where `widest` really is zero with a latent
            // plugin loaded is **a plugin on insert 0**, because the forward
            // pass starts at insert 1 and `outLat[0]` is never written. A line
            // sized to zero there would clamp this delay to a block and align
            // nothing, and a blend on a master bus compressor is the most
            // ordinary use of this control there is, which is the same reason
            // ProjectIO gives for writing the attribute on the master at all.
            //
            // Zero when the slot is bypassed, which is what `fxLatency` already
            // says about it, and `setDelay` flushes the line on the way. Ardour
            // does both for its own un-processed path around a plugin:
            // `signal_latency()` returns 0 when the insert is inactive and the
            // delay buffers are flushed (`plugin_insert.cc:1405`).
            //
            // `prepare` can allocate, and this is inside the critical section.
            // That is the cost the deferred latency handler's own note already
            // sets out for every align in the mixer, accepted by CLAUDE.md as
            // "a chance of a dropped block every time somebody clicks a bypass
            // button". It grows only when a plugin reports more than it did.
            // Bounded, which `reportedLatency` itself is not: it clamps the
            // bottom of what a plugin says and not the top. One `widest`
            // figure used to size every line in the mixer and there is now a
            // line per slot, so a plugin reporting a nonsense figure asks for
            // it 136 times, and `reported + blockSize + 1` is a signed overflow
            // for a figure near the top of an int. The ceiling is far above any
            // real plugin: a quarter of a second of lookahead at 48 kHz is
            // 12000 samples and the worst mastering processors report a few
            // tens of thousands. A plugin that claims more than twenty seconds
            // is broken, and what it gets is a blend aligned to the ceiling
            // rather than an allocation sized to its claim.
            const int dryDelay = std::min (live ? reported : 0, SlotMix::maxDryDelay);

            auto& fxSlot = insertSlots[(size_t) i].fx[(size_t) k];
            fxSlot.dryAlign.prepare (2, dryDelay, std::max (blockSize, 1));
            fxSlot.dryAlign.setDelay (dryDelay);
        }

        entry.fxLatency = sum;

        // An insert carrying a live input is exempt from compensation, and
        // several can be at once: recording a band is a microphone on each of
        // several inserts, and every one of those players has to be able to
        // play. Deliberately not conditioned on the per insert arm, which
        // changes without a graph update: being exempt when it did not have
        // to be costs the alignment of other material on that insert, which
        // is the trade already documented for monitoring, while being
        // compensated when it should not be is unplayable latency.
        //
        // MonitorRule::mayBeAudible is asked rather than this deciding,
        // because the audio path's own answer comes out of the same header and
        // the two have to agree: anything mixMonitorInput can make audible,
        // this must already have exempted. An insert whose input is opened
        // without the graph knowing is the fault with no symptom, which is a
        // player hearing themselves through whatever plugins happen to be
        // loaded elsewhere, with nothing on screen to say so. That implication
        // is enumerated over the whole state space in MonitorRuleTest.
        //
        // The override is read here and the arm and the recorder are not, and
        // that is the whole distinction mayBeAudible exists to draw: an
        // override changes on the message thread and takes the graph lock, so
        // the graph may depend on it, while the arm changes without telling
        // the graph anything.
        //
        // `assigned` rather than resolving the assignment against the device,
        // which is the weaker of the two readings of "has an input". Weaker in
        // the safe direction: resolving implies assigned, because
        // InputSource::resolve is only reached for an assigned choice, so this
        // exempts a superset of what can actually be heard.
        //
        // How much of a superset is small, and the first version of this
        // comment got it wrong rather than loose. It said an assignment to
        // input 7 on a two input device is assigned and does not resolve.
        // InputSource::resolve clamps to the channels the device has, so that
        // strip is monitored from input 2 and resolves perfectly well; valid
        // comes back false for one reason only, a device with no input
        // channels at all. An audit found it.
        //
        // Narrowing this to the resolved reading would make the graph depend
        // on whether a device with inputs is open, which changes without a
        // graph update, which is the thing the paragraph above refuses to do.
        entry.monitored = i >= 1
                       && ! exportingFullyCompensated
                       && MonitorRule::mayBeAudible (
                              monitorMode.load(),
                              insertMonitorOverride[(size_t) i].load(),
                              InputSource::assignmentFromStored (insertInput[(size_t) i].load()).assigned);

        // Insert 0 is the master and has no send of its own to resolve, so
        // its row is left empty rather than gathered and ignored.
        entry.sendTo.resize (i == 0 ? 0 : (size_t) kNumSends);

        for (int s = 0; s < (int) entry.sendTo.size(); ++s)
            entry.sendTo[(size_t) s] = controls[(size_t) i].sendTo[(size_t) s].load();
    }

    for (int c = 0; c < kNumChannels; ++c)
    {
        auto& source  = channelSlots[(size_t) c];
        auto& channel = setup.channels[(size_t) c];

        channel.latency    = reportedLatency (source.plugin.get());
        latencyWatch.record (latencyLayout.channel (c), channel.latency);
        channel.insert     = source.insert.load();
        channel.splitBuses = source.splitBuses.load();

        if (! channel.splitBuses)
            continue;

        channel.busInsert.resize ((size_t) kMaxOutBuses);
        channel.busChannels.resize ((size_t) kMaxOutBuses);

        for (int b = 0; b < kMaxOutBuses; ++b)
        {
            channel.busInsert[(size_t) b]  = source.busInsert[(size_t) b].load();
            channel.busChannels[(size_t) b] = source.busChannelCount[(size_t) b];
        }
    }

    LatencyGraph::compute (setup, latencyGraph);

    const auto& graph = latencyGraph;
    const int   block = std::max (blockSize, 1);

    for (int c = 0; c < kNumChannels; ++c)
    {
        auto& slot = channelSlots[(size_t) c];

        slot.align.prepare (2, graph.widest, block);
        slot.align.setDelay (graph.channelDelay[(size_t) c]);

        const auto& buses = graph.busDelay[(size_t) c];

        for (size_t b = 0; b < buses.size() && b < (size_t) kMaxOutBuses; ++b)
        {
            if (slot.busChannelCount[b] <= 0)
                continue;

            slot.busAlign[b].prepare (2, graph.widest, block);
            slot.busAlign[b].setDelay (buses[b]);
        }

        // A LINE THAT IS NOT BEING PROCESSED IS EMPTIED, every time this runs,
        // and an audit found this missing. It is the one rule that keeps the
        // channel's two mixing paths honest, and without it this function's new
        // habit of leaving a line alone becomes a fault.
        //
        // `mixChannelOutput` has three exits and only one of them runs a given
        // line. A channel with no instrument is skipped before it is reached at
        // all. A split channel returns after its bus loop, so `align` is not
        // processed for as long as the split is on. An unsplit channel never
        // reaches the bus loop, and `LatencyGraph::compute` does not even
        // publish a `busDelay` for it, so the bus lines above are not prepared,
        // not given a delay and not processed.
        //
        // So each of those lines is frozen rather than draining: it holds what
        // it held at the moment it went out of use, for as long as it stays out
        // of use, which can be minutes. `prepare` used to empty it on every
        // recompute, which meant it was always empty when it came back. Now
        // that prepare leaves an unchanged line alone, folding a split drum
        // machine back to stereo and splitting it again would hand back up to
        // the widest delay in the graph of audio from before the fold, at full
        // level, on top of the current mix: 85 ms behind a 4096 sample plugin,
        // measured. It is the same fault `SlotMix::canSkipDryTap` already names
        // for the dry leg, "a fragment of the right strip from an arbitrary
        // time ago", one level up.
        //
        // Emptied as it goes out of use rather than as it comes back, which is
        // the same thing and is the safer of the two: the gesture that takes a
        // line out of use recomputes the graph, so this runs then, and nothing
        // touches the line between that recompute and the one that brings it
        // back.
        const bool heard    = slot.plugin != nullptr;
        const bool splitting = heard && slot.splitBuses.load() && slot.outputBuses > 1;

        if (! splitting)
            for (size_t b = 0; b < (size_t) kMaxOutBuses; ++b)
                slot.busAlign[b].reset();

        if (! heard || splitting)
            slot.align.reset();
    }

    for (int i = 1; i < kNumInserts; ++i)
    {
        auto& slot = insertSlots[(size_t) i];

        slot.align.prepare (2, graph.widest, block);
        slot.align.setDelay (graph.insertDelay[(size_t) i]);

        const auto& sends = graph.sendDelay[(size_t) i];

        for (size_t s = 0; s < sends.size() && s < (size_t) kNumSends; ++s)
        {
            slot.sendAlign[s].prepare (2, graph.widest, block);
            slot.sendAlign[s].setDelay (sends[s]);
        }
    }

    for (int i = 0; i < kNumInserts; ++i)
        clipDelaySamples[(size_t) i].store (graph.clipDelay[(size_t) i]);

    totalLatency.store (graph.totalLatency);

    // Which inserts are audible depends on the same routing this function has
    // just read, so it is recomputed here rather than at a second list of call
    // sites that would have to be kept in step with this one. See updateSolo.
    updateSolo();
}

void AudioEngine::resetAlignmentLines (bool alsoSlotDryLegs) noexcept
{
    for (auto& c : channelSlots)
    {
        c.align.reset();
        for (auto& busLine : c.busAlign)
            busLine.reset();
    }

    for (auto& ins : insertSlots)
    {
        ins.align.reset();
        for (auto& sendLine : ins.sendAlign)
            sendLine.reset();

        if (alsoSlotDryLegs)
            for (auto& f : ins.fx)
                f.dryAlign.reset();
    }
}

// ---------------------------------------------------------------------------
// A plugin that changed its own latency
//
// The decisions are in PluginLatencyWatch.h, which has no JUCE and is tested
// over generated sequences. What is here is the plumbing that header
// deliberately does not contain: receiving the notification, getting off
// whatever thread it arrived on, and reading what the plugins report now.
// ---------------------------------------------------------------------------
void AudioEngine::LatencyWatcher::audioProcessorChanged (juce::AudioProcessor*,
                                                         const ChangeDetails& details)
{
    // A flag and a wake up, and nothing else, which is the whole point of it.
    // JUCE's own header on this callback: "This will be called synchronously,
    // and many audio processors will call it during their audio callback. This
    // means that not only has your handler code got to be completely
    // thread-safe, but it's also got to be VERY fast, and avoid blocking. If
    // you need to handle this event on your message thread, use this callback
    // to trigger an AsyncUpdater". Ardour fixed a real deadlock here, 423a921,
    // caused by a plugin calling restartComponent from inside its own process.
    //
    // Which plugin reported is deliberately ignored. The recompute reads every
    // plugin anyway, so a report is a reason to go and look rather than a
    // description of what to look at. It also means a plugin moved between
    // slots, or between racks, needs no re-registration: the listener belongs
    // to the instance, and applyFxMove moves instances.
    if (! details.latencyChanged)
        return;

    // One atomic store, and that is the whole of the audio thread's share of
    // this. See the note on the timer in the header for why nothing is posted
    // from here.
    reported.store (true, std::memory_order_release);
}

void AudioEngine::LatencyWatcher::timerCallback()
{
    // The exchange happens BEFORE the latencies are read, and that order is
    // load bearing rather than stylistic.
    //
    // decide() consumes the outstanding report on the strength of figures the
    // caller read beforehand. So a plugin reporting in the window between that
    // read and the decision has to leave something behind. Cleared first, such
    // a report sets the atomic again and the next hop calls report() again.
    // Cleared afterwards, this hop would wipe it, the recompute would record
    // the older reading, and the studio would be stale with nothing
    // outstanding to say so. Reading and then clearing looks identical and is
    // not.
    if (reported.exchange (false, std::memory_order_acquire))
        engine.latencyWatch.report();

    // A report that arrived during a take or a bounce stays outstanding, and
    // this is what comes back for it: a take finishing is not an event this
    // object hears about, so being asked again on the next tick is the whole
    // mechanism.
    engine.serviceLatencyReports();
}

bool AudioEngine::serviceLatencyReports()
{
    // Message thread only, and the watch's outstanding flag is written from
    // nowhere else, so this read needs no lock. The flag being clear is the
    // common case by a long way, because this is reached on every tick of the
    // timer whether or not anything has reported. Reports that are not about
    // latency never get this far: audioProcessorChanged drops those itself.
    if (! latencyWatch.isOutstanding())
        return false;

    // MIDI as well as audio, which an audit asked for: applyFxMove refuses a
    // move during either and cites the same paragraph of RecordAlign.h to say
    // why, so the two had better agree about what a take is. See State.
    const PluginLatency::State state { isRecordingAudio() || isRecordingMidi(),
                                       offlineActive.load() };

    // Asked here as well as inside decide(), and the reason is the lock rather
    // than the logic: graphLock is held by renderOffline for the whole of a
    // bounce, so a thread that waits on it waits for the export. The message
    // thread doing that is a frozen window for minutes. It is not a burnt core,
    // which this comment used to claim: juce::SpinLock::enter spins twenty
    // times and then yields in a loop.
    //
    // This guard narrows the exposure and does not close it, which is worth
    // stating plainly because an audit caught the earlier version of this
    // comment claiming a proof. renderOffline stores offlineActive and then
    // sleeps 60 ms before taking the lock, so losing the race needs this
    // thread descheduled between the load below and the acquisition for longer
    // than that, which is a long preemption and not an impossible one. Every
    // other setter in this file that recomputes the graph has the same
    // exposure and has always had it; the difference here is that this one
    // arrives on a timer rather than on a click, so it is written down.
    if (state.mustWait())
        return true;

    const juce::SpinLock::ScopedLockType lock (graphLock);

    // Read under the lock, so the figures compared are the figures
    // updateLatency would read, and so nothing can record over the record
    // between the comparison and the recompute. The scratch is sized in the
    // constructor, so the gather itself cannot allocate.
    //
    // The recompute below can, and saying otherwise here would be the most
    // expensive kind of wrong comment, because this is the note somebody reads
    // before adding anything else to this critical section.
    // LatencyDelay::prepare reallocates its ring whenever the widest delay in
    // the graph grows, and a plugin raising its reported latency is exactly
    // the input that makes it grow: a limiter switching on 4096 samples of
    // lookahead reallocates every align in the mixer, a few megabytes of
    // allocator traffic, with this lock held while the audio thread is trying
    // it. That is not new and it is not this change's to fix: CLAUDE.md
    // already accepts it for every control that recomputes the graph, as "a
    // chance of a dropped block every time somebody clicks a bypass button".
    // What a recompute that grows nothing costs is now nothing at all, which
    // is the half of this that was fixed: prepare returns without touching
    // the ring when the room asked for is room it already has.
    // It is, though, the reason the comparison below is still worth making. It
    // is no longer the reason that comparison was called a correctness
    // requirement, and PluginLatencyWatch.h now says so where it made the
    // claim: what a recompute arriving at the same answer costs is this lock
    // hold and, on the one input that grows a ring, this reallocation. Both are
    // worth refusing to a notification any plugin can raise whenever it likes.
    // Neither is a wrong answer.
    for (int i = 0; i < kNumInserts; ++i)
        for (int k = 0; k < kNumFxSlots; ++k)
            latencyReportScratch[latencyLayout.fx (i, k)]
                = reportedLatency (insertSlots[(size_t) i].fx[(size_t) k].plugin.get());

    for (int c = 0; c < kNumChannels; ++c)
        latencyReportScratch[latencyLayout.channel (c)]
            = reportedLatency (channelSlots[(size_t) c].plugin.get());

    const auto action = latencyWatch.decide (latencyReportScratch.data(),
                                             latencyReportScratch.size(),
                                             state);

    // updateLatency records what it reads back into the watch, so the figures
    // compared above become the figures held, without a second pass.
    if (action == PluginLatency::Action::recompute)
        updateLatency();

    // Cannot be wait, given the guard above, and asked rather than assumed so
    // that the one place deciding whether to keep waiting stays the watch.
    return action == PluginLatency::Action::wait;
}

void AudioEngine::setSend (int insertIndex, int sendIndex, int destination, float level)
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts)
        || ! juce::isPositiveAndBelow (sendIndex, kNumSends))
        return;

    // Forward only. Allowing a send backwards would either feed a bus that has
    // already been mixed this block, or close a loop.
    const int to = (destination > insertIndex && destination < kNumInserts) ? destination : 0;

    const int wasGoingTo = controls[(size_t) insertIndex].sendTo[(size_t) sendIndex].exchange (to);

    // The ceiling is the fader's ceiling, read out of the law rather than
    // written here. It used to be unity, which no documented product has: a
    // post fader send on a track pulled 10 dB down had lost 10 dB of reverb
    // with nothing able to put it back. Ardour stops a send at its own
    // max-gain, +6 dB as shipped, and Studio One documents +10; this studio's
    // fader tops out at +10, and a mixer with one gain law is the point.
    //
    // Clamped here rather than trusted from the caller because the project
    // loader comes through this function too, so a file holding a figure this
    // build cannot reach is held at the ceiling instead of reaching the audio
    // thread.
    const float wasAt = controls[(size_t) insertIndex].sendLevel[(size_t) sendIndex]
        .exchange ((float) SendLevel::clampGain ((double) level));

    // ONLY WHEN THE DESTINATION MOVED, which is the same argument setSendTap
    // below makes for itself and which was missing here. LatencyGraph::Insert
    // carries fxLatency, sendTo and monitored, and no level of any kind, so a
    // recompute after a level change cannot arrive at a different answer than
    // the one already in the delay lines. It is work taken under the lock the
    // audio thread is only trying for.
    //
    // What made that worth fixing rather than merely tidy was what a recompute
    // used to cost, and the past tense is the point: every one of them called
    // LatencyDelay::prepare, which reset whether or not anything had grown, so
    // every one emptied all 136 slot dry legs along with every other align in
    // the mixer. One flush was the 85 ms SlotMix.h describes. A send fader has
    // no step and pushes on every value change, so a drag was one flush per
    // pixel, and a line of 4096 samples refills at one sample per sample:
    // measured on the real line in SlotMixDryLegTest, a flush every 4800
    // samples leaves a 4096 sample dry leg silent for 85 per cent of the
    // gesture and 8.18 dB down, and a flush at or inside the delay leaves it
    // silent for the whole of it. On a master bus compressor at half blend
    // that was the whole mix dropping while somebody trimmed a reverb send on
    // another strip.
    //
    // prepare no longer clears a line it has not had to grow, so a stray
    // recompute is no longer audible. This guard stays anyway and is not
    // merely tidiness: a recompute still walks the whole graph and still takes
    // the lock the audio thread is only trying for, and it can still reallocate
    // every ring in the mixer on the one input that grows them.
    //
    // The sends' own lines are no longer dropped by a level change either, and
    // that is a gain rather than a side effect: a level is not a path, so there
    // was never anything in flight for it to invalidate.
    if (wasGoingTo != to)
    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        updateLatency();
    }
    else
    {
        // THE SOLO CLOSURE STILL HAS TO FOLLOW THE AMOUNT, which the paragraph
        // above does not cover and which SoloGraph.h claimed was already
        // happening. It was not: updateLatency calls updateSolo at the end of
        // itself, so the destination branch got both and an amount change got
        // neither. Found by the audit of the send switch, since the switch
        // raised the same question one field over.
        //
        // The closure depends on the amount only through "is it above
        // nothing", so the recompute is needed only where that answer moves,
        // which is a crossing rather than a drag. Asked through
        // SoloGraph::sendCarriesAudio rather than by comparing against zero
        // here, so there is one definition of what counts as a route, and
        // through SendEnable::deliveredLevel so that a crossing on a send that
        // is switched off is correctly no crossing at all: it was delivering
        // nothing before and after.
        //
        // updateSolo alone, not updateLatency, for the reason the paragraph
        // above gives at length. That paragraph is in the past tense now: a
        // recompute of the delay lines on every crossing USED TO flush all 136
        // slot dry legs for a figure that cannot have changed, and prepare no
        // longer clears a line it has not had to grow. What is left is the walk
        // over the whole graph with the lock held, which is reason enough and
        // is the reason that still stands.
        const bool enabled = ! controls[(size_t) insertIndex].sendOff[(size_t) sendIndex].load();

        const auto wasARoute = [&] (float lvl)
        {
            return SoloGraph::sendCarriesAudio (insertIndex, to,
                                                SendEnable::deliveredLevel (enabled, lvl),
                                                kNumInserts);
        };

        if (wasARoute (wasAt) != wasARoute (controls[(size_t) insertIndex]
                                              .sendLevel[(size_t) sendIndex].load()))
        {
            const juce::SpinLock::ScopedLockType lock (graphLock);
            updateSolo();
        }
    }
}

void AudioEngine::setSendTap (int insertIndex, int sendIndex, SendTap::Tap tap) noexcept
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts)
        || ! juce::isPositiveAndBelow (sendIndex, kNumSends))
        return;

    // No graph update of any kind, and both halves of that are deliberate.
    //
    // No compensation update, because the two taps sit at the same point in
    // the latency chain: SendTap.h has the derivation and says that a pre FX
    // tap would be the one that breaks it.
    //
    // No solo update either, which is the less obvious half. A send is a
    // propagation edge for solo whatever point it is tapped at, so neither the
    // reachability matrix nor any insert's gain depends on this. Ardour's
    // Route::direct_feeds_according_to_reality walks its processors without
    // ever asking whether one is pre or post fader, which is the primary
    // source for that. A graph recompute here would be work that cannot change
    // its own answer, taken under the lock the audio thread is trying for.
    controls[(size_t) insertIndex].sendTap[(size_t) sendIndex].store (tap);
}

void AudioEngine::setSendPan (int insertIndex, int sendIndex, float position) noexcept
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts)
        || ! juce::isPositiveAndBelow (sendIndex, kNumSends))
        return;

    // Made sound before it is stored rather than after it is read. A control
    // cannot send a NaN, but a project file can, and a position that reaches
    // this atomic unchecked is one the audio thread has to check on every block
    // of every send for ever. The same reasoning Preferences.h sets out for a
    // settings file: the bound belongs where the value arrives.
    //
    // No graph update of either kind, for the reasons setSendTap gives and one
    // more: a pair of gains has no latency, confirmed negatively from Ardour,
    // where the whole panner family never mentions it. See SendPan.h.
    controls[(size_t) insertIndex].sendPan[(size_t) sendIndex]
        .store ((float) SendPan::sanitise ((double) position));
}

void AudioEngine::setSendPanOwn (int insertIndex, int sendIndex, bool ownPanner) noexcept
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts)
        || ! juce::isPositiveAndBelow (sendIndex, kNumSends))
        return;

    // The position is left exactly where it is, which is the decision Ardour
    // takes the other way and is recorded as a decision in SendPan.h and in the
    // backlog. Ardour's first unlink jumps to centre, because it rebuilds the
    // panner over a Pannable that has no state yet and every panner constructor
    // resets one of those; its second unlink returns to where the send was
    // left. That is a side effect of `_has_state` rather than a designed
    // behaviour, and a send whose position is thrown away by a click somewhere
    // else is worse than one that remembers it.
    controls[(size_t) insertIndex].sendPanOwn[(size_t) sendIndex].store (ownPanner);
}

void AudioEngine::setSendEnabled (int insertIndex, int sendIndex, bool enabled) noexcept
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts)
        || ! juce::isPositiveAndBelow (sendIndex, kNumSends))
        return;

    // No updateLatency, and the reason is at the declaration rather than here
    // because it is a decision taken against the one reference that can be
    // read on it. Nothing else is touched either: the level, the destination,
    // the tap and the position are what the switch exists to leave alone, and
    // the fade is the ramp routeSends already runs on a target that has moved.
    controls[(size_t) insertIndex].sendOff[(size_t) sendIndex].store (! enabled);

    // THE SOLO CLOSURE, THOUGH, WHICH IS NOT THE SAME QUESTION AS THE DELAY,
    // and leaving it out was the one real fault the audit of this feature
    // found. Solo asks which inserts have to stay audible, and a send is a
    // route for that purpose while it carries audio. A send that has just been
    // switched off does not, so the closure has to be recomputed or soloing
    // its destination keeps the sending insert audible at full level: see
    // SendEnable::deliveredLevel for the measurement.
    //
    // updateSolo and NOT updateLatency, which is the whole reason this is
    // cheap enough to do on a button. updateLatency calls LatencyDelay::prepare
    // on everything, which used to empty all 136 slot dry legs whether or not
    // anything had grown, and setSend was fixed once already for doing that on
    // every pixel of a drag. prepare no longer clears a line it has not had to
    // grow, so the audible half of that is gone; the walk over the whole graph
    // under the lock the audio thread is only trying for is not. Nothing here
    // changes a path, so there is nothing in flight for a recompute to
    // invalidate and nothing for it to arrive at either.
    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateSolo();
}

void AudioEngine::setMuteAffectsPreFaderSends (bool shouldAffect)
{
    muteAffectsPreFaderSends.store (shouldAffect);

    // This one does change an answer, for every insert at once: it decides
    // whether the pre fader point is in the mute set, so it is what
    // preFaderSendGain is made of.
    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateSolo();
}

// ---------------------------------------------------------------------------
/** Works out which inserts are audible, and what each one's output is
    multiplied by.

    The rule, what it was checked against, and what it costs are all in
    SoloGraph.h. Everything that needs JUCE is here: reading the routing and
    the three flags out of the atomics, and publishing the answers.

    This hangs off the end of updateLatency rather than having its own set of
    call sites, and that is deliberate. The closure reads exactly the routing
    updateLatency has just read, and every path that changes a signal route in
    this studio already has to call updateLatency under the graph lock:
    loading or removing a plugin, bypassing an effect, moving a channel to
    another insert, changing a send, splitting a channel's buses. A second
    list of call sites to keep in step with that one is a list that will fall
    out of step, and the symptom would be an insert audible or silent for a
    routing that no longer exists.

    Ardour needs two further pieces of code for exactly this, one correcting
    its counters at both ends when an aux send appears or disappears and one
    zeroing a route's solo before removing it, and it still ships a repair
    path for the counters that leak anyway.

    Must be called with graphLock held. It allocates nothing: soloSetup and
    soloResult are members, and everything below is assign or resize on
    vectors that are already the right size after the first call.
*/
// ---------------------------------------------------------------------------
GainRamp::Targets AudioEngine::insertTargets (int index, PanLaw::Law law,
                                              PanLaw::Mode* modeUsed) const noexcept
{
    const auto& ctl = controls[(size_t) index];

    const auto mode = ctl.panMode.load();

    if (modeUsed != nullptr)
        *modeUsed = mode;

    // What a fader position means is FaderLaw.h's and which pair of gains a
    // pan position means is PanLaw.h's, and both are tested, because neither
    // can announce that it is wrong: a law a decibel out does not error, does
    // not crackle and looks entirely normal on a meter.
    const auto pan = PanLaw::gains (mode, law, (double) ctl.pan.load());

    // The fader and its VCA, as one number, because they are one multiply on
    // the way to the same place. VcaGroup.h has what a VCA is and why it is
    // not a route group; what matters here is where this line sits.
    //
    // **This is the only place in the engine a VCA is read, and it is the
    // reason playback and a bounce cannot disagree about one.** The comment
    // over this function's caller says that the fader, the pan and solo "meet
    // in insertTargets, which both this and the latch read, so the mixer and a
    // bounce cannot disagree about where a gain is going". A VCA applied
    // anywhere else would be exactly the divergence CLAUDE.md warns about:
    // anything added to playback and not to the export makes a bounce sound
    // different from what was heard, and a VCA pulling four strips down 3 dB
    // is not a subtle difference to find later in a finished file.
    //
    // It also means a VCA move travels through the gain ramp that is already
    // here, like the fader it is multiplied into, so moving one cannot step.
    // A gain that steps between blocks puts a broadband click into the master
    // chain at whatever level the mix is sitting at, and a VCA does it to up
    // to sixteen strips at once.
    //
    // An unassigned strip is multiplied by unity rather than branching around
    // the multiply, so the assigned and unassigned paths are one line and
    // cannot drift apart. There is a ternary, and it chooses a position rather
    // than choosing whether a VCA applies at all, which is the distinction: the
    // arithmetic below it is the same either way. `Vca::unityPosition` is exactly `FaderLaw::unityPosition`, whose
    // gain is exactly 1.0, so this is not an approximation of leaving the
    // strip alone: it is bit identical to it, which the test asserts over the
    // whole travel.
    const int vca = ctl.vca.load();

    const double vcaPosition = Vca::isVca (vca)
        ? (double) vcaPositions[(size_t) vca].load()
        : Vca::unityPosition;

    return { (double) soloGain[(size_t) index].load(),
             Vca::composite ((double) ctl.volume.load(), vcaPosition),
             pan.left,
             pan.right };
}

void AudioEngine::latchGainRamps (PanLaw::Law law)
{
    for (int i = 0; i < kNumInserts; ++i)
    {
        auto& ctl  = controls[(size_t) i];
        auto& slot = insertSlots[(size_t) i];

        PanLaw::Mode panMode = PanLaw::defaultMode;

        const auto stripTargets = insertTargets (i, law, &panMode);

        stripRamps[(size_t) i].latch (stripTargets);

        // The input stage too, and for the same reason as everything else in
        // this function: a bounce taken straight after a polarity flip would
        // otherwise start with the tail of that flip on the front of the file,
        // and a bounce with a trim set would fade from unity to it across the
        // front. How long that fade would be is the trim's own business, not a
        // fixed figure: the ramp is a slew limiter, so it is the distance over
        // the step, which at +20 dB is nine gain units and 45 ms. StripInput.h
        // sets out why the stage's times go with its trim.
        // Insert 0's stage does nothing, so this puts its ramps at unity.
        slot.inputRamps.latch (insertInputStage (i));

        // And the width, for the reason this whole function exists: a bounce
        // taken straight after a strip was narrowed would otherwise widen
        // across the front of the file, and the first block of a render would
        // carry the tail of a gesture the renderer never saw. Ardour does the
        // same thing in two places for the same reason, which GainRamp.h cites.
        widthRamps[(size_t) i].latch ((double) controls[(size_t) i].width.load());

        // Every slot's blend, for the same reason again: a bounce taken
        // straight after somebody dialled a compressor back to a third would
        // otherwise travel from the whole of the processed signal down to that
        // third across the front of the file. Five milliseconds of a mix that
        // was never set is exactly the kind of fault that sounds like nothing.
        for (int k = 0; k < kNumFxSlots; ++k)
            slot.fx[(size_t) k].dryRamp.latch ((double) ctl.fxDry[(size_t) k].load());

        for (int sendIndex = 0; sendIndex < kNumSends; ++sendIndex)
        {
            const int to = ctl.sendTo[(size_t) sendIndex].load();

            // Forward only, so anything else is off and feeds nothing. Same
            // test as routeSends makes, and it has to be the same test: a
            // ramp latched to a level whose destination the send loop then
            // refuses would sit at that level forever without ever being
            // applied, and would be the level the send jumped to the moment a
            // valid destination was chosen.
            const bool valid = to > i && to < kNumInserts;

            // The tap too, for the same reason and with the same consequence
            // if it is left out: a render whose first block found a tap
            // different from the one in sendActiveTap would read that as a tap
            // change and fade the send in from nothing over the first few
            // milliseconds of the bounce. Nothing about that looks wrong, and
            // it would be a bounce quietly different from what was heard.
            const auto tap = ctl.sendTap[(size_t) sendIndex].load();

            slot.sendActiveTo[(size_t) sendIndex]  = to;
            slot.sendActiveTap[(size_t) sendIndex] = tap;
            slot.sendTapLatched[(size_t) sendIndex] = tap;

            // And no crossfade in progress, for the same reason as the rest of
            // this: a render that inherited one would spend its first few
            // milliseconds mixing in a tap the send is no longer on.
            slot.sendTapFade[(size_t) sendIndex]  = 0.0;
            slot.sendFadeGain[(size_t) sendIndex] = 0.0;
            slot.sendFadePanL[(size_t) sendIndex] = 1.0;
            slot.sendFadePanR[(size_t) sendIndex] = 1.0;
            slot.sendFadeFrom[(size_t) sendIndex] = tap;

            // Not off the raw knob position, so that a render of a muted
            // strip with a pre fader send starts at the level that strip is
            // actually sending at instead of ramping down to it across the
            // front of the file. That part is SendTap::levelTarget's doing and
            // predates the switch.
            // Through SendEnable::levelTarget, which is the one composition
            // point: a switch honoured in routeSends and not here would be
            // exactly the playback against export divergence CLAUDE.md puts
            // first. A bounce would open with a switched off send at full
            // level and ramp it down across the front of the file, which is
            // not what was heard and does not sound like anything wrong.
            slot.sendRamp[(size_t) sendIndex].latch (
                valid ? SendEnable::levelTarget (! ctl.sendOff[(size_t) sendIndex].load(),
                                                 tap, (double) ctl.sendLevel[(size_t) sendIndex].load(),
                                                 (double) preFaderSendGain[(size_t) i].load())
                      : 0.0);

            // And the send's pan, for the reason this whole function exists: a
            // bounce taken straight after somebody moved a send off the strip's
            // pan would otherwise travel from the strip's position to the
            // send's across the front of the file.
            //
            // Through SendPan::target rather than off the position, for the
            // same reason the level above goes through SendEnable::levelTarget: a
            // send that follows the strip has a position of its own that it is
            // not using, and latching to that would put every linked send at
            // centre for the length of the render.
            {
                const auto pan = SendPan::target ({ (double) ctl.sendPan[(size_t) sendIndex].load(),
                                                    ctl.sendPanOwn[(size_t) sendIndex].load() },
                                                  tap,
                                                  { stripTargets.left, stripTargets.right },
                                                  panMode, law);

                slot.sendPanLeft [(size_t) sendIndex].latch (pan.left);
                slot.sendPanRight[(size_t) sendIndex].latch (pan.right);
            }

            // Nothing is fading, so there is nothing left to drain. A render
            // that inherited a flush would spend its first blocks emptying a
            // line on behalf of a fade that happened before the bounce began.
            slot.sendFlush[(size_t) sendIndex] = 0;
        }

        // Nothing has been copied into it yet for whatever is about to run, and
        // a stale copy is the one thing a pre fader send must not be allowed to
        // read. processInsert fills it before routeSends looks every block, so
        // this only has to be true for the first one.
        slot.preFaderReady = false;

        // And the other copy's flag, which is in exactly the same position: a
        // stale copy is the one thing a send must not be allowed to read, and
        // defending one of the two and not the other would have been a
        // distinction with no reason behind it.
        slot.prePanReady = false;
    }
}

void AudioEngine::updateSolo()
{
    auto& setup = soloSetup;

    setup.inserts.resize ((size_t) kNumInserts);

    setup.settings.soloMuteGain      = soloMuteGain.load();
    setup.settings.soloOverridesMute = soloOverridesMute.load();

    // The one setting the pre fader point answers to. It is folded into a gain
    // here rather than being read on the audio thread, so that the mixing loop
    // asks one question of one number whichever tap a send is on.
    setup.settings.muteAffectsPreFaderSends = muteAffectsPreFaderSends.load();

    for (int i = 0; i < kNumInserts; ++i)
    {
        auto& entry = setup.inserts[(size_t) i];
        auto& ctl   = controls[(size_t) i];

        entry.selfSoloed = ctl.solo.load();
        entry.muted      = ctl.mute.load();
        entry.isolated   = ctl.soloIsolate.load();

        // Insert 0 is the master and has no send of its own, so its row is
        // left empty rather than gathered and ignored, which is what
        // updateLatency does with the same row.
        entry.sendTo.resize (i == 0 ? 0 : (size_t) kNumSends);

        entry.sendLevel.resize (entry.sendTo.size());

        for (int sendIndex = 0; sendIndex < (int) entry.sendTo.size(); ++sendIndex)
        {
            entry.sendTo[(size_t) sendIndex]    = ctl.sendTo[(size_t) sendIndex].load();

            // The level as well as the destination, because a send turned all
            // the way down carries no audio and routeSends skips it. See
            // SoloGraph::sendCarriesAudio for what counting it anyway would
            // do to soloing an effects return.
            //
            // THE AMOUNT IT IS DELIVERING AT, not the amount on the knob, and
            // the difference is the switch. A send that is switched off carries
            // no audio for exactly the same reason one turned down carries
            // none, so it has to arrive here as the same thing: an audit found
            // this missing and measured what it came to, which was soloing a
            // reverb bus and hearing the full level dry vocal that feeds it.
            // SendEnable::deliveredLevel is the one place the two ways of
            // switching a send off are made indistinguishable.
            entry.sendLevel[(size_t) sendIndex]
                = SendEnable::deliveredLevel (! ctl.sendOff[(size_t) sendIndex].load(),
                                              ctl.sendLevel[(size_t) sendIndex].load());
        }
    }

    SoloGraph::compute (setup, soloResult);

    anySoloed.store (soloResult.anySoloed);

    for (int i = 0; i < kNumInserts; ++i)
    {
        const auto& state = soloResult.inserts[(size_t) i];

        soloGain[(size_t) i].store (state.gain);
        preFaderSendGain[(size_t) i].store (state.preFaderSendGain);
        soloedByOthers[(size_t) i].store (state.soloedByOthers);
        mutedByOthersSoloing[(size_t) i].store (state.mutedByOthersSoloing);
    }
}

// ---------------------------------------------------------------------------

void AudioEngine::setMute (int insert, bool shouldMute)
{
    if (! juce::isPositiveAndBelow (insert, kNumInserts))
        return;

    controls[(size_t) insert].mute.store (shouldMute);

    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateSolo();
}

void AudioEngine::setSolo (int insert, bool shouldSolo)
{
    // Never the master. Soloing the thing every other insert is summed into
    // would mean soloing the whole mix, and the strip does not offer it;
    // this is the guard for a project file that says otherwise. Ardour draws
    // the same line with Route::can_solo.
    if (insert < 1 || insert >= kNumInserts)
        return;

    controls[(size_t) insert].solo.store (shouldSolo);

    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateSolo();
}

void AudioEngine::setSoloIsolate (int insert, bool shouldIsolate)
{
    if (insert < 1 || insert >= kNumInserts)
        return;

    controls[(size_t) insert].soloIsolate.store (shouldIsolate);

    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateSolo();
}

//==============================================================================
// ---- MIDI remote control ----------------------------------------------------

double AudioEngine::remoteControlValue (MidiRemote::Target target, int insert) const noexcept
{
    if (! juce::isPositiveAndBelow (insert, kNumInserts))
        return 0.0;

    const auto& ctl = controls[(size_t) insert];

    switch (target)
    {
        case MidiRemote::Target::pan:   return (double) ctl.pan.load();
        case MidiRemote::Target::fader: return (double) ctl.volume.load();

        // A button has nothing to take over, so nothing asks for its value.
        // Answering with the control's own state would be worse than
        // answering with nothing, because it would read as though a takeover
        // rule were being applied to it.
        case MidiRemote::Target::mute:
        case MidiRemote::Target::solo:
        default:                        return 0.0;
    }
}

void AudioEngine::applyMidiRemote()
{
    // Tried, never taken. The whole of CLAUDE.md's first rule is in this
    // line: the message thread holds this lock while it edits the table, and
    // a block that waited for it would be a block that missed its deadline.
    const juce::SpinLock::ScopedTryLockType lock (graphLock);

    if (! lock.isLocked())
        return;

    // Nothing mapped and nothing being learned is the ordinary case for a
    // project that has never used this, so it costs one comparison.
    if (remoteMap.count == 0 && remoteLearn.load() < 0)
        return;

    bool tookAny = false;
    remoteFiltered.clear();

    // Every message is copied across and the block is swapped only if
    // something was taken, rather than scanned first and rebuilt second.
    // One pass means one behaviour: a second pass would have to decide again
    // which messages were the mixer's, and learning changes that answer part
    // way through, so the two passes could disagree about the message that
    // armed it.
    //
    // What that relies on, stated because it is a reliance and not an
    // assumption: `addEvent` re-reads the bytes to work out an event's real
    // length and adds nothing at all if they are not a valid message, so a
    // malformed event in this block would be dropped rather than passed on.
    // Everything in `liveMidi` at this point came out of
    // juce::MidiMessageCollector, which builds it from whole MidiMessages, so
    // there is nothing malformed in it to lose. The order survives: the
    // iteration is in order and addEvent keeps the buffer sorted, placing an
    // event at an existing position after the ones already there.

    // meta.data rather than meta.getMessage(), which is the discipline this
    // file already states further down and which matters more here than
    // anywhere: juce::MidiMessage keeps four bytes inline and mallocs for
    // anything longer, so building one per message would allocate on the
    // audio thread for every system exclusive message a control surface
    // sends, and a control surface is exactly what this feature is for.
    // Nothing below needs more than the three bytes of a Control Change.
    for (const auto meta : liveMidi)
    {
        bool taken = false;

        // A Control Change is status 0xB0 with the channel in the low nibble
        // and three bytes in all. Read off the bytes rather than through
        // MidiMessage for the reason above, and masked to seven bits because
        // that is what a data byte is.
        //
        // Controllers 120 to 127 arrive here too: they are Channel Mode
        // messages, All Notes Off among them, and they are left alone without
        // a test of their own because no mapping can hold one. MidiRemote's
        // own `numControllers` is 120 and `learn` refuses anything above it,
        // so `find` can never match one. The guard is in the one place rather
        // than in two that could disagree.
        if (meta.numBytes == 3 && (meta.data[0] & 0xf0) == 0xb0)
        {
            // The table stores the nibble the status byte carries, which
            // counts channels from zero. Only the interface counts from one.
            const int channel    = meta.data[0] & 0x0f;
            const int controller = meta.data[1] & 0x7f;
            const int value      = meta.data[2] & 0x7f;

            // Read per message and not once before the loop, which is how
            // this was first written and is a fault an audit caught. A block
            // is up to twenty messages: three byte messages are 960
            // microseconds apart and a 1024 sample block is 21 milliseconds
            // at 48 kHz, so an encoder sending a pair of controllers lands
            // both of them inside one. With the flag read once, the store
            // that disarms it a few lines below moved the atomic and left the
            // local saying "still learning", so the second controller was
            // learned as well. `find` keys on the channel and the controller,
            // so it was not a replacement: the fader ended up driven by two
            // knobs, the strip's menu showed only the first of them, and
            // under pick-up or jump the second one threw the fader across
            // most of its travel. Two smaller faults went with it: every
            // later message in that block took this branch instead of being
            // applied, and the mapping was seeded from the last value in the
            // block rather than the one that made it.
            const int learning = remoteLearn.load();

            if (learning >= 0)
            {
                const int insert = learning / MidiRemote::numTargets;
                const auto target = MidiRemote::targetAt (learning % MidiRemote::numTargets);

                // The learning message seeds the mapping and is not applied:
                // it says where the hand is, which is what the takeover rule
                // needs to know and is not something the player asked to have
                // done. MidiRemote::Table::learn has the argument.
                if (remoteMap.learn (channel, controller, target, insert, kNumInserts, value))
                {
                    // Disarmed here rather than by the interface, so a second
                    // controller moved straight afterwards does not bind over
                    // the one just learned.
                    // Published from the audio thread, which is allowed:
                    // the lock is held, tried rather than taken, and these
                    // are plain atomic stores. Sixty eight of them is the
                    // price of a learn, which happens when somebody clicks a
                    // menu item, not once a block.
                    republishRemoteBindings();

                    remoteLearn.store (-1);
                    remoteMoved.fetch_add (1);
                    taken = true;
                }

                // A learn that failed, which can only be a full table, leaves
                // the message alone: it is not the mixer's, because nothing
                // was bound to it.
            }
            else if (const int index = remoteMap.find (channel, controller); index >= 0)
            {
                const auto action = remoteMap.receive (index, value,
                                                       remoteControlValue (
                                                           remoteMap.mappings[(size_t) index].target,
                                                           remoteMap.mappings[(size_t) index].insert));

                if (action.kind == MidiRemote::Action::Kind::setValue
                      && juce::isPositiveAndBelow (action.insert, kNumInserts))
                {
                    auto& ctl = controls[(size_t) action.insert];

                    // Clamped on the way in, the way the automation path at
                    // the other end of this file clamps: the header promises
                    // the range and a clamp here costs nothing, and the
                    // alternative is trusting two files to agree forever.
                    //
                    // AND AN AUTOMATION LANE STILL WINS, in this same block.
                    // `applyAutomation` runs later in the callback and writes
                    // these same two atomics from a curve, so on a strip with
                    // a volume lane under the play head a hardware fader move
                    // is applied here and reverted a few hundred lines down,
                    // and the knob does nothing while the transport is inside
                    // the curve. That is the hazard the VCA bake-in in
                    // MixerComponent.h documents at length for the same
                    // atomics, it is not introduced here, and an audit found
                    // that this path had no note about it. Written down
                    // rather than worked around: a remote that beat an
                    // automation lane would be a second answer to what a lane
                    // means, and the right fix is the write mode this studio
                    // does not have yet. See Research/BACKLOG.md.
                    if (action.target == MidiRemote::Target::pan)
                        ctl.pan.store ((float) juce::jlimit (-1.0, 1.0, action.value));
                    else
                        ctl.volume.store ((float) juce::jlimit (FaderLaw::minPosition,
                                                                FaderLaw::maxPosition,
                                                                action.value));

                    remoteMoved.fetch_add (1);
                }
                else if (action.kind == MidiRemote::Action::Kind::toggle)
                {
                    // Queued rather than applied: setMute and
                    // applySoloGesture both take this lock properly and
                    // recompute the solo closure for the whole mixer.
                    if (remoteToggleFifo.getFreeSpace() > 0)
                    {
                        const auto scope = remoteToggleFifo.write (1);
                        scope.forEach ([&] (int i)
                        {
                            remoteToggleRing[(size_t) i] = { action.insert,
                                                             action.target == MidiRemote::Target::solo };
                        });
                    }

                    // A dropped toggle is a full queue, which is sixty four
                    // presses inside twenty milliseconds. Not counted as a
                    // move, because nothing moved.
                }

                // Taken whatever the takeover rule decided. A refused message
                // is still the mixer's: delivering it to the instrument
                // because a fader declined to move would make a knob's effect
                // depend on where the fader happened to be.
                taken = true;
            }
        }

        if (taken)
            tookAny = true;
        else
            remoteFiltered.addEvent (meta.data, meta.numBytes, meta.samplePosition);
    }

    if (tookAny)
        liveMidi.swapWith (remoteFiltered);
}

void AudioEngine::serviceRemote()
{
    const int ready = remoteToggleFifo.getNumReady();

    if (ready <= 0)
        return;

    int applied = 0;

    {
        const auto scope = remoteToggleFifo.read (ready);

        scope.forEach ([&] (int i)
        {
            const auto toggle = remoteToggleRing[(size_t) i];

            if (! juce::isPositiveAndBelow (toggle.insert, kNumInserts))
                return;

            // Through the same calls the buttons on the strip make, which is
            // what keeps one answer to what solo means. applySoloGesture with
            // no modifier is a plain click, so an exclusive solo project stays
            // exclusive when the solo arrives from a footswitch.
            if (toggle.solo)
                applySoloGesture (toggle.insert, false);
            else
                setMute (toggle.insert, ! isMuted (toggle.insert));

            ++applied;
        });
    }

    if (applied > 0)
        remoteMoved.fetch_add (applied);
}

bool AudioEngine::learnRemote (MidiRemote::Target target, int insert)
{
    if (! MidiRemote::isValidTarget (target, insert, kNumInserts))
        return false;

    remoteLearn.store (insert * MidiRemote::numTargets + (int) target);
    return true;
}

void AudioEngine::cancelRemoteLearn()
{
    remoteLearn.store (-1);
}

void AudioEngine::forgetRemote (MidiRemote::Target target, int insert)
{
    const juce::SpinLock::ScopedLockType lock (graphLock);
    remoteMap.forgetTarget (target, insert);
    republishRemoteBindings();
}

void AudioEngine::republishRemoteBindings() noexcept
{
    for (auto& entry : remoteBinding)
        entry.store (0);

    for (int i = 0; i < remoteMap.count; ++i)
    {
        const auto& m = remoteMap.mappings[(size_t) i];

        if (! juce::isPositiveAndBelow (m.insert, kNumInserts))
            continue;

        const auto slot = (size_t) (m.insert * MidiRemote::numTargets + (int) m.target);

        // The FIRST mapping pointing at a control wins the published entry,
        // because that is what the strip has always shown and because a
        // control can be reached from more than one controller. The strip
        // says so in its own words rather than pretending there is only one.
        if (remoteBinding[slot].load() == 0)
            remoteBinding[slot].store (1 + m.channel * 128 + m.controller);
    }
}

bool AudioEngine::remoteMappingFor (MidiRemote::Target target, int insert,
                                    int& channel, int& controller) const noexcept
{
    if (! juce::isPositiveAndBelow (insert, kNumInserts))
        return false;

    const int stored = remoteBinding[(size_t) (insert * MidiRemote::numTargets
                                                 + (int) target)].load();

    if (stored == 0)
        return false;

    channel    = (stored - 1) / 128;
    controller = (stored - 1) % 128;
    return true;
}

int AudioEngine::numRemoteMappings()
{
    const juce::SpinLock::ScopedLockType lock (graphLock);
    return remoteMap.count;
}

bool AudioEngine::remoteMappingAt (int index, int& channel, int& controller,
                                   MidiRemote::Target& target, int& insert)
{
    const juce::SpinLock::ScopedLockType lock (graphLock);

    if (index < 0 || index >= remoteMap.count)
        return false;

    const auto& m = remoteMap.mappings[(size_t) index];
    channel    = m.channel;
    controller = m.controller;
    target     = m.target;
    insert     = m.insert;
    return true;
}

bool AudioEngine::addRemoteMapping (int channel, int controller,
                                    MidiRemote::Target target, int insert)
{
    const juce::SpinLock::ScopedLockType lock (graphLock);
    const bool added = remoteMap.add (channel, controller, target, insert, kNumInserts);
    republishRemoteBindings();
    return added;
}

void AudioEngine::clearRemoteMappings()
{
    remoteLearn.store (-1);

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        remoteMap.clear();
        republishRemoteBindings();
    }

    // The table first and the queue second, and the order is the whole of it:
    // with no mappings left the audio thread cannot queue another toggle, so
    // what is drained here is everything there will ever be. The other way
    // round, a message matched between the drain and the clear would survive.
    //
    // An audit found what this is for. A footswitch pressed within twenty
    // milliseconds of opening another project had its mute applied after the
    // new project's own mutes had been set from its file, so the song opened
    // with a strip muted that its file did not say was muted and nothing on
    // screen to say why. `serviceRemote` runs on a timer and `resetEngine`
    // runs on the message thread between two of its ticks, which is what
    // leaves the gap.
    //
    // Drained by reading rather than by `reset`, which is the same choice
    // `startMidiRecording` makes a few hundred lines up and for the same
    // reason: AbstractFifo's reset is not safe against a writer, and reading
    // is what a consumer is allowed to do.
    const auto scope = remoteToggleFifo.read (remoteToggleFifo.getNumReady());
    (void) scope;
}

void AudioEngine::setRemoteTakeover (MidiRemote::Takeover rule, int threshold)
{
    const juce::SpinLock::ScopedLockType lock (graphLock);
    remoteMap.takeover = rule;
    remoteMap.threshold = std::clamp (threshold, MidiRemote::minThreshold, MidiRemote::maxThreshold);
}

MidiRemote::Takeover AudioEngine::getRemoteTakeover()
{
    const juce::SpinLock::ScopedLockType lock (graphLock);
    return remoteMap.takeover;
}

int AudioEngine::getRemoteThreshold()
{
    const juce::SpinLock::ScopedLockType lock (graphLock);
    return remoteMap.threshold;
}


void AudioEngine::setInsertTrimDb (int index, double db) noexcept
{
    if (index <= 0 || index >= kNumInserts)
        return;

    // Clamped on the way in as well as on the way out, so the atomic never
    // holds a figure outside the control's range. The reading side clamps too,
    // because it is also the loading path.
    controls[(size_t) index].trimDb.store ((float) StripInput::clampTrimDb (db));
}

void AudioEngine::setInsertVca (int index, int vca) noexcept
{
    if (index <= 0 || index >= kNumInserts)
        return;

    // Resolved rather than trusted, because the project loader comes through
    // here too. A file naming a VCA this build does not have becomes
    // unassigned rather than landing on a neighbouring master: losing a
    // grouping is a mix that is less than it was, while putting a strip under
    // the wrong master is a mix that is wrong, and nothing about the second
    // looks broken. VcaGroup.h has that argument and where else this studio
    // makes it.
    controls[(size_t) index].vca.store (Vca::resolveAssignment (index, vca, kNumInserts));

    // No graph lock and no updateLatency, and this is the whole reason a VCA
    // is cheap rather than a second mixer pass. A VCA has no inputs, no
    // outputs, no inserts and no sends, so assigning one moves no signal, adds
    // no latency and changes nothing solo depends on. A recompute here could
    // not change its own answer, and it would be taken under the lock the audio
    // thread is only ever trying for. See the declaration.
}

int AudioEngine::getInsertVca (int index) const noexcept
{
    if (index <= 0 || index >= kNumInserts)
        return Vca::none;

    return controls[(size_t) index].vca.load();
}

void AudioEngine::setVcaPosition (int vca, double position) noexcept
{
    if (! Vca::isVca (vca))
        return;

    // Clamped to the travel on the way in, so the atomic never holds a
    // position off the end of a fader that has two physical ends. This is the
    // loading path as well as the control's, same as the trim.
    vcaPositions[(size_t) vca].store ((float) std::clamp (position,
                                                          FaderLaw::minPosition,
                                                          FaderLaw::maxPosition));
}

double AudioEngine::getVcaPosition (int vca) const noexcept
{
    if (! Vca::isVca (vca))
        return Vca::unityPosition;

    return (double) vcaPositions[(size_t) vca].load();
}

void AudioEngine::setInsertVolumeAndVca (int index, double position, int vca) noexcept
{
    if (index <= 0 || index >= kNumInserts)
        return;

    // Both stores under the graph lock, because `insertTargets` reads the
    // fader and the assignment in one expression and a block that caught them
    // half applied would be heard. The declaration has the figures, measured
    // in Tests/VcaProbe.cpp: a dip reaching 50 dB one way round and a jump
    // reaching 70 dB the other, and a strip sitting 9.5 dB above where it was
    // while an alert box tells the reader it got quieter. The audio thread
    // only tries this lock, so a block either sees both of these or neither.
    //
    // Nothing here allocates, and the arithmetic stays outside: the caller
    // hands in a position already worked out, so what runs under the lock is
    // two atomic stores and a clamp.
    const juce::SpinLock::ScopedLockType lock (graphLock);

    controls[(size_t) index].volume.store ((float) std::clamp (position,
                                                               FaderLaw::minPosition,
                                                               FaderLaw::maxPosition));

    controls[(size_t) index].vca.store (Vca::resolveAssignment (index, vca, kNumInserts));

    // Still no updateLatency, for the reason setInsertVca gives: a VCA has no
    // inputs, outputs, inserts or sends, and a fader position has never been
    // in the compensation graph either. The lock here is about two writes
    // being seen together, not about the graph changing shape.
}

void AudioEngine::setInsertMeterPoint (int index, MeterTap::Point point) noexcept
{
    // Insert 0 is refused rather than clamped to the default, so that a caller
    // asking for something the master cannot do is a no-op and not a silent
    // write of a different value. See the declaration for why the master has
    // only one position.
    if (index <= 0 || index >= kNumInserts)
        return;

    // No graph lock and no updateLatency on purpose. A meter is an
    // observation: moving one changes no signal and adds no latency, and the
    // rule that a tap point must never reach the compensation graph is
    // SendTap.h's and applies here word for word.
    controls[(size_t) index].meterPoint.store (point);
}

MeterTap::Point AudioEngine::getInsertMeterPoint (int index) const noexcept
{
    if (index <= 0 || index >= kNumInserts)
        return MeterTap::defaultPoint;

    return controls[(size_t) index].meterPoint.load();
}

MeterTap::Point AudioEngine::getInsertMeterPointInUse (int index) const noexcept
{
    if (index < 0 || index >= kNumInserts)
        return MeterTap::defaultPoint;

    return meterPointLive[(size_t) index].load();
}

double AudioEngine::getInsertTrimDb (int index) const noexcept
{
    if (index <= 0 || index >= kNumInserts)
        return 0.0;

    return (double) controls[(size_t) index].trimDb.load();
}

void AudioEngine::setInsertWidth (int index, double width) noexcept
{
    // Every insert, the master included, which is the one place this differs
    // from the trim and the polarity above. See the declaration for why the
    // master's exemption from those does not transfer to this.
    if (index < 0 || index >= kNumInserts)
        return;

    // Resolved rather than clamped, because the project loader comes through
    // here too and a file is not a control: an attribute that is not a number
    // reads back as a NaN, every comparison against which is false, so a clamp
    // would hand it straight back and both matrix coefficients would be NaN.
    // That silences this insert and everything summed into it, with nothing to
    // say where it came from. StereoWidth.h has that argument.
    controls[(size_t) index].width.store ((float) StereoWidth::resolve (width));

    // No graph lock and no updateLatency, for the same reason as setInsertVca:
    // a matrix across a pair of legs moves no signal between inserts, adds no
    // latency and changes nothing solo depends on, so a recompute here could
    // not change its own answer and would be taken under a lock the audio
    // thread only ever tries for.
}

double AudioEngine::getInsertWidth (int index) const noexcept
{
    if (index < 0 || index >= kNumInserts)
        return StereoWidth::unity;

    return (double) controls[(size_t) index].width.load();
}

void AudioEngine::setInsertTimeOffsetMs (int index, double ms) noexcept
{
    // The 0 rather than setInsertPolarity's `index <= 0`: every insert takes an
    // offset, the master included, which is the one place this differs from the
    // trim and the polarity. See the declaration for why the master's exemption
    // from those does not transfer to this.
    if (index < 0 || index >= kNumInserts)
        return;

    // Resolved rather than clamped, for the same reason the width above gives:
    // the project loader comes through here too and a file is not a control.
    // An attribute that is not a number reads back as a NaN, every comparison
    // against which is false, and a NaN read position is therefore ACCEPTED by
    // both of renderAudioClips' span tests rather than refused by them, which
    // is the opposite of what this comment said until an audit measured it. It
    // reaches ClipResampler::read, where it is cast to an int and then
    // overflowed: undefined behaviour on the audio thread. The span tests
    // refuse a NaN themselves now and this still resolves, because the point
    // of a guard at the door is that nothing behind it has to be trusted.
    // TrackOffset::clampMs carries the measurement.
    controls[(size_t) index].timeOffsetMs.store ((float) TrackOffset::clampMs (ms));

    // No graph lock and no updateLatency. Nothing else in the project moves
    // when one strip is offset: the shift is applied where that insert's own
    // clips are read, so no other path's length changes and the answer the
    // graph would recompute is the answer it already holds.
    //
    // TrackOffsetTest runs the real LatencyGraph::compute over randomised
    // mixers either side of every offset this control can produce and requires
    // every figure back bit identical. Read that for what it is: it proves the
    // graph is a pure function of its own Setup, so an offset cannot reach it
    // through anything shared, and it cannot prove that a later version could
    // not put an offset into that Setup, which no test in C++ can. The first
    // version of this comment claimed the stronger thing and an audit found
    // four copies of the claim, one of them describing a test that did not
    // exist at all.
}

double AudioEngine::getInsertTimeOffsetMs (int index) const noexcept
{
    if (index < 0 || index >= kNumInserts)
        return TrackOffset::defaultMs;

    return (double) controls[(size_t) index].timeOffsetMs.load();
}

void AudioEngine::setInsertPolarity (int index, int channel, bool shouldInvert) noexcept
{
    if (index <= 0 || index >= kNumInserts)
        return;

    auto& ctl = controls[(size_t) index];

    // Read, change, write. Safe because this is the control surface: the
    // interface is the only writer and the audio thread only reads, and it
    // reads both channels in one load, so it cannot catch a strip half
    // flipped. That is the reason the pair is one integer rather than two
    // booleans.
    auto updated = StripInput::Polarity { ctl.polarity.load() };
    updated.setInverted (channel, shouldInvert);
    ctl.polarity.store (updated.bits);
}

StripInput::Polarity AudioEngine::getInsertPolarity (int index) const noexcept
{
    if (index <= 0 || index >= kNumInserts)
        return {};

    return StripInput::Polarity { controls[(size_t) index].polarity.load() };
}

StripInput::Stage AudioEngine::insertInputStage (int index) const noexcept
{
    StripInput::Stage stage;

    // Insert 0 comes back as a stage that does nothing rather than as the
    // master's own numbers, so every path agrees about the master without each
    // one testing for it: the mixing loop skips it, the latch puts its ramps at
    // unity, and the save path writes nothing for it.
    if (index <= 0 || index >= kNumInserts)
        return stage;

    const auto& ctl = controls[(size_t) index];
    stage.trimDb   = (double) ctl.trimDb.load();
    stage.polarity = StripInput::Polarity { ctl.polarity.load() };

    return stage;
}

void AudioEngine::applySoloGesture (int insert, bool modifierHeld)
{
    if (insert < 1 || insert >= kNumInserts)
        return;

    const bool already = controls[(size_t) insert].solo.load();

    switch (SoloGraph::gestureFor (exclusiveSolo.load(), modifierHeld, already))
    {
        case SoloGraph::Gesture::clearAll:
            clearAllSolos();
            return;

        case SoloGraph::Gesture::exclusive:
            // Written as one pass over every insert followed by one recompute
            // rather than as a setSolo per strip: fifteen recomputes would
            // each take the graph lock, and the intermediate states are mixes
            // nobody asked for.
            for (int i = 1; i < kNumInserts; ++i)
                controls[(size_t) i].solo.store (i == insert);
            break;

        case SoloGraph::Gesture::toggle:
            controls[(size_t) insert].solo.store (! already);
            break;
    }

    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateSolo();
}

void AudioEngine::clearAllSolos()
{
    for (int i = 1; i < kNumInserts; ++i)
        controls[(size_t) i].solo.store (false);

    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateSolo();
}

void AudioEngine::setSoloSettings (float gain, bool overridesMute, bool exclusive)
{
    // Stored as it arrives, bounds and all. SoloGraph refuses a figure it
    // cannot make sense of rather than clamping it, because a clamp hands a
    // NaN straight back, and it falls back to full mute, which is both the
    // documented default and the one reading that cannot damage a mix.
    soloMuteGain.store (gain);
    soloOverridesMute.store (overridesMute);
    exclusiveSolo.store (exclusive);

    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateSolo();
}


void AudioEngine::setControlRoom (ControlRoom::State s) noexcept
{
    // Brought inside the range here as well as where it is used, so what a
    // caller reads back is what the speakers will do rather than what it
    // asked for. A settings file is the thing that puts a number out of range
    // in here, and the guard in ControlRoom.h says what a NaN one would cost.
    controlRoomDimDb.store (ControlRoom::clampDimDb (s.dimDb));
    controlRoomLatches.store (ControlRoom::pack (s));
}

ControlRoom::State AudioEngine::getControlRoom() const noexcept
{
    return ControlRoom::unpack (controlRoomLatches.load(), controlRoomDimDb.load());
}

/*
    The control room, and the one thing about it that needs saying next to the
    code rather than only in its header: this runs on the way to the speakers
    and nowhere else.

    Applied after the master, after the preview and after the click, which is
    the second deliberate choice here. Not after absolutely everything,
    and the two exceptions are worth naming rather than leaving the comment to
    overstate itself. JUCE sums the output of every audio callback added after
    this engine's into the buffer once this one has returned, and it sums its
    own Test tone in after all of them, so the loopback probe's tone and the
    Test button in Preferences > Audio both bypass this section. The first of
    those is the right way round and is load bearing: a round trip measurement
    taken through a dim or a cut would be a measurement of the control room,
    and an audit confirmed the engine is always the first callback, so the
    probe is safe by construction. The second is a reachable contradiction of
    everything below, since pressing Test while the speakers are cut or
    dimmed for somebody puts a tone out at half scale, and it is JUCE's button
    rather than one of ours. Ardour's metronome bypasses its monitor
    section entirely (session_click.cc:254-256 sends the click straight to its
    own ports) and Harrison documents the consequence, that the monitor volume
    knob does not control the click. That is the wrong trade for this studio.
    Dim is the thing you reach for while somebody is playing, and a dim that
    leaves the click at full level is not a dim. A mono check that includes a
    click which was never in the mix is not a mono check either. On a console
    everything the room hears goes through the monitor path, and that is the
    behaviour taken here: in practice the click is centred, so the fold leaves
    it alone, and what changes is that a dim dims it and a cut cuts it.

    The coefficients are slewed per sample rather than per block, for the
    reason GainRamp.h gives at length: a ramp across the buffer makes the
    gesture's length a function of the buffer size. It matters less here than
    anywhere else in the mixer, since nothing downstream of this is recorded
    or rendered, but there is one law in this engine rather than one law and
    one exception, and the exception is what somebody later would copy.
*/
void AudioEngine::applyControlRoom (float* outL, float* outR, int numSamples) noexcept
{
    if (outL == nullptr || numSamples <= 0)
        return;

    const auto state  = getControlRoom();
    const double step = GainRamp::stepPerSample (sampleRate, GainRamp::levelSeconds);
    auto& ramps = controlRoomRamps;

    // One output channel is one leg, and ControlRoom.h carries why that is a
    // figure of its own rather than the matrix with a missing column.
    if (outR == nullptr)
    {
        const double target = ControlRoom::oneChannelGain (state);

        for (int i = 0; i < numSamples; ++i)
            outL[i] = (float) (ramps.oneChannel.next (target, step) * (double) outL[i]);

        return;
    }

    const auto m = ControlRoom::matrixFor (state);

    for (int i = 0; i < numSamples; ++i)
    {
        // Both legs read before either is written, because each output is a
        // function of both inputs. Written in place one at a time, the left
        // output is fine and the right one then reads the left leg it has
        // already overwritten: under a fold the right leg would come out as
        // a quarter of the left plus three quarters of the right, which is a
        // stereo image pulled to one side rather than a fold, and it would
        // sound like a mix decision. This is the one line in here that is a
        // bug if it moves.
        const double inL = (double) outL[i];
        const double inR = (double) outR[i];

        const double ll = ramps.leftFromLeft  .next (m.leftFromLeft,   step);
        const double lr = ramps.leftFromRight .next (m.leftFromRight,  step);
        const double rl = ramps.rightFromLeft .next (m.rightFromLeft,  step);
        const double rr = ramps.rightFromRight.next (m.rightFromRight, step);

        outL[i] = (float) (ll * inL + lr * inR);
        outR[i] = (float) (rl * inL + rr * inR);
    }
}

void AudioEngine::setMonitorMode (Monitor m)
{
    if (monitorMode.load() == m)
        return;

    monitorMode.store (m);

    // Turning monitoring on takes the compensation delay off the monitored
    // insert, and turning it off puts it back, so the graph has to be redone
    // either way. See the note in updateLatency.
    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateLatency();
}

void AudioEngine::setInsertMonitorOverride (int index, MonitorRule::Override o)
{
    // Insert 0 is refused rather than clamped, the way the input and the input
    // stage are: the master takes no input, so there is nothing on it to
    // monitor, and an override stored there would be a setting that saves,
    // loads and does nothing.
    if (index <= 0 || index >= kNumInserts)
        return;

    auto& slot = insertMonitorOverride[(size_t) index];

    if (slot.load() == o)
        return;

    slot.store (o);

    // The graph has to be redone in both directions. Forcing this insert on
    // takes the compensation delay off it even when the project wide choice is
    // off, which is the one that is a correctness matter: without it the
    // player hears themselves through the full delay, which is exactly what
    // the exemption exists to prevent. Forcing it never puts the delay back,
    // because the exemption is otherwise granted for having an input wired at
    // all. See the note in updateLatency, and the Latency section of
    // MonitorRule.h for why this differs from setMonitorRule.
    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateLatency();
}

void AudioEngine::setInsertMonitorMedia (int index, MonitorRule::Media media)
{
    // Insert 0 is refused rather than clamped, the way the input, the input
    // stage and the override are: the master takes no input, so there is
    // never a monitored input on it for an arrangement to be gated under, and
    // a setting stored there would be one that saves, loads and does nothing.
    if (index <= 0 || index >= kNumInserts)
        return;

    insertMonitorMedia[(size_t) index].store (media);

    // No graph lock and no updateLatency, which is the difference from
    // setInsertMonitorOverride above and is deliberate rather than an
    // omission. The compensation exemption is about whether a live input can
    // be heard, and this setting cannot change that: MonitorRule::playbackAudible
    // reads inputAudible and never the reverse, so nothing updateLatency asks
    // can depend on it. CLAUDE.md names a forgotten updateLatency as the
    // compensation fault least able to announce itself, so the reason it is
    // absent is written here rather than left for somebody to infer.
    //
    // A plain store with no lock is also all the audio thread needs. It reads
    // this once per block in updateClipGateTargets and the answer only moves
    // a ramp target, so a change landing between two blocks is a 5 ms fade
    // rather than a discontinuity.
}

void AudioEngine::startAudioRecording()
{
    const auto   figures = getRecordFigures();
    const double rate    = figures.sampleRate > 0.0 ? figures.sampleRate : sampleRate;
    const double bps     = rate > 0.0 ? bpm.load() / 60.0 / rate : 0.0;

    // An instrument recording taps a channel's own output and has nothing to
    // do with sockets, so it keeps its own recorder and none of the input
    // ones are started.
    if (recordSource.load() >= 0)
    {
        // And no offset either, which is Ardour's CaptureTime alignment
        // rather than its ExistingMaterial one: it picks between them the
        // same way, by whether a track is fed from a physical input, and this
        // one is fed from inside the mixer.
        //
        // Nothing to put back on the converter side, since the audio never
        // leaves the studio. What is arguable is the rest of it: when the
        // notes being bounced are a pattern playing off the arrangement there
        // is nothing to correct and an offset would drag the bounce off the
        // grid, but when somebody is playing the keyboard into it live they
        // are following backing they hear late, so their performance lands
        // late by the same amount a MIDI recording does. The mode cannot tell
        // those apart, and a bounce that drifts off the grid is the worse of
        // the two, so this stays at zero.
        //
        // This used to say it was the same open problem as the MIDI tap, and
        // it is not: the tap is fed only from the hardware input and the
        // keyboard, so it knows it has a live performance and is offset. The
        // consequence is that the two halves of Rec: Instrument sound and its
        // notes would disagree with each other, which is worse than both of
        // them being late together, so the tap holds its offset at zero for
        // exactly this mode. See the tap for the other end of that.
        recorder.setCaptureOffset (0, bps);

        // Two channels, and this is the one recorder that says so flatly. It
        // taps a channel's own output inside the mixer, which is stereo
        // whatever is loaded into it, so there is no socket to ask about and
        // no mono case to detect: an instrument panned anywhere but the
        // centre genuinely differs between the two sides.
        recorder.begin (2);
        return;
    }

    // Latched here, once, for every armed strip: the figure has to be the same
    // on all of them or two microphones on one performance would come back
    // out of phase with each other.
    const int offset = RecordAlign::captureOffsetSamples (figures);

    // What the callback will see, asked once here rather than per strip. The
    // device cannot change under this: JUCE stops the callback around a device
    // restart, and this runs on the message thread, which is where a restart
    // would be driven from.
    const int deviceInputs = getInputChannelCount();

    for (int i = 1; i < kNumInserts; ++i)
    {
        const auto assignment = InputSource::assignmentFromStored (insertInput[(size_t) i].load());

        // Armed and wired. Armed with nothing plugged in would produce a file
        // of silence and a clip nobody asked for.
        if (assignment.assigned && insertArmed[(size_t) i].load())
        {
            // One channel for one instrument. A mono source is resolved to the
            // same device channel on both legs, so capturing two of them wrote
            // the performance down twice: twice the disk, twice the read, and
            // a file that calls itself stereo to everything it is handed to.
            // Which is to say the same fault InputSource.h was written for,
            // one step further down the path: the monitoring was centred and
            // the take was made stereo to centre it.
            //
            // Resolved against the device rather than taken from the choice,
            // because a pair picked on a device that has not got it falls back
            // to mono and the take has to follow it. See
            // InputSource::takeChannels.
            const auto pick = InputSource::resolve (assignment.choice, deviceInputs);

            inputRecorders[(size_t) i].setCaptureOffset (offset, bps);
            inputRecorders[(size_t) i].begin (InputSource::takeChannels (pick));
        }
    }
}

std::vector<AudioEngine::CapturedInput> AudioEngine::stopAudioRecording()
{
    std::vector<CapturedInput> captured;

    for (int i = 1; i < kNumInserts; ++i)
    {
        if (! inputRecorders[(size_t) i].isActive())
            continue;

        auto passes = inputRecorders[(size_t) i].end();

        if (! passes.empty())
            captured.push_back ({ i, std::move (passes) });
    }

    return captured;
}

bool AudioEngine::isRecordingAudio() const noexcept
{
    if (recorder.isActive())
        return true;

    for (const auto& capture : inputRecorders)
        if (capture.isActive())
            return true;

    return false;
}

void AudioEngine::setInsertInput (int insertIndex, InputSource::Assignment assignment)
{
    // Never the master. It is where every insert is summed after each has
    // been lined up, so a live input there would run through the whole master
    // chain and pick up its lookahead, which is the one thing the monitoring
    // exemption exists to prevent.
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts) || insertIndex < 1)
        return;

    const int wanted = InputSource::assignmentToStored (assignment);

    // Nothing to do when it has not moved. Worth the test: clearing every
    // input, resetting the engine and loading a project all walk every insert
    // in a loop, and without this a project open took the graph lock about
    // thirty times. The audio thread only ever tries that lock, so each one
    // is a chance of a dropped block.
    if (insertInput[(size_t) insertIndex].exchange (wanted) == wanted)
        return;

    // An insert carrying a live input is exempt from delay compensation and
    // one that has stopped carrying it is not, so the graph has to be redone.
    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateLatency();
}

void AudioEngine::setInsertArmed (int insertIndex, bool armed)
{
    if (juce::isPositiveAndBelow (insertIndex, kNumInserts) && insertIndex >= 1)
        insertArmed[(size_t) insertIndex].store (armed);
}

void AudioEngine::setFxBypass (int insertIndex, int slotIndex, bool shouldBypass)
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts)
        || ! juce::isPositiveAndBelow (slotIndex, kNumFxSlots))
        return;

    controls[(size_t) insertIndex].bypass[(size_t) slotIndex].store (shouldBypass);

    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateLatency();
}

void AudioEngine::setFxDry (int insertIndex, int slotIndex, float dry) noexcept
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts)
        || ! juce::isPositiveAndBelow (slotIndex, kNumFxSlots))
        return;

    // Clamped here rather than trusted from the caller, because the project
    // loader comes through this function too and an .ahp is hand editable XML.
    // SlotMix::clampDry sends anything that is not a number to the default
    // instead of letting it through: a NaN reaching the audio thread as a gain
    // silences the insert from this slot down, with nothing to say which slot
    // did it.
    controls[(size_t) insertIndex].fxDry[(size_t) slotIndex]
        .store ((float) SlotMix::clampDry ((double) dry));

    // No graph update, and no lock. See the note in the header: the slot's
    // latency is the plugin's reported figure at every position of this
    // control, because the dry leg inside the slot is delayed to match, so
    // there is nothing for the graph to recompute. The audio thread reads one
    // atomic and ramps toward it.
}

float AudioEngine::getFxDry (int insertIndex, int slotIndex) const noexcept
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts)
        || ! juce::isPositiveAndBelow (slotIndex, kNumFxSlots))
        return SlotMix::noDry;

    return controls[(size_t) insertIndex].fxDry[(size_t) slotIndex].load();
}

// ---------------------------------------------------------------------------
// Plugins

void AudioEngine::preparePlugin (juce::AudioPluginInstance& plugin)
{
    plugin.setPlayHead (&playHead);
    plugin.setRateAndBufferSizeDetails (sampleRate, blockSize);
    plugin.prepareToPlay (sampleRate, blockSize);
}

int AudioEngine::channelsFor (const juce::AudioPluginInstance& p)
{
    return std::max ({ 2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels() });
}

void AudioEngine::setChannelPlugin (int channel, std::unique_ptr<juce::AudioPluginInstance> plugin)
{
    if (! juce::isPositiveAndBelow (channel, kNumChannels))
        return;

    juce::AudioBuffer<float> buffer;
    std::vector<float> lastAuto, modBase, modWritten;
    std::vector<bool>  modActive;
    int channels = 2, buses = 1;
    bool sum = false;
    if (plugin != nullptr)
    {
        // Switch on every output bus, so multi-output instruments can be heard.
        // VST3 marks extra outputs as "auxiliary" and hosts often leave them off.
        plugin->enableAllBuses();
        buses = plugin->getBusCount (false);
        sum   = buses > 1;          // by default, mix them all together

        preparePlugin (*plugin);

        // Attached after prepareToPlay rather than before it. JUCE's VST3
        // client calls setLatencySamples from inside prepareToPlay, which
        // reports a change, and there is nothing for that report to tell us:
        // this function recomputes the graph a few lines below anyway.
        plugin->addListener (&latencyWatcher);

        channels = channelsFor (*plugin);
        buffer.setSize (channels, bufferCapacity());

        // Sized here, on the message thread, for the same reason the effect
        // slots size theirs here: the audio thread indexes these and must not
        // be the one to grow them.
        const auto numParams = (size_t) plugin->getParameters().size();
        lastAuto.assign (numParams, -1.0f);
        modBase.assign (numParams, 0.0f);
        modWritten.assign (numParams, -1.0f);
        modActive.assign (numParams, false);
    }

    juce::AudioBuffer<float> mixdown (2, bufferCapacity());

    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        auto& slot = channelSlots[(size_t) channel];
        old = std::move (slot.plugin);
        slot.plugin   = std::move (plugin);
        slot.buffer   = std::move (buffer);
        slot.mixdown  = std::move (mixdown);
        slot.channels = channels;
        slot.outputBuses = buses;
        slot.sumOutputs.store (sum);
        slot.splitBuses.store (false);
        slot.lastAuto = std::move (lastAuto);

        // Moved over rather than left alone, so a modulator does not carry
        // the previous plugin's resting values onto the new one's parameters
        // when the two happen to expose the same number of them.
        slot.modBase    = std::move (modBase);
        slot.modWritten = std::move (modWritten);
        slot.modActive  = std::move (modActive);

        // Where each bus sits in the plugin's buffer. Buses are not always
        // stereo and not always in order, so this is asked rather than assumed.
        for (int b = 0; b < kMaxOutBuses; ++b)
        {
            slot.busInsert[(size_t) b].store (0);
            slot.busFirstChannel[(size_t) b] = -1;
            slot.busChannelCount[(size_t) b] = 0;
        }

        if (slot.plugin != nullptr)
            for (int b = 0; b < std::min (buses, kMaxOutBuses); ++b)
                if (auto* bus = slot.plugin->getBus (false, b))
                {
                    slot.busFirstChannel[(size_t) b] =
                        slot.plugin->getChannelIndexInProcessBlockBuffer (false, b, 0);
                    slot.busChannelCount[(size_t) b] = bus->getNumberOfChannels();
                }

        // The instrument is a different instrument, so what its compensation
        // line is holding is the previous one's tail, and draining it would
        // put a fragment of the old sound into the first block of the new one.
        // The bus lines are covered by the rule in updateLatency, since the
        // split has just been switched off above; this one is not, because a
        // channel that had a plugin and has another is heard both before and
        // after. Dropped rather than drained for the reason setChannelInsert
        // gives: it is the same question about the same line.
        //
        // Before updateLatency rather than after, which does not matter and is
        // worth saying so: prepare either leaves the ring alone or carries an
        // empty history across, so an emptied line stays emptied either way.
        slot.align.reset();

        updateLatency();
    }

    if (old != nullptr)
    {
        old->removeListener (&latencyWatcher);
        old->releaseResources();
    }
}

juce::AudioPluginInstance* AudioEngine::getChannelPlugin (int channel) const noexcept
{
    return juce::isPositiveAndBelow (channel, kNumChannels) ? channelSlots[(size_t) channel].plugin.get() : nullptr;
}

void AudioEngine::setChannelInsert (int channel, int insertIndex)
{
    if (! juce::isPositiveAndBelow (channel, kNumChannels))
        return;

    const int to  = juce::jlimit (0, kNumInserts - 1, insertIndex);
    const int was = channelSlots[(size_t) channel].insert.exchange (to);

    // How far this instrument is held back depends on what else arrives at the
    // insert it now feeds.
    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateLatency();

    // AND WHAT IS IN THE LINE BELONGS TO THE INSERT IT WAS TAKEN FOR, which is
    // the rule `setSend` writes down for the same gesture one level down: audio
    // left draining after a reroute is the old destination's material arriving
    // at the new one, through its effects, its fader and its pan. It used to be
    // dropped by prepare, and only where the two inserts happened to want
    // different delays would setDelay still drop it, which is the common case
    // when the latency comes from an instrument rather than from an insert,
    // because then every insert wants the same figure. An audit found it
    // decided by accident and the opposite way from the send path.
    if (was != to)
        channelSlots[(size_t) channel].align.reset();
}

void AudioEngine::resetInstruments()
{
    const juce::SpinLock::ScopedLockType lock (graphLock);
    for (auto& c : channelSlots)
    {
        if (c.plugin == nullptr)
            continue;
        c.plugin->suspendProcessing (true);
        c.plugin->reset();
        c.plugin->releaseResources();
        preparePlugin (*c.plugin);
        c.plugin->suspendProcessing (false);
    }
    std::fill (clipNotes.begin(), clipNotes.end(), (juce::uint8) 0);
    std::fill (liveNotes.begin(), liveNotes.end(), (juce::uint8) 0);
    std::fill (livePedal.begin(), livePedal.end(), (juce::uint8) 0);
}

void AudioEngine::setChannelSumsOutputs (int channel, bool shouldSum) noexcept
{
    if (juce::isPositiveAndBelow (channel, kNumChannels))
        channelSlots[(size_t) channel].sumOutputs.store (shouldSum);
}

bool AudioEngine::getChannelSumsOutputs (int channel) const noexcept
{
    return juce::isPositiveAndBelow (channel, kNumChannels) && channelSlots[(size_t) channel].sumOutputs.load();
}

void AudioEngine::setChannelSplitsBuses (int channel, bool shouldSplit)
{
    if (! juce::isPositiveAndBelow (channel, kNumChannels))
        return;

    channelSlots[(size_t) channel].splitBuses.store (shouldSplit);

    // Each bus may now land on a different insert, so the compensation has to
    // be worked out again.
    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateLatency();
}

bool AudioEngine::getChannelSplitsBuses (int channel) const noexcept
{
    return juce::isPositiveAndBelow (channel, kNumChannels)
        && channelSlots[(size_t) channel].splitBuses.load();
}

void AudioEngine::setBusInsert (int channel, int bus, int insertIndex)
{
    if (! juce::isPositiveAndBelow (channel, kNumChannels)
        || ! juce::isPositiveAndBelow (bus, kMaxOutBuses))
        return;

    const int to  = juce::jlimit (0, kNumInserts - 1, insertIndex);
    const int was = channelSlots[(size_t) channel].busInsert[(size_t) bus].exchange (to);

    const juce::SpinLock::ScopedLockType lock (graphLock);
    updateLatency();

    // One bus of one channel, for the reason setChannelInsert gives in full.
    if (was != to)
        channelSlots[(size_t) channel].busAlign[(size_t) bus].reset();
}

int AudioEngine::getBusInsert (int channel, int bus) const noexcept
{
    if (! juce::isPositiveAndBelow (channel, kNumChannels)
        || ! juce::isPositiveAndBelow (bus, kMaxOutBuses))
        return 0;

    return channelSlots[(size_t) channel].busInsert[(size_t) bus].load();
}

juce::String AudioEngine::getBusName (int channel, int bus) const
{
    if (! juce::isPositiveAndBelow (channel, kNumChannels)
        || ! juce::isPositiveAndBelow (bus, kMaxOutBuses))
        return {};

    auto& slot = channelSlots[(size_t) channel];
    if (slot.plugin == nullptr)
        return {};

    if (auto* b = slot.plugin->getBus (false, bus))
    {
        const auto name = b->getName();
        if (name.isNotEmpty())
            return name;
    }

    return "Out " + juce::String (bus + 1);
}

int AudioEngine::getChannelOutputBuses (int channel) const noexcept
{
    return juce::isPositiveAndBelow (channel, kNumChannels) ? channelSlots[(size_t) channel].outputBuses : 0;
}

void AudioEngine::setFx (int insertIndex, int slotIndex, std::unique_ptr<juce::AudioPluginInstance> plugin)
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts) || ! juce::isPositiveAndBelow (slotIndex, kNumFxSlots))
        return;

    juce::AudioBuffer<float> scratch, dry;
    std::vector<float> lastAuto;
    int channels = 2;
    if (plugin != nullptr)
    {
        preparePlugin (*plugin);

        // After prepareToPlay, for the reason in setChannelPlugin.
        plugin->addListener (&latencyWatcher);

        channels = channelsFor (*plugin);
        scratch.setSize (channels, bufferCapacity());

        // The unprocessed copy, two channels because that is the width of the
        // insert's own buffer, which is what it is copied from and blended back
        // into. Sized here on the message thread for the same reason the
        // scratch is: the audio thread indexes it and must not be the one to
        // grow it.
        dry.setSize (2, bufferCapacity(), false, true, true);

        // Allocated here, on the message thread, because the audio thread
        // indexes it and must not be the one to grow it.
        lastAuto.assign ((size_t) plugin->getParameters().size(), -1.0f);
    }

    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        auto& slot = insertSlots[(size_t) insertIndex].fx[(size_t) slotIndex];
        old = std::move (slot.plugin);
        slot.plugin   = std::move (plugin);
        slot.scratch  = std::move (scratch);
        slot.dry      = std::move (dry);
        slot.lastAuto = std::move (lastAuto);
        slot.channels = channels;

        // Bypass is cleared before the recount, so the new plugin's delay is
        // included rather than measured as though it were switched off.
        controls[(size_t) insertIndex].bypass[(size_t) slotIndex].store (false);

        // AND THE BLEND, for the reason applyFxMove gives for carrying it: it
        // belongs to the effect and not to the slot it is sitting in. This is
        // the other place an effect leaves a slot, and an audit found it
        // missing here while applyFxMove had it. Left behind, removing a
        // saturator that had been blended to a fifth and loading an equaliser
        // into the same slot runs the equaliser at a fifth from its first
        // block, with the control having read 100 per cent for as long as the
        // slot was empty. ProjectIO's reset covers the same leak between
        // projects and cannot cover it inside one session.
        //
        // The ramp as well, and not only the control. A ramp left at the old
        // position with the control back at the default would fade the new
        // plugin in from wherever the last one was blended to, over the
        // blend's own five milliseconds, on the front of the first block it
        // ever plays.
        controls[(size_t) insertIndex].fxDry[(size_t) slotIndex].store (SlotMix::noDry);
        slot.dryRamp.latch ((double) SlotMix::noDry);

        updateLatency();
    }

    if (old != nullptr)
    {
        old->removeListener (&latencyWatcher);
        old->releaseResources();
    }
}

FxMove::Rack AudioEngine::fxRack (int insertIndex) const noexcept
{
    FxMove::Rack rack;

    // An insert that does not exist comes back with no slots in it, which every
    // plan in FxMove.h refuses, rather than as an empty rack of the usual size,
    // which they would happily plan a move over.
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts))
        return rack;

    rack.slots = kNumFxSlots;
    for (int slot = 0; slot < kNumFxSlots; ++slot)
        rack.occupied[(size_t) slot] = insertSlots[(size_t) insertIndex].fx[(size_t) slot].plugin != nullptr;

    return rack;
}

bool AudioEngine::applyFxMove (const FxMove::Plan& plan, int fromInsert, int toInsert)
{
    static_assert (kNumFxSlots <= FxMove::maxSlots,
                   "FxMove::maxSlots has to cover a whole rack: a plan writes one shift per slot");

    if (! juce::isPositiveAndBelow (fromInsert, kNumInserts)
        || ! juce::isPositiveAndBelow (toInsert, kNumInserts))
        return false;

    if (! plan.allowed)
        return false;

    // A copy plan applied here would lift the original out of `fromSlot` and
    // put it in `toSlot`, which is a plugin destroyed by a duplicate: a copy
    // plan describes two steps and this function applies three. Nothing reaches
    // it today, because `MixerComponent::moveFx` only ever builds `within` and
    // `across` plans, and applyFxCopy guards the mirror image of this at
    // length. Guarded both ways round rather than one, because a plan is a
    // value and the two kinds are a type apart only in the enum.
    if (plan.kind != FxMove::Kind::move)
        return false;

    if (! plan.movesAnything())
        return true;                  // dropped on its own slot: nothing to do, and nothing wrong

    if (! juce::isPositiveAndBelow (plan.fromSlot, kNumFxSlots)
        || ! juce::isPositiveAndBelow (plan.toSlot, kNumFxSlots)
        || plan.numShifts > kNumFxSlots)
        return false;

    if ((plan.sameRack) != (fromInsert == toInsert))
        return false;                 // a plan made for the other shape of move

    // The one restriction Avid documents on this gesture: "Plug-ins cannot be
    // moved or duplicated during recording". It is the right one to keep. A
    // move changes which plugins sit in front of which, so it moves the
    // compensation figure, and RecordAlign.h latches that figure once when a
    // take starts precisely so it cannot move partway through a performance.
    if (isRecordingAudio() || isRecordingMidi())
        return false;

    // Does the plan fit the rack this engine actually holds? The caller plans
    // over a wider view of it, where a slot whose plugin is missing from this
    // computer counts as occupied, so a shift may well read a slot that is
    // empty in here. What may never happen is a shift arriving on a slot that
    // still holds a plugin, because that overwrites it: an effect destroyed by
    // a reorder, with its automation left addressing the one that replaced it.
    // Walked through on a copy of the occupancy first so that a plan which does
    // not fit is refused whole rather than applied halfway.
    {
        bool sourceFull[kNumFxSlots] {}, destFull[kNumFxSlots] {};
        for (int slot = 0; slot < kNumFxSlots; ++slot)
        {
            sourceFull[slot] = insertSlots[(size_t) fromInsert].fx[(size_t) slot].plugin != nullptr;
            destFull[slot]   = insertSlots[(size_t) toInsert].fx[(size_t) slot].plugin != nullptr;
        }

        bool* const dest = plan.sameRack ? sourceFull : destFull;
        sourceFull[plan.fromSlot] = false;                 // the lift

        for (int i = 0; i < plan.numShifts; ++i)
        {
            const auto shift = plan.shifts[i];
            if (! juce::isPositiveAndBelow (shift.from, kNumFxSlots)
                || ! juce::isPositiveAndBelow (shift.to, kNumFxSlots)
                || dest[shift.to])
                return false;

            dest[shift.to]   = dest[shift.from];
            dest[shift.from] = false;
        }

        if (dest[plan.toSlot])
            return false;
    }

    auto& source = insertSlots[(size_t) fromInsert];
    auto& dest   = insertSlots[(size_t) toInsert];
    auto& sourceBypass = controls[(size_t) fromInsert].bypass;
    auto& destBypass   = controls[(size_t) toInsert].bypass;
    auto& sourceDry    = controls[(size_t) fromInsert].fxDry;
    auto& destDry      = controls[(size_t) toInsert].fxDry;

    // Declared out here so that whatever it is holding when the lock goes is
    // destroyed out here too. Today it comes out holding nothing worth freeing,
    // because a slot with no plugin owns no allocation: setFx moves an empty
    // scratch buffer and an empty lastAuto into a slot as it empties it. That
    // is a property of one other function rather than of anything in here, so
    // this does not lean on it. The audio thread only ever *tries* the graph
    // lock, every moment it is held is a moment a block can be dropped, and a
    // free is an allocator call like any other.
    //
    // Every step below is a swap rather than an assignment for the same reason,
    // and the reason it works is in the headers rather than in anything this
    // code does. juce::AudioBuffer's move assignment hands its allocation over
    // through juce::HeapBlock, whose own move assignment is a pointer swap, so
    // no buffer is ever freed by one of these. std::vector's is not: assigning
    // over a non empty lastAuto frees it there and then. Swapping through a
    // slot that is empty leaves every one of those frees to this local, after
    // the lock. Read out of juce_AudioSampleBuffer.h and juce_HeapBlock.h at
    // the 9.0.3 tag rather than remembered, because none of it compiles here.
    FxSlot inTransit;

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);

        // The three steps FxMove::Plan specifies, in its order. The lift has to
        // come first: a reorder slides the displaced run into the slot being
        // vacated, so the first shift's destination is that slot, and shifting
        // before lifting would overwrite the plugin being moved.
        std::swap (inTransit, source.fx[(size_t) plan.fromSlot]);
        const bool  movedBypass = sourceBypass[(size_t) plan.fromSlot].load();
        const float movedDry    = sourceDry[(size_t) plan.fromSlot].load();
        sourceBypass[(size_t) plan.fromSlot].store (false);
        sourceDry[(size_t) plan.fromSlot].store (SlotMix::noDry);

        for (int i = 0; i < plan.numShifts; ++i)
        {
            const auto shift = plan.shifts[i];
            std::swap (dest.fx[(size_t) shift.to], dest.fx[(size_t) shift.from]);

            // Bypass belongs to the effect, not to the slot it is sitting in.
            // Left behind, a displaced plugin comes back switched on and the
            // one that took its place is silently switched off, which is a
            // chain that no longer sounds like the one that was built.
            destBypass[(size_t) shift.to].store (destBypass[(size_t) shift.from].load());
            destBypass[(size_t) shift.from].store (false);

            // And the mix, for exactly the reason the bypass moves: it belongs
            // to the effect and not to the slot it is sitting in. Left behind,
            // a displaced plugin comes back at the whole of its processed
            // signal and the one that took its place is silently blended down,
            // which is a chain that no longer sounds like the one that was
            // built. The ramp and the dry line travel inside FxSlot with the
            // plugin, so only the control itself has to be carried here.
            destDry[(size_t) shift.to].store (destDry[(size_t) shift.from].load());
            destDry[(size_t) shift.from].store (SlotMix::noDry);
        }

        std::swap (dest.fx[(size_t) plan.toSlot], inTransit);
        destBypass[(size_t) plan.toSlot].store (movedBypass);
        destDry[(size_t) plan.toSlot].store (movedDry);

        // CLAUDE.md's standing rule, and this operation belongs on its list.
        // A move between inserts changes what each insert's chain costs, so it
        // moves the compensation figure for both of them and for everything
        // lined up against them. A reorder inside one insert leaves the total
        // alone for a plugin that reports a fixed latency, which is most of
        // them, and nothing here may assume that of all of them.
        updateLatency();
    }

    return true;
}

bool AudioEngine::applyFxCopy (const FxMove::Plan& plan, int fromInsert, int toInsert,
                               std::unique_ptr<juce::AudioPluginInstance> duplicate,
                               bool bypassed, float dryBlend)
{
    static_assert (kNumFxSlots <= FxMove::maxSlots,
                   "FxMove::maxSlots has to cover a whole rack: a plan writes one shift per slot");

    if (! juce::isPositiveAndBelow (fromInsert, kNumInserts)
        || ! juce::isPositiveAndBelow (toInsert, kNumInserts))
        return false;

    // A plan made for the other gesture is refused rather than applied, because
    // the two differ in what the caller has already done with the project's
    // addresses: a move relocates the source address and a copy leaves it on
    // the original. Applying a move plan here would place the duplicate where
    // the engine agrees with the plan and the automation does not.
    if (! plan.allowed || plan.kind != FxMove::Kind::copy)
        return false;

    if (duplicate == nullptr)
        return false;

    if (! juce::isPositiveAndBelow (plan.fromSlot, kNumFxSlots)
        || ! juce::isPositiveAndBelow (plan.toSlot, kNumFxSlots)
        || plan.numShifts > kNumFxSlots)
        return false;

    if ((plan.sameRack) != (fromInsert == toInsert))
        return false;

    // Avid's one documented restriction on this gesture, which names the
    // duplicate as well as the move: "Plug-ins cannot be moved or duplicated
    // during recording". A duplicate adds an effect to a chain, so it moves
    // that insert's compensation figure, and RecordAlign.h latches that figure
    // once when a take starts precisely so it cannot move partway through
    // somebody's performance.
    if (isRecordingAudio() || isRecordingMidi())
        return false;

    // Does the plan fit the rack this engine actually holds? The same question
    // applyFxMove asks and for the same reason, with one difference that is the
    // whole of this gesture: THERE IS NO LIFT. A copy takes nothing out of the
    // source, so no slot is freed before the shifts run, and a plan that
    // borrowed the source slot as room would be caught here rather than
    // overwriting the original with its own duplicate.
    //
    // Only the destination rack is walked, because that is the only rack a copy
    // writes to: when the two are one rack, the source is this one.
    {
        bool destFull[kNumFxSlots] {};
        for (int slot = 0; slot < kNumFxSlots; ++slot)
            destFull[slot] = insertSlots[(size_t) toInsert].fx[(size_t) slot].plugin != nullptr;

        for (int i = 0; i < plan.numShifts; ++i)
        {
            const auto shift = plan.shifts[i];
            if (! juce::isPositiveAndBelow (shift.from, kNumFxSlots)
                || ! juce::isPositiveAndBelow (shift.to, kNumFxSlots)
                || destFull[shift.to])
                return false;

            destFull[shift.to]   = destFull[shift.from];
            destFull[shift.from] = false;
        }

        if (destFull[plan.toSlot])
            return false;
    }

    // Everything the new slot needs, allocated out here on the message thread,
    // which is the same list setFx prepares and for the same reasons: the audio
    // thread indexes the scratch, the dry copy and lastAuto and must never be
    // the one to grow them.
    FxSlot incoming;
    preparePlugin (*duplicate);
    duplicate->addListener (&latencyWatcher);        // after prepareToPlay, as setChannelPlugin says
    incoming.channels = channelsFor (*duplicate);
    incoming.scratch.setSize (incoming.channels, bufferCapacity());
    incoming.dry.setSize (2, bufferCapacity(), false, true, true);
    incoming.lastAuto.assign ((size_t) duplicate->getParameters().size(), -1.0f);
    incoming.plugin = std::move (duplicate);

    // Clamped rather than trusted, which is the one thing this function was
    // taking on faith. Every other argument is checked, and checked against the
    // rack the engine actually holds rather than against the plan, on the
    // stated ground that a plan is a value and a caller can hand over any value
    // it likes. A blend is a value too, and SlotMix::clampDry exists because of
    // what the unclamped one does: setFxDry clamps on the way in from the
    // project loader because an .ahp is hand editable XML, and a NaN reaching
    // the audio thread as a gain silences the insert from this slot down with
    // nothing to say which slot did it. The only caller today reads the figure
    // off the original's own atomic, where it is already clamped, so this
    // changes no behaviour and closes the one gap in the guard.
    const float blend = (float) SlotMix::clampDry ((double) dryBlend);

    // The blend starts latched where it is going to sit rather than ramping to
    // it, for the reason setFx gives: a ramp left at the default would fade the
    // duplicate in from the whole of its processed signal over the blend's five
    // milliseconds, on the front of the first block it ever plays, which for a
    // duplicate of a blended effect is an audible swell that the original does
    // not have.
    incoming.dryRamp.latch ((double) blend);

    auto& dest       = insertSlots[(size_t) toInsert];
    auto& destBypass = controls[(size_t) toInsert].bypass;
    auto& destDry    = controls[(size_t) toInsert].fxDry;

    {
        const juce::SpinLock::ScopedLockType lock (graphLock);

        // Two steps rather than the move's three, and in this order. The shifts
        // come first because the duplicate's slot is only clear once they have
        // run; there is nothing to lift out of the way first, which is exactly
        // why a copy cannot borrow the source slot as room.
        for (int i = 0; i < plan.numShifts; ++i)
        {
            const auto shift = plan.shifts[i];
            std::swap (dest.fx[(size_t) shift.to], dest.fx[(size_t) shift.from]);

            // Bypass and blend belong to the effect and not to the slot, so a
            // displaced plugin takes them with it. Left behind, the chain that
            // was built is not the chain that plays: the displaced effect comes
            // back switched on and at full wet, and the duplicate arriving in
            // its slot is silently switched off or blended down. The same two
            // lines applyFxMove carries, and the same reason.
            destBypass[(size_t) shift.to].store (destBypass[(size_t) shift.from].load());
            destBypass[(size_t) shift.from].store (false);
            destDry[(size_t) shift.to].store (destDry[(size_t) shift.from].load());
            destDry[(size_t) shift.from].store (SlotMix::noDry);
        }

        std::swap (dest.fx[(size_t) plan.toSlot], incoming);
        destBypass[(size_t) plan.toSlot].store (bypassed);
        destDry[(size_t) plan.toSlot].store (blend);

        // CLAUDE.md's standing rule, and a duplicate is on its list twice over:
        // it adds a plugin's reported latency to that insert's chain, and the
        // shifts it made room with change nothing about the total only for
        // plugins that report a fixed latency, which nothing here may assume of
        // all of them.
        updateLatency();
    }

    // `incoming` now holds whatever the destination slot was holding, and it
    // was declared before the lock so that it is destroyed out here, after the
    // lock has gone. A slot with no plugin owns no allocation today, which is a
    // property of setFx and applyFxMove rather than of anything in here, so
    // this does not lean on it: a free is an allocator call like any other and
    // the audio thread only ever *tries* the graph lock.
    return true;
}

juce::AudioPluginInstance* AudioEngine::getFx (int insertIndex, int slotIndex) const noexcept
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts) || ! juce::isPositiveAndBelow (slotIndex, kNumFxSlots))
        return nullptr;
    return insertSlots[(size_t) insertIndex].fx[(size_t) slotIndex].plugin.get();
}

void AudioEngine::forgetAutomationFor (int insertIndex, int slotIndex) noexcept
{
    if (! juce::isPositiveAndBelow (insertIndex, kNumInserts)
        || ! juce::isPositiveAndBelow (slotIndex, kNumFxSlots))
        return;

    const juce::SpinLock::ScopedLockType lock (graphLock);

    // The same sentinel setFx seeds it with. Anything outside the nought to one
    // a normalised parameter lives in would do, and using the one the rest of
    // the engine already means by "nothing has been written yet" keeps there
    // from being two answers to that question.
    auto& last = insertSlots[(size_t) insertIndex].fx[(size_t) slotIndex].lastAuto;

    for (auto& v : last)
        v = -1.0f;
}

// ---------------------------------------------------------------------------
// Arrangement, preview, recording queues

void AudioEngine::setSnapshot (Snapshot&& newSnapshot)
{
    songEnd.store (newSnapshot.songEnd);
    snapshotChanged.store (true);   // notes from the old arrangement must be released
    {
        const juce::SpinLock::ScopedLockType lock (graphLock);
        std::swap (snapshot, newSnapshot);
    }
    // the previous snapshot is freed here, on the message thread
}

void AudioEngine::preview (std::shared_ptr<SampleData> sample)
{
    const SampleData* raw = sample.get();
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);
        previewData = raw;
        previewPos  = 0.0;
    }
    previewHold = std::move (sample);
}

void AudioEngine::startMidiRecording (int channel)
{
    midiRecording.store (false);

    // Discarded by reading rather than by reset(). juce::AbstractFifo::reset
    // writes both indices and is not safe against a writer still inside a
    // write, which the audio thread can be: it checked midiRecording a few
    // instructions ago. A read is the one side this thread is allowed to
    // touch, and leaves the FIFO empty just the same.
    { const auto discard = midiFifo.read (midiFifo.getNumReady()); juce::ignoreUnused (discard); }
    { const auto discard = paramFifo.read (paramFifo.getNumReady()); juce::ignoreUnused (discard); }

    midiRecordChannel.store (juce::jlimit (0, kNumChannels - 1, channel));
    pluginMidiCaptured.store (0);
    midiRecordStart.store (-1.0);

    // Latched once, here, for the same reason startAudioRecording latches the
    // audio one and Ardour refuses an alignment change while a DiskWriter is
    // running (session.cc:8156-8163). The figure moves whenever somebody
    // loads a plugin anywhere in the mixer, and a figure that moved partway
    // through a take would shift the notes after the change against the notes
    // before it: a performance with a step in the middle of it, put there by
    // something that happened on another track.
    midiCaptureOffset.store (RecordAlign::midiCaptureOffsetSamples (getRecordFigures()));
    midiCaptureOffsetBeats.store (0.0);

    midiRecording.store (true);
}

void AudioEngine::drainRecordedMidi (std::vector<RecordedMidi>& out)
{
    const auto scope = midiFifo.read (midiFifo.getNumReady());
    scope.forEach ([&] (int index) { out.push_back (midiRing[(size_t) index]); });
}

void AudioEngine::drainRecordedParams (std::vector<RecordedParam>& out)
{
    const auto scope = paramFifo.read (paramFifo.getNumReady());
    scope.forEach ([&] (int index) { out.push_back (paramRing[(size_t) index]); });
}

// Called from whichever thread the plugin reports its parameter moves on,
// which can be the audio thread: a plugin is free to report from inside its
// own processBlock. The lock is therefore tried rather than taken, and the
// move is dropped if another thread is mid-write. A parameter stream arrives
// dozens of times a second while a knob is turning, so losing one of them is
// inaudible, and the alternative is the audio thread spinning.
void AudioEngine::pushRecordedParam (int index, float value)
{
    if (! midiRecording.load() || ! playing.load())
        return;

    // Offset with the notes rather than left on the raw transport. A knob
    // moved while playing is the same gesture following the same late
    // monitoring, and its points are written into the same clip as the notes,
    // so leaving it unmoved would split a performance from its own automation
    // by the whole figure.
    //
    // What this does not correct for is the plugin's own reporting delay,
    // which nothing measures, exactly as the typed keyboard's dispatch delay
    // is left in the notes.
    const auto placed = RecordAlign::placeMidiEvent (beatPosition.load(),
                                                     midiCaptureOffsetBeats.load(),
                                                     midiRecordStart.load());
    if (! placed.keep)
        return;

    const double beat = placed.beat;
    const juce::SpinLock::ScopedTryLockType lock (paramWriteLock);
    if (! lock.isLocked())
        return;

    const auto scope = paramFifo.write (1);
    scope.forEach ([&] (int i) { paramRing[(size_t) i] = { beat, index, value }; });
}

// ---------------------------------------------------------------------------
// Device lifecycle

void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const double newRate = device->getCurrentSampleRate() > 0.0
                         ? device->getCurrentSampleRate() : 44100.0;
    const int newBlockSize = std::max (16, device->getCurrentBufferSizeSamples());

    midiCollector.reset (newRate);
    recorder.prepare (newRate);

    // All of them, because arming happens while the device is open and
    // preparing allocates. A ring is four seconds of two channels, so
    // seventeen of them is a few tens of megabytes and nothing is reserved
    // for a take until that insert is actually armed.
    for (auto& capture : inputRecorders)
        capture.prepare (newRate);

    // Everything from here is behind the graph lock, including the engine's
    // own block sized buffers and the rate and block size themselves. JUCE
    // stops the device callback around a restart, so the live path would be
    // safe either way, but an offline export holds this lock for its whole
    // run and writes blockBeats every block. Changing the audio device while
    // a bounce is in flight was therefore reallocating the array that export
    // was writing through.
    const juce::SpinLock::ScopedLockType lock (graphLock);

    sampleRate = newRate;
    blockSize  = newBlockSize;
    clickDecay = std::exp (-1.0 / (sampleRate * 0.008));
    liveMidi.ensureSize (8192);

    // The same size as the block it is filtering, because on the swap the two
    // exchange their storage: sized smaller, the first busy block would
    // allocate on the audio thread and then hand the small buffer back.
    remoteFiltered.ensureSize (8192);
    fxMidi.ensureSize (2048);

    const int cap = bufferCapacity();
    capacity = 0;                 // nothing may run the graph while it is being resized
    blockBeats.assign ((size_t) cap, 0.0);
    clickBuffer.assign ((size_t) cap, 0.0f);
    silence.assign ((size_t) cap, 0.0f);

    for (auto& c : channelSlots)
    {
        // Bytes, not events, and JUCE spends about nine of them per three
        // byte message. The worst case here is stopTrackedNotes releasing a
        // note on every one of the sixteen MIDI channels at once, which is
        // two thousand messages, and growing this buffer is the audio thread
        // allocating inside the graph lock.
        c.midi.ensureSize (32768);
        c.mixdown.setSize (2, cap, false, true, true);
        if (c.plugin != nullptr)
        {
            c.plugin->releaseResources();
            preparePlugin (*c.plugin);
            c.buffer.setSize (c.channels, cap);
        }
    }
    for (auto& ins : insertSlots)
    {
        ins.buffer.setSize (2, cap);
        ins.sendScratch.setSize (2, cap, false, true, true);

        // The pre fader copy of this insert, for whichever of its sends are
        // taken there. Sized with everything else rather than when a send first
        // asks for one, because the audio thread is where it would first be
        // asked for and the audio thread may not allocate.
        ins.preFaderScratch.setSize (2, cap, false, true, true);
        ins.preFaderReady = false;

        // The post fader, pre pan copy, on the same terms and for the same
        // reason: the audio thread is where it would first be asked for, and
        // the audio thread may not allocate.
        ins.prePanScratch.setSize (2, cap, false, true, true);
        ins.prePanReady = false;

        // The send pan ramps start at unity rather than at zero, which is what
        // a value initialised Ramp would be. Zero is silence, so a slot that
        // reached the audio thread with them where a default constructor left
        // them would send nothing at all until something moved. Done here in a
        // loop rather than in the member's initialiser so that it stays right
        // if kNumSends ever changes: a braced list one short would leave the
        // new send silent, which is the quietest possible way to be wrong.
        for (int s = 0; s < kNumSends; ++s)
        {
            ins.sendPanLeft [(size_t) s].latch (1.0);
            ins.sendPanRight[(size_t) s].latch (1.0);

            ins.sendFadePanL[(size_t) s] = 1.0;
            ins.sendFadePanR[(size_t) s] = 1.0;
        }
        for (auto& f : ins.fx)
            if (f.plugin != nullptr)
            {
                f.plugin->releaseResources();
                preparePlugin (*f.plugin);
                f.scratch.setSize (f.channels, cap);
                f.dry.setSize (2, cap, false, true, true);
            }
    }
    capacity = cap;

    loudness.prepare (sampleRate);
    corrLR = corrLL = corrRR = 0.0;

    // THE METERS START FROM NOTHING ON A DEVICE OPENING, which the loudness
    // meter two lines up has always done and which the strip meters now need
    // for the same reason plus one of their own.
    //
    // The ballistics themselves survive a restart correctly, because the fall
    // and the hold are both counted in seconds: that is the whole point of the
    // change and it works. What does not survive is the meaning of the
    // readings. A buffer size changed in Preferences closes and reopens the
    // device, and without this the first block after it resumes the old bar
    // and falls from it over up to four and a half seconds, keeps the old
    // marker, and keeps the old over latched with nothing to say which session
    // it came from. The latch is the one that matters: it never expires, so
    // left here it would be permanent.
    //
    // Published as well as cleared, so a strip that is not reached by any
    // position this block does not keep showing the old figure.
    for (int i = 0; i < kNumInserts; ++i)
    {
        MeterBallistics::clear (meterBallisticsL[(size_t) i]);
        MeterBallistics::clear (meterBallisticsR[(size_t) i]);

        auto& ctl = controls[(size_t) i];
        ctl.peakL.store (0.0f); ctl.peakR.store (0.0f);
        ctl.holdL.store (0.0f); ctl.holdR.store (0.0f);
        ctl.overL.store (false); ctl.overR.store (false);
    }

    MeterBallistics::clear (inputMeterState);
    inputLevel.store (0.0f);

    // Plugins report their latency only once prepared, and the block size just
    // changed, so the delay lines are sized and set here.
    updateLatency();

    // AND EMPTIED HERE, which used to happen inside updateLatency and no
    // longer does. LatencyDelay::prepare cleared every line it was handed,
    // which was wrong on every other caller and right on this one: a device
    // opening may be opening at a new sample rate, and samples captured at the
    // old one are not audio at the new one, they are a transposed fragment of
    // the last session. The block size moved too, and both plugin loops above
    // have just released and re-prepared every plugin in the studio, so the
    // wet legs are empty and the dry legs are cleared along with them. This is
    // the one place that is true, which is why it is the one caller passing
    // true.
    //
    // It sits with the meters and the ramps below rather than apart from them
    // because it is the same decision: a device opening starts from nothing.
    resetAlignmentLines (true);

    // Where the ramps are going, not where they were. A device opening or
    // changing its rate is not a moment to fade anything: the step size is
    // worked out from the sample rate, and a ramp left half way across a
    // restart would be a fade over whatever the new rate makes of it.
    latchGainRamps (panLaw.load());

    // The control room is latched for the same reason, and the reason is not
    // cosmetic here either: the step size comes from the sample rate, so a
    // device opening with the fold already engaged would otherwise fade into
    // mono over however long the new rate makes of five milliseconds.
    {
        // How many legs the feed has, read where the device is, so the strip
        // and the arithmetic are asking the same question.
        controlRoomLegs.store (device != nullptr
                                   ? device->getActiveOutputChannels().countNumberOfSetBits()
                                   : 2);

        const auto state = getControlRoom();
        const auto m     = ControlRoom::matrixFor (state);

        controlRoomRamps.leftFromLeft  .latch (m.leftFromLeft);
        controlRoomRamps.leftFromRight .latch (m.leftFromRight);
        controlRoomRamps.rightFromLeft .latch (m.rightFromLeft);
        controlRoomRamps.rightFromRight.latch (m.rightFromRight);
        controlRoomRamps.oneChannel    .latch (ControlRoom::oneChannelGain (state));
    }
}

void AudioEngine::audioDeviceStopped()
{
    const juce::SpinLock::ScopedLockType lock (graphLock);
    forEachPlugin ([] (juce::AudioPluginInstance& p) { p.releaseResources(); });
}

// ---------------------------------------------------------------------------
// The audio callback

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                    float* const* outputChannelData, int numOutputChannels,
                                                    int numSamples,
                                                    const juce::AudioIODeviceCallbackContext&)
{
    // Reverb and delay tails decay toward zero and become denormal floats,
    // which some CPUs handle in microcode at around a hundred times the cost.
    // Without this the CPU meter spikes seconds after the sound has stopped.
    juce::ScopedNoDenormals noDenormals;

    // ---- input meter ----
    // Only the channels actually wired to an insert. Metering everything
    // looks helpful and is the opposite: it moves for an instrument in a
    // socket the studio is not recording, which is exactly the "looks fine,
    // is wrong" shape that made the original one speaker fault so hard to
    // place. With nothing wired it reads the first input, so somebody who
    // has not set anything up yet can still see that a signal is arriving.
    float inPeak = 0.0f;

    if (inputChannelData != nullptr && numInputChannels > 0)
    {
        bool metered = false;

        for (int i = 1; i < kNumInserts; ++i)
        {
            const auto assignment = InputSource::assignmentFromStored (insertInput[(size_t) i].load());

            if (! assignment.assigned)
                continue;

            const auto pick = InputSource::resolve (assignment.choice, numInputChannels);

            if (! pick.valid)
                continue;

            metered = true;

            for (int ch : { pick.left, pick.right })
                if (auto* in = inputChannelData[ch])
                    for (int s = 0; s < numSamples; ++s)
                        inPeak = std::max (inPeak, std::abs (in[s]));
        }

        if (! metered)
            if (auto* in = inputChannelData[0])
                for (int s = 0; s < numSamples; ++s)
                    inPeak = std::max (inPeak, std::abs (in[s]));
    }

    // THE SAME BALLISTICS AS A STRIP METER, which this did not have and which
    // is the whole reason the change that introduced MeterBallistics.h is worth
    // anything here. This line used to be
    //
    //     inputLevel.store (std::max (inPeak, inputLevel.load() * 0.85f));
    //
    // a constant factor per block, so -1059 dB/s at a 64 sample buffer and
    // -66 dB/s at 1024: the identical fault the strip meters had, in the one
    // meter in the studio that is labelled "In" and the one a record level is
    // actually set by. An audit found it still here after the strips were
    // fixed, which would have left the transport bar's two meters visibly
    // disagreeing, "Out" gliding down over four and a half seconds beside an
    // "In" that snapped off in tens of milliseconds.
    //
    // Through the same function the strips use rather than a second copy of the
    // arithmetic, so there is one fall rate in the studio and not two.
    MeterBallistics::advance (inputMeterState, inPeak,
                              (numSamples > 0 && sampleRate > 0.0)
                                ? (double) numSamples / sampleRate : 0.0,
                              MeterBallistics::Config{});

    inputLevel.store (inputMeterState.level);

    // ---- the tuner's tap ----
    // Only while the tuner is on screen, and only one channel. The left of the
    // resolved pick rather than a sum of the pair: a mono choice resolves both
    // sides to the same channel, so one instrument in one socket is read
    // exactly, and summing two microphones on one source would comb filter it,
    // which is the one thing that puts a false dip in a difference function.
    if (tunerListening.load())
    {
        int readChannel = -1;

        if (inputChannelData != nullptr && numInputChannels > 0)
        {
            // Which input to read, including the fallbacks, is in
            // InputSource.h where it can be tested. All that is left here is
            // reading the atomics it asks for.
            const auto choice = InputSource::tunerSource (getTunerSource(), kNumInserts,
                                                          [this] (int i)
            {
                return InputSource::assignmentFromStored (insertInput[(size_t) i].load());
            });

            const auto pick = InputSource::resolve (choice, numInputChannels);

            if (pick.valid)
                if (auto* in = inputChannelData[pick.left])
                {
                    tunerRing.write (in, numSamples);
                    readChannel = pick.left;
                }
        }

        tunerChannel.store (readChannel);
    }

    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (auto* out = outputChannelData[ch])
            std::fill_n (out, numSamples, 0.0f);

    if (offlineActive.load())
        return;                    // an export owns the graph right now

    float* outL = numOutputChannels > 0 ? outputChannelData[0] : nullptr;
    float* outR = numOutputChannels > 1 ? outputChannelData[1] : nullptr;

    // ---- transport requests ----
    bool jumped = false;
    if (rewind.exchange (false))
    {
        position = songStart.load();
        lastClickIndex = noClickYet;
        jumped = true;
    }
    const double jumpTo = locateRequest.exchange (-1.0e9);
    if (jumpTo > -1.0e8)
    {
        position = jumpTo;
        lastClickIndex = noClickYet;
        jumped = true;
    }

    const bool   isRunning      = playing.load();
    const double countEnd       = countInEnd.load();
    const bool   counting       = isRunning && position < countEnd;
    if (! counting && countingIn.load())
        cancelCountIn();                       // the count reached the record point
    const bool   clickOn        = metronome.load() || counting;
    const double currentBpm     = bpm.load();
    const double beatsPerSample = currentBpm / 60.0 / sampleRate;

    // Read once per block, like the pan law, so that one block is clicked
    // under one signature. The tempo conversion above has no business knowing
    // about it: the signature moves bar lines and nothing else, so
    // beatsPerSample stays the tempo over sixty with no denominator in it.
    const Meter::Signature signature = getTimeSignature();
    // isRecordingAudio rather than recorder.isActive: the input takes live in
    // inputRecorders now, and reading only the instrument recorder here meant
    // the transport looped at the end of the last clip during an input
    // recording and played over the take that had just been made.
    const bool   recording      = isRecordingAudio() || midiRecording.load();
    const bool   sequencing     = isRunning && ! counting;   // clips stay quiet during the count
    const double songTail       = songEnd.load();
    const int    slots          = (int) blockBeats.size();
    const int    n              = std::min (numSamples, slots);
    const double blockStartBeat = position;

    // A loop range set on the playlist repeats over itself, and it does so
    // while recording as well, because recording round a loop is the only
    // reason to set one. With no range, playback loops at the end of the bar
    // the last clip finishes in (`songEnd` arrives already rounded up to a
    // whole bar, see SongLength.h), which is a different thing: it is for
    // auditioning an arrangement, and looping it while recording would record
    // over the take just played.
    const double rangeStart = loopRangeStart.load();
    const double rangeEnd   = loopRangeEnd.load();
    const bool   ranged     = rangeEnd - rangeStart >= kMinLoopBeats;
    const double loopFrom   = ranged ? rangeStart : 0.0;
    const double loopTo     = ranged ? rangeEnd : ((! recording && songTail > 0.0) ? songTail : 0.0);

    // ---- live MIDI (hardware, on-screen piano, typing keyboard) ----
    liveMidi.clear();
    midiCollector.removeNextBlockOfMessages (liveMidi, numSamples);

    // Before the keyboard state and before anything reads the block, because
    // a mapped controller message belongs to the mixer and is taken out of it
    // here. See the remote API in AudioEngine.h for why it is consumed.
    applyMidiRemote();

    keyboardState.processNextMidiBuffer (liveMidi, 0, numSamples, true);

    // ---- playhead, loop, metronome ----
    bool wrapped = false;
    int  blockWrapCount = 0;
    if (n > 0)
        std::fill_n (clickBuffer.begin(), n, 0.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        if (isRunning)
        {
            if (! counting && loopTo > loopFrom && position >= loopTo)
            {
                position = loopFrom;
                lastClickIndex = noClickYet;
                wrapped  = true;

                // Where the recorder splits one continuous capture into one
                // take per time round. Noted here rather than acted on,
                // because the audio for this block has not been handed over
                // yet and the offset is into that block.
                if (blockWrapCount < (int) blockWraps.size())
                    blockWraps[(size_t) blockWrapCount++] = { i, position };
            }
            if (i < slots)
                blockBeats[(size_t) i] = position;

            // The click sounds once per display beat, which is the
            // denominator unit: six times a 6/8 bar rather than four times
            // three quarters. So the index this counts is a click index and
            // not a quarter, and the two agree only in 4/4.
            const auto clickIndex = Meter::clickIndexAt (signature, position);
            if (clickIndex != lastClickIndex)
            {
                lastClickIndex = clickIndex;
                if (clickOn)
                {
                    // Fifty milliseconds whatever the signature, because a
                    // fast click cannot buzz: the burst is written into the
                    // buffer with = rather than +=, and a retrigger resets both
                    // the phase and the level, so a click arriving before the
                    // last has finished replaces it instead of summing with it.
                    // Shortening the burst to fit the gap instead, which this
                    // did for a while, cuts the decay three times higher up.
                    // The click is one per display beat, so a thirty second
                    // note click at 400 bpm puts them 18.75 ms apart: a fixed
                    // fifty is replaced at exp(-18.75/8) of its level against
                    // the 8 ms decay, a tenth, while half the gap cuts it at
                    // exp(-9.4/8), a third. Neither is a clean zero and the
                    // quieter one is what the studio has always shipped.
                    clickSamplesLeft = (int) (sampleRate * 0.05);
                    clickPhase = 0.0;
                    clickFreq  = Meter::isAccentedClick (signature, clickIndex) ? 1760.0 : 1320.0;

                    // Read once per click rather than per sample: a level
                    // changed mid click would otherwise step on a decay that
                    // is already running, which is audible as a chirp.
                    clickAmp   = clickGain.load();
                }
            }
            position += beatsPerSample;
        }

        if (clickSamplesLeft > 0 && i < slots)
        {
            clickBuffer[(size_t) i] = (float) std::sin (clickPhase) * clickAmp;
            clickPhase += juce::MathConstants<double>::twoPi * clickFreq / sampleRate;
            clickAmp   *= (float) clickDecay;
            --clickSamplesLeft;
        }
    }

    // What each of these is worth is in TransportSilence.h, deliberately not
    // here: it used to be, and a wrap quietly got the same answer as a stop.
    //
    // Named rather than positional. The engine reading this table by position
    // would mean somebody reordering the fields of Event silently rewires the
    // transport, which is the same trade the instrument makes when it saves
    // every choice by its id rather than its index.
    const TransportSilence::Event transportEvent
    {
        .stopped   = wasRunning && ! isRunning,
        .jumped    = jumped,
        .wrapped   = wrapped,
        .panicking = false,          // read inside scheduleMidi, from the atomic
    };

    // The start of playback is not a gain change. Whatever the clip gates are
    // holding, the arrangement was silent a sample ago, because clips are only
    // read while `sequencing`, so there is nothing for a gate to fade from and
    // a fade is all a slew can produce. Put where they are going instead,
    // which is the argument GainRamp.h makes for latch and the one Ardour
    // makes at amp.cc:409-428 when it reseeds a gain because the transport is
    // not where it expected to be.
    //
    // Read before wasRunning is overwritten, and acted on inside the graph
    // lock below rather than here, after updateClipGateTargets: the reason for
    // both is at clipGatesNeedLatch.
    //
    // This is the first block after the TRANSPORT starts, which with a count
    // in is a bar or two before the first block that reads a clip. That is
    // still the right block to latch in, and the reason is an ordering
    // elsewhere rather than anything here: startWithCountIn is only reached
    // from MainComponent::toggleRecord, which calls startAudioRecording
    // first, so every armed strip is already `recording` for the whole of the
    // count and the targets this latches do not move between here and the
    // punch. Said out loud because it is load bearing: a count in offered for
    // plain playback, or recorders begun after the transport, would want the
    // latch at the end of the count instead.
    if (isRunning && ! wasRunning)
        clipGatesNeedLatch = true;

    wasRunning = isRunning;

    // ---- audio recording tap ----
    // After the transport loop rather than before it, so that a pass boundary
    // found in this block is handed over with the block it falls inside.
    const int recordFrom = recordSource.load();
    bool recordingTapped = false;
    if (sequencing && recordFrom < 0 && numInputChannels > 0 && inputChannelData != nullptr)
    {
        for (int i = 1; i < kNumInserts; ++i)
        {
            auto& capture = inputRecorders[(size_t) i];

            if (! capture.isActive())
                continue;

            const auto assignment = InputSource::assignmentFromStored (insertInput[(size_t) i].load());

            const auto pick = assignment.assigned
                                ? InputSource::resolve (assignment.choice, numInputChannels)
                                : InputSource::Resolved{};

            const bool usable = pick.valid
                             && pick.left  < numInputChannels
                             && pick.right < numInputChannels;

            // An active take that cannot be read this block is padded rather
            // than skipped. Skipping shortens the take and shifts everything
            // after the gap earlier against the arrangement, with nothing to
            // say it happened. Clearing a strip's input mid take is two
            // clicks, so this is reachable.
            if (! usable)
            {
                if (numSamples <= (int) silence.size())
                    capture.push (silence.data(), silence.data(), numSamples, blockStartBeat,
                                  blockWraps.data(), blockWrapCount);
                continue;
            }

            // A null right channel still says "one instrument", and the
            // recorder still answers it by hearing the left down both sides,
            // but that answer is no longer what centres a mono take. The
            // channel count is latched at `begin` from the same resolved
            // input, so a source that was mono when record was pressed is one
            // channel in the file and is centred when it is played, by the
            // same `std::min (1, channels - 1)` read every mono sample gets.
            // This is now the mid take case, and it is one case rather than
            // two: a strip switched to a mono socket after the capture
            // started. An input cleared does not arrive here at all, which an
            // audit corrected in this comment: it leaves `assignment.assigned`
            // false, so `pick` is unusable and the padding branch above pushes
            // silence down both sides instead.
            //
            // Left as it is because a stereo capture that suddenly has one
            // channel of truth is better off with it down both sides than with
            // silence down one, which is the fault this whole path exists to
            // have stopped.
            capture.push (inputChannelData[pick.left],
                          pick.isCentred() ? nullptr : inputChannelData[pick.right],
                          numSamples, blockStartBeat, blockWraps.data(), blockWrapCount);
        }
    }

    // ---- MIDI recording tap ----
    // Aligned, by RecordAlign::midiCaptureOffsetSamples, which has the whole
    // derivation and the sources. The figure is the studio's own compensation
    // plus the output latency plus one audio block, with no input latency in
    // it, and it is latched in startMidiRecording rather than read here.
    //
    // Everything in liveMidi is somebody playing, now: it is filled a few
    // hundred lines above from the hardware MIDI input and from the on-screen
    // and typing keyboard, and a pattern playing off the arrangement never
    // reaches it. That is what makes the offset unambiguous here, and it is
    // what distinguishes this path from the instrument recorder in
    // startAudioRecording, which taps a channel's output inside the mixer,
    // cannot tell a live performance from a bounce, and stays at zero.
    //
    // The on-screen and typing keyboard shares this offset and is right to
    // within a block rather than exactly, which is worth saying rather than
    // leaving to be discovered. MidiKeyboardState::processNextMidiBuffer puts
    // a lone pending note at sample 0 of the current block where the collector
    // anchors to the end of it, so the typed path's own correct offset is one
    // block smaller. It is not given a second figure because the difference is
    // one block while the message thread's dispatch delay in front of it is
    // unmeasured and of the same order: two offsets would claim a precision
    // that is not there. Before this it was late by the whole compensation
    // plus the output latency, so a block is the residual of a fix rather
    // than a fault introduced.
    if (midiRecording.load() && sequencing && n > 0)
    {
        if (midiRecordStart.load() < 0.0)
            midiRecordStart.store (blockStartBeat);

        // Held at zero for an instrument take, which is Rec: Instrument sound
        // and its notes. That take has two halves, the channel's own audio and
        // the notes that drove it, and the audio half cannot be offset because
        // the instrument recorder cannot tell a live performance from a
        // pattern being bounced off the grid. Offsetting only the notes would
        // make the two halves of one performance disagree by the whole figure,
        // and the project would then play it as a flam that moves whenever
        // somebody loads a plugin elsewhere. Both late together is the lesser
        // fault and is what every version so far has done, so that mode is
        // left exactly as it was. See startAudioRecording for the other end.
        const double offsetBeats = recordSource.load() >= 0
                                     ? 0.0
                                     : (double) midiCaptureOffset.load() * beatsPerSample;

        // Published for pushRecordedParam, which runs on whichever thread a
        // plugin reports a knob move on and so has no tempo of its own to
        // convert a sample count with.
        midiCaptureOffsetBeats.store (offsetBeats);

        const double recordStart = midiRecordStart.load();

        for (const auto meta : liveMidi)
        {
            if (meta.numBytes < 1 || meta.numBytes > 3)
                continue;

            const double raw = blockBeats[(size_t) juce::jlimit (0, n - 1, meta.samplePosition)];

            const auto placed = RecordAlign::placeMidiEvent (raw, offsetBeats, recordStart);

            // Asked before the FIFO is written to rather than after. A write
            // scope taken and then abandoned is a slot published with whatever
            // the last take left in it.
            if (! placed.keep)
                continue;

            const auto scope = midiFifo.write (1);
            scope.forEach ([&] (int index)
            {
                auto& r = midiRing[(size_t) index];
                r.beat = placed.beat;
                r.size = meta.numBytes;
                for (int b = 0; b < 3; ++b)
                    r.bytes[b] = b < meta.numBytes ? meta.data[b] : (juce::uint8) 0;
            });
        }
    }

    // ---- the mixer graph ----
    {
        const juce::SpinLock::ScopedTryLockType lock (graphLock);
        if (lock.isLocked() && numSamples <= capacity && numSamples <= slots)
        {
            playHead.bpm       = currentBpm;
            playHead.signature = signature;
            playHead.ppq       = blockStartBeat;
            playHead.seconds   = blockStartBeat * 60.0 / currentBpm;
            playHead.samples   = (juce::int64) (playHead.seconds * sampleRate);
            playHead.playing   = isRunning;
            playHead.recording = recording;
            playHead.looping   = loopTo > loopFrom;
            playHead.loopStart = loopFrom;
            playHead.loopEnd   = loopTo;

            for (auto& ins : insertSlots)
                ins.buffer.clear (0, numSamples);

            // After a locate, whatever is sitting in the compensation buffers
            // belongs to the old position, so it is dropped rather than played
            // over the new one. A loop wrap is left alone: that audio really is
            // the continuation of what was just heard.
            if (jumped)
            {
                resetAlignmentLines (false);

                // THE ONE COMPENSATION LINE THAT IS DELIBERATELY NOT DROPPED
                // HERE is each slot's own dry leg, and it is worth the note
                // because the obvious tidy up makes it worse.
                //
                // Everything above is a path lined up against other paths, so
                // what it holds belongs to the old position and nothing wants
                // it. A slot's dry leg is lined up against its own plugin, and
                // a hosted plugin's pipeline is not flushed on a locate
                // either: for its reported latency after a locate the wet leg
                // is still delivering pre-locate audio. Flushing the dry would
                // leave the two legs of one blend disagreeing for exactly that
                // long, which is a dip of the dry proportion on the front of
                // every locate.
            }

            scheduleMidi (numSamples, transportEvent, sequencing);
            if (sequencing)
                applyAutomation (blockStartBeat);

            // And after a locate, whatever the gain ramps are holding belongs
            // to the old position too. Latched here rather than up in the
            // branch above, because applyAutomation has just written the
            // volume and pan atomics for the new position and those are two of
            // the four things these ramps follow: latching before it would put
            // them on the gains of wherever the transport used to be and then
            // slew from there. That ordering is the whole of the fault this
            // line exists to avoid, and it is the same one the authority
            // behind the latch names: Ardour reseeds from the first sample of
            // the curve, not from the control it left behind (amp.cc:409-428).
            //
            // A loop wrap is deliberately left to ramp, for the same reason
            // the branch above leaves its compensation lines alone: that audio
            // really is the continuation of what was just heard, and a gain
            // stepping at every wrap is a click once a bar.
            if (jumped)
            {
                latchGainRamps (panLaw.load());

                for (auto& ins : insertSlots)
                    ins.sendFlush.fill (0);
            }

            // Locked to the song while it plays, free running while stopped.
            applyModulation (isRunning ? blockStartBeat : modFreeClock);
            modFreeClock += numSamples * beatsPerSample;

            // instruments
            const int recordingChannel = (midiRecording.load() && sequencing) ? midiRecordChannel.load() : -1;
            for (int slotIndex = 0; slotIndex < kNumChannels; ++slotIndex)
            {
                auto& c = channelSlots[(size_t) slotIndex];
                if (c.plugin == nullptr)
                    continue;

                // Remember what goes in, so anything the plugin passes straight
                // through isn't recorded a second time
                sentToPluginCount = 0;
                if (slotIndex == recordingChannel)
                    for (const auto meta : c.midi)
                        if (meta.numBytes >= 2 && sentToPluginCount < (int) sentToPlugin.size())
                            sentToPlugin[(size_t) sentToPluginCount++] =
                                (juce::uint32) ((meta.data[0] << 8) | meta.data[1]);

                juce::AudioBuffer<float> view (c.buffer.getArrayOfWritePointers(), c.channels, numSamples);
                view.clear();
                c.plugin->processBlock (view, c.midi);

                // Notes played inside the plugin's own window (Synplant's branches,
                // arpeggiators, internal sequencers) come back out here
                if (slotIndex == recordingChannel)
                    capturePluginMidi (slotIndex, c.midi, numSamples);

                mixChannelOutput (c, view, numSamples);
            }

            // Recording an instrument's own output: tap it before the mixer
            if (sequencing && recordFrom >= 0 && recorder.isActive()
                && juce::isPositiveAndBelow (recordFrom, kNumChannels))
            {
                auto& source = channelSlots[(size_t) recordFrom].buffer;
                if (source.getNumChannels() >= 2 && source.getNumSamples() >= numSamples)
                {
                    recorder.push (source.getReadPointer (0), source.getReadPointer (1),
                                   numSamples, blockStartBeat, blockWraps.data(), blockWrapCount);
                    recordingTapped = true;
                }
            }

            // Before the clips are rendered, because that is what reads it,
            // and with the device's channel count because the decision asks
            // whether each insert's input resolves against the open device.
            // The same question mixMonitorInput asks a few lines below, from
            // the same gatherer, so the arrangement is gated exactly when the
            // input is heard.
            updateClipGateTargets (numInputChannels);

            // The first block of playback, latched rather than slewed, for the
            // reason at clipGatesNeedLatch. After the targets rather than
            // before them, because the answer standing from a stopped
            // transport is the opposite one under Rule::tapeMachine, which is
            // the cell this exists for. And here rather than in
            // latchGainRamps, which renderOffline also calls: a latch in there
            // would move live state from inside an export.
            if (clipGatesNeedLatch)
            {
                for (int i = 0; i < kNumInserts; ++i)
                    clipGateRamps[(size_t) i].latch (clipGateTarget[(size_t) i]);

                clipGatesNeedLatch = false;
            }

            if (sequencing)
                renderAudioClips (numSamples);

            // After the clips have read the gates and before anything else
            // this block, and outside the `sequencing` test on purpose: the
            // gates have to keep travelling while the transport is stopped or
            // they are stale the moment it starts. See advanceClipGates.
            advanceClipGates (numSamples);

            // Input monitoring goes in here, so it is heard through the
            // insert's effects, but without the compensation delay the other
            // sources get. That delay exists to line internal paths up with
            // each other; on a monitor path it would just be latency the
            // player feels.
            mixMonitorInput (inputChannelData, numInputChannels, numSamples);

            // Before the inserts, because each of them obeys the answer rather
            // than working it out, and here rather than beside
            // updateClipGateTargets so that it sits next to the loop that
            // reads it. It takes the device's input data because the input
            // position is a reading of that and not of any insert's buffer:
            // by this line mixMonitorInput has already summed the live input
            // into the strip on top of the arrangement, so a magnitude taken
            // there would be the take plus whatever else is on the insert.
            updateMeterPoints (inputChannelData, numInputChannels, numSamples);

            // One law for the whole block, read once. Read inside the loop
            // instead and a change arriving mid block would be applied to some
            // inserts and not others, so the mix would be momentarily mixed
            // under two laws at once.
            const auto blockLaw = panLaw.load();

            // inserts into master
            auto& master = insertSlots[0].buffer;
            for (int i = 1; i < kNumInserts; ++i)
            {
                processInsert (i, numSamples, blockLaw);

                auto& slot = insertSlots[(size_t) i];

                // Fed forward, so the destination is still ahead in this
                // same pass. Which point the copy is taken from is per send
                // and is routeSends' own question: both taps sit after the
                // effect slots, so neither moves anything the compensation
                // produces and neither changes the order of this loop.
                routeSends (i, numSamples);

                // Then hold this insert back to match the others.
                slot.align.process (slot.buffer, 2, numSamples);

                master.addFrom (0, 0, slot.buffer, 0, 0, numSamples);
                master.addFrom (1, 0, slot.buffer, 1, 0, numSamples);
            }
            processInsert (0, numSamples, blockLaw);

            // Measured here, after every effect: this is what actually leaves
            // the studio, which is what a loudness figure has to describe.
            measureMix (master, numSamples, isRunning);

            if (outL != nullptr) std::copy_n (master.getReadPointer (0), numSamples, outL);
            if (outR != nullptr) std::copy_n (master.getReadPointer (1), numSamples, outR);
        }
    }

    // If the graph was skipped this block, keep the take in time
    if (sequencing && recordFrom >= 0 && recorder.isActive() && ! recordingTapped
        && numSamples <= (int) silence.size())
        recorder.push (silence.data(), silence.data(), numSamples, blockStartBeat,
                       blockWraps.data(), blockWrapCount);

    // ---- preview and metronome (after the master, so mastering FX don't touch them) ----
    if (outL != nullptr)
    {
        renderPreview (outL, outR, numSamples);
        for (int i = 0; i < n; ++i)
        {
            outL[i] += clickBuffer[(size_t) i];
            if (outR != nullptr)
                outR[i] += clickBuffer[(size_t) i];
        }
    }

    // ---- the control room, last of all and on the way out only ----
    // Everything this engine puts in front of the speakers has now been
    // summed, the click and the preview included, which is the point: this is
    // the speaker feed and not the mix. applyControlRoom carries why the
    // click is inside it, why renderOffline has no counterpart, and the two
    // things JUCE itself adds after this engine has returned and which this
    // therefore cannot reach.
    applyControlRoom (outL, outR, numSamples);

    beatPosition.store (position);
}

void AudioEngine::stopTrackedNotes (int slot, bool includeLive, bool includeClips, bool liftPedal)
{
    auto& midi = channelSlots[(size_t) slot].midi;
    const HoldPedal::Rows rows { includeLive, includeClips };

    // THE PEDAL AND THE NOTE OFFS ARE ONE SEQUENCE AND CANNOT BE TWO CALLS.
    // The first version of this had the lift in a function of its own, called
    // by the two paths that want it, immediately before this one. It compiled,
    // it sent the right bytes in the right order, and it defeated the whole
    // change: lifting the pedal releases every key the pedal was holding up,
    // so by the time this ran there was nothing left that needed an off and
    // the individual note offs the specification asks for were never sent.
    // Byte for byte what the studio sent before the pedal was modelled at
    // all, with a model underneath it that nothing could read. An audit found
    // it by running the two versions side by side; nothing about it looked
    // wrong.
    //
    // So the decision is HoldPedal's, which is tested, and this is left with
    // the translation into JUCE. On the stack rather than a member, because
    // the audio thread must not allocate and 774 bytes of stack is nothing.
    HoldPedal::Message out[HoldPedal::kMaxReleaseMessages];

    for (int ch = 1; ch <= midiChannels; ++ch)
    {
        const int count = HoldPedal::releaseSequence (pedalChannel (slot, ch), ch, rows,
                                                      liftPedal, false,
                                                      out, HoldPedal::kMaxReleaseMessages);

        // A REFUSAL HERE WOULD NOT BE A SAFE FAILURE, which is why it is
        // asserted rather than left to the loop below. `releaseSequence`
        // returns -1 when the room it was given could not hold the messages,
        // and writes nothing: the loop then runs zero times, so every note
        // off AND the pedal lift for this MIDI channel are dropped with
        // nothing in the signal to say so. At a stop that is every tracked
        // note on this channel hanging, which is a louder version of the
        // fault this whole change exists to end.
        //
        // It cannot happen: the array is `kMaxReleaseMessages` long, which is
        // the most a release can ever write, and `theWorstCaseFitsExactly` in
        // HoldPedalTest pins that constant against a release with every key
        // of both rows sounding. An audit cut the constant by one and the rest
        // of the suite stayed green, which is why that check exists and why
        // this assertion names it.
        jassert (count >= 0);

        // ONE STEP OF THE SPECIFIED ORDER IS JUCE'S AND NOT OURS, which is
        // worth saying where it happens because `HoldPedal.h` says the order
        // is the specification and a reader could stop looking there.
        // `releaseSequence` returns the pedal lift first and All Notes Off
        // last, and every one of these goes in at sample 0, so what reaches
        // the plugin in that order is whatever `MidiBuffer::addEvent` does
        // with two events at the same timestamp. Append and the order holds;
        // insert in front and the lift arrives behind the note offs it exists
        // to get in front of, which latches every one of them in a conformant
        // receiver. The bytes would be right and the sequence useless, with
        // nothing failing anywhere.
        //
        // It appends: `MidiBufferHelpers::findEventAfter` skips while
        // `getEventTime (d) <= samplePosition`, so a new event goes past
        // everything already at its own time. Read in a mirror of JUCE's own
        // source rather than in the 9.0.3 tree this project pins, because
        // that tree cannot be fetched from the sandbox, so this is the
        // dependency's shape confirmed and not its version. A 2021 forum post
        // reports the opposite from an older revision, which is the reason
        // this note names the comparison rather than saying it is fine: if
        // JUCE ever reverted to `<`, nothing in this repository would notice.
        // Somebody with a checkout can settle it in one line, and
        // Research/BACKLOG.md asks for that.
        for (int i = 0; i < count; ++i)
            midi.addEvent (juce::MidiMessage ((int) out[i].status,
                                              (int) out[i].data1,
                                              (int) out[i].data2), 0);
    }
}

void AudioEngine::releaseStaleClipNotes (double beat)
{
    for (int slot = 0; slot < kNumChannels; ++slot)
    {
        auto* row = clipNotes.data() + (size_t) slot * 128;
        const bool pedalDown = pedalChannel (slot, 1).pedalDown();

        // EACH CHANNEL IS ASKED AT ITS OWN READ POSITION, not at the block's.
        // A shifted channel is hearing a different part of the arrangement
        // from the one the transport is on, so asking what the part holds at
        // the transport's beat would release every note of a late channel the
        // moment anything called this, and hold on to notes a channel being
        // read early has already finished with. The shift is latched once per
        // block by scheduleMidi, which is the only caller's caller.
        const double readBeat = TrackOffset::beatRead (beat, noteShiftBeats[(size_t) slot]);

        for (int note = 0; note < 128; ++note)
        {
            // `false`, because an edit to a clip somewhere in the arrangement
            // is no reason to take the player's foot off the pedal, and a key
            // whose off is already waiting on that pedal needs nothing from
            // here.
            if (! HoldPedal::needsNoteOff (row[note], false))
                continue;

            bool stillHeld = false;
            for (const auto& clip : snapshot.midi)
            {
                if (clip.channel != slot
                    || ! TrackOffset::spanHoldsBeat (readBeat, clip.start, clip.end))
                    continue;
                for (const auto& n : clip.notes)
                    if (n.note == note && n.on <= readBeat && n.off > readBeat)
                    {
                        stillHeld = true;
                        break;
                    }
                if (stillHeld)
                    break;
            }

            if (! stillHeld)
            {
                channelSlots[(size_t) slot].midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);

                // Deferred rather than acted on if the pedal is down, because
                // that is what the receiver will do with it. The pedal is not
                // lifted here: an edit to a clip somewhere in the arrangement
                // is no reason to take the player's foot off.
                HoldPedal::noteOff (row, note, pedalDown);
            }
        }
    }
}

void AudioEngine::capturePluginMidi (int slot, const juce::MidiBuffer& produced, int numSamples)
{
    juce::ignoreUnused (slot);
    const int n = std::min (numSamples, (int) blockBeats.size());
    if (n <= 0)
        return;

    for (const auto meta : produced)
    {
        if (meta.numBytes < 2 || meta.numBytes > 3)
            continue;

        // Skip anything we fed in that the plugin simply passed along
        const auto key = (juce::uint32) ((meta.data[0] << 8) | meta.data[1]);
        bool echoed = false;
        for (int i = 0; i < sentToPluginCount; ++i)
            if (sentToPlugin[(size_t) i] == key)
            {
                sentToPlugin[(size_t) i] = 0xffffffff;   // consume one match
                echoed = true;
                break;
            }
        if (echoed)
            continue;

        const auto message = juce::MidiMessage (meta.data, meta.numBytes, 0.0);
        if (! message.isNoteOnOrOff() && ! message.isController() && ! message.isPitchWheel())
            continue;

        pluginMidiCaptured.fetch_add (1);
        const auto scope = midiFifo.write (1);
        // Deliberately not offset, where the live tap is. A plugin generates
        // against the transport it is handed, so an arpeggiator running free
        // is already on the grid and moving it earlier would drag it off. That
        // is the same reason the instrument recorder stays at zero, and it
        // does mean one clip can hold both conventions: a chord played in live
        // sits earlier than the notes the plugin made from it. Each is right
        // in its own frame and neither is guessed at.
        const double beat = blockBeats[(size_t) juce::jlimit (0, n - 1, meta.samplePosition)];
        scope.forEach ([&] (int index)
        {
            auto& r = midiRing[(size_t) index];
            r.beat = beat;
            r.size = meta.numBytes;
            for (int b = 0; b < 3; ++b)
                r.bytes[b] = b < meta.numBytes ? meta.data[b] : (juce::uint8) 0;
        });
    }
}

HoldPedal::Channel AudioEngine::pedalChannel (int slot, int midiChannel) noexcept
{
    const int s  = juce::jlimit (0, kNumChannels - 1, slot);
    const int ch = juce::jlimit (1, midiChannels, midiChannel) - 1;

    HoldPedal::Channel c;
    c.live = liveNotes.data() + ((size_t) s * midiChannels + (size_t) ch) * 128;
    c.clip = ch == 0 ? clipNotes.data() + (size_t) s * 128 : nullptr;
    c.down = livePedal.data() + (size_t) s * midiChannels + (size_t) ch;
    return c;
}

void AudioEngine::trackLiveMessage (int slot, const juce::uint8* data, int numBytes)
{
    if (data == nullptr || numBytes < 2)
        return;

    // The whole rule, including the pedal, is HoldPedal.h's, which is tested.
    // This is left with the one thing it is for, which is working out whose
    // keys these are.
    const int channel = (data[0] & 0x0f) + 1;
    HoldPedal::receive (pedalChannel (slot, channel), data, numBytes);
}

void AudioEngine::scheduleMidi (int numSamples, TransportSilence::Event transportEvent, bool isRunning)
{
    // The panic is read here, where it always has been, rather than beside the
    // other three. That is worth more than it looks: this function runs inside
    // the graph lock, so a panic raised during a block whose try lock failed is
    // still waiting in the next block that gets through. The other three are
    // computed outside the lock and are lost with that block, which is a real
    // fault and is written up in Research/BACKLOG.md rather than fixed here.
    transportEvent.panicking = panicRequest.exchange (false);

    const auto silence = TransportSilence::actionFor (transportEvent);
    const bool editedWhilePlaying = snapshotChanged.exchange (false) && isRunning && ! silence.anything();

    for (int slot = 0; slot < kNumChannels; ++slot)
    {
        auto& c = channelSlots[(size_t) slot];
        c.midi.clear();
        if (c.plugin == nullptr)
            continue;

        // The pedal has to arrive ahead of the note offs rather than after
        // them: a note the pedal is holding up survives a note off, and
        // survives All Notes Off too, until the pedal is lifted. Written the
        // other way round, which is how this was until an audit put a buffer
        // order against the comment that claimed it, the pedal is lifted
        // after everything it was holding has already been latched.
        //
        // `stopTrackedNotes` is what keeps that order, in one call, for the
        // reason its own comment gives at length. MidiBuffer::addEvent keeps
        // insertion order for events at the same sample, so what goes in
        // first arrives first.
        // One call, so the lift cannot be separated from the note offs it is
        // there to let through. TransportSilence only ever asks for the lift
        // alongside both sets of note offs, and the condition says so rather
        // than assuming it.
        if (silence.sustainUp || silence.clipNoteOffs || silence.liveNoteOffs)
            stopTrackedNotes (slot, silence.liveNoteOffs, silence.clipNoteOffs, silence.sustainUp);

        if (silence.allNotesOff || silence.allSoundOff)
            for (int ch = 1; ch <= midiChannels; ++ch)
            {
                if (silence.allNotesOff)
                    c.midi.addEvent (juce::MidiMessage::allNotesOff (ch), 0);

                if (silence.allSoundOff)
                    c.midi.addEvent (juce::MidiMessage::allSoundOff (ch), 0);
            }
    }

    // EVERY CHANNEL'S NOTE READ SHIFT, LATCHED ONCE PER BLOCK.
    //
    // This is where the time offset reaches an instrument. A channel is
    // generated rather than read, so the control cannot delay it the way a
    // clip is delayed, by reading further back; what it does instead is read
    // the part itself at a shifted position, which is Apple's answer for a
    // software instrument track and is written up in TrackOffset.h.
    //
    // ONLY THE USER'S OFFSET, NEVER THE COMPENSATION, which is the one place
    // this path deliberately differs from renderAudioClips. Playlist audio has
    // no delay line in front of it, so reading further back is the only delay
    // it has and TrackOffset::readShift adds the two together. An instrument
    // has ChannelSlot::align, which is what the compensation graph already uses
    // to hold it back, so adding the compensation here as well would delay that
    // channel twice and the drift would grow with whatever latency anything
    // else in the mixer had.
    //
    // Latched during a render, read live otherwise, for the reason renderOffline
    // latches the pan law: a control moved halfway through a bounce would splice
    // the read in the middle of the file.
    const bool renderingNow = offlineActive.load();
    const double noteBeatsPerSample = sampleRate > 0.0 ? bpm.load() / 60.0 / sampleRate : 0.0;
    bool anyNoteReadMoved = false;

    for (int slot = 0; slot < kNumChannels; ++slot)
    {
        const auto& c = channelSlots[(size_t) slot];

        // THE FIRST BUS THAT IS HEARD, which is not always bus 0, and an audit
        // is the reason this is a loop rather than a subscript. mixChannelOutput
        // skips a bus with no channels in it and so does LatencyGraph::compute,
        // so a plugin whose first bus is declared and disabled is heard on its
        // second and third while bus 0 goes nowhere. Reading busInsert[0] there
        // gave the destination of a bus that is not in circuit, and the strips
        // the instrument actually came out of each showed a figure that moved
        // nothing. The rule is the insert the first bus is HEARD on, and the
        // rule had to be handed what it says it is about.
        int firstHeardBus = 0;

        for (int b = 0; b < juce::jmin (c.outputBuses, (int) kMaxOutBuses); ++b)
            if (c.busChannelCount[(size_t) b] > 0)
            {
                firstHeardBus = b;
                break;
            }

        // Resolved the way mixChannelOutput resolves where that bus is heard,
        // in TrackOffset.h rather than here, because it is a choice no
        // manufacturer documents rather than a reading of the routing.
        const int insertForNotes
            = TrackOffset::notesInsert (c.splitBuses.load(), c.outputBuses,
                                        c.insert.load(),
                                        c.busInsert[(size_t) firstHeardBus].load(),
                                        kNumInserts);

        const int offsetSamples
            = renderingNow ? renderOffsetSamples[(size_t) insertForNotes]
                           : TrackOffset::samplesFor ((double) controls[(size_t) insertForNotes]
                                                          .timeOffsetMs.load(),
                                                      sampleRate);

        if (TrackOffset::readMoved (noteShiftSamples[(size_t) slot], offsetSamples))
            anyNoteReadMoved = true;

        noteShiftSamples[(size_t) slot] = offsetSamples;
        noteShiftBeats[(size_t) slot]   = TrackOffset::shiftBeats (offsetSamples, noteBeatsPerSample);
    }

    // An edit can delete or shorten a clip whose note is sounding: release
    // anything the new arrangement no longer holds down.
    //
    // A MOVED READ IS THE SAME SITUATION ARRIVING BY A DIFFERENT ROUTE, and it
    // is the half of the instrument offset that no manufacturer documents.
    // Nothing visits the stretch of the part the read has just left, so a note
    // off waiting in it is never delivered and the note hangs until the next
    // stop. Releasing what the part no longer holds at the new position is the
    // same question releaseStaleClipNotes already answers, asked at each
    // channel's own read beat, which is why the latch above comes first.
    if ((editedWhilePlaying || (anyNoteReadMoved && isRunning)) && numSamples > 0)
        releaseStaleClipNotes (blockBeats[0]);

    // Live playing follows the selected channel. If it changes while a note is
    // held, the old channel has to be told, or that note plays forever.
    const int selected = selectedChannel.load();
    if (selected != liveChannel)
    {
        // THE PEDAL COMES UP FIRST, and this is the path that needed it most.
        // A note off and All Notes Off are both latched by a pedal that is
        // down, and the lift, when the player's foot eventually comes up, is
        // routed to the newly selected channel, because that is where live
        // MIDI goes: the channel being left here would never hear it at all,
        // so the note rang until the transport was next touched. The next
        // stop, rewind or click in the ruler lifts the pedal on every slot,
        // which is a long time while tracking over a stopped transport and
        // can be the whole of a take.
        //
        // The same call the stop path makes, with the same answer to the
        // lift. A wrap deliberately answers it the other way.
        stopTrackedNotes (liveChannel, true, false, true);
        for (int ch = 1; ch <= midiChannels; ++ch)
            channelSlots[(size_t) liveChannel].midi.addEvent (juce::MidiMessage::allNotesOff (ch), 0);
        liveChannel = selected;
    }

    // meta.data rather than meta.getMessage(): juce::MidiMessage keeps four
    // bytes inline and mallocs for anything longer, so building one here
    // would allocate on the audio thread for every system exclusive message
    // a control surface sends. Nothing below needs more than the first two
    // bytes anyway.
    for (const auto meta : liveMidi)
        trackLiveMessage (selected, meta.data, meta.numBytes);
    channelSlots[(size_t) selected].midi.addEvents (liveMidi, 0, numSamples, 0);

    if (! isRunning || snapshot.midi.empty())
        return;

    // THE SAME READING OF THE TEMPO THE SHIFT WAS CONVERTED WITH, which is one
    // fewer read of that atomic in this block and is NOT the whole of the
    // problem. The claim first written here was that the fault every latch in
    // processInsert refuses was refused, and an audit measured that it is not:
    // the block's own beat grid is built from a third read, in the device
    // callback, and renderAudioClips takes a fourth. A setBpm landing between
    // the callback's read and this one gives one block whose beats are spaced
    // at one tempo while the shift was converted at another, which is exactly
    // "convert the shift at one tempo and place the events at another", and
    // between this read and renderAudioClips' it puts the playlist audio and
    // the instrument on one offset insert at different distances for a block.
    //
    // Left rather than fixed, deliberately and with the reason: the grid read
    // and the clip read both pre-date this change, the cure is to pass one
    // figure down from the callback into both, and doing that on the night the
    // note read arrives would put a change to the shipped audio path in a
    // feature that cannot be compiled here. Research/BACKLOG.md carries it as
    // an open question rather than this comment carrying a claim that is not
    // true.
    const double beatsPerSample = noteBeatsPerSample;

    // Split the block where the loop jumps back
    int segStart = 0;
    for (int i = 1; i <= numSamples; ++i)
    {
        if (i < numSamples && blockBeats[(size_t) i] >= blockBeats[(size_t) i - 1])
            continue;

        const int    s0 = segStart, s1 = i;
        const double a  = blockBeats[(size_t) s0];
        const double b  = blockBeats[(size_t) s1 - 1] + beatsPerSample;
        segStart = i;

        for (const auto& clip : snapshot.midi)
        {
            auto& slot = channelSlots[(size_t) clip.channel];
            if (slot.plugin == nullptr)
                continue;

            // THE PART IS READ AT A SHIFTED POSITION, which is the whole of the
            // instrument half of the time offset. The segment's own span of
            // beats is moved by this channel's shift and everything below asks
            // about the moved span: which clips are worth looking at, which
            // events fall inside it, and where in the block each one goes.
            //
            // All three have to move together or the fault has no sound of its
            // own. Move the span and place the events against the block's own
            // first beat and the part is heard a block away from where it
            // should be, right only at a shift of nothing. Move the placement
            // and not the span and the part is right except at its edges, where
            // notes go missing. The three are one decision and they are in
            // TrackOffset.h for that reason.
            const double noteShift = noteShiftBeats[(size_t) clip.channel];
            const double aRead = TrackOffset::beatRead (a, noteShift);
            const double bRead = TrackOffset::beatRead (b, noteShift);

            // The same pair of span tests the audio read uses, with the same
            // contract between them: this one may never refuse a clip the per
            // event test below would have read, and both refuse a NaN rather
            // than accepting it by failing to refuse it.
            if (! TrackOffset::spanCouldBeRead (clip.start, clip.end, aRead, bRead))
                continue;

            auto sampleFor = [&] (double beat)
            {
                return TrackOffset::sampleFor (beat, aRead, beatsPerSample, s0, s1 - 1);
            };
            auto* active = clipNotes.data() + (size_t) clip.channel * 128;

            // The arrangement goes out on MIDI channel 1, so the pedal that
            // can latch its releases is the player's pedal on that channel of
            // this same slot. One plugin, one cable, one receiver.
            const bool pedalDown = pedalChannel (clip.channel, 1).pedalDown();

            for (const auto& note : clip.notes)
            {
                if (TrackOffset::spanHoldsBeat (note.on, aRead, bRead))
                {
                    slot.midi.addEvent (juce::MidiMessage::noteOn (1, note.note, note.velocity), sampleFor (note.on));
                    HoldPedal::noteOn (active, note.note);
                }
                if (TrackOffset::spanHoldsBeat (note.off, aRead, bRead))
                {
                    slot.midi.addEvent (juce::MidiMessage::noteOff (1, note.note), sampleFor (note.off));

                    // Not forgotten while the pedal holds it up. Forgetting it
                    // is what left a note at a loop wrap releasable only by a
                    // panic: the engine believed it had gone, so the next stop
                    // sent no note off for it and leaned on All Notes Off,
                    // which a receiver is not required to recognise at all.
                    HoldPedal::noteOff (active, note.note, pedalDown);
                }
            }
        }
    }
}

void AudioEngine::applyAutomation (double beat)
{
    const bool recordingMidi = midiRecording.load();
    const int  recordChannel = midiRecordChannel.load();

    for (const auto& clip : snapshot.midi)
    {
        // A LANE INSIDE A CLIP MOVES WITH THE CLIP'S NOTES, read at the same
        // shifted position scheduleMidi reads them at and latched by the same
        // line of it. A lane in here is a bend or a sweep drawn against the
        // part, so a part moved ten milliseconds late with its bend left where
        // it was is a bend that drifts against its own note, which sounds like
        // the instrument being out of tune rather than like a timing control.
        //
        // The standalone curves at the bottom of this function deliberately do
        // not move, and the line between them is Apple's: the Delay parameter
        // is "applied to regions on the track", so what is inside a region
        // moves with it and what is drawn against the timeline stays where it
        // was drawn.
        //
        // TWO CONSEQUENCES AN AUDIT ASKED FOR BY NAME, because the first
        // version of this said the unmoved ones were all mixer curves and they
        // are not. A standalone curve can target a channel parameter, which is
        // this same shifted instrument, so the rule is not "the mixer does not
        // follow an offset" but "the arrangement does not". And those curves
        // are applied after these and deliberately win where both aim at one
        // parameter, so a standalone curve on a parameter a clip lane also
        // drives is what is heard, unshifted, with the lane's shifted reading
        // overwritten. That follows from the stated rule rather than breaking
        // it, and somebody reading only the rule would not have expected it.
        const double clipBeat = TrackOffset::beatRead (beat, noteShiftBeats[(size_t) clip.channel]);

        if (! TrackOffset::spanHoldsBeat (clipBeat, clip.start, clip.end) || clip.lanes.empty())
            continue;
        if (recordingMidi && clip.channel == recordChannel)
            continue;   // don't fight the user while they record

        auto& slot = channelSlots[(size_t) clip.channel];
        if (slot.plugin == nullptr)
            continue;

        const auto& params = slot.plugin->getParameters();
        for (const auto& lane : clip.lanes)
        {
            // Checked against the vector that is actually indexed, not only
            // against the parameter list, which is what the mixer path a few
            // lines down does. The two agree today because setChannelPlugin
            // sizes lastAuto from getParameters() under the graph lock, but
            // the asymmetry is the risk, not the current behaviour.
            if (! juce::isPositiveAndBelow (lane.paramIndex, params.size())
                || (size_t) params.size() != slot.lastAuto.size()
                || lane.lane.points.empty())
                continue;
            if (! params[lane.paramIndex]->isAutomatable())
                continue;
            const float v = juce::jlimit (0.0f, 1.0f, lane.lane.valueAt (clipBeat));
            auto& last = slot.lastAuto[(size_t) lane.paramIndex];
            if (std::abs (v - last) < 1.0e-4f)
                continue;
            params[lane.paramIndex]->setValue (v);
            last = v;
        }
    }

    // Curves that live on the playlist rather than inside a pattern. They are
    // applied after the in-clip lanes, so that where both aim at the same
    // parameter the standalone curve is what is heard: it is the one drawn
    // against the arrangement, which is what a producer reaching for it means
    // by automating a section.
    for (const auto& curve : snapshot.automation)
    {
        if (beat < curve.start || beat >= curve.end || curve.points.empty())
            continue;
        if (recordingMidi && curve.target.kind == AutoTargetKind::channelParam
            && curve.target.channel == recordChannel)
            continue;   // don't fight the user while they record

        applyCurve (curve, beat);
    }
}

// A mixer insert is not a plugin in a channel slot, so it needs its own way in:
// a fader and a pan are controls of the mixer itself, and an effect's
// parameters are reached through the insert and the slot rather than through a
// channel. Hence a second resolution path beside the one above rather than a
// wider index.
void AudioEngine::applyCurve (const AutoCurveRT& curve, double beat)
{
    const auto& target = curve.target;
    const double reading = autoCurveValueAt (curve.points, beat);
    const float  wanted  = autoControlValue (target.kind, reading);

    // A parameter write has to be compared against what was written last
    // block, not merely stored: a plugin is free to quantise or ignore what it
    // is given, so reading the parameter back and comparing with that would
    // write every block forever. The controls below are plain atomics, so
    // comparing with the live value is enough for them.
    const auto writeParam = [&] (juce::AudioPluginInstance* plugin, std::vector<float>& last)
    {
        if (plugin == nullptr)
            return;

        const auto& params = plugin->getParameters();
        if (! juce::isPositiveAndBelow (target.paramIndex, params.size())
            || (size_t) params.size() != last.size())
            return;
        if (! params[target.paramIndex]->isAutomatable())
            return;

        auto& written = last[(size_t) target.paramIndex];
        if (std::abs (wanted - written) < 1.0e-4f)
            return;

        params[target.paramIndex]->setValue (juce::jlimit (0.0f, 1.0f, wanted));
        written = wanted;
    };

    switch (target.kind)
    {
        case AutoTargetKind::channelParam:
        {
            if (! juce::isPositiveAndBelow (target.channel, kNumChannels))
                return;
            auto& slot = channelSlots[(size_t) target.channel];
            writeParam (slot.plugin.get(), slot.lastAuto);
            return;
        }

        case AutoTargetKind::insertVolume:
        {
            if (! juce::isPositiveAndBelow (target.insert, kNumInserts))
                return;
            auto& volume = controls[(size_t) target.insert].volume;
            if (std::abs (volume.load() - wanted) > 1.0e-5f)
                volume.store (juce::jlimit ((float) FaderLaw::minPosition,
                                            (float) FaderLaw::maxPosition, wanted));
            return;
        }

        case AutoTargetKind::insertPan:
        {
            if (! juce::isPositiveAndBelow (target.insert, kNumInserts))
                return;
            auto& pan = controls[(size_t) target.insert].pan;
            if (std::abs (pan.load() - wanted) > 1.0e-5f)
                pan.store (juce::jlimit (-1.0f, 1.0f, wanted));
            return;
        }

        case AutoTargetKind::insertFxParam:
        {
            if (! juce::isPositiveAndBelow (target.insert, kNumInserts)
                || ! juce::isPositiveAndBelow (target.fxSlot, kNumFxSlots))
                return;

            // Bypassing an effect takes it out of the signal path, so moving
            // its parameters would be writing into something nothing is
            // hearing. Left alone rather than written, so unbypassing it finds
            // the automation where the curve says it should be.
            if (controls[(size_t) target.insert].bypass[(size_t) target.fxSlot].load())
                return;

            auto& slot = insertSlots[(size_t) target.insert].fx[(size_t) target.fxSlot];
            writeParam (slot.plugin.get(), slot.lastAuto);
            return;
        }
    }
}

// ---------------------------------------------------------------------------
// Modulation
//
// A modulator rides on top of whatever a parameter is already set to, rather
// than replacing it: the knob still means what it means, and the modulator
// moves it around that point. Several modulators on one parameter add up.
//
// Telling the engine's own writing apart from a knob the user grabbed needs no
// extra plumbing. Before writing, the parameter is compared with what was
// written last block; if it has moved on its own, somebody else set it, and
// that becomes the new resting value. That covers the user turning it, a
// plugin preset loading, and automation, all with one check.
// ---------------------------------------------------------------------------
void AudioEngine::applyModulation (double beat)
{
    if (snapshot.modulators.empty())
        return;

    for (int channel = 0; channel < kNumChannels; ++channel)
    {
        auto& slot = channelSlots[(size_t) channel];
        if (slot.plugin == nullptr)
            continue;

        const auto& params = slot.plugin->getParameters();
        const auto  count  = (size_t) params.size();

        // Sized by setChannelPlugin, under the graph lock, because growing a
        // vector here would be allocating on the audio thread. If it somehow
        // disagrees, the block is skipped rather than resized: a plugin that
        // has lost its modulation for one buffer is a far smaller problem
        // than a malloc inside the device callback.
        if (slot.modBase.size() != count || slot.modWritten.size() != count
            || slot.modActive.size() != count)
            continue;

        // Gather this block's offset for every parameter this channel modulates.
        bool anyThisChannel = false;
        for (const auto& m : snapshot.modulators)
        {
            if (! m.enabled)
                continue;

            for (const auto& t : m.targets)
                if (t.kind == AutoTargetKind::channelParam && t.channel == channel
                    && juce::isPositiveAndBelow (t.paramIndex, (int) count))
                {
                    const size_t p = (size_t) t.paramIndex;

                    if (! slot.modActive[p])
                    {
                        // First time this parameter is touched: wherever it sits
                        // now is the value to move around.
                        slot.modBase[p] = params[t.paramIndex]->getValue();
                        slot.modActive[p] = true;
                        slot.modWritten[p] = slot.modBase[p];
                    }

                    anyThisChannel = true;
                }
        }

        if (! anyThisChannel)
            continue;

        for (size_t p = 0; p < count; ++p)
        {
            if (! slot.modActive[p])
                continue;

            auto* param = params[(int) p];
            if (! param->isAutomatable())
                continue;

            const float current = param->getValue();
            if (std::abs (current - slot.modWritten[p]) > 1.0e-4f)
                slot.modBase[p] = current;      // somebody else moved it

            float offset = 0.0f;
            for (const auto& m : snapshot.modulators)
            {
                if (! m.enabled)
                    continue;

                // Once per modulator rather than once per target per
                // parameter: the shape depends only on the modulator and the
                // beat, and this is the innermost loop in the callback. A
                // plugin with several hundred parameters was evaluating the
                // same sine that many times per block.
                const float v = m.valueAt (beat);

                for (const auto& t : m.targets)
                    if (t.kind == AutoTargetKind::channelParam
                        && t.channel == channel && (size_t) t.paramIndex == p)
                        offset += v * t.depth;
            }

            const float wanted = juce::jlimit (0.0f, 1.0f, slot.modBase[p] + offset);
            if (std::abs (wanted - slot.modWritten[p]) > 1.0e-5f)
            {
                param->setValue (wanted);
                slot.modWritten[p] = wanted;
            }
        }
    }
}

void AudioEngine::renderAudioClips (int numSamples)
{
    if (numSamples <= 0)
        return;

    const double currentBpm     = bpm.load();
    const double secondsPerBeat = 60.0 / currentBpm;

    // Playlist audio has no plugin in front of it, so it would otherwise run
    // ahead of whatever else lands on the same insert. Reading that far back in
    // the arrangement delays it by the same amount, without a delay line. The
    // amount is per insert, because a send can make one bus run later than
    // another.
    const double beatsPerSample = currentBpm / 60.0 / sampleRate;

    // THE ARRANGEMENT'S OWN GATE, which is the other half of monitoring.
    //
    // An insert whose live input is being heard can have its own clips
    // silenced underneath it, so that punching in gives the player themselves
    // rather than themselves over the previous take. Which inserts those are
    // was decided once by updateClipGateTargets before this function was
    // called; MonitorRule.h has the five references, which disagree, and why
    // the default is to hear both.
    //
    // A BOUNCE IS NEVER GATED, whatever monitoring is doing. This is the same
    // rule as exportingFullyCompensated next door and it matters for the same
    // reason: a monitoring decision has no business in a rendered file, and a
    // bounce that silenced whole tracks because a microphone was plugged in
    // would be the worst kind of playback against export divergence, since
    // nothing about it looks wrong.
    //
    // renderOffline owns the graph for the whole of a render and the device
    // callback returns early while it does, so this flag is exactly "am I in
    // a bounce" and cannot go stale. What it is handed to is GainRamp's
    // gatedGain rather than used here, and that is the correction an audit
    // forced: this used to force the ramp's TARGET to one and leave the read
    // alone, which during a render is not the same thing at all, because
    // nothing advances the ramp while the live mixer is paused. The whole
    // measurement is at gatedGain.
    const bool rendering = offlineActive.load();

    // The same travel every other gain in this mixer uses, from GainRamp.h.
    // No reference publishes a figure for this particular fade and the header
    // says so rather than borrowing Ardour's 5 ms time constant, which is a
    // different quantity that happens to share a number.
    const double gateStep = GainRamp::stepPerSample (sampleRate, GainRamp::levelSeconds);

    // Nothing is advanced in here, in either direction, and that is a change
    // from the first version of this function rather than an omission. The
    // ramps are advanced once per block by advanceClipGates, from the device
    // callback, whether or not anything is sequencing. Advancing them here
    // meant they only moved while the transport was rolling, so a gate whose
    // target had gone to zero while the transport was stopped was still wide
    // open when somebody pressed play, and the first five milliseconds of
    // that strip's arrangement were a tick of the previous take. An audit
    // found it.
    if (snapshot.audio.empty())
        return;

    double lo = blockBeats[0], hi = lo;
    for (int i = 1; i < numSamples; ++i)
    {
        lo = std::min (lo, blockBeats[(size_t) i]);
        hi = std::max (hi, blockBeats[(size_t) i]);
    }

    // EVERY INSERT'S READ SHIFT, COMPENSATION AND THE USER'S OFFSET TOGETHER,
    // resolved once per block rather than once per clip, because several clips
    // can land on one insert and the conversion from milliseconds to samples
    // involves a rounding.
    //
    // A stack array of seventeen ints, which allocates nothing: this runs on
    // the audio thread. The offset is converted here rather than published as a
    // second atomic beside the one the user's figure lives in, because a
    // published copy would need re-resolving whenever the device's sample rate
    // changed, and a rate change that forgot to do it would leave every offset
    // in the project meaning the wrong amount of time with nothing to say so.
    // One source of truth and one multiply per insert per block.
    std::array<int, (size_t) kNumInserts> insertReadShift {};
    TrackOffset::Window searchWindow;

    for (int i = 0; i < kNumInserts; ++i)
    {
        // Latched during a render, read live otherwise. `renderOffline`
        // resolves every offset once before its loop, for the same reason it
        // latches the pan law: a control moved halfway through a bounce would
        // put a splice in the middle of the file, and a bounce has to be the
        // same from its first sample to its last.
        const int offsetSamples
            = rendering ? renderOffsetSamples[(size_t) i]
                        : TrackOffset::samplesFor ((double) controls[(size_t) i].timeOffsetMs.load(),
                                                   sampleRate);

        insertReadShift[(size_t) i]
            = TrackOffset::readShift (clipDelaySamples[(size_t) i].load(), offsetSamples);

        TrackOffset::widen (searchWindow, insertReadShift[(size_t) i]);
    }

    // WHICH CLIPS ARE WORTH READING, widened in both directions rather than
    // one. The search below rejects a clip whose span misses the block's own
    // beats, and a shifted read asks for beats the block does not contain, so
    // a clip the unshifted comparison would reject can still be needed.
    //
    // `back` is what this studio has always had: compensation is never
    // negative, so the read only ever reached backwards. `forward` is new with
    // the offset and is zero in every project that has none, which is what
    // keeps this line bit identical for anybody who never touches the control.
    // Getting the new direction wrong is not a wrong number: it is the front
    // of a clip missing, which is silence where the music was.
    lo -= searchWindow.back    * beatsPerSample;
    hi += searchWindow.forward * beatsPerSample;

    for (const auto& clip : snapshot.audio)
    {
        const auto* data = clip.data;
        if (data == nullptr)
            continue;

        const double clipEnd = clip.start + clip.playLength / secondsPerBeat;

        // Could this block reach the clip at all. Through TrackOffset.h rather
        // than as the comparison this used to be, because it is a decision and
        // has to agree with the per sample test below and with the window: a
        // refusal one sample too wide is the front or the back of a clip
        // missing, which is silence where the music was. The implication is
        // asserted in TrackOffsetTest with clip edges placed exactly on the
        // beats an insert reads, which is the only place these can be wrong.
        if (! TrackOffset::spanCouldBeRead (clip.start, clipEnd, lo, hi))
            continue;

        const int insertIndex = juce::jlimit (0, kNumInserts - 1, clip.insert);

        // The product is taken once per clip and the subtraction once per
        // sample, which is what this loop already did. Both halves are in
        // TrackOffset.h rather than written out here, because that is where
        // the sign convention lives and a second copy of it beside the first
        // is how this file's own export fault got in.
        const double shift = TrackOffset::shiftBeats (insertReadShift[(size_t) insertIndex],
                                                      beatsPerSample);

        // Read rather than stepped, because this loop is over clips and then
        // over samples: several clips can land on one insert, and calling
        // next() here would advance that insert's ramp once per clip.
        //
        // Asked per sample rather than hoisted into a "this block is not
        // gated" flag, which the first version did. The decision is three
        // comparisons and this loop already makes two function calls and a
        // windowed sinc read per sample, so the saving was not measurable and
        // the cost was a second copy of the decision beside the first. That
        // second copy is exactly how the export fault below got in.
        const auto&  gate       = clipGateRamps[(size_t) insertIndex];
        const double gateTarget = clipGateTarget[(size_t) insertIndex];


        auto& dest = insertSlots[(size_t) insertIndex].buffer;
        auto* left  = dest.getWritePointer (0);
        auto* right = dest.getWritePointer (1);

        const int    frames  = data->audio.getNumSamples();
        const auto*  srcL    = data->audio.getReadPointer (0);
        const auto*  srcR    = data->audio.getReadPointer (std::min (1, data->audio.getNumChannels() - 1));
        const double srcRate = data->sampleRate;

        // Warped clips read along the piecewise line their markers describe.
        // The segment table is precomputed on the message thread, so the cost
        // here is one comparison and one multiply-add per sample, and the cursor
        // means a block that plays forward does not search at all. It is
        // corrected rather than trusted, so looping back is safe.
        // The range is checked rather than trusted. It costs one test per clip
        // per block, and the alternative is reading off the end of the table on
        // the audio thread, which takes the whole studio down.
        const bool warpOk = clip.warpCount > 0 && clip.warpFirst >= 0
                         && (size_t) clip.warpFirst + (size_t) clip.warpCount <= snapshot.warp.size();
        const WarpSegment* warp = warpOk ? snapshot.warp.data() + clip.warpFirst : nullptr;
        int warpCursor = 0;

        // How far the read position advances per output sample, in source
        // samples. It is what decides the cutoff of the read, by Smith's
        // min{Fs,Fs'} rule: see ClipResampler.h. Three things make it anything
        // other than one, and the arithmetic collapses to a single product
        // because the block's beats are evenly spaced:
        // the file's own rate against the device's, the clip's stretch ratio,
        // and, for a warped clip, the slope of the segment being read, which
        // is why that one is taken inside the loop.
        const double plainStep = ClipResampler::stepFor (clip.rate, srcRate, sampleRate);

        // How far outside the file the widest read can reach, which is what
        // the range check below has to allow for.
        //
        // The old check refused any position outside the buffer, which was
        // right for a two sample read. It is widened rather than kept, and an
        // audit corrected what that is worth, so the honest version is here
        // rather than the flattering one: keeping it would not have cut any of
        // a clip's own content, because every position inside the file still
        // reads with the whole kernel and the taps hanging off the end are
        // dropped by the read itself. What it would have refused is the
        // kernel's ring out at positions before the first sample and after the
        // last, which for an ordinary clip is outside its own span and never
        // emitted anyway. So this is a correctness margin for the case where a
        // clip's span does reach past its file, not a fix for a fault the old
        // check would have caused.
        const int reach = clipKernel.crossings * (int) ClipResampler::Kernel::maxTrackedStep + 2;

        for (int i = 0; i < numSamples; ++i)
        {
            const double beat = TrackOffset::beatRead (blockBeats[(size_t) i], shift);
            if (! TrackOffset::spanHoldsBeat (beat, clip.start, clipEnd))
                continue;

            const double seconds = warp != nullptr
                                 ? warpSourceAtSegment (warp, clip.warpCount, warpCursor, beat)
                                 : clip.readOffset + (beat - clip.start) * secondsPerBeat * clip.rate;
            const double frame   = seconds * srcRate;

            // Accepted rather than refused, for the reason the two span tests
            // above carry: a guard written as a refusal refuses nothing
            // against a NaN, because every comparison against one is false. A
            // NaN here can only come from a NaN position or rate rather than
            // from the offset, which TrackOffset.h refuses at its own door,
            // but this is the one call site that can reach
            // ClipResampler::read, and an audit measured what that does with
            // a NaN: an undefined cast to an int and then a signed overflow
            // on the audio thread. Tests/TrackOffsetProbe.cpp reproduces it.
            if (! (frame >= -(double) reach && frame < (double) (frames + reach)))
                continue;

            // Taken after warpSourceAtSegment has moved the cursor, so it is
            // the slope of the segment this sample is actually inside. A warped
            // clip changes rate at every marker, and reading the cutoff off the
            // wrong segment is the same fault as not scaling the kernel at all,
            // only intermittent.
            const double step = warp != nullptr
                              ? ClipResampler::stepForWarpSlope (warp[warpCursor].slope,
                                                                 beatsPerSample, srcRate)
                              : plainStep;

            // A comped stretch is ramped at its joins, and the clip's own two
            // edges are ramped by whatever fade they carry. Four comparisons
            // for every clip with neither, and a quarter cycle of sine only
            // inside the few milliseconds of an actual join or edge.
            //
            // The two multiply rather than one replacing the other: a comp
            // join is inside the performance and a clip edge is where the
            // performance meets the arrangement, so a folder faded in at its
            // start and comped at its first join needs both. This is the only
            // place either is applied, and `renderOffline` calls this same
            // function over the same snapshot, so a bounce cannot disagree
            // with what was heard.
            const float gain = clip.gain
                             * (float) compFadeGain (clip.fade, beat)
                             * (float) ClipFade::gainAt (clip.edgeFade, beat)
                             * (float) gate.gatedGain (gateTarget, gateStep, i, rendering);

            const auto sample = ClipResampler::read (clipKernel, srcL, srcR, frames, frame, step);

            left[i]  += sample.left  * gain;
            right[i] += sample.right * gain;
        }
    }

}

void AudioEngine::processInsert (int index, int numSamples, PanLaw::Law law)
{
    auto& slot = insertSlots[(size_t) index];
    auto& ctl  = controls[(size_t) index];

    // WHERE THIS STRIP'S METER IS READING, resolved once per block by
    // updateMeterPoints and obeyed here. This function decides nothing about
    // it: it asks MeterTap::readAt at each of the two moments it can take a
    // magnitude at, and the position that reads before this function runs at
    // all is published by updateMeterPoints itself. See MeterTap.h for the
    // three positions and the reason this one is a lookup rather than a
    // decision.
    //
    // Nothing is published if no moment matches, which cannot happen while
    // every position reads at exactly one of them, and both the static_assert
    // in MeterTap.h and the first check in MeterTapTest are about keeping that
    // true. If it ever stopped being true the meter would decay to silence,
    // which is a dead meter rather than a plausible wrong number.
    const auto meterPoint = meterPointLive[(size_t) index].load();

    bool  metered = false;
    float meterL = 0.0f, meterR = 0.0f;

    const auto takeReading = [&] (MeterTap::Moment moment)
    {
        if (metered || ! MeterTap::readAt (meterPoint, moment))
            return;

        // One scan per insert per block whatever the position, which is what
        // the single tap this replaced cost. Three positions measured and two
        // thrown away would be three times the work for one answer.
        meterL  = slot.buffer.getMagnitude (0, 0, numSamples);
        meterR  = slot.buffer.getMagnitude (1, 0, numSamples);
        metered = true;

        // THE OVER SCAN HAPPENS HERE AND NOT AT THE END OF THIS FUNCTION, and
        // that is the whole reason it is a separate call from publishMeter. An
        // over is a statement about individual samples, so it has to be asked
        // of the buffer at the instant the meter reads it: by the end of this
        // function the fader, the pan and the mute have been multiplied
        // through, and a pre fader position would then be reporting overs that
        // only exist after a fader it sits in front of.
        //
        // A second pass over the block rather than one fused with the
        // magnitude above. getMagnitude is JUCE's own loop and the rule is in
        // MeterBallistics.h with no JUCE in it, and keeping them apart is what
        // lets the rule be tested at all.
        //
        // What it costs, stated against the branch this function usually
        // takes rather than the expensive one. An earlier version of this
        // comment set the scan beside "the per sample gain chord this same
        // function multiplies through", and an audit pointed out that two
        // hundred lines below, the settled path says a steady mix is one
        // constant multiply per channel and that this is "the common case by a
        // long way". So on almost every block there is no chord to be lost
        // beside, and the scan is of the same order as the whole gain stage:
        // an absolute value, a comparison and a branch per sample per channel,
        // over memory already in cache from the magnitude. That is still
        // nothing worth fusing two loops for, and it is nothing measured
        // against the eight effect slots the same block has just been through,
        // but it is not free and the comment should not have implied it was.
        scanMeterOver (index, ctl,
                       slot.buffer.getReadPointer (0),
                       slot.buffer.getReadPointer (1),
                       numSamples);
    };

    // THE INPUT STAGE, which is the first thing on the strip and so the first
    // thing in this function: ahead of the effect slots below, ahead of the
    // pre fader tap, ahead of the fader and ahead of two of the three places
    // the meter can read. StripInput.h has the sources for that ordering,
    // which every reference read agrees on.
    //
    // In here rather than in either loop, so a bounce gets it for the reason
    // CLAUDE.md gives: renderOffline calls this function too, and a stage on
    // the playback path and not the export path would make a bounce sound
    // different from what was heard. There is no second copy of it anywhere.
    //
    // What is upstream of this point is what gets recorded, and that is the
    // arrangement every reference that documents it has: Ardour's disk writer
    // sits ahead of its trim with the comment "insert BEFORE TRIM", and the two
    // recorders here are ahead of this line already, the input ones at the
    // device and the instrument one at a channel's own output. So a take on
    // disk carries neither of these controls and can be fixed again tomorrow,
    // while the mix, the bounce and the monitoring all carry them. Monitoring
    // matters more than it looks: it is what lets somebody flip a polarity
    // while playing and hear the blend come good, which is the only way the
    // control is usable at all.
    if (index >= 1)
    {
        const auto stage = insertInputStage (index);

        // Both halves have to be asked. A stage whose controls are at unity but
        // whose ramps are still travelling home is still doing something, and
        // skipping it there would jump the level part way through the fade.
        if (! StripInput::canSkip (stage, slot.inputRamps))
        {
            const auto step = StripInput::stepPerSample (sampleRate);

            for (int c = 0; c < StripInput::numChannels && c < slot.buffer.getNumChannels(); ++c)
            {
                // The target is read once here and handed over, rather than
                // once a sample: it costs a pow, and on almost every strip it
                // is constant for the whole block.
                StripInput::applyBlock (slot.buffer.getWritePointer (c), numSamples,
                                        slot.inputRamps[c], stage.target (c), step);
            }
        }
    }

    // How far the blend may travel in one sample. Read once for the rack
    // rather than once a slot, because it depends only on the sample rate.
    const double dryStep = GainRamp::stepPerSample (sampleRate, SlotMix::blendSeconds);

    for (int k = 0; k < kNumFxSlots; ++k)
    {
        auto& fx = slot.fx[(size_t) k];
        if (fx.plugin == nullptr || ctl.bypass[(size_t) k].load())
            continue;

        // THE UNPROCESSED COPY, taken before the plugin and delayed by the
        // plugin's own reported latency so that the two sides of the blend are
        // the same moment of the performance. SlotMix.h has the law, the
        // sources, and why a latent slot's copy may not be skipped.
        //
        // TWO GATES, NOT ONE, and the difference between them is a fault this
        // shipped with. The copy and the line run whenever the line holds
        // state, because skipping them there leaves a fragment of an older
        // block to be blended in whenever the control next moves. The blend
        // LOOP runs only when it is doing something, which is a weaker
        // condition: at the default it is a multiply by one and by nothing,
        // which is bit identical to leaving the wet alone for every finite
        // sample and is a NaN for one that is not. Asked as one gate, an
        // untouched control on a latent slot turned a single infinity from
        // anywhere upstream into a dead strip. SlotMix::blendIsIdentity has the
        // measurements and SlotMixDryLegTest asserts both halves.
        //
        // The ramp is read by both gates before the blend advances it, which is
        // what makes them agree about the same block rather than about the
        // block either side of a move.
        //
        // The size test can never fail: `dry` is sized with the scratch in
        // setFx and again whenever the device changes, and the caller has
        // already refused a block wider than the capacity. It is asked anyway
        // because the alternative to asking is reading past the end of it, and
        // skipping leaves the slot as it was before this control existed.
        const double dryTarget = (double) ctl.fxDry[(size_t) k].load();
        const bool   tapDry    = ! SlotMix::canSkipDryTap (dryTarget, fx.dryRamp, fx.dryAlign.getDelay())
                              && fx.dry.getNumChannels() >= 2
                              && fx.dry.getNumSamples() >= numSamples;
        const bool   blendDry  = tapDry && ! SlotMix::blendIsIdentity (dryTarget, fx.dryRamp);

        if (tapDry)
        {
            fx.dry.copyFrom (0, 0, slot.buffer, 0, 0, numSamples);
            fx.dry.copyFrom (1, 0, slot.buffer, 1, 0, numSamples);
            fx.dryAlign.process (fx.dry, 2, numSamples);
        }

        juce::AudioBuffer<float> view (fx.scratch.getArrayOfWritePointers(), fx.channels, numSamples);
        view.clear();
        const int ins = fx.plugin->getTotalNumInputChannels();
        if (ins > 0)                          view.copyFrom (0, 0, slot.buffer, 0, 0, numSamples);
        if (ins > 1 && fx.channels > 1)       view.copyFrom (1, 0, slot.buffer, 1, 0, numSamples);

        fxMidi.clear();
        fx.plugin->processBlock (view, fxMidi);

        const int outs = std::max (1, fx.plugin->getTotalNumOutputChannels());
        slot.buffer.copyFrom (0, 0, view, 0, 0, numSamples);
        slot.buffer.copyFrom (1, 0, view, std::min (1, outs - 1), 0, numSamples);

        if (blendDry)
        {
            float* const wet[2] { slot.buffer.getWritePointer (0), slot.buffer.getWritePointer (1) };
            const float* const dry[2] { fx.dry.getReadPointer (0), fx.dry.getReadPointer (1) };

            SlotMix::blendBlock (wet, dry, 2, numSamples, fx.dryRamp, dryTarget, dryStep);
        }
    }

    // The meter's pre fader position reads here, at the same instant a pre
    // fader send is taken from, which is the point of putting the two lines
    // together: one of them is what the player's reverb is being fed and the
    // other is the number on the strip beside it, and a studio where those
    // two disagree about where "pre fader" is would be worse than one with
    // neither.
    takeReading (MeterTap::Moment::afterEffects);

    // THE PRE FADER TAP, which is here and nowhere else because here is the
    // only place it can be: after the effect slots and before the multiply
    // below. See SendTap.h for what the two taps are and where the names come
    // from.
    //
    // Both the latch and the copy are in this function rather than in
    // routeSends, and that is the point of them. routeSends runs later in the
    // same block, so if it read ctl.sendTap itself a click on the control could
    // land between the two reads: this function would decide no copy was
    // needed, and routeSends would then take a send out of whatever that buffer
    // last held, which is this insert's audio from an earlier block. That is a
    // few milliseconds of the right strip at the wrong time, which is not a
    // sound anybody could trace back to a mixer control.
    //
    // It is also what makes a bounce match what was heard without a second
    // copy of the decision, because renderOffline calls this function too.
    // CLAUDE.md's rule about the export path is the reason the tap is inside
    // the shared function instead of in either loop.
    if (index >= 1)
    {
        bool wantsPreFader = false;
        bool wantsPrePan   = false;

        for (int s = 0; s < kNumSends; ++s)
        {
            const auto tap = ctl.sendTap[(size_t) s].load();

            slot.sendTapLatched[(size_t) s] = tap;

            // And the other copy, which every send that is not at the pre fader
            // tap reads, whether it follows the strip or not. The pan became a
            // stage of the send's own rather than something the post fader
            // buffer carries: see SendPan.h for the double application that
            // would otherwise be, and for why a linked send is the same as no
            // send pan at all rather than a special case of one.
            //
            // The three clauses are the three taps a send can be reading inside
            // one block, exactly as for the copy above, and the predicate is in
            // SendPan.h beside the reasoning for the same reason.
            //
            // NARROWED ON THE DESTINATION, which the pre fader copy deliberately
            // is not, and the asymmetry is the point rather than an oversight.
            // The argument against narrowing is that it is a second opinion on
            // something routeSends decides; what makes it worth having here and
            // not there is that the post fader tap is the DEFAULT, so this
            // predicate is otherwise true for every insert on every block of
            // every project, sends wired or not, and two copies and two gain
            // passes across fifteen inserts is not a cost to hand somebody who
            // has never touched a send. An audit put the figure at about 1.4
            // million float copies a second at 48 kHz.
            //
            // The same test routeSends makes, and it has to be the same test,
            // which is the sentence latchGainRamps already carries about the
            // same comparison. The level is deliberately NOT part of it: a send
            // at nothing still has a ramp that has to reach nothing, and
            // routeSends keeps feeding it until it does.
            //
            // And the switch sits exactly where the level sits, for the same
            // reason: a send that has just been switched off is fading, out of
            // this copy, for the next five milliseconds and then draining
            // through its alignment line after that. Declining the copy the
            // moment the switch went off would replace the fade with a cut,
            // because routeSends latches the ramp to nothing when the buffer
            // it needs is not there. That is the one way to make this feature
            // click, and it would click at the far end of the compensation
            // rather than at the button.
            const int sendTo = ctl.sendTo[(size_t) s].load();

            wantsPrePan = wantsPrePan
                       || (sendTo > index && sendTo < kNumInserts
                           && SendPan::prePanCopyWanted (
                                  tap,
                                  slot.sendActiveTap[(size_t) s],
                                  slot.sendTapFade[(size_t) s],
                                  slot.sendFadeFrom[(size_t) s]));

            // Three reasons to need the copy, and the second two are what make
            // the crossfade in routeSends possible at all.
            //
            // The send is on the pre fader tap; or it was on it as of the last
            // block, which is the block routeSends is about to notice the
            // change in; or it has left it and the fade off it is still
            // running, which is the case that would otherwise lose the signal
            // it is fading away from half way through.
            //
            // In SendTap.h rather than here because the predicate routeSends
            // asks is this one short of a clause, so the two read like a
            // duplication with a mistake in it and are neither. The reason
            // they differ is written down beside them, with the property that
            // neither may decline a copy something is about to read.
            wantsPreFader = wantsPreFader
                         || SendTap::preFaderCopyWantedBeforeRouting (
                                tap,
                                slot.sendActiveTap[(size_t) s],
                                slot.sendTapFade[(size_t) s],
                                slot.sendFadeFrom[(size_t) s]);
        }

        // Taken only when a send on this insert is asking for it, so an insert
        // with none pays nothing at all: the common case by a long way, and the
        // same argument the ramps make for their settled path.
        //
        // It is not narrowed any further than that. A send parked with no
        // destination, or with its level at nothing, still counts, and the
        // alternative would be repeating routeSends' own tests for those here:
        // a second opinion on a destination and a level that this function
        // would then have to keep in step with the function that acts on them.
        // The copy it costs is two channels of one block.
        //
        // The size test cannot fire as the engine stands, because
        // audioDeviceAboutToStart holds the graph lock across the resize and
        // sets capacity to zero while it runs, so the callback does not reach
        // the graph with a stale size. It is kept for what it would cost to be
        // wrong rather than for a path anybody can name: this function may not
        // allocate, so the only other answer available here is to read a buffer
        // shorter than the block, and routeSends already has somewhere sound to
        // put a send it cannot serve.
        slot.preFaderReady = wantsPreFader
                          && slot.preFaderScratch.getNumChannels() >= 2
                          && slot.preFaderScratch.getNumSamples() >= numSamples;

        if (slot.preFaderReady)
        {
            slot.preFaderScratch.copyFrom (0, 0, slot.buffer, 0, 0, numSamples);
            slot.preFaderScratch.copyFrom (1, 0, slot.buffer, 1, 0, numSamples);
        }

        // Decided here and taken further down, because the copy it wants does
        // not exist yet: it is this buffer after the width and after the level
        // but before the pan, so the only place it can be taken is inside the
        // multiply that applies them. The flag is set here so that both halves
        // read one answer, in one block, from one set of atomics: the taps have
        // just been latched above and reading them again later would be a
        // second opinion on which buffer a send is coming out of.
        slot.prePanReady = wantsPrePan
                        && slot.prePanScratch.getNumChannels() >= 2
                        && slot.prePanScratch.getNumSamples() >= numSamples;
    }

    // THE WIDTH OF THE STEREO IMAGE, which is here because here is the only
    // place it can be: after the pre fader tap, and before the pan.
    //
    // Before the pan is the part that is a decision, and it is audible.
    // Anticorrelated content balanced half right and then narrowed to mono
    // survives the collapse at -12.04 dB, while narrowing first and then
    // balancing gives silence, because a balance control has already broken
    // the symmetry that made the cancellation exact. Width is the cure for
    // what the control room's mono button reveals, so it has to sit where that
    // fold will see it the same way. Against the fader there is no decision at
    // all: the fader, solo and the VCA are one scalar on both legs, and a
    // scalar commutes with this matrix. StereoWidth.h argues both, and records
    // that Ardour and Cubase fuse width and pan into one operation and so make
    // neither choice.
    //
    // The consequence of the tap being above this line: a pre fader send
    // carries no width and a post fader send carries it, because the post
    // fader copy is taken out of this same buffer afterwards. That is where
    // the two taps already are. **Only the pre fader half of it agrees with
    // Ardour**, and an earlier version of this claimed the whole: Ardour puts
    // every send ahead of its panner, and Ardour's width IS its panner, so no
    // Ardour send carries width at all. On the post fader half this departs
    // from the only reference that publishes an order, which is worth saying
    // plainly rather than borrowing its name for both halves. A pre fader send
    // is somebody's cue mix, and being free of mix decisions is what it is
    // for; a post fader send is a copy of what the strip is contributing, and
    // the width is part of that.
    //
    // And it is inside processInsert rather than in either mixing loop, which
    // is CLAUDE.md's rule about the export path: renderOffline calls this
    // function too, so a bounce gets the width from this line and cannot
    // disagree with what was heard.
    {
        const double widthTarget = (double) ctl.width.load();
        auto&        widthRamp   = widthRamps[(size_t) index];

        // Both halves have to be asked, exactly as the input stage above asks
        // both: a control back at unity whose ramp is still travelling home is
        // still doing something, and skipping it there would jump the image
        // part way through the move.
        //
        // The skip is exact rather than nearly exact. At unity the
        // coefficients are exactly 1 and exactly 0, so the matrix is the
        // identity on every finite sample and not an approximation of it. It
        // is worth the branch because every strip sits at unity until somebody
        // moves one, and the matrix is four multiplies and two adds a sample
        // on each of seventeen inserts, the master included.
        const bool idle = StereoWidth::isUnity (widthTarget) && widthRamp.settled (widthTarget);

        // The channel test cannot fire while every insert buffer is stereo,
        // and is kept for what it would cost to be wrong rather than for a
        // path anybody can name: this function may not allocate, so reading a
        // second channel that is not there is the only other answer available.
        if (! idle && slot.buffer.getNumChannels() >= 2)
        {
            auto* left  = slot.buffer.getWritePointer (0);
            auto* right = slot.buffer.getWritePointer (1);

            if (widthRamp.settled (widthTarget))
            {
                // Nothing is moving, so the matrix is one pair of constants
                // for the whole block and a steady mix comes out the same
                // every time, which is the same argument the strip gains make
                // for their settled path.
                const auto c = StereoWidth::coefficients (widthRamp.value);

                for (int i = 0; i < numSamples; ++i)
                {
                    const auto out = StereoWidth::apply (c, (double) left[i], (double) right[i]);

                    left [i] = (float) out.left;
                    right[i] = (float) out.right;
                }
            }
            else
            {
                // The parameter is slewed and the matrix derived from it, so
                // every intermediate value is an exact width: the mid gain
                // stays one all the way through a move, exactly below unity
                // and within two units in the last place above it, and there
                // is no power dip of the kind that makes the pan's span
                // short. The
                // level span rather than the pan's for that reason, and
                // worked out per block because a device change rewrites the
                // sample rate and a cached step would be the old rate's.
                const double widthStep = GainRamp::stepPerSample (sampleRate, GainRamp::levelSeconds);

                for (int i = 0; i < numSamples; ++i)
                {
                    const auto c   = StereoWidth::coefficients (widthRamp.next (widthTarget, widthStep));
                    const auto out = StereoWidth::apply (c, (double) left[i], (double) right[i]);

                    left [i] = (float) out.left;
                    right[i] = (float) out.right;
                }
            }
        }
    }

    // The fader, the pan and solo, which between them are what an insert's
    // output is multiplied by.
    //
    // None of the three laws is here. What a fader position means is
    // FaderLaw.h's, which pair of gains a pan position means is PanLaw.h's,
    // and what solo adds up to across the whole mixer is SoloGraph's, and all
    // three are tested because none of them can announce that it is wrong: a
    // law a decibel out does not error, does not crackle and looks entirely
    // normal on a meter. They meet in insertTargets, which both this and the
    // latch read, so the mixer and a bounce cannot disagree about where a gain
    // is going.
    //
    // Mute is not read here either, and that is the point rather than a
    // refactor. What an insert's output is multiplied by depends on every
    // other insert's solo and on the send matrix, so it is worked out by
    // SoloGraph on the message thread and read as one number. Whether a mute
    // still wins over a solo on the same insert is part of that arithmetic,
    // which is why reading ctl.mute here as well would be a second opinion
    // rather than a safety net.
    //
    // That multiply is also what carries solo into the sends, and it still does
    // although routeSends no longer copies out of this buffer: the solo ramp is
    // part of the level, and the level is what the post fader, pre pan copy
    // carries. Without it an insert silenced by somebody else's solo would feed
    // a bus that solo is keeping audible, and would be heard through it.
    //
    // The targets are worked out once per block rather than cached anywhere.
    // In balance mode the pan is a comparison; in pan mode it is three sines
    // and two divisions, and three square roots on top under the -4.5 dB law,
    // and the fader is two std::pow, one for the strip's own position and one
    // for its VCA master's, which an unassigned strip pays as well because the
    // two paths are deliberately one line. Next to a whole block of audio that is
    // nothing, and a cached copy would be a second version of the pan position
    // and the fader position, updated from the message thread, free to
    // disagree with the atomics they came from.
    //
    // The law arrives as an argument rather than being read here, so that one
    // block, and one whole bounce, is mixed under one law. See the call sites.
    //
    // RAMPED RATHER THAN STEPPED, which is not a polish. A gain that steps
    // between two blocks puts a discontinuity on the signal at whatever it
    // happened to be, and a step's spectrum falls at only 6 dB per octave, so
    // a mix sitting at -10 dBFS gives a broadband click at -10 dBFS into the
    // master chain. One press of solo does that to up to fifteen inserts at
    // once; one drag of a fader does it sixty times a second. Solo was ramped
    // and the fader two lines below it was not.
    //
    // Ardour does not apply its own figure flat either: every gain in it, the
    // fader, the sends and the mute alike, goes through `Amp::apply_gain`,
    // which runs a one pole toward the target with its state held across
    // blocks. An earlier version of this comment said `Delivery::run`
    // interpolated across the buffer. It does not, and the difference is the
    // whole of the design: interpolating across the buffer would make the
    // smoothing time a function of the buffer size, which is the one shape of
    // this fix that would make a bounce differ from what was heard.
    //
    // What the ramp is, what it costs, how much of the artifact it removes and
    // what it leaves behind are all in GainRamp.h. One thing worth knowing
    // from here: a change of pan mode or of pan law used to be a step of up to
    // 3 dB in the middle of whatever was playing, and now travels like
    // everything else, because both change where the two pan gains are going
    // rather than where they are.
    //
    // How far any of them may travel in one sample is worked out per block
    // rather than held somewhere, because the sample rate is a member that a
    // device change rewrites and a cached step would be the old rate's for one
    // block after it.
    const double levelStep = GainRamp::stepPerSample (sampleRate, GainRamp::levelSeconds);
    const double panStep   = GainRamp::stepPerSample (sampleRate, GainRamp::panSeconds);

    PanLaw::Mode panMode = PanLaw::defaultMode;

    const auto targets = insertTargets (index, law, &panMode);
    auto&      ramps   = stripRamps[(size_t) index];

    // WHERE EACH SEND'S PAN STAGE IS TRAVELLING, resolved here because here is
    // the one place that knows both halves: the strip's own pan pair, which a
    // send following the strip travels to, and the mode and law it was worked
    // out under. Read once, from one set of atomics, in one block, and obeyed
    // by routeSends: the same discipline the tap latch above applies, and for
    // the same failure, which is the two functions disagreeing about one send
    // inside one block.
    //
    // Insert 0 has no sends of its own, so its row is left alone rather than
    // resolved and ignored, which is what updateSolo and updateLatency do with
    // the same row.
    if (index >= 1)
    {
        const PanLaw::Gains stripPan { targets.left, targets.right };

        for (int s = 0; s < kNumSends; ++s)
            slot.sendPanLatched[(size_t) s]
                = SendPan::target ({ (double) ctl.sendPan[(size_t) s].load(),
                                     ctl.sendPanOwn[(size_t) s].load() },
                                   slot.sendTapLatched[(size_t) s],
                                   stripPan, panMode, law);
    }

    // Nothing is moving, so the block is one exact constant multiply per
    // channel and a steady mix comes out the same every time. This is the
    // common case by a long way: a mix is listened to far more often than it
    // is adjusted.
    if (ramps.settled (targets))
    {
        const auto split = ramps.splitGains();
        const auto gain  = split.pair();

        // THE POST FADER, PRE PAN COPY, which is what a send at the post fader
        // tap reads. Taken here because here is the only place it exists: after
        // the width and after the level, and before the pan. See SendPan.h for
        // why the pan had to become a stage of the send's own, which is that
        // applying one on top of the panned buffer would apply a law twice.
        //
        // The level is applied to the copy rather than the pair, so what the
        // send reads is this strip without its pan rather than this strip
        // without anything. A send has always carried the fader at this tap and
        // SendTap.h is where that is argued; nothing here changes it.
        if (slot.prePanReady)
        {
            slot.prePanScratch.copyFrom (0, 0, slot.buffer, 0, 0, numSamples);
            slot.prePanScratch.copyFrom (1, 0, slot.buffer, 1, 0, numSamples);
            slot.prePanScratch.applyGain (0, 0, numSamples, (float) split.level);
            slot.prePanScratch.applyGain (1, 0, numSamples, (float) split.level);
        }

        slot.buffer.applyGain (0, 0, numSamples, (float) gain.left);
        slot.buffer.applyGain (1, 0, numSamples, (float) gain.right);
    }
    else
    {
        // Per sample, because the gain a sample gets is the product of four
        // ramps and the straight line between the ends of a block is not that
        // product. GainRamp.h has what goes wrong with the chord and with
        // spreading a move that arrives early across the whole buffer: both
        // are the buffer size reaching the sound.
        //
        // Both channels out of one call, rather than a ramp advanced per
        // channel, which is the shape CLAUDE.md warns about: it would give the
        // two channels different halves of every move, which is a pan on every
        // gain change. GainRamp::Strip is written so that cannot be spelled
        // here, and so that the measurement in GainRampTest drives the same
        // arithmetic this does.
        auto* left  = slot.buffer.getWritePointer (0);
        auto* right = slot.buffer.getWritePointer (1);

        // Null where no send wants the copy, tested per sample rather than by
        // writing this loop out twice. A branch on a pointer that does not
        // change inside the block is free next to four ramps and two multiplies,
        // and a second copy of the loop would be a second chance to associate
        // the strip's own multiply differently. THAT is the thing that has to be
        // bit for bit what it was before any of this, and it is: the ramps are
        // advanced once each per sample in the same order and the product is
        // formed the same way.
        //
        // The COPY is not bit for bit the same between this branch and the
        // settled one, and an audit asked for that to be said rather than left
        // to be found. Up there the level is rounded to a float and the
        // multiply is a float one, because applyGain is what makes the settled
        // case one vectorised pass; here it is a double multiply rounded once.
        // So a send's own samples differ from the release before this by the
        // association of the pan, plus a rounding of the level that depends on
        // which branch the block took: about one part in ten million, below
        // every meter in the studio and below the dither on any export.
        auto* preL = slot.prePanReady ? slot.prePanScratch.getWritePointer (0) : nullptr;
        auto* preR = slot.prePanReady ? slot.prePanScratch.getWritePointer (1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            // One advance of the four ramps, read two ways. Asking for the
            // level and the pair separately would advance them twice and give
            // the copy and the strip two different halves of the same move.
            const auto split = ramps.nextSplit (targets, levelStep, panStep);
            const auto gain  = split.pair();

            // Read before either is written, because the copy is taken from the
            // same samples the strip's own multiply consumes.
            const double sourceL = (double) left [i];
            const double sourceR = (double) right[i];

            if (preL != nullptr)
            {
                preL[i] = (float) (sourceL * split.level);
                preR[i] = (float) (sourceR * split.level);
            }

            left [i] = (float) (sourceL * gain.left);
            right[i] = (float) (sourceR * gain.right);
        }
    }

    // The output position: after the fader, the pan, the mute and the ramps.
    // This is where the meter has always read and it is still the default, so
    // a project that says nothing about a metering point reads exactly what it
    // read before this existed. MeterTap.h has why the position is called
    // output rather than post fader, which is that this studio's tap is
    // Ardour's MeterOutput and Cubase's Post-Panner and is not what either
    // product means by post fader.
    takeReading (MeterTap::Moment::afterStripGains);

    if (metered)
        publishMeter (index, ctl, meterL, meterR, numSamples);
}

// ---------------------------------------------------------------------------
/** Moves one instrument's output into the mixer.

    Normally everything the plugin produced is folded to stereo and added to
    the channel's insert. When the channel is set to split, each output bus
    goes to its own insert instead, which is what gives every drum in a machine
    like Microtonic its own strip, fader and effects.

    Shared by playback and export, so a bounce cannot route differently from
    what was heard.
*/
// ---------------------------------------------------------------------------
/** Passes the interface's inputs through to the inserts they are wired to, so
    each player hears themselves through the studio's own effects.

    One input per insert and several inserts at once, which is what recording
    more than one player is. Each insert keeps its own fade, so arming a
    second microphone does not interrupt the first.

    Deliberately not delay compensated. That compensation lines internal paths
    up with each other; on a monitor path it would only add latency the player
    feels directly. Lining the take itself up with the arrangement is a
    separate job, done once per take at startAudioRecording with the figure
    RecordAlign.h works out. It used to be done in the window instead, which
    is why that header is worth reading before changing anything here.

    The level ramps rather than switching, because changing input or turning
    monitoring on or off mid-performance would otherwise click, and a click
    into a guitar amp simulator is loud.
*/
AudioEngine::MonitorView AudioEngine::monitorViewFor (int i, int numInputChannels) noexcept
{
    const auto assignment = InputSource::assignmentFromStored (insertInput[(size_t) i].load());

    // The resolved reading of "has an input" rather than the assigned one.
    // That is the stronger of the two and it is the right one here, because
    // what this answers is what can actually be heard this block. The graph
    // uses the weaker reading on purpose, for the reason updateLatency gives:
    // it may not depend on whether a device with inputs happens to be open.
    const auto pick = assignment.assigned
                        ? InputSource::resolve (assignment.choice, numInputChannels)
                        : InputSource::Resolved{};

    // This insert's own input recorder, not the instrument one. Testing the
    // instrument recorder here meant that bouncing a plugin's output opened
    // the monitor on every wired insert, mixing live microphones into the
    // room during a take that had nothing to do with them. It is also what
    // answers "is this strip being recorded" for the rules that ask,
    // including through the count-in, since the recorders are begun before
    // the transport rolls.
    //
    // The ladder rather than two flags handed over side by side: each branch
    // names its own state, so there are no two same typed values here to
    // exchange. MonitorRule::Capture carries what that was protecting
    // against, which an audit found by exchanging them.
    //
    // The recorder first, because it outranks the arm: a take running on a
    // strip whose arm was cleared under it is still being recorded.
    const auto capture = inputRecorders[(size_t) i].isActive()
                             ? MonitorRule::Capture::recording
                             : insertArmed[(size_t) i].load()
                                   ? MonitorRule::Capture::armed
                                   : MonitorRule::Capture::idle;

    // The resolved channels come back with the decision rather than being
    // worked out again by the caller that needs them. One resolve per insert
    // per block, and nothing to drift.
    return { .state = { .hasInput = pick.valid,
                        .capture  = capture,
                        .overrideChoice = insertMonitorOverride[(size_t) i].load() },
             .pick  = pick };
}

/*  WHAT THE ARRANGEMENT DOES UNDER A MONITORED INPUT

    The other half of monitoring. Until this existed a monitored input was
    added to its insert and the insert's own clips went on playing, so
    punching in on a guitar part meant hearing the previous take and the
    guitar at once for the whole pass. MonitorRule.h has the five references,
    which genuinely disagree about whether that is right, and why the default
    is the one that changes nothing.

    Computed once per block, here, rather than inside renderAudioClips, for
    two reasons. That loop runs over clips and then over samples, and several
    clips can land on one insert, so a decision taken inside it would be taken
    once per clip. And a target that moved between two clips on the same
    insert would ramp them differently inside one block, which is two gains on
    one strip.

    The decision follows MonitorRule::inputAudible rather than the monitor
    ramp's own level, and that distinction matters during an input change:
    mixMonitorInput fades its monitor out, swaps the channels at silence and
    fades back in, which is a few milliseconds at zero while the strip is
    still being monitored. Following the level would bring the arrangement
    back for those milliseconds and take it away again, which is a flutter
    rather than a fade.
*/
/*  Advanced once per block, from the device callback, whether or not anything
    is sequencing.

    It used to be done at the end of renderAudioClips, which only runs while
    the transport is moving, and that was wrong in both directions. A gate
    whose target went to zero while the transport was stopped, which is an
    armed strip with a microphone on it, was still wide open when somebody
    pressed play, so the first five milliseconds of that strip's arrangement
    were a tick of the previous take. And the mirror case: a gate left closed
    by a pass, on a strip no longer monitored, faded its arrangement in over
    five milliseconds at the top of the next playback. An audit found both.

    THAT IS NOT WHAT FIXES EITHER OF THEM NOW, and this comment claimed it did
    for one more night than it should have. Advancing while stopped only puts
    a gate where it belongs if the transport sat stopped for long enough, which
    is a remedy that depends on how long somebody waited before pressing play.
    The thing that makes the start of playback exact is the latch at
    clipGatesNeedLatch, and it covers both directions at once by not fading at
    all. A reader who trusted the paragraph above and took that latch out would
    put both artifacts straight back.

    So what is left for this to do, outside the `sequencing` test, is smaller
    than it was and worth stating rather than implying. While the transport
    rolls it is the whole mechanism: it is what makes a gate travel when
    somebody punches in, punches out or changes the setting mid take. While the
    transport is stopped it decides nothing audible, because nothing reads
    these gates then and the latch overwrites them at the edge. It is kept
    unconditional so that these ramps are always travelling towards their
    current target, and nothing reading one has to ask first whether the
    transport was moving.

    Not called at all during a render. The live mixer is paused for the whole
    of one, so moving these would be moving the live session's state from
    inside an export, and the session has to be left exactly as it was
    afterwards, the way the transport position is. What keeps a bounce
    ungated is not this: it is GainRamp::gatedGain, which answers with the
    gain rather than with a target, and the audit that forced that
    distinction is recorded there.
*/
void AudioEngine::advanceClipGates (int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    const double step = GainRamp::stepPerSample (sampleRate, GainRamp::levelSeconds);

    for (int i = 0; i < kNumInserts; ++i)
        clipGateRamps[(size_t) i].advance (clipGateTarget[(size_t) i], step, numSamples);
}

void AudioEngine::updateClipGateTargets (int numInputChannels) noexcept
{
    const auto mode = monitorMode.load();
    const auto rule = monitorRule.load();

    // Latched once before the loop, exactly as mixMonitorInput latches them,
    // and for the same reason: every insert in one block has to be decided
    // under one transport state, or an edge arriving mid loop would gate one
    // strip's arrangement and not another's inside the same block.
    const MonitorRule::Transport transport { playing.load() };

    // Insert 0 takes no input, so there is never a monitored input on it for
    // an arrangement to be gated under. Written rather than left to the loop
    // bound below, because this array is read by index and an entry nothing
    // ever writes is an entry somebody later assumes is meaningful.
    clipGateTarget[0] = 1.0;

    for (int i = 1; i < kNumInserts; ++i)
        clipGateTarget[(size_t) i]
            = MonitorRule::playbackAudible (mode, rule, transport,
                                            monitorViewFor (i, numInputChannels).state,
                                            insertMonitorMedia[(size_t) i].load())
                  ? 1.0 : 0.0;
}

void AudioEngine::publishMeter (int index, InsertControls& ctl,
                                float left, float right, int numSamples) noexcept
{
    // In one function rather than at each tap, so that three metering
    // positions cannot end up with three ballistics.
    //
    // WHAT CHANGED HERE AND WHY IT WAS WRONG. This used to be two lines:
    //
    //     ctl.peakL.store (std::max (left, ctl.peakL.load() * 0.9f));
    //
    // A constant factor per block, so the fall rate was a function of the
    // buffer size: 0.9 per block is -686 dB/s at 64 samples and 48 kHz and
    // -43 dB/s at 1024, sixteen times the rate for the same instrument,
    // decided by a control in the audio preferences that has nothing to do
    // with metering. Tracking is done at a small buffer and mixing at a large
    // one, so both were met in ordinary use. The rate is now in decibels per
    // second and the block reaches it only through its own length in seconds,
    // which is the unit Reaper's guide and Ardour's constants both publish.
    // MeterBallistics.h has the sources and the figures.
    //
    // The block length comes in as an argument rather than being taken from a
    // member, because this runs from two places with two different cadences:
    // the device callback's buffer and renderOffline's render block. A member
    // would be whichever of those wrote it last, which is the shape of fault
    // the engine has already shipped once in this exact corner.
    const double blockSeconds = (numSamples > 0 && sampleRate > 0.0)
                                  ? (double) numSamples / sampleRate
                                  : 0.0;

    auto& stateL = meterBallisticsL[(size_t) index];
    auto& stateR = meterBallisticsR[(size_t) index];

    // Default configured: none of the four figures is a preference yet, which
    // MeterBallistics.h records as a decision with the reasoning.
    const MeterBallistics::Config config {};

    MeterBallistics::advance (stateL, left,  blockSeconds, config);
    MeterBallistics::advance (stateR, right, blockSeconds, config);

    ctl.peakL.store (stateL.level);
    ctl.peakR.store (stateR.level);
    ctl.holdL.store (stateL.hold);
    ctl.holdR.store (stateR.hold);

    // The latch is published from the same state the scan writes, so an over
    // reaches the interface in the same block it happened in rather than
    // waiting for the next one.
    ctl.overL.store (stateL.over);
    ctl.overR.store (stateR.over);
}

void AudioEngine::scanMeterOver (int index, InsertControls& ctl,
                                 const float* left, const float* right, int numSamples) noexcept
{
    auto& stateL = meterBallisticsL[(size_t) index];
    auto& stateR = meterBallisticsR[(size_t) index];

    const MeterBallistics::Config config {};

    MeterBallistics::scanForOver (stateL, left,  numSamples, config);
    MeterBallistics::scanForOver (stateR, right, numSamples, config);

    // Published here as well as in publishMeter, and an audit established that
    // at present this store reaches nothing publishMeter would not have
    // reached microseconds later in the same block. Both call sites are
    // followed unconditionally by publishMeter: in updateMeterPoints the scan
    // is inside `if (l != nullptr)` and the publish is the next statement
    // outside it, and in processInsert the scan runs only from takeReading,
    // which is the only thing that sets `metered`, with `if (metered)
    // publishMeter` as the function's last statement and no return in between.
    //
    // Kept rather than deleted, and the reason is honest about that: the rule
    // is that whoever writes the latch publishes it, so a future position that
    // scans without going on to publish cannot leave an over invisible. The
    // earlier version of this comment claimed an ordering the input position
    // depended on, which is not a reason, and the declaration in the header
    // already states the real one.
    //
    // Safe to store twice because the latch is monotonic until something
    // clears it, so neither call can undo the other.
    ctl.overL.store (stateL.over);
    ctl.overR.store (stateR.over);
}

void AudioEngine::clearInsertMeter (int index) noexcept
{
    if (index < 0 || index >= kNumInserts)
        return;

    // The flag only. The state it clears belongs to the audio thread, which
    // consumes this at the top of the next block: see the declaration, and
    // InsertControls::meterClearRequested for why the message thread must not
    // write that state itself.
    controls[(size_t) index].meterClearRequested.store (true);
}

void AudioEngine::clearAllInsertMeters() noexcept
{
    // Insert 0 included, and deliberately: the master is the strip whose overs
    // are the ones that reach the file, so a "clear everything" that left it
    // lit would clear every meter except the one worth looking at.
    for (int i = 0; i < kNumInserts; ++i)
        clearInsertMeter (i);
}

void AudioEngine::updateMeterPoints (const float* const* inputChannelData,
                                     int numInputChannels, int numSamples) noexcept
{
    const auto mode = monitorMode.load();
    const auto rule = monitorRule.load();

    // Latched once before the loop, exactly as mixMonitorInput and
    // updateClipGateTargets latch it and for the same reason: every insert in
    // one block has to be decided under one transport state.
    const MonitorRule::Transport transport { playing.load() };

    // A BOUNCE CARRIES NO MONITORING, which is the same rule as `rendering` in
    // processInsert and exportingFullyCompensated next door, and it is said in
    // code here rather than left to follow from renderOffline passing no input
    // data. The two are not the same claim: no input data means there is
    // nothing to measure, and this means the input position is not reached in
    // the first place. Relying on the first to produce the second would be a
    // behaviour that holds by accident, which is how the faults in this file
    // usually start.
    const bool rendering = offlineActive.load();

    // THE CLEARS, CONSUMED BEFORE ANY SCAN OR ANY PUBLISH IN THIS BLOCK, and
    // in one loop of their own rather than beside the work, which is the only
    // arrangement that makes the gesture mean one thing.
    //
    // The two readings of a meter are taken in two different places: the
    // input position scans the device's own channels in this function, and the
    // other two scan an insert's buffer in processInsert, which runs after
    // this. So a clear consumed next to either one would be consumed after the
    // other had already scanned, and an over that arrived in the same block as
    // the click would survive on one position and not on the other. Up here it
    // is ahead of both, so a click clears what was on the meter when it was
    // clicked and this block is then metered from nothing.
    //
    // A signal that is still over re-lights the indicator immediately, which
    // is the right answer and is what Pro Tools does: the latch says the
    // signal is over now, not that somebody has not acknowledged it yet.
    //
    // Over every insert including 0, because the master takes no input and so
    // never enters the loop below.
    for (int i = 0; i < kNumInserts; ++i)
    {
        if (controls[(size_t) i].meterClearRequested.exchange (false))
        {
            MeterBallistics::clear (meterBallisticsL[(size_t) i]);
            MeterBallistics::clear (meterBallisticsR[(size_t) i]);

            // Published at once rather than left to the next publishMeter, so
            // a click on a silent strip clears the display instead of leaving
            // the old reading on it until something plays. An insert whose
            // chosen position is not reached this block, which is every strip
            // not metering its input in this function, would otherwise not be
            // published here at all.
            auto& ctl = controls[(size_t) i];
            ctl.peakL.store (0.0f); ctl.peakR.store (0.0f);
            ctl.holdL.store (0.0f); ctl.holdR.store (0.0f);
            ctl.overL.store (false); ctl.overR.store (false);
        }
    }

    // The master, written rather than left to the loop bound below, because
    // this array is read by index and an entry nothing ever writes is an entry
    // somebody later assumes is meaningful. The same reason
    // updateClipGateTargets writes clipGateTarget[0] by hand.
    meterPointLive[0].store (MeterTap::resolve (MeterTap::defaultPoint, { .isMaster = true }));

    for (int i = 1; i < kNumInserts; ++i)
    {
        auto& ctl = controls[(size_t) i];

        const auto view = monitorViewFor (i, numInputChannels);

        // THE ARM IS THE TRIGGER, not what is audible: see metersTheCapture
        // in MeterTap.h, which has Ardour's rule and the audit finding that
        // the first version of this had the two the wrong way round.
        //
        // A BOUNCE CAPTURES NOTHING, which is why the capture is forced idle
        // during a render rather than the whole decision being short
        // circuited. A strip left armed while somebody exports is not
        // recording anything, and reading its arm here would point its meter
        // at an input that is not being delivered for the length of the
        // bounce.
        const auto capture = rendering ? MonitorRule::Capture::idle
                                       : view.state.capture;

        // The monitoring decision itself, not the monitor's ramp and not its
        // target. A tap that moved with the crossfade would flap every time
        // somebody changed input, because mixMonitorInput fades out, swaps at
        // silence and fades back in, and for those few milliseconds the ramp
        // says nothing is being heard while the player is plainly still
        // monitoring that strip. What the meter follows is what the controls
        // say, which is this.
        //
        // Read by metersTheCapture only inside Ardour's one exception, where
        // Ardour reads its auto input flag. This studio answers that question
        // per insert and per block instead of session wide, and this is that
        // whole answer in one bool.
        const bool audible = ! rendering
                          && MonitorRule::inputAudible (mode, rule, transport, view.state);

        const auto point = MeterTap::resolve (ctl.meterPoint.load(),
                                              { .isMaster = false,
                                                .capture = capture,
                                                .transport = transport,
                                                .inputAudible = audible });

        meterPointLive[(size_t) i].store (point);

        if (! MeterTap::readAt (point, MeterTap::Moment::beforeInputStage))
            continue;   // the scan below is paid for only by a strip metering its input

        // What the recorders write, which is the resolved channels rather than
        // the ones the monitor fade is still reading: a meter should show the
        // input that has been chosen at once, where the monitor has to get
        // there through silence to avoid a click.
        //
        // An insert whose input does not resolve against the open device has
        // nothing to read, and reads silence. That is the honest answer and it
        // is the same one Ardour gives a track with nothing connected, and it
        // is also what a bounce gets: renderOffline asks this with no input
        // data at all, so a strip set to the input position reads nothing
        // through an export, because nothing is coming in during one.
        float left = 0.0f, right = 0.0f;

        if (inputChannelData != nullptr && view.pick.valid)
        {
            const int readLeft  = view.pick.left;
            const int readRight = view.pick.right;

            if (readLeft >= 0 && readLeft < numInputChannels
                && readRight >= 0 && readRight < numInputChannels)
            {
                const auto* l = inputChannelData[readLeft];
                const auto* r = inputChannelData[readRight];

                // A mono source resolves both sides to the same channel, so
                // one null pointer is the device declining to hand over a
                // channel rather than a mono pick. See InputSource.h.
                if (l == nullptr) l = r;
                if (r == nullptr) r = l;

                if (l != nullptr)
                {
                    for (int n = 0; n < numSamples; ++n)
                    {
                        left  = std::max (left,  std::abs (l[n]));
                        right = std::max (right, std::abs (r[n]));
                    }

                    // THE READING THAT ANSWERS FOR WHAT AN INPUT RECORDER
                    // WRITES, and for that recorder only: the instrument one
                    // taps a channel's output inside the mixer and no position
                    // meters it, so no over indication exists for it. See
                    // MeterBallistics.h, which carries the whole limit, and
                    // MeterTap.h, which carries the gap it comes from.
                    //
                    // An over seen
                    // at either of the other two positions is an over on the
                    // strip, with the trim, the effects and possibly the fader
                    // in front of it; the recorders are upstream of all of
                    // those. So this is the position whose latch means the
                    // take itself went over, and on an armed strip it is the
                    // position MeterTap::resolve has already selected.
                    //
                    // A mono pick has resolved both sides to the same channel
                    // above, so both latches see the same samples, which is
                    // right: a mono source is the same signal in both halves
                    // of the buffer.
                    scanMeterOver (i, ctl, l, r, numSamples);
                }
            }
        }

        publishMeter (i, ctl, left, right, numSamples);
    }
}

void AudioEngine::mixMonitorInput (const float* const* inputChannelData,
                                   int numInputChannels, int numSamples)
{
    const auto mode = monitorMode.load();
    const auto rule = monitorRule.load();

    // Latched once, before the loop, the way the pan law and the time
    // signature are: every insert in one block is monitored under one
    // transport state. Read per insert instead, a transport edge arriving
    // mid loop would open one strip's input and close another's inside the
    // same block, and the two would then be ramping in opposite directions
    // from a state neither of them was in.
    const MonitorRule::Transport transport { playing.load() };

    bool anyLive = false;

    // The same figure every other gain in the mixer travels at, from
    // GainRamp.h, which has the argument for it. One constant in one place:
    // this used to be its own literal, and the fader next door had none at
    // all.
    //
    // The same ramp the rest of the mixer uses, rather than a second copy of
    // the same arithmetic: this loop used to clamp its own float by hand.
    const double step = GainRamp::stepPerSample (sampleRate, GainRamp::levelSeconds);
    const float gain = monitorGain.load();

    for (int i = 1; i < kNumInserts; ++i)
    {
        auto& ramp = monitorRamps[(size_t) i];
        const double rampValue = ramp.value;

        // Gathered by monitorViewFor rather than here, so that this and
        // updateClipGateTargets cannot drift: under Media::silenced the
        // arrangement is gated exactly when this input is heard, and two
        // copies of the gathering would be two chances for those to disagree.
        // The comments that stood here about which recorder is asked and why
        // the ladder is a ladder are at that function.
        const auto view = monitorViewFor (i, numInputChannels);
        const auto& state = view.state;
        const auto& pick  = view.pick;

        // The decision itself is in MonitorRule.h, with the sources for
        // every rule in it. Asked rather than decided here: it is a table
        // with a cell that two shipped behaviours differ by, and a table in
        // the device callback is a table nothing can test.
        //
        // The state it is asked about is gathered per insert inside the loop,
        // unlike the choice, the rule and the transport, which are latched
        // before it: those are one answer for the whole mixer and the
        // insert's is not, so there is nothing for a mid loop change to make
        // inconsistent between two strips. A change to the override also
        // takes the graph lock and recomputes, so a block that straddles one
        // has the ramp to cover it.
        const bool listening = MonitorRule::inputAudible (mode, rule, transport, state);

        // Changing input is as much of a discontinuity as switching monitoring
        // on and off, and the same answer applies: fade out, swap at silence,
        // fade back in. Cutting straight from one socket to another puts a
        // full scale step into whatever effects the player is monitoring
        // through, and a click into a guitar amp simulator is loud.
        // What this insert should be reading, which is nothing when it has no
        // input. Tracked even then, so that a fade to silence completes and
        // the old channels stop being read.
        const int wantLeft  = pick.valid ? pick.left  : -1;
        const int wantRight = pick.valid ? pick.right : -1;

        const bool changingSource = wantLeft  != monitorActiveLeft[(size_t) i]
                                 || wantRight != monitorActiveRight[(size_t) i];

        const float target = (listening && ! changingSource) ? 1.0f : 0.0f;

        if (changingSource && rampValue <= 0.0)
        {
            monitorActiveLeft[(size_t) i]  = wantLeft;
            monitorActiveRight[(size_t) i] = wantRight;
        }

        if (rampValue <= 0.0 && target <= 0.0f)
            continue;

        // Still reading the channels it was reading, because the ramp has not
        // reached silence yet. Setting an insert to "No input" has to fade
        // out like everything else: cutting the gain in one sample is the
        // click this whole mechanism exists to avoid, and clearing an input
        // is two clicks away in the mixer.
        const int readLeft  = monitorActiveLeft[(size_t) i];
        const int readRight = monitorActiveRight[(size_t) i];

        // Nothing adopted yet, or the device has shrunk under us. Either way
        // there is nothing safe to read, so drop the level rather than take a
        // channel of an array that does not have it.
        if (inputChannelData == nullptr
            || readLeft < 0 || readRight < 0
            || readLeft >= numInputChannels || readRight >= numInputChannels)
        {
            ramp.latch (0.0);
            continue;
        }

        const auto* left  = inputChannelData[readLeft];
        const auto* right = inputChannelData[readRight];

        if (left == nullptr)  left = right;
        if (right == nullptr) right = left;

        // Both null means the device handed over channels it has no data for.
        if (left == nullptr)
            continue;

        auto& dest = insertSlots[(size_t) i].buffer;
        auto* outL = dest.getWritePointer (0);
        auto* outR = dest.getWritePointer (1);

        for (int n = 0; n < numSamples; ++n)
        {
            const float scaled = (float) ramp.next ((double) target, step) * gain;
            outL[n] += left[n]  * scaled;
            outR[n] += right[n] * scaled;
        }

        if (ramp.value > 0.0)
            anyLive = true;
    }

    monitoring.store (anyLive);
}



void AudioEngine::mixChannelOutput (ChannelSlot& c, const juce::AudioBuffer<float>& view,
                                    int numSamples)
{
    const int outs = juce::jlimit (1, c.channels, c.plugin->getTotalNumOutputChannels());
    const int main = juce::jlimit (0, kNumInserts - 1, c.insert.load());

    juce::AudioBuffer<float> folded (c.mixdown.getArrayOfWritePointers(), 2, numSamples);

    if (c.splitBuses.load() && c.outputBuses > 1)
    {
        for (int b = 0; b < std::min (c.outputBuses, kMaxOutBuses); ++b)
        {
            const int first = c.busFirstChannel[(size_t) b];
            const int count = c.busChannelCount[(size_t) b];

            if (first < 0 || count <= 0 || first >= outs)
                continue;

            folded.clear();

            // A mono bus is heard in both ears rather than only the left.
            folded.addFrom (0, 0, view, first, 0, numSamples);
            folded.addFrom (1, 0, view, std::min (first + (count > 1 ? 1 : 0), outs - 1), 0, numSamples);

            c.busAlign[(size_t) b].process (folded, 2, numSamples);

            const int routed = c.busInsert[(size_t) b].load();
            const int to = routed > 0 ? juce::jlimit (1, kNumInserts - 1, routed) : main;

            auto& dest = insertSlots[(size_t) to].buffer;
            dest.addFrom (0, 0, folded, 0, 0, numSamples);
            dest.addFrom (1, 0, folded, 1, 0, numSamples);
        }

        return;
    }

    folded.clear();

    if (c.sumOutputs.load() && outs > 2)
    {
        // Fold every output bus down into stereo
        for (int ch = 0; ch < outs; ++ch)
            folded.addFrom (ch & 1, 0, view, ch, 0, numSamples);
    }
    else
    {
        folded.addFrom (0, 0, view, 0, 0, numSamples);
        folded.addFrom (1, 0, view, std::min (1, outs - 1), 0, numSamples);
    }

    c.align.process (folded, 2, numSamples);

    auto& dest = insertSlots[(size_t) main].buffer;
    dest.addFrom (0, 0, folded, 0, 0, numSamples);
    dest.addFrom (1, 0, folded, 1, 0, numSamples);
}

void AudioEngine::measureMix (const juce::AudioBuffer<float>& master, int numSamples, bool isRunning)
{
    if (analysisReset.exchange (false))
    {
        // reset() rather than prepare(): this is the audio thread, and
        // prepare() is where the meter's buffers are sized. Nothing it would
        // redo has changed, because the sample rate only moves in
        // audioDeviceAboutToStart, which prepares the meter itself.
        loudness.reset();
        corrLR = corrLL = corrRR = 0.0;
    }

    // The spectrum's tap, taken before the early return below and deliberately
    // not gated on the transport.
    //
    // The loudness has to be gated: an integrated figure that kept averaging
    // through an idle session would walk down towards silence and describe
    // nothing that was ever played. A band display has no integration over the
    // session at all, only its own ballistics, which read silence as silence
    // and recover in a time constant. And the master carries a live input
    // while somebody is monitoring a guitar through it, which is a spectrum
    // worth looking at and never a loudness worth integrating.
    if (spectrumListening.load() && numSamples > 0 && master.getNumChannels() >= 2)
    {
        // Interleaved into one ring rather than written to two, so that a
        // snapshot of it is one frame of both legs. AudioEngine.h carries why
        // two rings could not promise that.
        //
        // A block larger than the bound keeps only its newest samples, which
        // is what the ring itself would do with an oversized write, and the
        // scratch buffer is sized for the bound so nothing here allocates.
        const int n = juce::jmin (numSamples, Tuner::largestStudioBlockSamples);

        const auto* l = master.getReadPointer (0) + (numSamples - n);
        const auto* r = master.getReadPointer (1) + (numSamples - n);

        for (int i = 0; i < n; ++i)
        {
            spectrumInterleave[(std::size_t) (2 * i)]     = l[i];
            spectrumInterleave[(std::size_t) (2 * i + 1)] = r[i];
        }

        spectrumRing.write (spectrumInterleave.data(), 2 * n);
    }

    // Only while the transport rolls, so an idle session does not quietly
    // average itself down toward silence.
    if (! isRunning || numSamples <= 0 || master.getNumChannels() < 2)
    {
        analysisRunning.store (false);
        return;
    }

    analysisRunning.store (true);
    loudness.process (master.getArrayOfReadPointers(), 2, numSamples);

    // Correlation between the two channels, which is what tells you whether a
    // mix will survive being folded to mono.
    const auto* l = master.getReadPointer (0);
    const auto* r = master.getReadPointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        corrLR += (double) l[i] * r[i];
        corrLL += (double) l[i] * l[i];
        corrRR += (double) r[i] * r[i];
    }

    // Decay, so the figure follows the music rather than the whole session.
    const double keep = std::pow (0.5, numSamples / (sampleRate * 2.0));
    corrLR *= keep; corrLL *= keep; corrRR *= keep;

    const double denominator = std::sqrt (corrLL * corrRR);
    analysisCorrelation.store (denominator > 1.0e-12 ? (float) (corrLR / denominator) : 1.0f);

    analysisIntegrated.store (loudness.getIntegratedLufs());
    analysisShortTerm.store (loudness.getShortTermLufs());
    analysisMomentary.store (loudness.getMomentaryLufs());
    analysisRange.store (loudness.getLoudnessRange());
    analysisTruePeak.store (loudness.getTruePeak());
}

void AudioEngine::setSpectrumListening (bool shouldListen) noexcept
{
    // Marked before the flag goes up, so nothing can slip in between and be
    // counted as fresh when it is not. The other order would be harmless and
    // this one needs no argument.
    if (shouldListen && ! spectrumListening.load())
        spectrumFreshFrom.store (spectrumRing.totalWritten());

    spectrumListening.store (shouldListen);
}

bool AudioEngine::readSpectrumFrame (std::vector<float>& left, std::vector<float>& right)
{
    if (left.empty() || left.size() != right.size())
        return false;

    const std::size_t want       = left.size();
    const std::size_t interleaved = 2 * want;

    // Nothing written before the display was turned on. The counter is
    // cumulative and never reset, so without this the first frame after the
    // view comes back is whatever was playing when it was last closed, and the
    // analyser seeds on its first frame, so it would be drawn at full
    // confidence. The subtraction cannot wrap: the mark is taken from this
    // same counter, which only ever increases.
    if (spectrumRing.totalWritten() - spectrumFreshFrom.load() < (std::uint64_t) interleaved)
        return false;

    if (spectrumSnapshot.size() != interleaved)
        spectrumSnapshot.assign (interleaved, 0.0f);

    if (! spectrumRing.readLatest (spectrumSnapshot))
        return false;

    // The snapshot starts on a left sample, and that is by construction rather
    // than by luck: the ring is only ever written in whole blocks of two
    // channels, so its counter is always even, and an even number of samples
    // taken from an even position leaves the interleaving in step.
    for (std::size_t i = 0; i < want; ++i)
    {
        left[i]  = spectrumSnapshot[2 * i];
        right[i] = spectrumSnapshot[2 * i + 1];
    }

    return true;
}

AudioEngine::MixReading AudioEngine::getMixReading() const
{
    MixReading r;
    r.integratedLufs = analysisIntegrated.load();
    r.shortTermLufs  = analysisShortTerm.load();
    r.momentaryLufs  = analysisMomentary.load();
    r.loudnessRange  = analysisRange.load();
    r.truePeak       = analysisTruePeak.load();
    r.correlation    = analysisCorrelation.load();
    r.measuring      = analysisRunning.load();
    return r;
}

void AudioEngine::routeSends (int index, int numSamples)
{
    auto& slot = insertSlots[(size_t) index];
    auto& ctl  = controls[(size_t) index];

    const double levelStep = GainRamp::stepPerSample (sampleRate, GainRamp::levelSeconds);
    const double panStep   = GainRamp::stepPerSample (sampleRate, GainRamp::panSeconds);

    for (int s = 0; s < kNumSends; ++s)
    {
        const int   to    = ctl.sendTo[(size_t) s].load();
        const float level = ctl.sendLevel[(size_t) s].load();

        // The tap as processInsert latched it, not as the atomic reads now.
        // Reading the atomic here is the one thing that would let this function
        // and processInsert disagree about which buffer a send is coming out of
        // inside one block: see the latch itself for what that sounds like.
        const auto  tap   = slot.sendTapLatched[(size_t) s];

        auto& ramp      = slot.sendRamp[(size_t) s];
        auto& activeTo  = slot.sendActiveTo[(size_t) s];
        auto& activeTap = slot.sendActiveTap[(size_t) s];

        // Where this send's pan is going, as processInsert resolved it, and the
        // two ramps taking it there.
        const auto panTarget = slot.sendPanLatched[(size_t) s];

        auto& panL = slot.sendPanLeft [(size_t) s];
        auto& panR = slot.sendPanRight[(size_t) s];

        // PUTS THE PAN WHERE THE SEND IS NOT BEING HEARD, called on every path
        // out of this loop that feeds nothing.
        //
        // Without it the claim that a send following the strip follows it
        // sample for sample is false, and falsified by the ordinary case rather
        // than an exotic one: the strip's own pan ramps advance in processInsert
        // on every block, and these advance only on a block that reaches the
        // pan stage. So a strip whose pan was moved while a send sat with no
        // destination, or with its level at nothing, had a send still holding a
        // pan from before the move. Pointing it somewhere then faded the level
        // in from silence exactly as designed, with the image arriving on the
        // wrong side and swinging across over the next millisecond and a half.
        // That arrives through sendAlign, so up to 85 ms after the click that
        // caused it, which is the shape of fault the latch below exists to
        // prevent and which the pan was not given.
        const auto settlePan = [&]
        {
            panL.latch (panTarget.left);
            panR.latch (panTarget.right);
        };

        // Forward only, so the destination has not been mixed yet this block.
        const bool valid = to > index && to < kNumInserts;

        // A destination change is a routing change rather than a level
        // change, and the two want different answers. The level is ramped
        // below; a destination is adopted at once and fed in from nothing, so
        // choosing a bus for a send whose level is already up fades it in over
        // the same few milliseconds as everything else instead of appearing at
        // full level in one sample.
        //
        // What is deliberately not done is fading the old destination out,
        // which is the half of this that cannot be done with one ramp. The
        // copy reaches its destination through sendAlign, a delay line holding
        // up to the compensation of the whole graph, so by the time a fade out
        // at this end emerged at the other the send would already have been
        // repointed, and the audio still in flight would arrive at the new
        // destination instead. Doing it properly means feeding the old
        // destination until its own line has drained, which is a second ramp
        // and a second destination held alongside this one. Left, with the
        // unlock named: today repointing a live send still truncates it at the
        // old bus, which is what it did before any of this, and choosing one
        // no longer clicks at the new one.
        auto& align = slot.sendAlign[(size_t) s];
        auto& flush = slot.sendFlush[(size_t) s];

        const bool destinationChanged = to != activeTo;

        if (destinationChanged)
        {
            activeTo  = to;

            // The tap comes along with it rather than being noticed separately
            // next block. A destination change throws the line away, so there
            // is nothing left of the old tap to fade away from.
            activeTap = tap;
            slot.sendTapFade[(size_t) s] = 0.0;

            ramp.latch (0.0);

            // What is in the line belongs to the destination it was taken for,
            // and that destination is no longer this one. Dropping it is a
            // truncation of a send that was already being truncated; letting
            // it drain would be the old bus's audio arriving at the new one,
            // a few milliseconds of the wrong material on the wrong strip.
            align.reset();
            flush = 0;

            // The pan with it, for the reason settlePan gives: a send fading in
            // from silence at a destination it has just been pointed at must
            // arrive where it belongs rather than travel there over the first
            // millisecond and a half of the fade in.
            settlePan();
        }
        if (! valid)
        {
            // Nothing to feed and nowhere to feed it, so there is no fade to
            // be had: turning a destination off is the same truncation as
            // repointing it. Latched rather than left where it was so that
            // choosing a destination again starts from silence.
            //
            // The line is NOT emptied here, and that is deliberate rather than
            // an omission. The branch above already emptied it on the one
            // block where the destination changed, and nothing can write to it
            // afterwards because process is never reached while a send is off,
            // so there is nothing to empty. Doing it here instead costs a
            // memset of the whole line on every block of every switched off
            // send, which is two per insert by default: with a lookahead
            // plugin reporting 4096 samples and a 64 sample buffer that is
            // over a megabyte a block, walked through the cache, in a 1.3 ms
            // budget, paid by somebody who does not use sends at all.
            ramp.latch (0.0);
            flush = 0;

            // And no crossfade, because there is nothing flowing for one to be
            // between. A fade left armed here would be waiting on audio that
            // only arrives once a destination is chosen again, and by then it
            // would be a fade away from a tap the send left some time ago.
            slot.sendTapFade[(size_t) s] = 0.0;

            settlePan();
            continue;
        }

        // What the cut does to a send is the tap's question, and SendTap.h is
        // where it is answered: a post fader send's cut is already in the
        // buffer it is copied from, and folding it in again here would arrive
        // at its square. A pre fader send is copied from a buffer nothing has
        // been applied to, so whatever cut it is supposed to carry has to be
        // folded in, and whether that is a cut at all is the one setting.
        // The switch is folded into this one figure rather than applied to it
        // afterwards, which is the whole of SendEnable.h: two ramps multiplied
        // are not either trajectory, and the measurement of what that comes to
        // is in Tests/SendEnableTest.cpp.
        //
        // Read from the atomic here rather than latched in processInsert, which
        // the tap beside it is, and the difference is which decision it
        // reaches. A tap decides which buffer a send is copied out of, so the
        // two functions have to agree about it inside one block. The switch
        // decides only where this send's gain is heading, and nothing before
        // this line asks.
        const bool enabled = ! ctl.sendOff[(size_t) s].load();

        const double target = SendEnable::levelTarget (enabled, tap, (double) level,
                                                       (double) preFaderSendGain[(size_t) index].load());

        if (! destinationChanged && tap != activeTap)
        {
            // A TAP CHANGE WITH THE SAME DESTINATION IS NOT A DESTINATION
            // CHANGE, and treating it as one was wrong in both halves.
            //
            // The destination branch above throws the alignment line away,
            // which is right when the audio in it was taken for a bus that is
            // no longer this send's. Here the bus has not changed: those
            // samples were taken for exactly the destination they are still
            // going to, so emptying the line would punch a hole in the send of
            // however long the compensation happens to be. With a lookahead
            // plugin on the destination reporting 4096 samples that is 85
            // milliseconds of silence on a bus somebody is still sending to.
            //
            // And latching the ramp to nothing does not avoid a click, it
            // moves it. The line would keep handing out the old tap's audio at
            // full level while the new tap faded in behind it, so the step
            // would arrive at the far end a few milliseconds later, where
            // nothing connects it to the control that caused it.
            //
            // What makes this case different from every other discontinuity in
            // the mixer is that **both signals exist in the same block**:
            // processInsert leaves the pre fader copy beside the post fader
            // buffer. So the two are mixed instead, the line is left alone, and
            // the send travels between two steady states.
            //
            // Which is why the gain is **held** rather than ramped across the
            // fade, and why the ramp is put straight onto the new tap's target
            // instead of slewing toward it. Each side of the fade is then a
            // resolved steady state and the answer is a convex combination of
            // the two, which cannot exceed either. Ramping the gain while the
            // fade ran was two moves at once, and the product of the two is not
            // monotone: SendTap::fadeSample carries the measurement of what
            // that did on a muted strip, where both steady states are silence
            // and it produced a burst.
            //
            // The ramp being latched costs an in progress level move its
            // remaining travel, since a send whose amount was being dragged
            // arrives at the amount in one sample instead of over the rest of
            // the slew. That is bounded by the convex combination above, so it
            // cannot overshoot, and dragging an amount and changing a tap in
            // the same five milliseconds is not a gesture anybody makes.
            //
            // A second change while a fade is still running fades from the tap
            // it was heading for rather than from the blend, which is a
            // discontinuity of whatever that fade had left to travel. It is
            // only reachable by clicking the control twice inside five
            // milliseconds, and setSendTap has no caller but the button.
            slot.sendFadeFrom[(size_t) s] = activeTap;
            slot.sendFadeGain[(size_t) s] = ramp.value;
            slot.sendTapFade[(size_t) s]  = 1.0;

            // AND THE PAN, HELD AND LATCHED THE SAME WAY, because for a send
            // following the strip the pan is part of each side's resolved state
            // and it DIFFERS BETWEEN THE TWO TAPS: unity at the pre fader one,
            // the strip's pair at the post fader one.
            //
            // The first version of this applied one pan, the arriving tap's, to
            // the finished blend. The identity it rested on is true of the
            // arithmetic and false of the premise: multiplying a convex sum by
            // one gain per channel is exact, and it multiplies the DEPARTING
            // side by a pan that side does not carry. An audit measured what
            // that came to, with the strip in pan mode under a compensated law
            // and the fader down: up to 1.90, 2.59 and 3.01 dB above the louder
            // of the two steady states at -3, -4.5 and -6 dB compensated,
            // bounded by the law's own reciprocal centre gain. In balance mode,
            // which is the default, there is no overshoot and the departing leg
            // instead collapses over the pan's millisecond and a half rather
            // than the crossfade's five, which is not the trajectory this
            // crossfade exists to guarantee.
            //
            // So each side is resolved here instead, which gives
            // SendTap::fadeSample back the premise its own measurement is
            // about. The departing pan is held for the length of the fade, the
            // way the gain beside it is; the arriving one is latched, the way
            // the gain beside it is, and for the same reason: each side then
            // cannot exceed its own steady state, so the blend cannot exceed
            // either.
            slot.sendFadePanL[(size_t) s] = panL.value;
            slot.sendFadePanR[(size_t) s] = panR.value;

            panL.latch (panTarget.left);
            panR.latch (panTarget.right);

            ramp.latch (target);
            activeTap = tap;
        }

        // Zero level and a ramp already at zero is the only case that can be
        // skipped. Skipping on the level alone, which is what this did before
        // the ramp existed, would be the one way to make a send click on the
        // way down: the moment somebody pulled the level to nothing the send
        // would stop being mixed, with the ramp still at whatever it had
        // reached. Ardour states the rule as a comment on three of its own
        // classes, delivery.cc:325-327 and the same words in send.cc and
        // internal_send.cc: "we need to continue running until the gain has
        // gone to zero".
        //
        // The three terms, and what each one left out would click, are in
        // SendEnable::finished. The predicate is there rather than spelled out
        // here so that a test pins the real condition: this line used to be
        // spelled out, and the test asserted a hand written replica of it that
        // would have gone on passing after the line moved.
        //
        // `quiet` is the first two terms on their own, which the flush below
        // asks for separately: a send whose fade has reached zero is what
        // starts the line draining, and a send whose line has drained is what
        // stops it being mixed.
        const bool rampAtZero = ramp.settled (0.0);
        const bool quiet      = target <= 0.0 && rampAtZero;

        if (SendEnable::finished (target, rampAtZero, flush))
        {
            // Nothing is flowing, so there is nothing for a crossfade to be
            // between: a tap changed on a send whose level is already at
            // nothing is simply the new tap, and the fade is dropped rather
            // than left armed to run whenever the level next comes up. Raising
            // the level then arms a fade of its own from a held gain of zero,
            // which is a fade in.
            slot.sendTapFade[(size_t) s] = 0.0;

            settlePan();
            continue;
        }

        // A pre fader send with no copy to read is in exactly the position of a
        // send with no scratch to copy through, so it is the same branch: the
        // alternative is reading a buffer processInsert did not fill this
        // block, which is older audio off the right strip.
        //
        // A fade away from the pre fader tap needs that copy too, for as long as
        // it is still mixing it in, which is why processInsert keeps taking it
        // while one is running. A fade only runs while audio is flowing: the
        // two paths above that feed nothing drop it rather than leave it armed.
        auto& fade = slot.sendTapFade[(size_t) s];

        const bool needsPreFaderCopy
            = SendTap::preFaderCopyWantedWhileRouting (tap, fade, slot.sendFadeFrom[(size_t) s]);

        // And the other copy, on the same terms. activeTap rather than tap is
        // passed for the second argument even though the two are equal by here,
        // every change above having been written down: passing tap twice would
        // read as a degenerate call that somebody would later be tempted to
        // simplify away, and the clause it stands for is the one that keeps the
        // copy being taken through the block routeSends notices a change in.
        const bool needsPrePanCopy
            = SendPan::prePanCopyWanted (tap, activeTap, fade, slot.sendFadeFrom[(size_t) s]);

        if (slot.sendScratch.getNumChannels() < 2 || slot.sendScratch.getNumSamples() < numSamples
            || (needsPreFaderCopy && ! slot.preFaderReady)
            || (needsPrePanCopy && ! slot.prePanReady))
        {
            // No scratch to copy through, so this block cannot be sent at all.
            // A gap in a send is a gap whatever the ramp does, so it is put
            // back to silence rather than left mid fade to resume from an
            // arbitrary level once the buffer reappears.
            ramp.latch (0.0);

            settlePan();
            continue;
        }

        // The whole of the difference between the two taps, in one choice of
        // buffer. prePanScratch has had the fader and the cut applied to it by
        // processInsert and not the pan; preFaderScratch is the copy taken
        // before all three.
        //
        // NEITHER OF THEM IS slot.buffer ANY MORE, and that is the change the
        // pan stage made. A send used to be copied out of the strip's own
        // output, which is where the pan already was, and a panner on top of
        // that would have applied a law twice: SendPan.h has the arithmetic and
        // the four references whose signal flow does not have this problem.
        //
        // Written as a function of the tap rather than as a ternary spelled out
        // here, because inverting this one choice is the quietest possible
        // breakage of the whole feature: both buffers are the right strip, in
        // time, at a plausible level, and the only symptom is a send that
        // follows a fader it was told not to follow. See SendTap::sourceIsPreFader.
        const auto& source = SendTap::sourceIsPreFader (tap) ? slot.preFaderScratch
                                                             : slot.prePanScratch;

        juce::AudioBuffer<float> copy (slot.sendScratch.getArrayOfWritePointers(), 2, numSamples);

        // Read before the loop below moves it, because it decides whether the
        // pan has already been folded into each side of the blend or is still
        // to be applied to the whole copy.
        const bool fading = fade > 0.0;

        if (fading)
        {
            // CROSSFADING OFF THE TAP THIS SEND HAS JUST LEFT, and the gains
            // are in here rather than being applied to the blend afterwards.
            // That is the whole correction: each side is resolved, so the
            // answer is a convex combination of two steady states.
            // SendTap::fadeSample is where that is written down and tested, and
            // it carries the measurement of what applying one gain to a blend
            // of two buffers did instead.
            const auto& from = SendTap::sourceIsPreFader (slot.sendFadeFrom[(size_t) s])
                                 ? slot.preFaderScratch : slot.prePanScratch;

            const auto* fromL = from.getReadPointer (0);
            const auto* fromR = from.getReadPointer (1);
            const auto* toL   = source.getReadPointer (0);
            const auto* toR   = source.getReadPointer (1);

            auto* outL = copy.getWritePointer (0);
            auto* outR = copy.getWritePointer (1);

            const double held = slot.sendFadeGain[(size_t) s];

            // The departing side's pan, held for the length of the fade exactly
            // as its gain is, because that is what makes it a resolved steady
            // state rather than this block's pan applied to the last tap's
            // audio.
            const double heldPanL = slot.sendFadePanL[(size_t) s];
            const double heldPanR = slot.sendFadePanR[(size_t) s];

            for (int i = 0; i < numSamples; ++i)
            {
                // The ramp is read rather than assumed to be at the target,
                // because the amount can be moved during the fade and the send
                // must then travel to where it is now going rather than to
                // where it was going when the tap changed.
                const double g = ramp.next (target, levelStep);

                // `fade` is what is left, and it is handed over as that rather
                // than turned into progress here, because the subtraction is
                // the one mistake in this loop that every property of the
                // blend survives: it stays convex, monotone and exact at both
                // ends, and only runs the five milliseconds backwards. It
                // lives in SendTap.h next to that reasoning.
                //
                // One figure for both channels, for the reason processInsert
                // gives about a level change: a crossfade running at different
                // rates on the two halves would move the image for as long as
                // it lasted.
                // The arriving side's pan is read rather than assumed to be at
                // its target, for the reason the gain above is: it can be moved
                // during the fade, and the send must then travel to where it is
                // now going rather than to where it was going when the tap
                // changed. It was latched to the target when the fade was
                // armed, so this is a constant unless somebody is dragging.
                const double panToL = panL.next (panTarget.left,  panStep);
                const double panToR = panR.next (panTarget.right, panStep);

                // Each side under its own pair of gains, which is the whole of
                // the correction: a side's level and its pan travel together,
                // so each side of the blend is that tap's own resolved output
                // and the answer is a convex combination of two steady states.
                outL[i] = (float) SendTap::fadeSampleRemaining (fromL[i], held * heldPanL,
                                                               toL[i],   g * panToL, fade);
                outR[i] = (float) SendTap::fadeSampleRemaining (fromR[i], held * heldPanR,
                                                               toR[i],   g * panToR, fade);

                fade = std::max (0.0, fade - levelStep);
            }
        }
        else if (ramp.settled (target))
        {
            // Which includes every block of a flush, where the level has
            // reached zero and this is feeding silence in to push the last of
            // the fade out of the alignment line.
            copy.copyFrom (0, 0, source, 0, 0, numSamples);
            copy.copyFrom (1, 0, source, 1, 0, numSamples);
            copy.applyGain ((float) ramp.value);
        }
        else
        {
            copy.copyFrom (0, 0, source, 0, 0, numSamples);
            copy.copyFrom (1, 0, source, 1, 0, numSamples);

            // Per sample and both channels together, for the reasons
            // processInsert gives: a move that arrives part way through a block
            // must not be spread across the rest of it, and a send is not a
            // place to put a stereo image on a level change.
            auto* left  = copy.getWritePointer (0);
            auto* right = copy.getWritePointer (1);

            for (int i = 0; i < numSamples; ++i)
            {
                const float g = (float) ramp.next (target, levelStep);
                left [i] *= g;
                right[i] *= g;
            }
        }

        // THE SEND'S OWN PAN STAGE, for every block the crossfade above has not
        // already folded it into. A fading block carries one pan per side of
        // the blend and this carries one for the whole copy, which is why the
        // two are exclusive rather than one running after the other: applying
        // this to a blend that already carries two is exactly the fault the
        // arming branch above records.
        //
        // Both channels out of one advance, because a pan that reached the two
        // sides at different rates is a send whose image moves whenever
        // anything else about it does. The same figure the strip's own pan
        // travels at, which is what makes a send that follows the strip follow
        // it sample for sample rather than merely arrive where it did.
        //
        // Skipped exactly when it does nothing, which is a linked pre fader
        // send, and a linked send on a strip that is centred. Exact unity
        // rather than a tolerance, because the question is whether the multiply
        // can be left out and only an exact one can: see
        // SendPan::isTransparent.
        if (! fading)
        {
            const bool idle = SendPan::isTransparent (panTarget)
                           && panL.settled (panTarget.left)
                           && panR.settled (panTarget.right);

            if (! idle)
            {
                if (panL.settled (panTarget.left) && panR.settled (panTarget.right))
                {
                    copy.applyGain (0, 0, numSamples, (float) panL.value);
                    copy.applyGain (1, 0, numSamples, (float) panR.value);
                }
                else
                {
                    auto* left  = copy.getWritePointer (0);
                    auto* right = copy.getWritePointer (1);

                    for (int i = 0; i < numSamples; ++i)
                    {
                        left [i] = (float) ((double) left [i] * panL.next (panTarget.left,  panStep));
                        right[i] = (float) ((double) right[i] * panR.next (panTarget.right, panStep));
                    }
                }
            }
        }

        // A bus fed from here runs at least as late as this insert, so the send
        // waits for whatever else arrives there.
        align.process (copy, 2, numSamples);

        // Enough to empty the line once the level reaches silence, and reset to
        // the whole of it while anything is still being sent. Read from the
        // line rather than assumed, because the figure is whatever the
        // compensation graph made it this block and it changes whenever a
        // plugin is loaded anywhere.
        flush = quiet ? std::max (0, flush - numSamples) : align.getDelay();

        auto& dest = insertSlots[(size_t) to].buffer;
        dest.addFrom (0, 0, copy, 0, 0, numSamples);
        dest.addFrom (1, 0, copy, 1, 0, numSamples);
    }
}

void AudioEngine::renderPreview (float* left, float* right, int numSamples)
{
    const juce::SpinLock::ScopedTryLockType lock (previewLock);
    if (! lock.isLocked() || previewData == nullptr)
        return;

    const auto* data   = previewData;
    const int   frames = data->audio.getNumSamples();
    const auto* srcL   = data->audio.getReadPointer (0);
    const auto* srcR   = data->audio.getReadPointer (std::min (1, data->audio.getNumChannels() - 1));
    const double step  = data->sampleRate / sampleRate;

    // The same bandlimited read the playlist gets, and for the same reason: an
    // audition is how somebody decides whether a file is the one they want, so
    // it should not be the one place in the studio that plays it through a
    // lowpass. A browser file at 44.1 kHz on a 48 kHz device is every sample
    // interpolated, which is the case ClipResampler.h measures.
    for (int i = 0; i < numSamples; ++i)
    {
        if (previewPos >= (double) (frames - 1))
        {
            previewData = nullptr;
            return;
        }

        const auto sample = ClipResampler::read (clipKernel, srcL, srcR, frames, previewPos, step);

        left[i] += sample.left * 0.8f;
        if (right != nullptr)
            right[i] += sample.right * 0.8f;
        previewPos += step;
    }
}


// ---------------------------------------------------------------------------
// Offline export

bool AudioEngine::renderOffline (double fromBeat, double toBeat, double tailSeconds,
                                 const std::vector<int>& stemInserts,
                                 const RenderSink& sink,
                                 const std::function<bool (double)>& progress)
{
    if (capacity <= 0 || blockSize <= 0 || sampleRate <= 0.0)
        return false;

    // Same reason as the live callback: decaying tails would otherwise make an
    // export crawl on CPUs that trap denormals.
    juce::ScopedNoDenormals noDenormals;

    offlineActive.store (true);
    juce::Thread::sleep (60);                 // let the device callback fall quiet

    const juce::SpinLock::ScopedLockType lock (graphLock);

    // A bounce is fully compensated, whatever monitoring is doing.
    //
    // The exemption that keeps a player able to play is a deliberate
    // misalignment, and it is the right trade while tracking. It is the wrong
    // trade in a rendered file: with several inputs wired, most of the mixer
    // would be uncompensated in the export, and the person would have a
    // bounce that does not match what a compensated playback sounds like with
    // nothing to say why. The engine's own rule is that a bounce must not
    // sound different from what was heard, and the honest reading of that is
    // that it must not inherit a tracking compromise either.
    exportingFullyCompensated = true;

    // The law is latched for the whole render rather than read per block, for
    // the same reason the record alignment figure is latched when recording
    // starts: an export runs on its own thread while the mixer stays live, and
    // a law changed halfway through would put the join in the middle of the
    // bounce, with the first half mixed under one law and the second under
    // another. Taking the graph lock in setPanLaw would prevent it too and
    // would spin the message thread for the length of the export.
    const auto renderLaw = panLaw.load();

    // AND THE TIME OFFSETS, latched for the whole render for exactly the
    // reason above. An audit asked the question the law's own comment answers:
    // the export runs on its own thread while the mixer stays live, so a
    // slider moved halfway through a bounce would splice the read position of
    // that strip in the middle of the file. The law's remedy is this one, so
    // the offsets take it too.
    //
    // A plain array rather than atomics, because it is written here and read
    // by renderAudioClips, which this function calls on this same thread and
    // only while the device callback has fallen quiet. Atomics here would
    // claim a race that cannot happen.
    for (int i = 0; i < kNumInserts; ++i)
        renderOffsetSamples[(size_t) i]
            = TrackOffset::samplesFor ((double) controls[(size_t) i].timeOffsetMs.load(), sampleRate);

    updateLatency();

    // The ramps start where they are going rather than where live playback
    // left them: move a fader, or engage a solo, and export at once, and the
    // front of the file would otherwise be the mixer catching up with the mix.
    // A bounce has to be the same from its first sample to its last.
    //
    // Done on the first block of the loop below rather than here, because two
    // of the four gains a ramp follows are written by the automation inside
    // that loop. The comment there has the failure that ordering causes.
    //
    // Solo cannot change during a render, because this function holds the
    // graph lock for all of it.
    bool firstBlock = true;

    struct RestoreCompensation
    {
        AudioEngine& engine;
        ~RestoreCompensation()
        {
            engine.exportingFullyCompensated = false;
            engine.updateLatency();

            // What the compensation lines are holding at this point is the
            // bounce, written into them block by block by the loop above while
            // the device callback was quiet. Live playback resuming over it
            // would replay the tail of the render for up to the widest delay in
            // the mixer, which behind a lookahead plugin is 85 ms of the end of
            // the file arriving on top of the session.
            //
            // Dropped here explicitly because it used to be dropped by
            // LatencyDelay::prepare, which cleared every line on every
            // recompute. The export start drops them too, for the same reason
            // in the other direction, and the dry legs go with them at both
            // ends for the reason set out there: what a blend can dip at either
            // boundary of a render is leaked material rather than music, and
            // leaving the dry leg full makes the leak louder rather than
            // smoother. This end is the one that lands on somebody's speakers
            // rather than in a file.
            engine.resetAlignmentLines (true);
        }
    } restoreCompensation { *this };

    // Remember the live transport so the session is undisturbed afterwards
    const double savedPosition = position;
    const bool   savedPlaying  = playing.load();
    const auto   savedLastClickIndex = lastClickIndex;

    // AND THE METERS, WHICH THE EPILOGUE'S PROMISE HAS TO COVER TOO.
    //
    // A render drives processInsert and updateMeterPoints for every insert, so
    // it writes the bar, the marker and the over latch exactly as playback
    // does. Before this change there was nothing much to restore: a decaying
    // peak left by a bounce was gone in ten blocks and nobody could have seen
    // it. The latch is new and it never expires, so an export could leave a
    // strip lit red for the rest of the session.
    //
    // That reading would be a statement about a signal the user never heard.
    // A bounce is fully compensated and unmonitored, which is the right trade
    // for a file and deliberately not what came out of the speakers, so the
    // levels inside it are legitimately not the levels of the playback they
    // came from: an insert can go over in a render that playback never lit.
    // Lit afterwards, it is indistinguishable from an over that happened while
    // somebody was listening, which is the exact failure MeterBallistics.h's
    // first page is about.
    //
    // The ballistics also run in rendered time rather than wall clock during a
    // render, since blockSeconds is the render block's own length: a four
    // minute bounce finishing in ten seconds advances the meter twenty four
    // times too fast, so the plateau flickers past in 125 ms. Restoring makes
    // that unobservable rather than merely undocumented.
    //
    // What the file measures is reported by the mix report, which is built for
    // it and says so with a true peak reading to BS.1770-4. The strip meters
    // answer for what is being played, and an export is not that.
    // THE TRANSPORT BAR'S "In" METER IS DELIBERATELY NOT IN HERE, and that is
    // the one thing to get right about this. inputMeterState is advanced by the
    // device callback outside the graph lock, because it sits ahead of the
    // try-lock and ahead of the offlineActive early return, so it is the one
    // piece of meter state a render shares with a thread that is still running.
    // A render never writes it: updateMeterPoints touches the per insert
    // ballistics and nothing else. Saving and restoring it from here would
    // therefore add a race that does not currently exist, and would clobber a
    // live input reading with one from before the bounce.
    const auto savedBallisticsL = meterBallisticsL;
    const auto savedBallisticsR = meterBallisticsR;

    std::array<float, kNumInserts> savedPeakL {}, savedPeakR {};
    std::array<float, kNumInserts> savedHoldL {}, savedHoldR {};
    std::array<bool,  kNumInserts> savedOverL {}, savedOverR {};

    for (int i = 0; i < kNumInserts; ++i)
    {
        auto& ctl = controls[(size_t) i];
        savedPeakL[(size_t) i] = ctl.peakL.load();
        savedPeakR[(size_t) i] = ctl.peakR.load();
        savedHoldL[(size_t) i] = ctl.holdL.load();
        savedHoldR[(size_t) i] = ctl.holdR.load();
        savedOverL[(size_t) i] = ctl.overL.load();
        savedOverR[(size_t) i] = ctl.overR.load();
    }

    playing.store (true);
    position = fromBeat;
    lastClickIndex = noClickYet;
    liveMidi.clear();
    panicRequest.store (true);                // start from silence

    // Compensation buffers hold audio from the live session; an export starts
    // clean. Explicitly, because it used to be a side effect of updateLatency
    // above: LatencyDelay::prepare cleared every line it was handed whether or
    // not anything had moved, and that fault was emptying the mixer on every
    // bypass click to get this one right.
    //
    // The slot dry legs go with them, which is what the side effect did and is
    // NOT what the locate path does, and the difference is worth the note
    // because the first version of this change got it the other way round.
    //
    // The locate argument is that a dry leg lines up against its own plugin
    // rather than against other paths, so clearing one leg of a blend and not
    // the other makes the two disagree for the length of that plugin's
    // latency. That much is true here too: nothing flushes a hosted plugin
    // around a render, so for its reported latency the wet leg is handing back
    // the live session's tail whatever the dry leg does.
    //
    // What that argument gets wrong at this particular boundary is which
    // quantity is being dipped. At a locate the transport resumes into real
    // material in both legs, so a dip is a dip of the music. At the front of a
    // bounce there is no bounce in either leg yet, so the only thing the blend
    // can be dipping is leaked live session audio: cleared, the front of the
    // file carries (1 - mix) of the tail through the plugin, and left alone it
    // carries that plus the mix of the tail raw, which sums to all of it. At a
    // third of blend that is 3.5 dB more of the leak and at a half it is 6 dB
    // more, for exactly the same duration. Dipping it was the better of two bad
    // options, so it is what this does. An audit worked that arithmetic out
    // after the change had picked the louder one.
    resetAlignmentLines (true);

    const int    n              = std::min (blockSize, capacity);
    const double beatsPerSample = bpm.load() / 60.0 / sampleRate;
    const double tailBlocks     = std::ceil (tailSeconds * sampleRate / n);
    const double totalBeats     = std::max (1.0e-6, toBeat - fromBeat);

    bool ok = true;
    int  tailLeft = -1;

    while (true)
    {
        const bool sequencing = position < toBeat;
        if (! sequencing)
        {
            if (tailLeft < 0)
                tailLeft = (int) tailBlocks;
            if (tailLeft-- <= 0)
                break;
        }

        const double blockStart = position;
        for (int i = 0; i < n; ++i)
        {
            blockBeats[(size_t) i] = position;
            position += beatsPerSample;
        }

        playHead.bpm       = bpm.load();

        // The same signature the live path reports. A hosted plugin that
        // follows the bar has to hear the same bar in a bounce as it did
        // through the speakers, which is the rule that `mixChannelOutput` and
        // `routeSends` exist for applied to the play head.
        playHead.signature = getTimeSignature();
        playHead.ppq       = blockStart;
        playHead.seconds   = blockStart * 60.0 / playHead.bpm;
        playHead.samples   = (juce::int64) (playHead.seconds * sampleRate);
        playHead.playing   = sequencing;
        playHead.recording = false;
        playHead.looping   = false;

        for (auto& ins : insertSlots)
            ins.buffer.clear (0, n);

        // Nothing happens to the play head during a render: it runs from
        // fromBeat to the end without looping and without being moved, so
        // there is nothing to silence. The clean start is the panicRequest
        // set before this loop, which scheduleMidi still consumes.
        scheduleMidi (n, {}, sequencing);
        if (sequencing)
            applyAutomation (blockStart);
        applyModulation (blockStart);

        // The gain ramps are put where they are going HERE, on the first block
        // and after that block's automation has been written, rather than
        // before the loop.
        //
        // That ordering is the whole of it. applyAutomation stores a volume or
        // pan curve's value straight into the same two atomics the mixer reads
        // its targets from, so a latch taken before the loop captures whatever
        // the live transport or somebody's hand last left in them, and then
        // this block overwrites them with the curve's value at fromBeat and
        // the mixer slews from one to the other. Two consequences, both silent
        // and both exactly what a latch exists to prevent: a bounce of a range
        // where a curve sits at unity, taken after playing to a fade out, opens
        // with the first few milliseconds fading in from the fade's last
        // value, so a downbeat at sample zero loses its attack; and rendering
        // the same range twice gives two different files, because the first
        // render leaves the atomics where its own last block put them.
        //
        // Ardour reseeds from the first sample of the automation curve for the
        // same reason, and tells the two cases apart by whether the transport
        // is where it expected to be (amp.cc:409-428).
        if (firstBlock)
        {
            latchGainRamps (renderLaw);
            firstBlock = false;
        }

        // A bounce carries no monitoring and captures nothing, so no strip's
        // meter follows an input through one and every one of them reads the
        // position that was chosen. Asked with no input data and no channels,
        // which is the truth about a render rather than a special case: there
        // is nothing coming in, so a strip set to the input position reads
        // silence through the export.
        //
        // EVERY BLOCK, NOT ONCE, and an audit is the reason. Resolving is what
        // nothing during a render can change, and the argument for doing it
        // once was about resolving. This function also PUBLISHES, for the one
        // position processInsert cannot, and publishing is per block: called
        // once, a strip metering its input got a single reading of ninety per
        // cent of whatever the live session had last left on it and then held
        // that figure for the whole bounce, so a strip that was peaking red
        // before the export stayed red throughout it. Two different jobs in
        // one function and the cadence of the quieter one was taken from the
        // louder one.
        //
        // Cheap enough offline to need no second thought: a render is not
        // realtime, and the alternative is a per block flag threaded through
        // for no gain.
        // THE RENDER BLOCK'S OWN LENGTH, not zero, and the difference matters
        // now that the fall is a rate per second. A block length of zero means
        // no time has passed, so MeterBallistics::fallPerBlock holds the
        // reading exactly still, and a strip metering its input would keep
        // whatever figure the live session last left on it for the whole
        // bounce: the same symptom the paragraph above describes from when
        // this was called once instead of per block, arriving by a different
        // route. The input data is still null, so nothing is scanned and the
        // reading falls to nothing through the export, which is the honest
        // answer because nothing is coming in during one.
        updateMeterPoints (nullptr, 0, n);

        for (int slotIndex = 0; slotIndex < kNumChannels; ++slotIndex)
        {
            auto& c = channelSlots[(size_t) slotIndex];
            if (c.plugin == nullptr)
                continue;

            juce::AudioBuffer<float> view (c.buffer.getArrayOfWritePointers(), c.channels, n);
            view.clear();
            c.plugin->processBlock (view, c.midi);

            // The export must route and line up exactly as playback does, or a
            // bounce would not match what was heard.
            mixChannelOutput (c, view, n);
        }

        if (sequencing)
            renderAudioClips (n);

        auto& master = insertSlots[0].buffer;
        for (int i = 1; i < kNumInserts; ++i)
        {
            processInsert (i, n, renderLaw);

            auto& slot = insertSlots[(size_t) i];
            routeSends (i, n);
            slot.align.process (slot.buffer, 2, n);

            master.addFrom (0, 0, slot.buffer, 0, 0, n);
            master.addFrom (1, 0, slot.buffer, 1, 0, n);

            if (std::find (stemInserts.begin(), stemInserts.end(), i) != stemInserts.end())
                sink (i, slot.buffer.getArrayOfReadPointers(), n);
        }
        processInsert (0, n, renderLaw);
        sink (-1, master.getArrayOfReadPointers(), n);

        if (progress && ! progress (juce::jlimit (0.0, 1.0, (position - fromBeat) / totalBeats)))
        {
            ok = false;
            break;
        }
    }

    // Leave the session exactly as it was
    panicRequest.store (true);
    position = savedPosition;
    lastClickIndex = savedLastClickIndex;
    playing.store (savedPlaying);
    playHead.playing = savedPlaying;

    // The meters included, for the reasons written where these were saved. Both
    // halves are needed: the ballistics state because a live block would
    // otherwise carry on falling from whatever the render left, and the
    // published readings because nothing republishes them while the transport
    // is stopped, so a bounce made with the device closed would leave the
    // render's figures on screen indefinitely.
    meterBallisticsL = savedBallisticsL;
    meterBallisticsR = savedBallisticsR;

    for (int i = 0; i < kNumInserts; ++i)
    {
        auto& ctl = controls[(size_t) i];
        ctl.peakL.store (savedPeakL[(size_t) i]);
        ctl.peakR.store (savedPeakR[(size_t) i]);
        ctl.holdL.store (savedHoldL[(size_t) i]);
        ctl.holdR.store (savedHoldR[(size_t) i]);
        ctl.overL.store (savedOverL[(size_t) i]);
        ctl.overR.store (savedOverR[(size_t) i]);
    }

    offlineActive.store (false);
    return ok;
}
