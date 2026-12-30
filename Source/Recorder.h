#pragma once
#include "CompModel.h"
#include "RecordAlign.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <vector>

// Captures input audio without ever blocking the audio thread.
// The audio thread writes into a ring buffer; a background thread
// moves that audio into growing memory.
//
// Where a take ends up on the timeline is not this file's decision. A capture
// arrives later than it was played, by both converters and by whatever the
// mixer is holding back, and putting that back is arithmetic that fails
// silently, so it lives in RecordAlign.h with no JUCE around it and a test
// over thousands of generated recordings.
//
// What is left here is the buffer copying and the file, and both of those
// fail quietly rather than loudly, which is the opposite of what this comment
// said for a long time. A capture that is a block short sits early against
// the arrangement with nothing to say so, and a take whose file was only half
// written is a performance that is still in memory, so the session sounds
// perfect and the loss appears the next time the project is opened. So every
// route that can shorten a capture is counted in `dropped`, and every write
// to the file is checked. Tests/RecorderTest.cpp holds both halves to that.
//
// Recording round a loop produces several takes rather than one. Rather than
// starting and stopping a recording at every wrap, which would mean a gap at
// each one and a race between the audio thread and whoever restarts it, the
// capture runs straight through and the audio thread simply notes where the
// transport came back round. The split happens at the end, on the message
// thread, where splitting a buffer is free and nothing is waiting on it.
class Recorder : private juce::Thread
{
public:
    struct Take
    {
        juce::AudioBuffer<float> audio;
        double startBeat = 0.0;

        // How much of `audio` sits in front of startBeat: the player's
        // response to something before the record point. Kept rather than
        // dropped so a take has something to drag its left edge back into,
        // and so a badly set record offset correction is recoverable. See
        // RecordAlign.h.
        int    preRollFrames = 0;

        int    droppedFrames = 0;
    };

    /** A point at which the transport jumped back to the start of the loop:
        how far into the capture it happened, and the beat it landed on.

        RecordAlign's own type, so the list the audio thread fills can be
        handed to the alignment without being copied into a second shape. */
    using LoopWrap = RecordAlign::Wrap;

    // Wraps, and so one fewer than the passes they produce: a capture with
    // n wrap points in it is cut into n + 1 passes. A take folder holds
    // kMaxCompTakes of them and ProjectIO stops loading there, so a folder
    // built with one more take loses that take the next time the project is
    // opened, and the comp span that pointed at it then resolves to a
    // different performance. The comp is the performance, so that is a worse
    // outcome than refusing the pass, and this cap is what makes it
    // unreachable. Fixed, so the audio thread never allocates to record one.
    static constexpr int maxPasses = (int) kMaxCompTakes - 1;

    Recorder() : juce::Thread ("ALLHAILPAN recorder") {}
    ~Recorder() override { stopThread (2000); }

    // Called when the audio device starts.
    void prepare (double newSampleRate)
    {
        const juce::ScopedLock sl (dataLock);

        // Whatever the writer thread has not taken yet, taken now, because
        // the resize below throws it away: setTotalSize resets the fifo's
        // positions. A device restart part way through a take is two clicks,
        // a buffer size change in Preferences, so this is reachable, and
        // without this the discarded frames go uncounted. That is the fault
        // CLAUDE.md names twice over: the take comes out short with nothing
        // to say so, and worse, `framesPushed` then runs permanently ahead of
        // what arrived, so every loop join recorded afterwards is placed late
        // by the discarded amount and cuts into the next performance.
        //
        // Safe to do here: JUCE stops the device callback around a restart,
        // so nothing is pushing while this runs.
        drain();

        sampleRate = newSampleRate;
        const int capacity = (int) (newSampleRate * 4.0);   // four seconds of slack
        fifo.setTotalSize (capacity);

        // Two channels whatever this recorder's last capture was, and whatever
        // its next one will be. **Do not size this from `channels`.** The
        // first version of this comment said the count was not known here,
        // which is wrong and was caught by an audit: a device restart part way
        // through a take is reachable, as the paragraph above says, so the
        // latch is often sitting right there to be read.
        //
        // It must not be read, because `prepare` is what a recorder gets at a
        // device restart and `begin` is what it gets at the next take, in that
        // order. Size the ring to the count of the capture that has just
        // finished and the next one widens the latch without widening the
        // ring: a mono take, a buffer size change in Preferences, then a
        // stereo pair armed, and the first `push` of that performance copies
        // into a channel the ring has not got. On the audio thread, in a
        // release build, that is a memcpy to the null terminator JUCE keeps
        // past the last channel pointer.
        //
        // Four seconds of a second channel is the whole price of not having
        // that, and a mono capture simply leaves it alone.
        ring.setSize (2, capacity);
    }

    bool isActive() const noexcept { return active.load(); }

    // ---- message thread ----
    /** How far ahead of its arrival each frame of the capture belongs, and the
        tempo to measure that in.

        Latched before a take rather than read while one is running, which is
        what Ardour does as well: it refuses an alignment change once a
        DiskWriter is recording. A figure that moved partway through a capture
        would put a join in the middle of a performance at the moment somebody
        loaded a plugin on another track.
    */
    void setCaptureOffset (int offsetSamples, double newBeatsPerSample) noexcept
    {
        captureOffset  = offsetSamples;
        beatsPerSample = newBeatsPerSample;
    }

    /** Starts a capture of `numChannels` channels, which is one for a mono
        source and two for a stereo pair. See InputSource::takeChannels.

        Latched here, once, rather than read while the capture runs, and that
        is load bearing rather than tidy. The engine resolves each strip's
        input in the device callback on every block, so clearing or changing
        an input mid take is two clicks and is reachable. A channel count that
        moved with it would change the shape of the take under a performance
        that is still being played. Ardour refuses an alignment change once a
        `DiskWriter` is running for the same reason, and `setCaptureOffset`
        above is latched for it too.

        So a stereo capture whose input is switched to a mono socket part way
        through keeps both channels and gets the same samples down each from
        then on, and a mono capture switched to a pair keeps one channel and
        hears the left of it. Both are a take whose source changed in the
        middle, which nothing can make whole; what matters is that neither is
        a file whose channel count disagrees with its own header.

        No parameter default on purpose. Every caller has to say which kind of
        source it is tapping, because the one that taps the mixer rather than
        a socket is the odd one out and should have to say so.
    */
    void begin (int numChannels)
    {
        {
            const juce::ScopedLock sl (dataLock);

            // Under the lock and before `active`, which is load bearing and is
            // not pinned by anything in `Tests/`: the test's pusher is the
            // thread that called `begin`, so it cannot tell this ordering from
            // the wrong one, and an audit confirmed that moving this store
            // after `active.store (true)` passes the whole suite. What it does
            // in the engine is let the device callback push one block of the
            // new performance under the previous take's count, while the
            // writer thread drains it under the new one. Leave it here.

            // Clamped rather than trusted, and the reason is a file rather
            // than a memory fault: an earlier version of this comment claimed
            // the audio thread indexes something by this count, and an audit
            // established that it does not. Both channel indices in `push`
            // are literals, and anything other than two simply turns the
            // second copy off.
            //
            // What an unclamped count does instead is worse than it sounds. A
            // count of seven builds a seven channel take, which
            // `writeWavFile` writes as a perfectly legal seven channel WAV,
            // and `SampleCache::load` then clamps the reload to two: the
            // performance comes back hard left with silence in the right leg,
            // which is the exact fault `InputSource.h` exists to have stopped,
            // arriving by another door. A count of zero or less reaches
            // `setSize (0, frames)` and then a copy into channel 0 of it.
            channels.store (numChannels >= 2 ? 2 : 1);

            takeL.clear();
            takeR.clear();
            // Thirty seconds, not two minutes. This is only here to avoid a
            // reallocation partway through a take, and a reallocation happens
            // on the writer thread rather than the audio thread, so the cost
            // of getting it wrong is small. The cost of reserving too much is
            // not: recording eight inputs at once means eight of these, and
            // two minutes each at 48 kHz would reserve the better part of
            // four hundred megabytes before a note had been played.
            takeL.reserve ((size_t) (sampleRate * 30.0));

            // And nothing at all for the second channel of a mono capture,
            // which is the same argument as the paragraph above in the case
            // this header now has: eight mono inputs at once would otherwise
            // reserve eight channels nobody is going to write to.
            if (channels.load() == 2)
                takeR.reserve ((size_t) (sampleRate * 30.0));

            fifo.reset();
        }
        dropped.store (0);
        startBeat.store (-1.0);
        framesPushed.store (0);
        wrapCount.store (0);
        active.store (true);
        startThread();
    }

    /** How many times round the loop the capture has been so far.

        An upper bound on the takes it will produce rather than a count of
        them: a pass with nothing audible in it is dropped when the capture is
        split, and this stops at `maxPasses` however many times the transport
        actually wrapped. */
    int passCount() const noexcept { return wrapCount.load(); }

    /** Every pass, in the order they were played. One take for a recording
        that did not loop, which is exactly what this returned before loop
        recording existed.

        A pass with no audio in it is dropped rather than returned empty: that
        happens when the transport wraps twice inside one block, which a loop
        shorter than the buffer size does.
    */
    std::vector<Take> end()
    {
        std::vector<Take> takes;

        if (! active.exchange (false))
            return takes;

        stopThread (2000);
        drain();

        const juce::ScopedLock sl (dataLock);

        const int captureChannels = channels.load();

        // The two channels of a stereo capture are appended together under
        // the same lock and are always the same length, so the shorter of
        // them is a belt and braces bound rather than a load bearing one.
        // Kept because both are then indexed with numbers derived from what
        // the audio thread supplied, and a take with one channel truncated is
        // a disappointment where reading past the end of a buffer is a crash.
        //
        // A mono capture never touches `takeR`, so the same expression would
        // bound every take at nothing. That is the fault this change could
        // most easily have shipped: a recording that ran perfectly and
        // produced no take at all, on the one path that is now the common one.
        const int total = captureChannels == 2
                            ? (int) std::min (takeL.size(), takeR.size())
                            : (int) takeL.size();
        if (total == 0)
            return takes;

        // The dropped count belongs to the capture as a whole rather than to
        // any one pass, so it is reported on each of them: the producer needs
        // to know the buffer was too small, and which pass it happened on is
        // not something this can say.
        const int droppedFrames = dropped.load();
        const int wraps = std::min (wrapCount.load(), maxPasses);

        // Which frames belong where, including the offset that puts a take back
        // where it was played. Decided in RecordAlign.h, which has a test over
        // it; all that happens here is the copying.
        const auto passes = RecordAlign::passes (total, startBeat.load(),
                                                 wrapFrames.data(), wraps,
                                                 captureOffset, beatsPerSample);

        takes.reserve (passes.size());

        for (const auto& pass : passes)
        {
            Take take;
            take.audio.setSize (captureChannels, pass.frames());
            take.audio.copyFrom (0, 0, takeL.data() + pass.firstFrame, pass.frames());

            if (captureChannels == 2)
                take.audio.copyFrom (1, 0, takeR.data() + pass.firstFrame, pass.frames());
            take.startBeat     = pass.startBeat;
            take.preRollFrames = pass.preRollFrames;
            take.droppedFrames = droppedFrames;
            takes.push_back (std::move (take));
        }

        takeL.clear(); takeL.shrink_to_fit();
        takeR.clear(); takeR.shrink_to_fit();
        return takes;
    }

    // ---- audio thread ----
    /** Adds a block to the capture. `wraps` lists the points inside this block
        at which the transport jumped back to the start of the loop, as offsets
        into the block, which is how the capture is later split into passes.
        They are offsets into the block rather than absolute positions because
        only this knows how much of the block the ring buffer actually took. */
    void push (const float* left, const float* right, int numFrames, double beatAtBlockStart,
               const LoopWrap* wraps = nullptr, int numWraps = 0) noexcept
    {
        if (! active.load())
            return;

        // A block with nothing to read is still a block of the performance.
        // The engine pads with silence where it can, and this is the case it
        // cannot: it checks its input indices against the device's channel
        // count rather than the pointer, and the guard in front of its
        // padding gives up on a block larger than its silence buffer. Either
        // way the take is short, so it is counted rather than skipped in
        // silence, because the dropped count is the only report there is.
        if (left == nullptr)
        {
            if (numFrames > 0)
                dropped.fetch_add (numFrames);

            return;
        }

        if (startBeat.load() < 0.0)
            startBeat.store (beatAtBlockStart);

        // A stereo capture given nothing for its right channel hears the left
        // down both, which is what it did for every take this studio ever
        // wrote. The engine still passes a null right on every block of every
        // mono capture, so this line is reached as often as it ever was; what
        // changed is that it only has an effect on a capture latched as stereo
        // whose input became a mono socket part way through. A source that was
        // mono when record was pressed is one channel, and `stereo` is false,
        // so the samples this stands in for are never read.
        if (right == nullptr)
            right = left;

        const bool stereo = channels.load() == 2;

        const auto scope = fifo.write (numFrames);
        auto copy = [&] (int ringStart, int count, int srcOffset)
        {
            if (count <= 0) return;
            ring.copyFrom (0, ringStart, left  + srcOffset, count);

            // Not a saved copy for its own sake: the second channel of the
            // ring is not read on a mono capture, so writing it would be
            // writing a value nothing can ever observe, and a reader of this
            // function would have to work out which of the two it was.
            if (stereo)
                ring.copyFrom (1, ringStart, right + srcOffset, count);
        };
        copy (scope.startIndex1, scope.blockSize1, 0);
        copy (scope.startIndex2, scope.blockSize2, scope.blockSize1);

        const int written = scope.blockSize1 + scope.blockSize2;
        const int base    = framesPushed.load();

        // A wrap is placed against the audio that was actually kept. If the
        // ring overran, the split drifts by however much was dropped, which is
        // the least of the problems a take with dropped samples has, and the
        // producer is told about those separately.
        for (int i = 0; i < numWraps && wraps != nullptr; ++i)
        {
            const int n = wrapCount.load();
            if (n >= maxPasses)
                break;
            wrapFrames[(size_t) n] = { base + std::clamp (wraps[i].frame, 0, written), wraps[i].beat };
            wrapCount.store (n + 1);
        }

        framesPushed.store (base + written);

        if (written < numFrames)
            dropped.fetch_add (numFrames - written);
    }

private:
    void run() override
    {
        while (! threadShouldExit())
        {
            drain();
            wait (15);
        }
    }

    void drain()
    {
        const juce::ScopedLock sl (dataLock);
        const auto scope = fifo.read (fifo.getNumReady());

        const bool stereo = channels.load() == 2;

        auto append = [this, stereo] (int start, int count)
        {
            if (count <= 0) return;
            const auto* l = ring.getReadPointer (0, start);
            takeL.insert (takeL.end(), l, l + count);

            if (stereo)
            {
                const auto* r = ring.getReadPointer (1, start);
                takeR.insert (takeR.end(), r, r + count);
            }
        };
        append (scope.startIndex1, scope.blockSize1);
        append (scope.startIndex2, scope.blockSize2);
    }

    juce::AbstractFifo       fifo { 1 };
    juce::AudioBuffer<float> ring;
    juce::CriticalSection    dataLock;
    std::vector<float>       takeL, takeR;
    double                   sampleRate = 44100.0;

    // Message thread only: set before a take begins and read once it has
    // ended, so the audio thread never touches either.
    int                      captureOffset  = 0;
    double                   beatsPerSample = 0.0;

    // How many channels this capture is taking, latched at `begin` and read
    // by the audio thread, the writer thread and the message thread, which is
    // what makes it an atomic rather than the plain int the two figures above
    // are. Two until a capture says otherwise, so a recorder that was never
    // begun cannot describe itself as something it has no samples for.
    std::atomic<int>    channels  { 2 };

    std::atomic<bool>   active    { false };
    std::atomic<double> startBeat { -1.0 };
    std::atomic<int>    dropped   { 0 };

    // Written by the audio thread, read once recording has stopped. Fixed
    // size, because growing it would mean allocating on the audio thread.
    std::array<LoopWrap, (size_t) maxPasses> wrapFrames {};
    std::atomic<int>    wrapCount    { 0 };
    std::atomic<int>    framesPushed { 0 };
};

// Writes a 24-bit WAV file. Kept self-contained on purpose.
//
// The layout is the one in the Microsoft/IBM Multimedia Programming Interface
// and Data Specifications 1.0, chapters 2 and 3: little endian throughout, a
// sixteen byte fmt chunk for WAVE_FORMAT_PCM, nBlockAlign of the channel
// count times three, nAvgBytesPerSec of the rate times that, and a pad byte
// after a data chunk of odd length, which the data size does not count and
// the RIFF size does. Plain 24 bit PCM rather than the extensible form is
// what Broadcast Wave and ITU-R BS.2088 require and what every reader takes.
//
// Three things in here are refusals rather than arithmetic, and each one is
// otherwise a file that looks finished and is not:
//
//  - Every write is checked. JUCE's FileOutputStream returns false for a
//    SHORT write and leaves the stream's own status ok, so asking the status
//    alone reports a saved take on a disk that filled up half way through
//    writing it. The take is still in memory, so nothing sounds wrong until
//    the project is reopened.
//  - A take longer than the format can hold is refused before anything is
//    written. The data chunk size and the RIFF size are both 32 bit, so past
//    4 GB, which is four hours and about eight minutes of 48 kHz stereo,
//    and twice that of one channel, there is no size that can be written
//    down. The arithmetic that works that out used to overflow a signed int
//    on the way to finding out, which is undefined behaviour and left a
//    negative size in the header.
//  - A file already at that path which could not be removed is refused,
//    because JUCE opens an existing file and seeks to its end, so the take
//    would be appended to whatever was there, under a header describing a
//    fraction of the result.
//
// The samples go out a few thousand frames at a time rather than being built
// into one block first, so a long take needs no second copy of itself in
// memory while it is written, and a failed allocation cannot throw past a
// function whose caller is reading a bool.
//
// No standard defines the scale from a float sample to an integer one, so the
// choice is stated rather than implied: full scale maps to 8388607, a
// millionth of a decibel below the top code and inaudible. What matters is
// the clamp rather than the constant. A sample above full scale with nothing
// holding it would wrap to full scale negative, which is a hard
// discontinuity on exactly the material where it happens, a master that
// touches the top.
/** The three sizes a WAV header states, and whether they can be stated at
    all.

    One function and one multiplication, because the sizes are wanted twice:
    once to decide whether the file is possible and once to write it down.
    Two expressions that have to agree is one of them being wrong later, and
    the second one here would be wrong in a way nothing could see, because the
    lengths where they diverge are lengths no test reaches by writing a file.

    That is also why the decision is out here rather than inside the writer.
    The boundary is 4 GB of samples, so the only way to ask where it falls is
    to ask it directly, and the two ways of getting it wrong need telling
    apart: too low refuses a rehearsal capture the format holds perfectly
    well, and too high is a negative size in a file that looks finished.
*/
struct WavSizes
{
    long long data = 0;    /**< the data chunk, which the pad byte is not part of */
    long long pad  = 0;    /**< one byte where RIFF needs the chunk word aligned */
    long long riff = 0;    /**< everything in the file after the RIFF size field */
};

inline bool wavSizes (int frames, int channels, WavSizes& sizes) noexcept
{
    // 1024 is not a format limit. It is the shape of buffer that cannot
    // exist, bounding the multiply below so that it cannot overflow its own
    // 64 bits before the comparison happens.
    if (frames < 0 || channels <= 0 || channels > 1024)
        return false;

    const long long data = (long long) frames * channels * 3;

    sizes.data = data;
    sizes.pad  = data & 1;
    sizes.riff = 36 + data + sizes.pad;    // 36 is the chunk ahead of the samples

    // Both sizes a WAV carries are unsigned 32 bit, so past 4 GB there is no
    // size to write down at all. That is four hours and about eight minutes
    // of 48 kHz 24 bit stereo.
    return sizes.riff <= 4294967295LL;
}

inline bool writeWavFile (const juce::File& file, const juce::AudioBuffer<float>& audio, double sampleRate)
{
    const int channels = audio.getNumChannels();
    const int frames   = audio.getNumSamples();
    const int bytes    = 3;

    WavSizes sizes;

    if (! wavSizes (frames, channels, sizes))
        return false;

    file.getParentDirectory().createDirectory();

    if (! file.deleteFile() && file.existsAsFile())
        return false;

    juce::FileOutputStream out (file);
    if (out.failedToOpen())
        return false;

    const long long rate     = (long long) sampleRate;
    const long long byteRate = rate * channels * bytes;

    bool ok = true;
    auto put = [&ok] (bool result) { ok = ok && result; };

    // The two sizes go into unsigned 32 bit fields, so a size above INT_MAX
    // has to be written as the same bits in a signed int. C++20 makes that
    // narrowing modular rather than implementation defined, so the cast is
    // the conversion the field wants rather than a hope.
    put (out.write ("RIFF", 4));  put (out.writeInt ((int) (unsigned int) sizes.riff));
    put (out.write ("WAVE", 4));
    put (out.write ("fmt ", 4));  put (out.writeInt (16));
    put (out.writeShort (1));                                  // PCM
    put (out.writeShort ((short) channels));
    put (out.writeInt ((int) rate));
    put (out.writeInt ((int) byteRate));
    put (out.writeShort ((short) (channels * bytes)));
    put (out.writeShort (24));
    put (out.write ("data", 4));  put (out.writeInt ((int) (unsigned int) sizes.data));

    const int chunkFrames = 4096;
    std::vector<juce::uint8> block ((size_t) chunkFrames * (size_t) channels * (size_t) bytes);

    for (int first = 0; first < frames && ok; first += chunkFrames)
    {
        const int count = std::min (chunkFrames, frames - first);
        auto* p = block.data();

        for (int i = 0; i < count; ++i)
            for (int c = 0; c < channels; ++c)
            {
                const int v = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, audio.getSample (c, first + i)) * 8388607.0f);
                *p++ = (juce::uint8) (v & 0xff);
                *p++ = (juce::uint8) ((v >> 8) & 0xff);
                *p++ = (juce::uint8) ((v >> 16) & 0xff);
            }

        put (out.write (block.data(), (size_t) count * (size_t) channels * (size_t) bytes));
    }

    // Reached by half of all mono takes, and by no stereo one. Two channels
    // of three byte samples is six bytes a frame, so a stereo data chunk is
    // always even; one channel is three bytes a frame, so the chunk is odd
    // whenever the frame count is, which is half of them. No take had ever
    // been mono, so until now nothing in the studio reached this branch,
    // though `RecorderTest` has written one channel files at odd lengths
    // since before that was true and has always asserted its three
    // properties. An audit corrected an earlier version of this comment,
    // which claimed the branch had never executed at all.
    //
    // Worth saying what the byte is for, since nothing obvious breaks without
    // it. The specification requires it: "If the chunk size is an odd number
    // of bytes, a pad byte with value zero is written after ckData". It is
    // what keeps the next chunk word aligned, and ITU-R BS.2088-2 permits
    // metadata chunks after the data chunk, so a file that ends here today
    // may not tomorrow. libsndfile logs that the chunk should have been even
    // and then adds the pad to its own idea of the length whether or not it
    // was written, and JUCE's reader calls such a file malformed while
    // deliberately tolerating it. Omitting it saves one byte and costs the
    // only two guarantees the format offers.
    if (sizes.pad != 0)
    {
        const juce::uint8 zero = 0;
        put (out.write (&zero, 1));
    }

    out.flush();

    // Both halves. The writes report a short file and the status reports a
    // failed one, and neither of them sees the other's.
    return ok && out.getStatus().wasOk();
}
