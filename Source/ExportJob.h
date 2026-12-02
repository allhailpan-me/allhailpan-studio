#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "AudioEngine.h"
#include "Dither.h"
#include <map>

// Renders the song on a background thread. Progress appears in the status bar,
// so the window stays usable while it works.
//
// Dither lives here, in the export, and nowhere else. That is not the playback
// against export divergence CLAUDE.md warns about, and the reason belongs here
// because this is where somebody will come looking for it: that rule is about
// the mixing loop, where anything on one path and not the other makes a bounce
// sound different from what was heard. Dither is not in the mixing loop. It is
// the final reduction of a float mix to a fixed point word length, which only
// happens when a file is written, and playback hands floats to the driver and
// reduces nothing. There is no counterpart on the playback path to leave it
// out of.
//
// The depth it writes at, whether the reduction to that depth is dithered, and
// whether that dither has its noise shaped are all chosen, in Preferences.
// What those choices mean, why only 16 bit is dithered, and why the quantiser
// is in Dither.h rather than left to JUCE are all in that header. The short
// version of the last one, because it is the reason this file writes integers
// rather than floats: JUCE's writeFromFloatArrays narrows with an arithmetic
// right shift, which is floor division rather than rounding, and leaves half
// an LSB of DC in the file.
//
// The shaping is the one of the three choices that can be asked for and not
// got. Its filter is designed for a sample rate, so a device running at one
// with no design gets flat triangular dither instead. That is resolved once in
// the constructor rather than at each use, and getDither and describeFormat
// both read the resolved answer, so what the status line says is what the file
// carries.
class ExportJob : public juce::Thread
{
public:
    ExportJob (AudioEngine& e, double songEnd, double sampleRate,
               const juce::File& master,
               std::vector<std::pair<int, juce::File>> stems,
               bool exportingStems,
               Dither::Depth depth, Dither::Mode dither)
        : juce::Thread ("ALLHAILPAN export"),
          engine (e), end (songEnd), rate (sampleRate),
          masterFile (master), stemFiles (std::move (stems)), withStems (exportingStems),
          bitDepth (depth), ditherMode (Dither::resolve (depth, dither, sampleRate))
    {
    }

    ~ExportJob() override { stopThread (4000); }

    std::atomic<double> progress { 0.0 };
    std::atomic<bool>   done { false }, succeeded { false };
    juce::String problem;

    const juce::File& getMasterFile() const noexcept { return masterFile; }
    bool exportedStems() const noexcept { return withStems; }
    int  numStems() const noexcept { return (int) stemFiles.size(); }

    Dither::Depth getDepth() const noexcept  { return bitDepth; }

    /** The dither actually used, which is not always the one asked for, and
        there are two reasons for that rather than one: the policy in Dither.h
        turns dither off above 16 bit, and it turns the shaping back into flat
        dither at a sample rate NoiseShape.h has no design for. Reported rather
        than recomputed by the caller, so what the status line says is what the
        file got. */
    Dither::Mode  getDither() const noexcept { return ditherMode; }

    /** What is being written, in words, for the status bar.

        Built here rather than at each of the places that shows it, because
        three copies of the same concatenation is three chances for one of
        them to name a depth the file does not have. */
    juce::String describeFormat() const
    {
        return juce::String (Dither::name (bitDepth)) + ", " + Dither::name (ditherMode);
    }

    void run() override
    {
        // One writer per file, and one quantiser per channel of it. Per
        // channel because two channels sharing a dither stream put identical
        // noise on both, which images it in the centre of the stereo field
        // instead of spreading it, and per file so that a stem is not
        // correlated with the master it is part of.
        struct Target
        {
            std::unique_ptr<juce::AudioFormatWriter> writer;
            std::vector<Dither::Quantiser> quantisers;
        };

        std::map<int, Target> targets;

        // Counted up so every channel of every file gets its own stream, and
        // fixed rather than taken from a clock so that exporting the same mix
        // twice gives the same file. A reproducible export is worth more than
        // an unpredictable one: it is the only way to tell a change in the mix
        // from a change in the noise.
        std::uint64_t nextSeed = 0x51de'ed1cedull;

        auto open = [&] (int index, const juce::File& file)
        {
            file.getParentDirectory().createDirectory();
            file.deleteFile();

            auto fileStream = std::make_unique<juce::FileOutputStream> (file);
            if (! fileStream->openedOk())
            {
                problem = "Couldn't write " + file.getFullPathName();
                return false;
            }

            // Held as the base type, because createWriterFor takes the pointer
            // by reference and so will not convert from a derived one.
            std::unique_ptr<juce::OutputStream> stream = std::move (fileStream);

            juce::WavAudioFormat wav;

            // The overload taking loose arguments is deprecated and will
            // eventually be removed, which would stop exports compiling. This
            // one takes the stream by reference and claims it on success, so
            // there is no raw pointer to hand over.
            //
            // The sample format is passed rather than left automatic. At 32
            // bits JUCE writes floating point unless told integral, so
            // automatic happens to be right today, and saying it out loud
            // means a change to that default cannot silently turn a float
            // export into 32 bit integer, which would be the same numbers
            // quantised with no dither and nothing to say so.
            const auto options = juce::AudioFormatWriterOptions{}
                                     .withSampleRate (rate)
                                     .withNumChannels (2)
                                     .withBitsPerSample (Dither::bitsFor (bitDepth))
                                     .withSampleFormat (Dither::isFixedPoint (bitDepth)
                                                            ? juce::AudioFormatWriterOptions::SampleFormat::integral
                                                            : juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);

            if (auto writer = wav.createWriterFor (stream, options))
            {
                Target t;
                t.writer = std::move (writer);

                for (int ch = 0; ch < 2; ++ch)
                    // The rate goes in because the noise shaping filter is
                    // designed for one. The quantiser applies the same policy
                    // to it that `ditherMode` above was resolved under, so the
                    // words in the status bar and the arithmetic in the file
                    // cannot disagree.
                    t.quantisers.emplace_back (bitDepth, ditherMode, nextSeed++, rate);

                // Every index is distinct: the master is -1 and the stem
                // list was sorted, uniqued and had 0 removed before it got
                // here. Worth knowing that emplace does not overwrite, so a
                // duplicate would destroy the writer just opened, finish a
                // file with no samples in it, and return true as though it
                // had worked.
                targets.emplace (index, std::move (t));
                return true;
            }

            problem = "Couldn't write " + file.getFullPathName();
            return false;
        };

        if (! open (-1, masterFile))
        {
            done.store (true);
            return;
        }
        for (const auto& [index, file] : stemFiles)
            if (! open (index, file))
            {
                done.store (true);
                return;
            }

        std::vector<int> stems;
        for (const auto& [index, target] : targets)
            if (index >= 0)
                stems.push_back (index);

        // Two channels of integer codes, grown to whatever the render hands
        // over rather than guessed at. This is a background thread, so the
        // allocation is only a question of not doing it per block.
        std::vector<int> codes;
        int codeCapacity = 0;

        const bool ok = engine.renderOffline (0.0, end, 4.0, stems,
            [&] (int index, const float* const* data, int numSamples)
            {
                auto it = targets.find (index);
                if (it == targets.end() || it->second.writer == nullptr || numSamples <= 0)
                    return;

                auto& target = it->second;

                if (! Dither::isFixedPoint (bitDepth))
                {
                    // Nothing to quantise, so nothing to dither. JUCE's
                    // writeFromFloatArrays passes the floats straight through
                    // when the writer is a floating point one, with no
                    // conversion at all.
                    target.writer->writeFromFloatArrays (data, 2, numSamples);
                    return;
                }

                if (numSamples > codeCapacity)
                {
                    codeCapacity = numSamples;
                    codes.resize ((size_t) codeCapacity * 2);
                }

                for (int ch = 0; ch < 2; ++ch)
                {
                    int* dest    = codes.data() + (size_t) ch * (size_t) codeCapacity;
                    auto& quant  = target.quantisers[(size_t) ch];
                    const float* src = data[ch];

                    // Left justified on the way out. write (const int**, n)
                    // takes samples spanning the whole 32 bit range and the
                    // WAV writer shifts them back down by exactly this much,
                    // so the code written to the file is the code computed
                    // here, with no floating point in between.
                    for (int i = 0; i < numSamples; ++i)
                        dest[i] = Dither::leftJustified (quant.code (src[i]), bitDepth);
                }

                // Two channels and a null terminator, because write's own
                // documentation says the outer array is zero terminated and
                // JUCE's internal caller does terminate it. The WAV writer
                // happens to take a channel count as well and so would not
                // read past the second, but relying on that would be relying
                // on an implementation detail of a library this project
                // cannot compile to check.
                const int* channels[3] = { codes.data(),
                                           codes.data() + (size_t) codeCapacity,
                                           nullptr };

                target.writer->write (channels, numSamples);
            },
            [this] (double amount)
            {
                progress.store (amount);
                return ! threadShouldExit();
            });

        targets.clear();                   // closes and finishes every file
        succeeded.store (ok && ! threadShouldExit());
        done.store (true);
    }

private:
    AudioEngine& engine;
    double end, rate;
    juce::File masterFile;
    std::vector<std::pair<int, juce::File>> stemFiles;
    bool withStems;
    Dither::Depth bitDepth;
    Dither::Mode  ditherMode;
};
