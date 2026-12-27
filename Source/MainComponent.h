#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "AudioEngine.h"
#include "PluginManager.h"
#include "PluginWindow.h"
#include "TypingKeyboard.h"
#include "Project.h"
#include "StretchCache.h"
#include "BrowserPanel.h"
#include "PlaylistComponent.h"
#include "PianoRollComponent.h"
#include "ChannelRackComponent.h"
#include "ModulatorPanel.h"
#include "MixReportPanel.h"
#include <array>
#include <atomic>
#include "MixerComponent.h"
#include "PluginPicker.h"
#include "PreferencesWindow.h"
#include "TunerPanel.h"
#include "Logo.h"
#include "ProjectIO.h"
#include "ExportJob.h"
#include <map>

class MainComponent : public juce::Component,
                      public juce::DragAndDropContainer,
                      private juce::Timer,
                      private juce::ChangeListener
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusLost (FocusChangeType) override;
    void mouseDown (const juce::MouseEvent&) override;

    // Asks to save unsaved work, then calls quitNow (unless the user cancels).
    void requestQuit (std::function<void()> quitNow);

private:
    enum class View { playlist, pianoRoll, rack, modulators, mixReport };

    // Records parameter moves from the plugin being recorded.
    // Only knobs the user actually grabs are recorded: plugins like Synplant
    // animate their own parameters constantly, and recording that flood would
    // play back as nonsense.
    struct ParamRecorder : public juce::AudioProcessorListener
    {
        explicit ParamRecorder (AudioEngine& e) : engine (e) {}

        // A hosted plugin is free to report a parameter change from inside
        // its own processBlock, which happens on the audio thread. So the
        // "is this knob being held" question has to be answerable without a
        // lock: a std::set behind a spin lock meant the audio thread could
        // spin waiting for a lock the message thread was holding across the
        // set's own allocation. A flag per parameter answers it with one
        // atomic read and nothing to allocate.
        //
        // Fixed length rather than sized from the plugin, because resizing it
        // is exactly what must not happen while the audio thread is reading.
        // No plugin exposes four thousand parameters; anything past the end
        // is simply not recorded, which is the same as the gesture never
        // having been seen.
        static constexpr int maxParams = 4096;

        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index) override
        {
            if (juce::isPositiveAndBelow (index, maxParams))
                held[(size_t) index].store (true);
            sawGesture.store (true);
        }
        void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int index) override
        {
            if (juce::isPositiveAndBelow (index, maxParams))
                held[(size_t) index].store (false);
        }
        void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float value) override
        {
            if (! juce::isPositiveAndBelow (index, maxParams) || ! held[(size_t) index].load())
                return;                          // the plugin moved it, not the user
            engine.pushRecordedParam (index, value);
        }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}

        void reset()
        {
            for (auto& h : held)
                h.store (false);
            sawGesture.store (false);
        }

        AudioEngine& engine;
        std::array<std::atomic<bool>, (size_t) maxParams> held {};
        std::atomic<bool> sawGesture { false };
    };

    // Notices when the user tweaks any plugin, so the project counts as changed.
    // It also remembers the last knob actually grabbed, which is how a
    // modulator learns what to attach to: the user opens the plugin's own
    // window and moves the control, rather than hunting for it by number.
    struct EditWatcher : public juce::AudioProcessorListener
    {
        std::atomic<bool> touched { false };
        std::atomic<bool> grabbed { false };

        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor* p, int index) override
        {
            const juce::SpinLock::ScopedLockType lock (grabLock);
            grabbedProcessor = p;
            grabbedParam = index;
            grabbed.store (true);
        }

        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { touched.store (true); }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}

        /** Takes the pending grab, if there is one. */
        bool takeGrab (juce::AudioProcessor*& processor, int& index)
        {
            if (! grabbed.exchange (false))
                return false;

            const juce::SpinLock::ScopedLockType lock (grabLock);
            processor = grabbedProcessor;
            index = grabbedParam;
            return processor != nullptr && index >= 0;
        }

        juce::SpinLock grabLock;
        juce::AudioProcessor* grabbedProcessor = nullptr;
        int grabbedParam = -1;
    };

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    // transport + recording
    void togglePlay();
    void stopAll();
    void playFrom (double beat);
    void setPosition (double beat);
    void toggleRecord();
    void finishRecording();
    void collectRecordedMidi();

    // arrangement
    void pushArrangement (bool allowRenders);
    /** Turns one source's passes into clips on one playlist track. Called
        once per armed insert, so several inputs recorded at once end up as
        several tracks rather than a heap on one. */
    void finishAudioRecording (std::vector<Recorder::Take> passes,
                               int track, const juce::String& sourceName);

    // channels, instruments, effects
    void refreshPluginLists();
    void refreshChannelControls();
    void selectChannel (int channel);
    void loadInstrument (const juce::PluginDescription&);
    void unloadInstrument (int channel);
    void showTuner();
    void showFxMenu (int insert, int slot);
    void showBusRouting (int channel);
    void loadFx (int insert, int slot, const juce::PluginDescription&);
    void openPluginWindow (juce::AudioPluginInstance&);
    void closePluginWindow (juce::AudioProcessor*);
    void updateFloatingWindows();

    /** Lights the solo indicator when anything is soloed. Called from the
        main timer rather than from every place a solo can change, because a
        solo can also come from loading a project or from the mixer window,
        and one poll of a published flag is cheaper than keeping a list of
        callers in step. */
    void refreshSoloAlert();
    void refreshPunchButton();

    // views and misc
    void undoRedo (bool redo);
    void updateUndoButtons();
    void setView (View);
    void toggleMixerWindow();

    // projects
    void showFileMenu();
    void newProject();
    void openProjectDialog();
    bool loadProject (const juce::File&, bool recovered = false);
    void saveCurrent (std::function<void()> then = {});
    void saveAs (bool collectSamples, std::function<void()> then = {});
    bool saveProject (const juce::File&, bool collectSamples);
    void autosave();
    void offerRecovery();
    void confirmDiscard (std::function<void()> then);
    void showLoadProblems (const ProjectIO::LoadReport&);
    void findMissingSamples();
    void exportAudio (bool stems);

    // MIDI file import and export. The export writes the arrangement, or just
    // the selected clips, as a standard multi-track file; the import is the
    // same path a dropped file takes, so there is one set of behaviour.
    void exportMidi (bool onlySelected);
    void importMidiDialog();
    void checkExportProgress();
    void clearSession();
    void markDirty();
    /** Takes the loop range as it stands to be the saved one, so that opening
        or saving a project does not leave it looking modified. */
    // Called wherever the loop range or the punch arrives from somewhere other
    // than a click on the button: File > New, and opening a project. The button
    // is refreshed with them, because latching the values without refreshing is
    // what left it lit over a project that had punch off, and dark over one
    // that had it on, with the record button then punching unannounced.
    void noteLoopRange() { lastLoopStart = project.loopStart; lastLoopEnd = project.loopEnd;
                           lastPunchEnabled = project.punchEnabled;
                           refreshPunchButton(); }
    void updateTitle();
    void ignoreEditsForAWhile() { ignoreEditsUntil = juce::Time::getMillisecondCounter() + 2000; }
    std::unique_ptr<juce::AudioPluginInstance> createPluginForProject (const juce::PluginDescription&, juce::String& error);
    static juce::File projectsFolder();
    void showPreferences (PreferencesComponent::Tab tab);

    // What each setting in the preferences window does, handed to it so that
    // the window owns the controls and this owns the effect.
    PreferencesActions preferenceActions();
    void setStatus (const juce::String&);

    /** Adds to whatever the status bar is already saying, when that was set a
        moment ago as part of the same action. */
    void appendStatus (const juce::String&);

    void updateTypingLabel();
    void checkModulationLearn();
    void paintStatus (juce::Graphics&, juce::Rectangle<int>);

    EditWatcher    editWatcher;      // must outlive every plugin
    PluginManager  plugins;
    AudioEngine    engine;
    TypingKeyboard typing { engine.keyboard() };
    SampleCache    cache;
    Project        project;
    StretchCache   stretchCache { [this] { pushArrangement (true); playlist.refresh(); } };
    ParamRecorder  paramRecorder { engine };

    BrowserPanel       browser   { cache, engine, plugins.settings() };
    PlaylistComponent  playlist  { project, engine, cache };
    PianoRollComponent pianoRoll { project, engine };
    ChannelRackComponent rack { project, engine };
    ModulatorPanel       modPanel { project, engine };
    MixReportPanel       mixReport { engine };
    MixerComponent     mixer     { engine, project, plugins.formats, editWatcher };
    SpinningLogo       logo;

    // top bar
    juce::TextButton playButton { "Play" }, stopButton { "Stop" }, recordButton { "Rec" }, clickButton { "Click" };

    // Punch in and punch out. A button rather than a menu item because it is
    // the thing you reach for between takes, and lit in the record colour
    // because what it changes is what the record button does. See Punch.h.
    juce::TextButton punchButton { "Punch" };

    // Lights whenever anything in the mixer is soloed, and clears every solo
    // when clicked. Ardour has one, internally called "rude solo", and it is
    // on the transport bar rather than in the mixer for the reason it exists
    // at all: leaving a solo up and then wondering where the mix went is the
    // commonest mistake anybody makes with solo, and an indicator that is only
    // visible in the mixer cannot catch somebody who is looking at the
    // playlist.
    juce::TextButton soloAlertButton { "Solo" };
    juce::ComboBox   recordMode, countInBox, monitorBox;

    // What the input menu was last built for. Starts at a count no device can
    // have, so the menu is built on the first timer tick whatever happens.
    int lastInputChannelCount = -1;
    juce::TextButton playlistTab { "Playlist" }, pianoTab { "Piano roll" }, rackTab { "Rack" };
    juce::TextButton modTab { "Mod" }, reportTab { "Report" }, mixerTab { "Mixer" };
    juce::TextButton audioButton { "Audio" }, pluginsButton { "Plugins" };
    juce::TextButton undoButton { "Undo" }, redoButton { "Redo" }, fileButton { "File" };
    juce::Slider     tempo;
    juce::Label      tempoLabel { {}, "Tempo" }, clock;

    /** The time signature, as a field somebody types "7/8" into.

        A field rather than two spin boxes or a menu, because the range the
        studio accepts is 99 numerators by six denominators and no menu of 594
        entries is usable. Meter::parse is what decides whether what was typed
        is a signature, so what the studio will take from a keyboard is tested
        rather than assumed, and anything it refuses puts the old text back.
    */
    juce::Label      timeSigLabel { {}, "Sig" }, timeSigField;

    /** Puts the signature into the project, the engine and the field at once,
        and refreshes everything the bar lines are drawn on. The one path in,
        which is what the tempo control is for the tempo. */
    void applyTimeSignature (const Meter::Signature&);
    void showTimeSignature();

    // channel bar
    juce::Label      channelLabel { {}, "Channel" }, insertLabel { {}, "Mixer" }, typingLabel;
    juce::ComboBox   channelBox, instrumentBox, insertBox;
    juce::TextButton showButton { "Show" }, unloadButton { "Unload" }, sumOutsButton { "Mix all outs" };
    juce::TextButton routeOutsButton { "Route outs..." };
    juce::TextButton browseButton { "Find..." };
    juce::MidiKeyboardComponent piano { engine.keyboard(), juce::MidiKeyboardComponent::horizontalKeyboard };

    juce::Array<juce::PluginDescription> instrumentTypes, effectTypes;
    std::map<juce::AudioProcessor*, std::unique_ptr<PluginWindow>> pluginWindows;
    bool windowsFloat = false;      // see updateFloatingWindows

    juce::Rectangle<int> topBar, channelBar, workArea, pianoArea, statusBar;
    juce::String startupError, statusMessage;
    juce::int64  statusTime = 0;
    juce::String loadingName;
    View view = View::playlist;
    bool focusGrabbed = false;

    // project file state
    juce::File currentFile;
    bool dirty = false;
    // What the loop range was when it was last noticed, so that moving it
    // marks the project as worth saving without becoming an undo step.
    double lastLoopStart = 0.0, lastLoopEnd = 0.0;
    bool   lastPunchEnabled = false;

    // The punch as it was when the record button was pressed, and nothing
    // reads the project's own range between then and the take landing. The
    // ruler is live while the transport rolls, so an unlatched range would let
    // a drag during a take decide what the performance replaced, and turning
    // Punch off mid take would sum the pass with the old one. Same discipline
    // as the record alignment figure, for the same reason. Unusable when
    // nothing is being punched.
    Punch::Range punchArmed { 0.0, 0.0, false, false };

    // The transport rolls in this far before a punch in, so the crossfade at
    // the punch has something of the new pass to fade from and the player
    // hears what they are playing into. One bar, which is Logic's published
    // figure for exactly this. See Punch.h and startRecording.
    //
    // A bar of the signature, read at the punch in, so it is one bar and not
    // four quarters: in 12/8 four quarters is two thirds of a bar and in 7/8
    // it rolls in from the middle of one. The comment said "one bar" and the
    // constant said four, which is the shape of fault this project keeps
    // meeting, so there is no constant any more.
    double punchLeadInBeats (double atBeat) const
    {
        return project.meter.barLengthQuartersAt (atBeat);
    }
    juce::uint32 ignoreEditsUntil = 0;
    int autosaveTicks = 0;

    // Ticks of this component's timer between autosaves, or zero for off. Set
    // from the settings file rather than compiled in, which it used to be.
    int autosaveEvery = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<MixerWindow> mixerWindow;
    std::unique_ptr<ExportJob> exportJob;
    juce::RecentlyOpenedFilesList recent;

    // recording state
    bool   recordingAudio = false, recordingMidi = false, recordingInstrument = false;
    int    audioTrack = 0, midiTrack = 0, midiChannel = 0;
    juce::AudioPluginInstance* recordingPlugin = nullptr;
    bool recordingPluginProducesMidi = false;
    std::vector<MidiNote> takeNotes;                    // absolute beats
    std::map<int, std::pair<double, float>> heldNotes;  // note -> (start, velocity)
    std::map<int, AutoLane> takeLanes;                  // param index -> lane (absolute beats)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
