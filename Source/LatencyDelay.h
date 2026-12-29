#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

//==============================================================================
/** A fixed whole-sample delay, used to line up signal paths of different
    lengths.

    Plugins that look ahead (limiters, mastering processors, spectral effects)
    report how many samples they hold back. Without compensation a track
    carrying one of those plays late against the others, and the amount changes
    whenever a plugin is loaded, so timing drifts as a project grows. Delaying
    every shorter path by the difference puts them all back in line.
*/
class LatencyDelay
{
public:
    /** Makes room for a delay of up to maxDelaySamples, processed in blocks of
        at most maxBlockSamples. Safe to call again with larger values.

        MAKES ROOM, AND NOTHING ELSE. This used to reset unconditionally, and
        that one line was audible across the whole studio.

        `AudioEngine::updateLatency` prepares the lines it owns on every
        recompute of the compensation graph, and a recompute is caused by
        loading or removing a plugin, bypassing an effect, moving a channel to
        another insert, changing a send destination, arming an input, a
        monitoring override, and a plugin changing its own reported latency.
        Almost none of those change what any given line is holding or how long
        it is holding it for. With the reset in here, every one of them emptied
        every compensated path in the mixer, and each then restarted from
        silence over its own delay: behind a 4096 sample lookahead plugin that
        is 85 ms at 48 kHz, on a strip nobody touched, because somebody clicked
        a bypass on another one. SlotMixDryLegTest measures what that came to.

        No manufacturer documents this case, and saying otherwise would be
        claiming an authority that does not exist: from outside, behaving
        correctly here is indistinguishable from nothing happening, so there is
        nothing for a manual to describe. What there is instead is unanimous
        agreement between the implementations that can be read, and the
        argument from the data structure that they all rest on.

        The argument: the delay IS the distance between where this line writes
        and where it reads, so an operation that changes neither the delay, the
        channel count nor the size has nothing to re-establish, and must
        therefore be a no-op. Ardour asserts exactly that distance on every
        processed block (libs/ardour/delayline.cc:188) and returns early out of
        set_delay on a no change call before it clears, reallocates or even
        stores anything (delayline.cc:306-311). JUCE compares a
        RenderSequenceSignature and does not rebuild its graph when it matches
        (juce_AudioProcessorGraph.cpp:1985-1992). juce::dsp::DelayLine::setDelay
        does not reset even when the delay really does change. There is no
        counter-example in any of them.

        Growing keeps what is in flight too, which is the second half of the
        same fault: the old code reallocated with keepExistingContent false, so
        any plugin anywhere raising its lookahead discarded the history of every
        line in the mixer, including all the ones whose own delay did not move.
        Ardour had this bug and fixed it in 2019 (commit cd5f70e69, "Previously
        buffers were dropped, and data was not copied to newly allocated
        buffers"), with a follow up for getting the read pointer adjustment
        wrong afterwards (ec2628f2c). Both are kept as mutations in the test.

        What is still cleared, and deliberately: setDelay, when the delay
        actually moves. Ardour does better than that, fading out over at most
        128 samples, inserting exactly the difference as silence and fading the
        incoming block back in, and that is worth doing. It is a change to
        setDelay with its own measurement of the step it bounds, so it is named
        in Research/BACKLOG.md rather than smuggled in here.
    */
    void prepare (int numChannels, int maxDelaySamples, int maxBlockSamples)
    {
        const int wanted = juce::jmax (1, maxDelaySamples + maxBlockSamples + 1);

        // Never shrinks. prepare does not re-clamp a delay that is already set,
        // so a smaller ring would leave the read position pointing outside it.
        if (ring.getNumChannels() >= numChannels && size >= wanted)
            return;

        const int oldChannels = ring.getNumChannels();
        const int oldSize     = size;
        const int newChannels = juce::jmax (numChannels, oldChannels);
        const int newSize     = juce::jmax (oldSize, wanted);

        // The audio in flight, captured by how far back it sits from the write
        // position rather than by where it sits in the old ring, so the restore
        // below does not have to reason about where the old ring wrapped. That
        // wrap is where Ardour's two bugs were, and this way there is no
        // branch for them to be wrong in: `process` reads at a distance from
        // the write position, so a history indexed by distance is the only
        // thing it can be restored from incorrectly.
        //
        // Only `delay` samples of it, because that is all `process` can ever
        // read back. Anything older is stale by definition and must not come
        // back out at the new size.
        //
        // Held as a member and assigned rather than declared here, which is the
        // discipline CLAUDE.md already states for this critical section:
        // updateLatency "reuses one Setup and one Result, held as members,
        // because it runs with the graph lock held and the audio thread only
        // ever tries that lock". A grow event walks every line in the mixer, so
        // a local here would be about 350 allocator round trips under that lock
        // on top of the 350 resizes. Assigning a member reallocates only when
        // this line has never had to carry as much across before, and never
        // again after that.
        //
        // The resize below still allocates and always did: this is `delay`
        // samples a channel against a ring of `delay + block + 1`, so the
        // carried history is the smaller of the two by some way. An audit asked
        // for this.
        const int inFlight = oldSize > 0 ? juce::jmin (delay, oldSize - 1) : 0;

        carried.assign ((size_t) inFlight * (size_t) juce::jmax (0, oldChannels), 0.0f);

        for (int ch = 0; ch < oldChannels; ++ch)
        {
            const auto* line = ring.getReadPointer (ch);

            for (int d = 1; d <= inFlight; ++d)
            {
                int pos = writePos - d;
                if (pos < 0)
                    pos += oldSize;

                carried[(size_t) ch * (size_t) inFlight + (size_t) (d - 1)] = line[pos];
            }
        }

        size = newSize;
        ring.setSize (newChannels, size, false, true, true);

        // Explicitly, rather than trusting what setSize does with a buffer it
        // was told not to keep: everything outside the restored history has to
        // be silence, and a channel that has just been added has no history at
        // all.
        ring.clear();

        // The write position does not move, which is what keeps the distance
        // to the read position equal to the delay at the new size. The growth
        // lands in the part of the ring between the write position and the
        // read position, which is the part holding nothing.
        for (int ch = 0; ch < oldChannels; ++ch)
        {
            auto* line = ring.getWritePointer (ch);

            for (int d = 1; d <= inFlight; ++d)
            {
                int pos = writePos - d;
                if (pos < 0)
                    pos += size;

                line[pos] = carried[(size_t) ch * (size_t) inFlight + (size_t) (d - 1)];
            }
        }
    }

    void reset() noexcept
    {
        ring.clear();
        writePos = 0;
    }

    /** Changing the delay invalidates what is already in flight, so the buffer
        is cleared rather than replaying samples from the wrong offset. */
    void setDelay (int samples) noexcept
    {
        const int wanted = juce::jlimit (0, juce::jmax (0, size - 1), samples);

        if (wanted != delay)
        {
            delay = wanted;
            reset();
        }
    }

    int getDelay() const noexcept { return delay; }

    /** Delays the first numChannels channels of the buffer in place. */
    void process (juce::AudioBuffer<float>& buffer, int numChannels, int numSamples) noexcept
    {
        if (delay <= 0 || size <= 0 || numSamples <= 0)
            return;

        const int channels = juce::jmin (numChannels, buffer.getNumChannels(), ring.getNumChannels());

        for (int ch = 0; ch < channels; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            auto* line = ring.getWritePointer (ch);
            int   w    = writePos;

            for (int i = 0; i < numSamples; ++i)
            {
                int readPos = w - delay;
                if (readPos < 0)
                    readPos += size;

                const float delayed = line[readPos];
                line[w] = data[i];
                data[i] = delayed;

                if (++w >= size)
                    w = 0;
            }
        }

        writePos += numSamples;
        while (writePos >= size)
            writePos -= size;
    }

private:
    juce::AudioBuffer<float> ring;
    int size = 0, writePos = 0, delay = 0;

    /** The audio in flight while the ring is being grown around it, by its
        distance back from the write position. A member so that growing does
        not allocate once per line per grow event, under the graph lock. */
    std::vector<float> carried;
};
