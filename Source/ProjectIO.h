#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Project.h"
#include "AudioEngine.h"

// Saving and loading .ahp project files.
//
// A project file is compressed XML holding the arrangement, tempo, mixer,
// every instrument and effect (with its full settings), and where each
// sample lives, both as an absolute path and relative to the project file.
namespace ProjectIO
{
    inline const juce::String extension { ".ahp" };
    inline const juce::String wildcard  { "*.ahp" };

    // Creates a plugin from a saved <HOSTED> element (description + state).
    // Returns nullptr and fills error if the plugin isn't available here.
    using PluginFactory = std::function<std::unique_ptr<juce::AudioPluginInstance> (const juce::PluginDescription&, juce::String& error)>;

    //==========================================================================
    // HOW A HOSTED PLUGIN IS WRITTEN INTO A FILE, DESCRIBED ONCE.
    //
    // An effect chain file (FxChain.h) carries the same <HOSTED> elements an
    // .ahp does, on purpose: that is what gives a chain the same missing plugin
    // behaviour a project has, by the same path, rather than a second
    // mechanism that could be half implemented. Two files knowing the layout
    // separately is how the two would come to disagree, so the layout lives
    // here and both read it through these.
    //
    // The element's tag, so a writer and a reader cannot differ about it.
    inline const juce::String hostedTag { "HOSTED" };

    // Writes one into `parent`: the plugin if there is one, or the element kept
    // verbatim for a plugin this computer does not have. Neither, and nothing
    // is written at all.
    void writePlugin (juce::XmlElement& parent, juce::AudioPluginInstance* plugin,
                      const std::shared_ptr<juce::XmlElement>& missing);

    // The two halves of reading one, for a caller that cannot use the factory
    // above because it creates its plugins asynchronously. A chain loads up to
    // eight at once and JUCE documents that some formats need the message
    // thread unblocked while an instance is created
    // (AudioPluginFormat::requiresUnblockedMessageThreadDuringCreation), so
    // eight synchronous creations on the message thread is not an option.
    bool describedPlugin (const juce::XmlElement& hosted, juce::PluginDescription& description);
    bool hostedState (const juce::XmlElement& hosted, juce::MemoryBlock& state);

    // What to call it in a message to somebody, when all there is to go on is
    // the saved element.
    juce::String pluginName (const juce::XmlElement& hosted);

    struct SaveOptions
    {
        bool collectSamples = false;   // copy samples into "<name> Samples" beside the project
        bool isAutosave     = false;   // don't touch sample file paths
    };

    struct LoadReport
    {
        double bpm = 128.0;
        double songStart = 0.0;
        juce::StringArray missingPlugins;
        juce::StringArray missingSamples;
    };

    juce::Result save (const juce::File& file, Project&, AudioEngine&, const SaveOptions&);
    juce::Result load (const juce::File& file, Project&, AudioEngine&, SampleCache&, const PluginFactory&, LoadReport&);

    // Removes every plugin and resets the mixer to defaults.
    void resetEngine (AudioEngine&);

    // Looks for missing samples (by file name) inside a folder and its subfolders.
    // Returns how many were found.
    int relinkMissing (Project&, SampleCache&, const juce::File& folder);

    juce::StringArray missingSampleNames (const Project&);

    juce::File autosaveFile();
}
