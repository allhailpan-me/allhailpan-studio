// ---------------------------------------------------------------------------
// Checks the path a recorded take takes from the device callback to the file.
//
// Recorder.h is the copying either side of RecordAlign.h. The arithmetic that
// decides where a take belongs has its own test; this covers the part that
// moves the samples, and the part that turns a finished take into bytes on
// disk, which is the only code in the studio that writes a WAV.
//
// Both halves fail in the way this project keeps meeting: quietly. A capture
// that is a block short is a take that sits early against the arrangement
// with nothing to say so, and a file that was half written is a performance
// that is still in memory and sounds perfect until the project is reopened.
// So the properties asserted here are the ones nothing else would notice:
//
//  - everything pushed comes back out, in order, across a ring wrap
//  - a take that was shortened says so, by every route that can shorten one
//  - a take has as many channels as its source did, latched when the capture
//    began, so a mono source is one channel and is centred by the reader
//  - the recorder cannot produce more passes than a project can store
//  - the bytes of the WAV, against the layout the specification gives rather
//    than against another copy of this writer's own arithmetic
//  - the writer reports a file it did not finish writing
//
// The JUCE surface the header needs is stubbed below. Two of those stubs are
// load bearing and are written against the real headers rather than from
// memory, because the behaviour under test is this header's response to
// theirs:
//
//  - AbstractFifo, whose documented contract is that it holds one item fewer
//    than its buffer and hands back a write in two parts when it wraps. The
//    two part copy is where a capture would be scrambled.
//  - FileOutputStream::write, which returns false for a SHORT write without
//    touching the stream's status. That is the exact shape of a full disk,
//    and it is why asking the status alone is not enough. Verified against
//    juce_FileOutputStream.cpp and juce_SharedCode_posix.h in 9.0.3.
//
// The stubs are a place to be paranoid, so the buffer bounds checks here are
// stricter than a JUCE release build's.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

static int failures = 0;

static void check (bool ok, const char* what)
{
    if (! ok)
    {
        std::printf ("  FAIL: %s\n", what);

        // A cap, because a broken guard can turn a check inside a loop into
        // millions of identical lines, and a mutation harness waiting on that
        // looks exactly like one that found nothing.
        if (++failures > 100)
        {
            std::printf ("\nToo many failures to be worth listing.\n");
            std::exit (1);
        }
    }
}

/** Reading the samples of a buffer that only claims a size is a mistake in
    the test rather than a wrong answer from the code, so it stops here rather
    than being counted: the buffer exists to ask whether the writer refuses a
    length before it touches anything. */
[[noreturn]] static void reportedSizeTouched (const char* what)
{
    std::printf ("  FAIL: %s on a buffer that only reports a size\n", what);
    std::exit (1);
}

//=============================================================================
// --- the JUCE surface Recorder.h uses --------------------------------------

namespace juce
{
    using uint8 = unsigned char;

    template <typename T> T jmax (T a, T b) { return a > b ? a : b; }
    template <typename T> T jmin (T a, T b) { return a < b ? a : b; }

    template <typename T> T jlimit (T lo, T hi, T v)
    {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    /** JUCE's roundToInt adds 1.5 * 2^52 and reads the low word back, which
        is IEEE round to nearest with ties to even. nearbyint is the same rule
        under the default rounding mode, so a tie here lands where it lands in
        the application. */
    template <typename FloatType>
    int roundToInt (FloatType value) { return (int) std::nearbyint ((double) value); }

    /** Enough of juce::AudioBuffer for this header, with the bounds checks a
        release build does not have.

        `setReportedSize` is a deliberate lie, and it has one use: the writer
        has to refuse a take too long for a WAV before it touches the samples,
        and a buffer that claims four hours without allocating four hours is
        the only cheap way to ask it. Anything that touches the samples of
        such a buffer stops the test. */
    template <typename Sample>
    class AudioBuffer
    {
    public:
        AudioBuffer() = default;

        void setSize (int newNumChannels, int newNumSamples)
        {
            channels.assign ((size_t) jmax (0, newNumChannels),
                             std::vector<Sample> ((size_t) jmax (0, newNumSamples), Sample (0)));
            numSamples = newNumSamples;
            reportedOnly = false;
        }

        void setReportedSize (int newNumChannels, int newNumSamples)
        {
            channels.clear();
            reportedChannels = newNumChannels;
            numSamples       = newNumSamples;
            reportedOnly     = true;
        }

        void clear()
        {
            for (auto& ch : channels)
                std::fill (ch.begin(), ch.end(), Sample (0));
        }

        int getNumChannels() const { return reportedOnly ? reportedChannels : (int) channels.size(); }
        int getNumSamples()  const { return numSamples; }

        void copyFrom (int destChannel, int destStart, const Sample* source, int num)
        {
            if (reportedOnly) reportedSizeTouched ("copyFrom");
            if (destChannel < 0 || destChannel >= (int) channels.size()
                || destStart < 0 || num < 0 || destStart + num > numSamples)
            {
                std::printf ("  FAIL: copyFrom out of range (ch %d, %d..%d of %d)\n",
                             destChannel, destStart, destStart + num, numSamples);
                ++failures;
                return;
            }

            for (int i = 0; i < num; ++i)
                channels[(size_t) destChannel][(size_t) (destStart + i)] = source[i];
        }

        const Sample* getReadPointer (int channel, int start = 0) const
        {
            if (reportedOnly) reportedSizeTouched ("getReadPointer");
            if (channel < 0 || channel >= (int) channels.size() || start < 0 || start > numSamples)
            {
                std::printf ("  FAIL: getReadPointer out of range (ch %d, start %d of %d)\n",
                             channel, start, numSamples);
                ++failures;
                return nullptr;
            }

            return channels[(size_t) channel].data() + start;
        }

        Sample getSample (int channel, int index) const
        {
            if (reportedOnly) reportedSizeTouched ("getSample");
            if (channel < 0 || channel >= (int) channels.size() || index < 0 || index >= numSamples)
            {
                std::printf ("  FAIL: getSample out of range (ch %d, index %d of %d)\n",
                             channel, index, numSamples);
                ++failures;
                return Sample (0);
            }

            return channels[(size_t) channel][(size_t) index];
        }

    private:
        std::vector<std::vector<Sample>> channels;
        int  numSamples       = 0;
        int  reportedChannels = 0;
        bool reportedOnly     = false;
    };

    //=========================================================================
    /** juce::AbstractFifo, to its documented contract.

        Transcribed from the behaviour in juce_AbstractFifo.cpp 9.0.3 rather
        than invented: it holds at most bufferSize - 1 items, a write or read
        that crosses the end of the buffer comes back as two blocks, and
        setTotalSize resets the positions. Those three are exactly what the
        header under test has to cope with. */
    class AbstractFifo
    {
    public:
        explicit AbstractFifo (int size) noexcept : bufferSize (size) {}

        int getTotalSize() const noexcept { return bufferSize; }

        int getNumReady() const noexcept
        {
            const int vs = validStart.load(), ve = validEnd.load();
            return ve >= vs ? (ve - vs) : (bufferSize - (vs - ve));
        }

        int getFreeSpace() const noexcept { return bufferSize - getNumReady() - 1; }

        void reset() noexcept { validEnd.store (0); validStart.store (0); }

        void setTotalSize (int newSize) noexcept { reset(); bufferSize = newSize; }

        void prepareToWrite (int numToWrite, int& startIndex1, int& blockSize1,
                             int& startIndex2, int& blockSize2) const noexcept
        {
            const int vs = validStart.load(), ve = validEnd.load();
            const int freeSpace = ve >= vs ? (bufferSize - (ve - vs)) : (vs - ve);
            numToWrite = jmin (numToWrite, freeSpace - 1);

            if (numToWrite <= 0)
            {
                startIndex1 = startIndex2 = blockSize1 = blockSize2 = 0;
            }
            else
            {
                startIndex1 = ve;
                startIndex2 = 0;
                blockSize1  = jmin (bufferSize - ve, numToWrite);
                numToWrite -= blockSize1;
                blockSize2  = numToWrite <= 0 ? 0 : jmin (numToWrite, vs);
            }
        }

        void finishedWrite (int numWritten) noexcept
        {
            int newEnd = validEnd.load() + numWritten;
            if (newEnd >= bufferSize) newEnd -= bufferSize;
            validEnd.store (newEnd);
        }

        void prepareToRead (int numWanted, int& startIndex1, int& blockSize1,
                            int& startIndex2, int& blockSize2) const noexcept
        {
            const int vs = validStart.load(), ve = validEnd.load();
            const int numReady = ve >= vs ? (ve - vs) : (bufferSize - (vs - ve));
            numWanted = jmin (numWanted, numReady);

            if (numWanted <= 0)
            {
                startIndex1 = startIndex2 = blockSize1 = blockSize2 = 0;
            }
            else
            {
                startIndex1 = vs;
                startIndex2 = 0;
                blockSize1  = jmin (bufferSize - vs, numWanted);
                numWanted  -= blockSize1;
                blockSize2  = numWanted <= 0 ? 0 : jmin (numWanted, ve);
            }
        }

        void finishedRead (int numRead) noexcept
        {
            int newStart = validStart.load() + numRead;
            if (newStart >= bufferSize) newStart -= bufferSize;
            validStart.store (newStart);
        }

        template <bool isWrite>
        class Scoped
        {
        public:
            Scoped (AbstractFifo& f, int num) : fifo (&f)
            {
                if (isWrite) f.prepareToWrite (num, startIndex1, blockSize1, startIndex2, blockSize2);
                else         f.prepareToRead  (num, startIndex1, blockSize1, startIndex2, blockSize2);
            }

            Scoped (const Scoped&) = delete;
            Scoped& operator= (const Scoped&) = delete;

            ~Scoped()
            {
                if (fifo == nullptr)
                    return;

                if (isWrite) fifo->finishedWrite (blockSize1 + blockSize2);
                else         fifo->finishedRead  (blockSize1 + blockSize2);
            }

            int startIndex1 = 0, blockSize1 = 0, startIndex2 = 0, blockSize2 = 0;

        private:
            AbstractFifo* fifo = nullptr;
        };

        Scoped<true>  write (int num) { return Scoped<true>  (*this, num); }
        Scoped<false> read  (int num) { return Scoped<false> (*this, num); }

    private:
        int bufferSize;
        std::atomic<int> validStart { 0 }, validEnd { 0 };
    };

    //=========================================================================
    /** Recursive, because end() drains under its own lock and drain takes the
        same one. juce::CriticalSection is recursive too. */
    class CriticalSection
    {
    public:
        void enter() const { mutex.lock(); }
        void exit()  const { mutex.unlock(); }
    private:
        mutable std::recursive_mutex mutex;
    };

    class ScopedLock
    {
    public:
        explicit ScopedLock (const CriticalSection& l) : lock (l) { lock.enter(); }
        ~ScopedLock() { lock.exit(); }
        ScopedLock (const ScopedLock&) = delete;
    private:
        const CriticalSection& lock;
    };

    //=========================================================================
    /** A real second thread, as in the application, but with its poll under
        the test's control.

        Recorder's writer thread is `drain(); wait (15);` round a loop, so
        `wait` is the only place a test can get between two drains. It counts
        the drain that has just finished and then blocks until the test lets
        another through, which is what makes a mid capture drain, and so a
        ring that has wrapped, reproducible rather than a sleep that usually
        works.

        Recorder inherits Thread privately, so the gate is a free object
        rather than a method. One recorder runs at a time in this file. */
    struct DrainGate
    {
        std::mutex mutex;
        std::condition_variable cv;
        long long completed = 0;    // drains finished
        long long permits   = 0;    // drains the test has allowed

        void reset()
        {
            const std::lock_guard<std::mutex> sl (mutex);
            completed = 0;
            permits   = 0;
        }

        /** Lets drains run until one has provably started after this call,
            and so after everything pushed before it. Two completions are
            required for that: the first may have been under way already. */
        void pump()
        {
            std::unique_lock<std::mutex> sl (mutex);
            const long long target = completed + 2;
            permits += 2;
            cv.notify_all();
            cv.wait (sl, [&] { return completed >= target || released; });
        }

        void release()
        {
            const std::lock_guard<std::mutex> sl (mutex);
            released = true;
            cv.notify_all();
        }

        void arm()
        {
            const std::lock_guard<std::mutex> sl (mutex);
            released = false;
        }

        bool released = false;
    };

    inline DrainGate& drainGate() { static DrainGate g; return g; }

    class Thread
    {
    public:
        explicit Thread (const char*) {}

        virtual ~Thread() { stopThread (0); }

        virtual void run() = 0;

        /** The real one takes startStopLock, returns false if the thread is
            already running, and starts nothing. begin() can be called twice,
            so that difference is not academic. */
        bool startThread()
        {
            if (worker.joinable() && ! exitFlag.load())
                return false;

            stopThread (0);
            drainGate().reset();
            drainGate().arm();
            exitFlag.store (false);
            worker = std::thread ([this] { run(); });
            return true;
        }

        bool stopThread (int)
        {
            exitFlag.store (true);
            drainGate().release();

            if (worker.joinable())
                worker.join();

            return true;
        }

        bool threadShouldExit() const { return exitFlag.load(); }

        /** Counts the drain that has just completed, then holds until the
            test allows another or the thread is stopped. */
        bool wait (int) const
        {
            auto& g = drainGate();
            std::unique_lock<std::mutex> sl (g.mutex);
            ++g.completed;
            g.cv.notify_all();
            g.cv.wait (sl, [&] { return g.permits > 0 || g.released || exitFlag.load(); });

            if (g.permits > 0)
                --g.permits;

            return true;
        }

    private:
        std::thread worker;
        std::atomic<bool> exitFlag { true };
    };

    //=========================================================================
    // A filesystem in memory, so the bytes the writer emits can be read back.

    struct Result
    {
        bool okFlag = true;
        static Result ok() { return { true }; }
        static Result fail() { return { false }; }
        bool wasOk()  const { return okFlag; }
        bool failed() const { return ! okFlag; }
    };

    struct FakeDisk
    {
        std::map<std::string, std::vector<uint8>> files;
        bool deleteShouldFail = false;
        bool openShouldFail   = false;
        bool flushShouldFail  = false;
        long long writeLimit  = -1;    // total bytes accepted per stream, -1 for no limit

        void reset()
        {
            files.clear();
            deleteShouldFail = false;
            openShouldFail   = false;
            flushShouldFail  = false;
            writeLimit       = -1;
        }
    };

    inline FakeDisk& disk() { static FakeDisk d; return d; }

    class File
    {
    public:
        File() = default;
        explicit File (std::string p) : path (std::move (p)) {}

        File getParentDirectory() const
        {
            const auto cut = path.find_last_of ('/');
            return File (cut == std::string::npos ? std::string() : path.substr (0, cut));
        }

        Result createDirectory() const { return Result::ok(); }

        bool existsAsFile() const { return disk().files.count (path) != 0; }

        bool deleteFile() const
        {
            if (disk().deleteShouldFail)
                return false;

            disk().files.erase (path);
            return true;
        }

        std::string path;
    };

    /** Writes into the fake disk, with JUCE's own reporting behaviour:

        - opening a file that already exists seeks to its end, so a write
          lands AFTER what is already there rather than replacing it, exactly
          as the posix openHandle does
        - a short write returns false and leaves the status untouched, which
          is the full disk case and the reason a caller cannot ask the status
          alone */
    class FileOutputStream
    {
    public:
        explicit FileOutputStream (const File& f) : file (f)
        {
            if (disk().openShouldFail)
            {
                status = Result::fail();
                return;
            }

            // An existing file is appended to, not replaced.
            bytes = disk().files.count (file.path) != 0 ? disk().files[file.path]
                                                        : std::vector<uint8>();
            accepted = 0;
            open = true;
        }

        ~FileOutputStream() { flush(); }

        bool failedToOpen() const { return status.failed(); }
        const Result& getStatus() const { return status; }

        bool write (const void* src, size_t numBytes)
        {
            if (! open)
                return false;

            const auto* p = static_cast<const uint8*> (src);
            size_t room = numBytes;

            if (disk().writeLimit >= 0)
            {
                const long long left = disk().writeLimit - accepted;
                room = left <= 0 ? 0 : jmin ((size_t) left, numBytes);
            }

            bytes.insert (bytes.end(), p, p + room);
            accepted += (long long) room;
            flush();

            return room == numBytes;    // status deliberately untouched
        }

        bool writeInt (int value)
        {
            const uint32_t v = (uint32_t) value;
            const uint8 out[4] { (uint8) (v & 0xff), (uint8) ((v >> 8) & 0xff),
                                 (uint8) ((v >> 16) & 0xff), (uint8) ((v >> 24) & 0xff) };
            return write (out, 4);
        }

        bool writeShort (short value)
        {
            const uint16_t v = (uint16_t) value;
            const uint8 out[2] { (uint8) (v & 0xff), (uint8) ((v >> 8) & 0xff) };
            return write (out, 2);
        }

        /** The real stream buffers small writes and pushes them out here, and
            a native write that fails at that point sets the status and
            reports nothing to anybody: flush returns void. So this is the one
            failure the per write checks cannot see, and the only thing that
            can notice it is the status. */
        void flush()
        {
            if (! open)
                return;

            if (disk().flushShouldFail)
            {
                status = Result::fail();
                return;
            }

            disk().files[file.path] = bytes;
        }

    private:
        File file;
        Result status = Result::ok();
        std::vector<uint8> bytes;
        long long accepted = 0;
        bool open = false;
    };
}

#include "Recorder.h"
#include "CompModel.h"   // kMaxCompTakes, which is what a take folder can hold

//=============================================================================
// --- helpers ---------------------------------------------------------------

static std::vector<juce::uint8>& fileBytes (const std::string& path)
{
    return juce::disk().files[path];
}

static uint32_t u32At (const std::vector<juce::uint8>& b, size_t at)
{
    return (uint32_t) b[at] | ((uint32_t) b[at + 1] << 8)
         | ((uint32_t) b[at + 2] << 16) | ((uint32_t) b[at + 3] << 24);
}

static uint16_t u16At (const std::vector<juce::uint8>& b, size_t at)
{
    return (uint16_t) ((uint32_t) b[at] | ((uint32_t) b[at + 1] << 8));
}

/** A 24 bit little endian two's complement sample, sign extended. */
static int int24At (const std::vector<juce::uint8>& b, size_t at)
{
    const uint32_t raw = (uint32_t) b[at] | ((uint32_t) b[at + 1] << 8)
                       | ((uint32_t) b[at + 2] << 16);
    return (raw & 0x800000u) != 0 ? (int) (raw | 0xff000000u) : (int) raw;
}

static bool fourccAt (const std::vector<juce::uint8>& b, size_t at, const char* tag)
{
    return b.size() >= at + 4 && std::memcmp (b.data() + at, tag, 4) == 0;
}

/** A sample value that is distinct for every frame and channel, so a block
    that arrives out of order, offset by one, or with one channel copied over
    the other cannot read as correct. */
static float stamp (int frame, int channel)
{
    return (float) (frame % 10000) * (channel == 0 ? 1.0e-4f : -1.0e-4f)
         + (channel == 0 ? 0.0f : 0.5f);
}

static const std::string kTakePath = "/Recordings/take.wav";
static juce::File takeFile() { return juce::File (kTakePath); }

//=============================================================================
// --- the capture -----------------------------------------------------------

/** Everything pushed comes back out, in order, with nothing lost, and the
    beat the capture started on is the first block's. */
static void testRoundTrip()
{
    std::printf ("Round trip, nothing drained mid capture\n");

    Recorder r;
    r.prepare (1000.0);           // a ring of four thousand frames
    r.setCaptureOffset (0, 0.0);
    r.begin (2);

    const int block = 128, blocks = 20;
    std::vector<float> l ((size_t) block), rr ((size_t) block);

    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < block; ++i)
        {
            l[(size_t) i]  = stamp (b * block + i, 0);
            rr[(size_t) i] = stamp (b * block + i, 1);
        }

        r.push (l.data(), rr.data(), block, b == 0 ? 4.0 : 0.0);
    }

    const auto takes = r.end();

    check (takes.size() == 1, "one take for a capture that did not loop");
    if (takes.empty()) return;

    const auto& t = takes.front();
    check (t.audio.getNumSamples() == block * blocks, "every frame pushed is kept");
    check (t.droppedFrames == 0, "nothing dropped when the ring is big enough");
    check (std::abs (t.startBeat - 4.0) < 1.0e-9, "the take starts on the first block's beat");

    bool ordered = true;
    for (int i = 0; i < t.audio.getNumSamples(); ++i)
    {
        if (std::abs (t.audio.getSample (0, i) - stamp (i, 0)) > 1.0e-7f
            || std::abs (t.audio.getSample (1, i) - stamp (i, 1)) > 1.0e-7f)
        {
            ordered = false;
            break;
        }
    }

    check (ordered, "the samples come back in the order they were pushed");
}

/** The ring is smaller than the capture, so the write and the read both come
    back in two parts. That is where a capture gets scrambled: the second part
    of a write reads from an offset into the source block, and the second part
    of a read appends after the first. */
static void testRingWrap()
{
    std::printf ("Round trip across a ring that wraps\n");

    Recorder r;
    r.prepare (1000.0);           // four thousand frames
    r.setCaptureOffset (0, 0.0);
    r.begin (2);

    // Deliberately not a divisor of the ring size, so the wrap lands inside a
    // block rather than on its edge.
    const int block = 300, blocks = 40;      // twelve thousand frames through a ring of four
    std::vector<float> l ((size_t) block), rr ((size_t) block);

    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < block; ++i)
        {
            l[(size_t) i]  = stamp (b * block + i, 0);
            rr[(size_t) i] = stamp (b * block + i, 1);
        }

        r.push (l.data(), rr.data(), block, b == 0 ? 0.0 : 0.0);
        juce::drainGate().pump();
    }

    const auto takes = r.end();

    check (takes.size() == 1, "one take");
    if (takes.empty()) return;

    const auto& t = takes.front();

    // If the writer thread had not kept up, this is where it would show, and
    // the order check below would be measuring a shorter take rather than a
    // scrambled one. So assert it rather than assume it.
    check (t.droppedFrames == 0, "the ring wrapped rather than overran");
    check (t.audio.getNumSamples() == block * blocks, "every frame survives the wrap");

    int firstWrong = -1;
    for (int i = 0; i < t.audio.getNumSamples(); ++i)
    {
        if (std::abs (t.audio.getSample (0, i) - stamp (i, 0)) > 1.0e-7f
            || std::abs (t.audio.getSample (1, i) - stamp (i, 1)) > 1.0e-7f)
        {
            firstWrong = i;
            break;
        }
    }

    if (firstWrong >= 0)
        std::printf ("  first wrong frame %d of %d\n", firstWrong, t.audio.getNumSamples());

    check (firstWrong < 0, "the samples are in order across every wrap of the ring");
}

/** One instrument is one channel, and a pair is two.

    CLAUDE.md's rule is that a mono source is centred rather than pinned to one
    speaker, and for a long time this header did that by writing the same
    samples down both sides of a stereo take. That centred it and wrote the
    performance twice. Centring is the reader's job now: a one channel sample
    is read into both legs by `std::min (1, channels - 1)` in both mixing
    loops, so the take is one channel and is still centred.

    So the property here is the channel count of the take against the count
    the capture was begun with, and the samples in it against what was pushed.
    Both halves matter: a take with the right number of channels and the wrong
    samples in them is the sort of fault this project keeps meeting. */
static void testCaptureChannelCount()
{
    std::printf ("One instrument is one channel, a pair is two\n");

    const int block = 64;
    std::vector<float> l ((size_t) block), rr ((size_t) block);
    for (int i = 0; i < block; ++i) { l[(size_t) i] = stamp (i, 0); rr[(size_t) i] = stamp (i, 1); }

    {
        Recorder r;
        r.prepare (1000.0);
        r.setCaptureOffset (0, 0.0);
        r.begin (1);
        r.push (l.data(), nullptr, block, 0.0);
        const auto takes = r.end();

        check (takes.size() == 1, "a mono push makes a take");
        if (! takes.empty())
        {
            const auto& t = takes.front();

            check (t.audio.getNumChannels() == 1, "one instrument is one channel");
            check (t.audio.getNumSamples() == block, "and every frame of it");

            bool right = t.audio.getNumSamples() == block;
            for (int i = 0; i < t.audio.getNumSamples() && right; ++i)
                right = std::abs (t.audio.getSample (0, i) - stamp (i, 0)) < 1.0e-7f;

            check (right, "holding the samples that were pushed, in order");
        }
    }

    // The same source, captured as stereo because that is what the strip was
    // set to when record was pressed. Both sides, the same in each, which is
    // what every take in this studio used to be and is now only what a capture
    // whose input changed under it gets.
    {
        Recorder r;
        r.prepare (1000.0);
        r.setCaptureOffset (0, 0.0);
        r.begin (2);
        r.push (l.data(), nullptr, block, 0.0);
        const auto takes = r.end();

        check (takes.size() == 1, "a stereo capture of one channel makes a take");
        if (! takes.empty())
        {
            const auto& t = takes.front();
            check (t.audio.getNumChannels() == 2, "a stereo capture stays two channels");

            bool centred = t.audio.getNumSamples() == block;
            for (int i = 0; i < t.audio.getNumSamples() && centred; ++i)
                centred = std::abs (t.audio.getSample (0, i) - t.audio.getSample (1, i)) < 1.0e-9f
                       && std::abs (t.audio.getSample (0, i) - stamp (i, 0)) < 1.0e-7f;

            check (centred, "given one channel it writes it to both sides, the same in each");
        }
    }

    // The latch, from both directions. The engine resolves a strip's input on
    // every block, so what `push` is handed can change in the middle of a
    // performance; what it cannot do is change the shape of the file.
    {
        Recorder r;
        r.prepare (1000.0);
        r.setCaptureOffset (0, 0.0);
        r.begin (1);
        r.push (l.data(), nullptr, block, 0.0);
        r.push (l.data(), rr.data(), block, 0.0);      // the input became a pair
        const auto takes = r.end();

        check (takes.size() == 1, "a mono capture whose input changed makes a take");
        if (! takes.empty())
        {
            const auto& t = takes.front();
            check (t.audio.getNumChannels() == 1,
                   "a mono capture handed a pair part way through stays one channel");
            check (t.audio.getNumSamples() == 2 * block,
                   "and keeps every frame of both blocks");

            bool left = true;
            for (int i = 0; i < block && left; ++i)
                left = std::abs (t.audio.getSample (0, block + i) - stamp (i, 0)) < 1.0e-7f;

            check (left, "hearing the left of the pair rather than a mix of it");
        }
    }

    {
        Recorder r;
        r.prepare (1000.0);
        r.setCaptureOffset (0, 0.0);
        r.begin (2);
        r.push (l.data(), rr.data(), block, 0.0);
        r.push (l.data(), nullptr, block, 0.0);        // the input became one socket
        const auto takes = r.end();

        check (takes.size() == 1, "a stereo capture whose input changed makes a take");
        if (! takes.empty())
        {
            const auto& t = takes.front();
            check (t.audio.getNumChannels() == 2,
                   "a stereo capture handed one channel part way through stays two");
            check (t.audio.getNumSamples() == 2 * block, "and keeps every frame");
        }
    }

    // A mono capture long enough to wrap the ring and long enough to need the
    // writer thread. This is the shape the change could most easily have
    // shipped broken: the length of a take used to be bounded by the shorter
    // of the two channel vectors, and a mono capture never fills the second,
    // so that bound would make every take empty. A recording that ran
    // perfectly and produced nothing, on what is now the common path.
    {
        const int rate = 1000;
        Recorder r;
        r.prepare ((double) rate);                      // four thousand frames of ring
        r.setCaptureOffset (0, 0.0);
        r.begin (1);

        const int blockSize = 700;
        const int blocks    = 9;                        // 6300 frames through a 4000 ring
        std::vector<float> wide ((size_t) blockSize);
        int pushed = 0;

        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < blockSize; ++i)
                wide[(size_t) i] = stamp (pushed + i, 0);

            r.push (wide.data(), nullptr, blockSize, 0.0);
            pushed += blockSize;
            juce::drainGate().pump();
        }

        const auto takes = r.end();

        check (takes.size() == 1, "a long mono capture makes one take");
        if (! takes.empty())
        {
            const auto& t = takes.front();
            check (t.audio.getNumChannels() == 1, "of one channel");
            check (t.audio.getNumSamples() == pushed,
                   "holding every frame that was pushed rather than none of them");

            int wrong = -1;
            for (int i = 0; i < t.audio.getNumSamples() && wrong < 0; ++i)
                if (std::abs (t.audio.getSample (0, i) - stamp (i, 0)) > 1.0e-7f)
                    wrong = i;

            check (wrong < 0, "in order, across every wrap of the ring");
        }
    }

    {
        Recorder r;
        r.prepare (1000.0);
        r.setCaptureOffset (0, 0.0);
        r.begin (2);
        r.push (l.data(), rr.data(), block, 0.0);
        const auto takes = r.end();

        check (takes.size() == 1, "a stereo push makes a take");
        if (! takes.empty())
        {
            const auto& t = takes.front();
            bool apart = true;
            for (int i = 0; i < t.audio.getNumSamples() && apart; ++i)
                apart = std::abs (t.audio.getSample (1, i) - stamp (i, 1)) < 1.0e-7f;

            check (apart, "a stereo source keeps its two sides");
        }
    }
}

/** The ring is two channels wide whatever this recorder last captured.

    Found by an audit, which sized the ring from the latch instead of from the
    constant and watched the whole of this file pass. It is not a no-op, and
    the sequence that breaks it is two clicks and a take:

        record a guitar on a mono input, so the latch is left at one
        change the buffer size in Preferences, which restarts the device and
            calls prepare on every recorder
        arm a stereo pair and record

    The first push of that second performance copies into a channel the ring
    has not got, on the audio thread, which in a release build is a memcpy to
    the null terminator JUCE keeps past the last channel pointer.

    Nothing else here could see it: every other test builds a fresh recorder
    and calls prepare once, while the latch is still at its default of two, and
    the one test that calls prepare twice only ever captures stereo. So the
    property is asserted directly, in the order that breaks it, and both takes
    are checked rather than only the second: a ring that is too narrow for the
    second take is the fault, and a ring that was somehow too narrow for the
    first would be the same fault a take earlier. */
static void testTheRingSurvivesAChangeOfSource()
{
    std::printf ("A mono take, a device restart, then a stereo one\n");

    const int block = 64;
    std::vector<float> l ((size_t) block), rr ((size_t) block);
    for (int i = 0; i < block; ++i) { l[(size_t) i] = stamp (i, 0); rr[(size_t) i] = stamp (i, 1); }

    Recorder r;

    // One mono take, which leaves the latch at one.
    r.prepare (1000.0);
    r.setCaptureOffset (0, 0.0);
    r.begin (1);
    r.push (l.data(), nullptr, block, 0.0);
    const auto first = r.end();

    check (first.size() == 1, "the mono take arrives");
    if (! first.empty())
        check (first.front().audio.getNumChannels() == 1, "and is one channel");

    // The device restart. prepare is what a recorder gets here, and it must
    // not take the latch as the shape of what comes next.
    r.prepare (1000.0);

    // Then a stereo pair on the same recorder.
    r.setCaptureOffset (0, 0.0);
    r.begin (2);
    r.push (l.data(), rr.data(), block, 0.0);
    const auto second = r.end();

    check (second.size() == 1, "the stereo take that follows it arrives");
    if (! second.empty())
    {
        const auto& t = second.front();
        check (t.audio.getNumChannels() == 2, "and is two channels");
        check (t.audio.getNumSamples() == block, "of the whole block");

        bool apart = t.audio.getNumChannels() == 2;
        for (int i = 0; i < t.audio.getNumSamples() && apart; ++i)
            apart = std::abs (t.audio.getSample (0, i) - stamp (i, 0)) < 1.0e-7f
                 && std::abs (t.audio.getSample (1, i) - stamp (i, 1)) < 1.0e-7f;

        check (apart, "with both sides of the pair in it, each its own samples");
    }

    // And the other way round, since a restart can fall either side of a
    // change of source and the ring is asked for the same width both times.
    Recorder s;
    s.prepare (1000.0);
    s.setCaptureOffset (0, 0.0);
    s.begin (2);
    s.push (l.data(), rr.data(), block, 0.0);
    const auto stereoFirst = s.end();

    s.prepare (1000.0);
    s.setCaptureOffset (0, 0.0);
    s.begin (1);
    s.push (l.data(), nullptr, block, 0.0);
    const auto monoSecond = s.end();

    check (stereoFirst.size() == 1 && monoSecond.size() == 1,
           "a stereo take and then a mono one both arrive");

    if (! monoSecond.empty())
    {
        check (monoSecond.front().audio.getNumChannels() == 1,
               "and the mono one is still one channel after a stereo capture");

        bool right = monoSecond.front().audio.getNumSamples() == block;
        for (int i = 0; i < monoSecond.front().audio.getNumSamples() && right; ++i)
            right = std::abs (monoSecond.front().audio.getSample (0, i) - stamp (i, 0)) < 1.0e-7f;

        check (right, "holding its own samples rather than the pair's");
    }
}

/** A mono capture splits into loop passes exactly as a stereo one does.

    The split is RecordAlign's arithmetic and has its own test, so what is
    asserted here is that the channel count does not reach it: the same pushes
    with the same wraps have to produce the same passes, of the same lengths,
    whichever shape the take is. A split that moved with the channel count
    would put the joins of a looped vocal in different places depending on
    whether the singer was recorded through one socket or two. */
static void testLoopPassesDoNotDependOnTheChannelCount()
{
    std::printf ("Loop passes are the same shape in mono and in stereo\n");

    const int block = 120;
    std::vector<float> l ((size_t) block), rr ((size_t) block);
    for (int i = 0; i < block; ++i) { l[(size_t) i] = stamp (i, 0); rr[(size_t) i] = stamp (i, 1); }

    auto capture = [&] (int channels)
    {
        Recorder r;
        r.prepare (1000.0);
        r.setCaptureOffset (7, 0.001);
        r.begin (channels);

        const Recorder::LoopWrap wraps[] { { 40, 0.0 }, { 90, 0.0 } };
        r.push (l.data(), channels == 2 ? rr.data() : nullptr, block, 0.0, wraps, 2);

        return r.end();
    };

    const auto mono   = capture (1);
    const auto stereo = capture (2);

    check (mono.size() == stereo.size(), "the same number of passes either way");
    check (mono.size() == 3, "and it is the three a pair of wraps makes");

    for (size_t i = 0; i < mono.size() && i < stereo.size(); ++i)
    {
        check (mono[i].audio.getNumChannels() == 1, "every mono pass is one channel");
        check (stereo[i].audio.getNumChannels() == 2, "every stereo pass is two");
        check (mono[i].audio.getNumSamples() == stereo[i].audio.getNumSamples(),
               "the passes are the same length either way");
        check (std::abs (mono[i].startBeat - stereo[i].startBeat) < 1.0e-12,
               "and start at the same beat");
        check (mono[i].preRollFrames == stereo[i].preRollFrames,
               "with the same pre-roll in front of them");

        const int n = std::min (mono[i].audio.getNumSamples(), stereo[i].audio.getNumSamples());
        bool same = true;
        for (int k = 0; k < n && same; ++k)
            same = std::abs (mono[i].audio.getSample (0, k) - stereo[i].audio.getSample (0, k)) < 1.0e-9f;

        check (same, "holding the same samples in the channel they share");
    }
}

/** The dropped count is the only report that a take is short, so every route
    that can shorten one has to reach it. */
static void testShorteningIsReported()
{
    std::printf ("Every way of shortening a take is counted\n");

    // 1. The ring overruns. One push larger than the ring, so the outcome
    //    does not depend on whether the writer thread has run.
    {
        Recorder r;
        r.prepare (1000.0);                // four thousand frames
        r.setCaptureOffset (0, 0.0);
        r.begin (2);

        const int block = 9000;
        std::vector<float> l ((size_t) block, 0.25f);
        r.push (l.data(), l.data(), block, 0.0);

        const auto takes = r.end();
        check (! takes.empty(), "an overrun still produces a take");

        if (! takes.empty())
        {
            const int kept = takes.front().audio.getNumSamples();
            check (kept > 0 && kept < block, "an overrun keeps what fitted");
            check (takes.front().droppedFrames == block - kept,
                   "the overrun reports exactly what it could not take");
        }
    }

    // 2. The block cannot be read at all. The engine pads with silence where
    //    it can, but the null is reachable: the input tap checks indices
    //    against the device's channel count and not the pointer, and the
    //    guard in front of the padding gives up when a block is larger than
    //    the silence buffer. A take that is a block short with nothing said
    //    is the fault CLAUDE.md names, so this has to be counted.
    {
        Recorder r;
        r.prepare (1000.0);
        r.setCaptureOffset (0, 0.0);
        r.begin (2);

        const int block = 128;
        std::vector<float> l ((size_t) block, 0.5f);

        r.push (l.data(), l.data(), block, 0.0);
        r.push (nullptr, nullptr, block, 0.0);        // the block that could not be read
        r.push (l.data(), l.data(), block, 0.0);

        const auto takes = r.end();
        check (! takes.empty(), "a capture with an unreadable block still produces a take");

        if (! takes.empty())
        {
            check (takes.front().audio.getNumSamples() == 2 * block,
                   "the unreadable block is not in the take");
            check (takes.front().droppedFrames == block,
                   "a block that could not be read is reported, not silently skipped");
        }
    }

    // 3. Pushing while nothing is recording is not a shortened take, so it
    //    must not be counted as one.
    {
        Recorder r;
        r.prepare (1000.0);
        r.setCaptureOffset (0, 0.0);

        const int block = 128;
        std::vector<float> l ((size_t) block, 0.5f);
        r.push (l.data(), l.data(), block, 0.0);
        r.push (nullptr, nullptr, block, 0.0);

        r.begin (2);
        r.push (l.data(), l.data(), block, 0.0);
        const auto takes = r.end();

        check (takes.size() == 1 && takes.front().audio.getNumSamples() == block,
               "only what was pushed while recording is in the take");
        check (! takes.empty() && takes.front().droppedFrames == 0,
               "a push before the take began is not reported as a loss");
    }
}

/** The device being restarted mid take: a buffer size change in Preferences,
    or a rate change. prepare() resizes the ring, and resizing a fifo resets
    its positions, so anything the writer thread had not yet taken is at
    stake. What must not happen is audio disappearing with nothing said and
    the later loop joins moving, because a wrap is stamped against the frames
    that were accepted and the slicing counts the frames that arrived. */
static void testDeviceRestartMidTake()
{
    std::printf ("The device restarted part way through a take\n");

    Recorder r;
    r.prepare (1000.0);
    r.setCaptureOffset (0, 0.0);
    r.begin (2);

    const int block = 128;
    std::vector<float> l ((size_t) block), rr ((size_t) block);

    auto pushBlock = [&] (int b)
    {
        for (int i = 0; i < block; ++i)
        {
            l[(size_t) i]  = stamp (b * block + i, 0);
            rr[(size_t) i] = stamp (b * block + i, 1);
        }

        r.push (l.data(), rr.data(), block, b == 0 ? 0.0 : 0.0);
    };

    for (int b = 0; b < 4; ++b)
        pushBlock (b);

    // The device restarts here. The writer thread has not been let through,
    // so all four blocks are still in the ring.
    r.prepare (1000.0);

    for (int b = 4; b < 8; ++b)
        pushBlock (b);

    const auto takes = r.end();

    check (takes.size() == 1, "one take across the restart");
    if (takes.empty()) return;

    const auto& t = takes.front();

    check (t.audio.getNumSamples() + t.droppedFrames == 8 * block,
           "a restart does not lose frames without reporting them");

    if (t.audio.getNumSamples() == 8 * block)
    {
        bool ordered = true;
        for (int i = 0; i < t.audio.getNumSamples() && ordered; ++i)
            ordered = std::abs (t.audio.getSample (0, i) - stamp (i, 0)) < 1.0e-7f;

        check (ordered, "and the capture is still in order across it");
    }
}

/** A loop recording is one capture cut into passes at the points the audio
    thread noted. */
static void testLoopPasses()
{
    std::printf ("Loop passes\n");

    Recorder r;
    r.prepare (1000.0);
    r.setCaptureOffset (0, 0.0);
    r.begin (2);

    const int block = 100;
    std::vector<float> l ((size_t) block, 0.1f);

    // Three passes: wraps 100 frames and 250 frames into the capture.
    r.push (l.data(), l.data(), block, 0.0);

    Recorder::LoopWrap w1 { 0, 8.0 };
    r.push (l.data(), l.data(), block, 1.0, &w1, 1);     // wrap at frame 100

    Recorder::LoopWrap w2 { 50, 16.0 };
    r.push (l.data(), l.data(), block, 2.0, &w2, 1);     // wrap at frame 250

    r.push (l.data(), l.data(), block, 3.0);

    check (r.passCount() == 2, "two wraps were noted");

    const auto takes = r.end();

    check (takes.size() == 3, "two wraps make three passes");
    if (takes.size() != 3) return;

    check (takes[0].audio.getNumSamples() == 100, "the first pass ends at the first wrap");
    check (takes[1].audio.getNumSamples() == 150, "the second runs between the wraps");
    check (takes[2].audio.getNumSamples() == 150, "the third runs to the end of the capture");

    check (std::abs (takes[1].startBeat - 8.0) < 1.0e-9, "a pass starts on the beat it wrapped to");
    check (std::abs (takes[2].startBeat - 16.0) < 1.0e-9, "and so does the next");

    int total = 0;
    for (const auto& t : takes)
        total += t.audio.getNumSamples();

    check (total == 400, "the passes between them hold the whole capture");
}

/** A wrap offset beyond the block, which is what an overrun leaves behind,
    must not place a join past the audio that was kept. */
static void testWrapOffsetIsClamped()
{
    std::printf ("A wrap offset past the end of what was kept\n");

    Recorder r;
    r.prepare (1000.0);
    r.setCaptureOffset (0, 0.0);
    r.begin (2);

    const int block = 100;
    std::vector<float> l ((size_t) block, 0.1f);

    Recorder::LoopWrap w { 100000, 4.0 };      // far beyond the block
    r.push (l.data(), l.data(), block, 0.0, &w, 1);
    r.push (l.data(), l.data(), block, 1.0);

    const auto takes = r.end();

    int total = 0;
    for (const auto& t : takes)
    {
        check (t.audio.getNumSamples() > 0, "no pass is empty");
        total += t.audio.getNumSamples();
    }

    check (total <= 2 * block, "no pass reaches past the capture");
}

/** The recorder must not be able to produce more passes than a project can
    store. CompModel caps a take folder at kMaxCompTakes, and ProjectIO stops
    loading there, so a folder built with one more take loses it on the next
    open and the comp span that pointed at it resolves to a different
    performance. */
static void testPassCountFitsATakeFolder()
{
    std::printf ("No more passes than a take folder holds\n");

    Recorder r;
    r.prepare (48000.0);
    r.setCaptureOffset (0, 0.0);
    r.begin (2);

    const int block = 8;
    std::vector<float> l ((size_t) block, 0.1f);

    // The first block carries no wrap, so the pass before the first wrap has
    // audio in it and is kept. Without that the first pass is empty and is
    // dropped, which hides exactly the off by one this is asking about.
    r.push (l.data(), l.data(), block, 0.0);

    // Then one wrap per block, for more blocks than the cap, drained as it
    // goes so the ring never overruns.
    const int blocks = Recorder::maxPasses + 50;

    for (int b = 0; b < blocks; ++b)
    {
        Recorder::LoopWrap w { 0, (double) (b + 1) * 4.0 };
        r.push (l.data(), l.data(), block, (double) (b + 1) * 4.0, &w, 1);

        if ((b % 64) == 0)
            juce::drainGate().pump();
    }

    check (r.passCount() == Recorder::maxPasses, "the wrap list stops at its cap");

    const auto takes = r.end();

    check ((size_t) takes.size() <= kMaxCompTakes,
           "a capture cannot make more takes than a take folder can store");

    std::printf ("  %d wraps noted, %d takes produced, folder holds %d\n",
                 r.passCount(), (int) takes.size(), (int) kMaxCompTakes);
}

/** begin and end in the states they can actually be called in. */
static void testLifecycle()
{
    std::printf ("Beginning and ending\n");

    Recorder r;
    r.prepare (1000.0);
    r.setCaptureOffset (0, 0.0);

    check (! r.isActive(), "a recorder starts idle");
    check (r.end().empty(), "ending a recorder that never began gives nothing");

    r.begin (2);
    check (r.isActive(), "begin arms it");
    check (r.end().empty(), "a capture with nothing in it produces no take");
    check (! r.isActive(), "end disarms it");
    check (r.end().empty(), "ending twice gives nothing the second time");

    // A second take on the same recorder must not carry the first one's audio.
    const int block = 64;
    std::vector<float> a ((size_t) block, 0.75f), b ((size_t) block, -0.75f);

    r.begin (2);
    r.push (a.data(), a.data(), block, 0.0);
    const auto first = r.end();

    r.begin (2);
    r.push (b.data(), b.data(), block, 0.0);
    const auto second = r.end();

    check (first.size() == 1 && second.size() == 1, "two takes, one each");

    if (first.size() == 1 && second.size() == 1)
    {
        check (second.front().audio.getNumSamples() == block, "the second take is its own length");
        bool clean = true;
        for (int i = 0; i < second.front().audio.getNumSamples() && clean; ++i)
            clean = second.front().audio.getSample (0, i) < 0.0f;

        check (clean, "and holds none of the first take's audio");
    }
}

/** A loop join inside a block the ring could not take whole.

    The wrap offsets the audio thread hands over are offsets into the block,
    and what the recorder does with them is place them against the audio it
    actually kept. After an overrun those two differ, and the whole point of
    counting the accepted frames rather than the offered ones is that the join
    still lands on real audio: a join placed past the end of the capture is
    clamped to the end of it, which loses the boundary and merges two
    performances into one pass. */
static void testJoinAfterAnOverrun()
{
    std::printf ("A loop join in a block the ring overran\n");

    for (int wrapFrame : { 0, 4500 })
    {
        Recorder r;
        r.prepare (1000.0);           // a ring of four thousand, holding 3999
        r.setCaptureOffset (0, 0.0);
        r.begin (2);

        // One block the ring cannot take whole. The wrap is either at its
        // head, which is inside what was accepted, or past what was accepted
        // but still inside the block, which is what the clamp is for.
        const int big = 5000;
        std::vector<float> l ((size_t) big, 0.3f);

        if (wrapFrame == 0)
        {
            r.push (l.data(), l.data(), big, 0.0);
            juce::drainGate().pump();

            const int block = 100;
            Recorder::LoopWrap w { 0, 32.0 };
            r.push (l.data(), l.data(), block, 1.0, &w, 1);
            r.push (l.data(), l.data(), block, 2.0);
        }
        else
        {
            Recorder::LoopWrap w { wrapFrame, 32.0 };
            r.push (l.data(), l.data(), big, 0.0, &w, 1);
            juce::drainGate().pump();
            r.push (l.data(), l.data(), 200, 1.0);
        }

        const auto takes = r.end();

        check (takes.size() == 2, "the join survives the overrun as a join");

        if (takes.size() == 2)
        {
            check (takes[0].audio.getNumSamples() == 3999,
                   "and lands at the end of the audio that was kept");
            check (std::abs (takes[1].startBeat - 32.0) < 1.0e-9,
                   "with the second pass starting on the beat it wrapped to");
        }

        if (failures > 0)
        {
            std::printf ("  wrap frame %d\n", wrapFrame);
            return;
        }
    }
}

/** begin called twice without an end between, which is a public entry point
    and reachable from anything that arms a recorder that is already running.
    The second take must not open with whatever the first one left in the
    ring. */
static void testBeginTwiceWithoutEnding()
{
    std::printf ("Beginning again without ending\n");

    // Twice, because the first capture can be waiting in either of two
    // places and begin() has to deal with both: already drained into memory,
    // which is what its clear is for, and still sitting in the ring, which is
    // what its fifo reset is for. Either one alone covers for the other if
    // only one of the two cases is asked.
    for (bool drainedFirst : { true, false })
    {
        Recorder r;
        r.prepare (1000.0);
        r.setCaptureOffset (0, 0.0);

        const int block = 100;
        std::vector<float> first ((size_t) block, 0.8f), second ((size_t) block, -0.4f);

        r.begin (2);
        r.push (first.data(), first.data(), block, 0.0);

        if (drainedFirst)
            juce::drainGate().pump();

        r.begin (2);                                       // no end between
        r.push (second.data(), second.data(), block, 5.0);

        const auto takes = r.end();

        check (takes.size() == 1, "one take");
        if (takes.empty()) return;

        const auto& t = takes.front();

        check (t.audio.getNumSamples() == block, "only the second capture is in it");
        check (std::abs (t.startBeat - 5.0) < 1.0e-9, "and it starts where the second one did");

        bool clean = true;
        for (int i = 0; i < t.audio.getNumSamples() && clean; ++i)
            clean = t.audio.getSample (0, i) < 0.0f;

        check (clean, "with none of the first capture's audio");

        if (failures > 0)
        {
            std::printf ("  the first capture was %s\n",
                         drainedFirst ? "drained into memory" : "left in the ring");
            return;
        }
    }
}

/** The pre-roll is the audio in front of the record point, which exists so a
    trim set wrong is recoverable rather than an attack lost for good. It has
    to be reported, not just kept: a take whose pre-roll is declared as
    nothing has its clip start on the first captured frame instead, so the
    whole performance sits late by the round trip and the only way back is to
    know the number that is missing.

    The property is tied to the audio rather than to RecordAlign's arithmetic:
    the frame at the reported pre-roll is the one that was played at the
    record point, and this capture is stamped so that frame is identifiable. */
static void testPreRollIsReported()
{
    std::printf ("The pre-roll in front of the record point\n");

    const int offset = 500;

    Recorder r;
    r.prepare (1000.0);
    r.setCaptureOffset (offset, 0.001);
    r.begin (2);

    const int block = 100, blocks = 20;
    std::vector<float> l ((size_t) block);

    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < block; ++i)
            l[(size_t) i] = stamp (b * block + i, 0);

        r.push (l.data(), l.data(), block, b == 0 ? 6.0 : 0.0);
    }

    const auto takes = r.end();

    check (takes.size() == 1, "one take");
    if (takes.empty()) return;

    const auto& t = takes.front();

    check (t.preRollFrames == offset, "the pre-roll is the offset the take was moved by");
    check (std::abs (t.startBeat - 6.0) < 1.0e-9, "and the take still starts where it was punched");

    if (t.preRollFrames >= 0 && t.preRollFrames < t.audio.getNumSamples())
        check (std::abs (t.audio.getSample (0, t.preRollFrames) - stamp (offset, 0)) < 1.0e-7f,
               "the frame at the pre-roll is the one played at the record point");
}

/** A second take on the same recorder must carry nothing of the first: not its
    audio, not its dropped count, not the beat it started on, not how far
    through the capture it had got, and not its loop joins. The last two are
    the quiet ones, because a stale frame count puts the next take's joins in
    the wrong place and a stale wrap cuts it where nothing happened. */
static void testBeginResetsEverything()
{
    std::printf ("A second take carries nothing of the first\n");

    Recorder r;
    r.prepare (1000.0);
    r.setCaptureOffset (0, 0.0);

    // A first take that overruns its ring and has a join in it.
    {
        r.begin (2);
        const int big = 9000;
        std::vector<float> l ((size_t) big, 0.5f);
        Recorder::LoopWrap w { 50, 99.0 };
        r.push (l.data(), l.data(), big, 1.0, &w, 1);
        const auto first = r.end();

        bool reported = false;
        for (const auto& t : first)
            reported = reported || t.droppedFrames > 0;

        check (reported, "the first take overran, which is what the second has to shrug off");
    }

    // The second: four blocks, one join two hundred frames in.
    r.begin (2);

    const int block = 100;
    std::vector<float> l ((size_t) block, -0.25f);

    r.push (l.data(), l.data(), block, 7.0);
    r.push (l.data(), l.data(), block, 8.0);

    Recorder::LoopWrap w { 0, 16.0 };
    r.push (l.data(), l.data(), block, 9.0, &w, 1);
    r.push (l.data(), l.data(), block, 10.0);

    const auto takes = r.end();

    check (takes.size() == 2, "one join makes two passes, and no stale join makes a third");
    if (takes.size() != 2) return;

    check (takes[0].audio.getNumSamples() == 200,
           "the join lands where it fell in this capture, not the last one");
    check (takes[1].audio.getNumSamples() == 200, "and the rest is the second pass");
    check (std::abs (takes[0].startBeat - 7.0) < 1.0e-9, "the take starts on its own first beat");
    check (takes[0].droppedFrames == 0 && takes[1].droppedFrames == 0,
           "and reports none of the first take's losses");
}

/** The ring is four seconds of slack, which is what lets the writer thread be
    a polling one. A capture shorter than that cannot drop a frame however
    long the thread is away, and that is the only reason there is no real time
    requirement on it. */
static void testRingHoldsFourSeconds()
{
    std::printf ("Four seconds of slack in the ring\n");

    Recorder r;
    r.prepare (1000.0);          // so four seconds is four thousand frames
    r.setCaptureOffset (0, 0.0);
    r.begin (2);

    const int block = 100, blocks = 39;     // three thousand nine hundred frames
    std::vector<float> l ((size_t) block, 0.1f);

    // Deliberately no drains let through at all.
    for (int b = 0; b < blocks; ++b)
        r.push (l.data(), l.data(), block, 0.0);

    const auto takes = r.end();

    check (takes.size() == 1, "one take");
    if (takes.empty()) return;

    check (takes.front().droppedFrames == 0,
           "just under four seconds survives with the writer thread never run");
    check (takes.front().audio.getNumSamples() == block * blocks,
           "and all of it is there");
}

/** Randomised, because the awkward shapes here are ones nobody would write
    down: a wrap on the first frame, two wraps in one block, an offset larger
    than the capture, a tempo of nothing. The assertion is that no take is
    empty, none reaches past the capture, and the pre-roll is inside its own
    pass. Sanitizers cover the indexing, which is the fault this would hide. */
static void testRandomisedCaptures()
{
    std::printf ("Randomised captures\n");

    std::mt19937 rng (20261210);
    int takesSeen = 0, wrapsSeen = 0;

    for (int iteration = 0; iteration < 400; ++iteration)
    {
        Recorder r;
        r.prepare (1000.0);

        const int  offset = (int) (rng() % 2000) - 500;
        const double bps  = (rng() % 4 == 0) ? 0.0 : (double) (rng() % 100) * 1.0e-5;
        r.setCaptureOffset (offset, bps);

        // Including counts no caller passes, because `begin` clamps rather
        // than trusts and the buffers it sizes are indexed by the audio
        // thread. A count of zero or of seven has to land on something sane.
        const int asked  = (int) (rng() % 4);           // 0, 1, 2, 3
        const int wanted = asked >= 2 ? 2 : 1;
        r.begin (asked);

        const int blocks = 1 + (int) (rng() % 12);
        int pushed = 0;

        for (int b = 0; b < blocks; ++b)
        {
            const int block = 1 + (int) (rng() % 300);
            std::vector<float> l ((size_t) block);
            for (int i = 0; i < block; ++i)
                l[(size_t) i] = stamp (pushed + i, 0);

            std::vector<Recorder::LoopWrap> wraps;
            const int numWraps = (int) (rng() % 3);
            for (int w = 0; w < numWraps; ++w)
                wraps.push_back ({ (int) (rng() % (unsigned) (block + 20)),
                                   (double) (rng() % 64) });

            r.push (l.data(), (rng() % 2) ? l.data() : nullptr, block,
                    (double) b * 2.0, wraps.empty() ? nullptr : wraps.data(),
                    (int) wraps.size());
            pushed += block;
            wrapsSeen += numWraps;

            if (rng() % 3 == 0)
                juce::drainGate().pump();
        }

        const auto takes = r.end();
        takesSeen += (int) takes.size();

        int sum = 0;
        for (const auto& t : takes)
        {
            check (t.audio.getNumSamples() > 0, "no pass is empty");
            check (t.audio.getNumChannels() == wanted,
                   "every take has the channels its capture was begun with");
            check (t.preRollFrames >= 0 && t.preRollFrames <= t.audio.getNumSamples(),
                   "the pre-roll is inside its own pass");
            sum += t.audio.getNumSamples();
        }

        check (sum <= pushed, "the passes together hold no more than was pushed");

        if (failures > 0)
        {
            std::printf ("  iteration %d, offset %d, bps %g, channels %d\n",
                         iteration, offset, bps, asked);
            return;
        }
    }

    std::printf ("  400 captures, %d wraps, %d takes, no pass out of range\n",
                 wrapsSeen, takesSeen);
}

//=============================================================================
// --- the file --------------------------------------------------------------

/** The header, byte for byte, against the layout in the specification rather
    than against this writer's own arithmetic.
    Microsoft/IBM Multimedia Programming Interface and Data Specifications 1.0,
    chapters 2 and 3: little endian throughout, fmt chunk of 16 bytes for PCM,
    nAvgBytesPerSec = rate * nBlockAlign, nBlockAlign = channels * bits / 8. */
static void testWavHeaderIsByteExact()
{
    std::printf ("The WAV header, byte for byte\n");

    juce::disk().reset();

    const int frames = 5;
    juce::AudioBuffer<float> audio;
    audio.setSize (2, frames);
    for (int i = 0; i < frames; ++i)
    {
        const float v = (float) i * 0.01f;
        audio.copyFrom (0, i, &v, 1);
        audio.copyFrom (1, i, &v, 1);
    }

    check (writeWavFile (takeFile(), audio, 48000.0), "a short take writes");

    const auto& b = fileBytes (kTakePath);
    const uint32_t dataSize = (uint32_t) (frames * 2 * 3);

    check (b.size() == 44 + dataSize, "44 bytes of header and then the samples");
    if (b.size() < 44) return;

    check (fourccAt (b, 0, "RIFF"),  "RIFF at 0");
    check (u32At (b, 4) == 36 + dataSize, "the RIFF size is everything after it");
    check (fourccAt (b, 8, "WAVE"),  "WAVE at 8");
    check (fourccAt (b, 12, "fmt "), "fmt, with its trailing space, at 12");
    check (u32At (b, 16) == 16, "a 16 byte fmt chunk");
    check (u16At (b, 20) == 1,  "WAVE_FORMAT_PCM");
    check (u16At (b, 22) == 2,  "two channels");
    check (u32At (b, 24) == 48000, "the sample rate");
    check (u32At (b, 28) == 48000 * 6, "nAvgBytesPerSec is rate times the block align");
    check (u16At (b, 32) == 6,  "nBlockAlign is six bytes for 24 bit stereo");
    check (u16At (b, 34) == 24, "24 bits per sample");
    check (fourccAt (b, 36, "data"), "data at 36");
    check (u32At (b, 40) == dataSize, "the data size is frames times the block align");
}

/** The invariants, over every rate and channel count the function can be
    handed. These survive a change of layout, which the fixed offsets above
    would not. */
static void testWavHeaderIsSelfConsistent()
{
    std::printf ("The header's own invariants, over several shapes\n");

    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int channels : { 1, 2 })
            for (int frames : { 1, 2, 3, 64, 441 })
            {
                juce::disk().reset();

                juce::AudioBuffer<float> audio;
                audio.setSize (channels, frames);

                if (! writeWavFile (takeFile(), audio, rate))
                {
                    check (false, "a small take writes at every rate");
                    return;
                }

                const auto& b = fileBytes (kTakePath);
                if (b.size() < 44) { check (false, "a header was written"); return; }

                const uint32_t blockAlign = u16At (b, 32);
                const uint32_t dataSize   = u32At (b, 40);
                const uint32_t pad        = dataSize & 1u;

                check (u16At (b, 22) == (uint16_t) channels, "the header says how many channels there are");
                check (blockAlign == (uint32_t) (channels * 3), "block align is channels times three");
                check (u32At (b, 28) == (uint32_t) rate * blockAlign, "byte rate is rate times block align");
                check (dataSize % blockAlign == 0, "the data holds whole frames");
                check (dataSize == (uint32_t) (frames * channels * 3), "and all of them");
                check (u32At (b, 4) == b.size() - 8, "the RIFF size is the file minus eight");
                check (u32At (b, 4) == 36 + dataSize + pad,
                       "the RIFF size counts the pad byte where there is one");
                check (b.size() == 44 + dataSize + pad, "the file is the header, the data and any pad");

                if (pad != 0)
                    check (b.back() == 0, "an odd data chunk is followed by a zero pad byte");
            }
}

/** The pad byte, over far more lengths than a test that writes files can
    reach, and in both directions.

    Worth its own sweep because this is the branch the change makes reachable.
    Two channels of three byte samples is six bytes a frame, so a stereo data
    chunk is always even and the pad was dead code from the day it was
    written; one channel is three bytes a frame, so it fires on half of all
    takes. The rule is Microsoft and IBM's Multimedia Programming Interface
    and Data Specifications 1.0, chapter 2: an odd chunk is followed by a zero
    pad byte, the chunk's own size does not count it, and the RIFF size does.

    Asserted as the property rather than as a list of lengths: one channel
    pads exactly when the frame count is odd, two channels never pad, and the
    RIFF size is the data plus the pad plus the thirty six bytes ahead of it,
    every time. */
static void testPadByteFollowsTheParity()
{
    std::printf ("The pad byte, over every length\n");

    for (int frames = 0; frames <= 4000; ++frames)
        for (int channels : { 1, 2 })
        {
            WavSizes sizes;

            if (! wavSizes (frames, channels, sizes))
            {
                check (false, "a short take is describable");
                return;
            }

            check (sizes.data == (long long) frames * channels * 3,
                   "the data chunk is the frames times the block align");
            check (sizes.pad == (sizes.data & 1),
                   "and is followed by a pad byte exactly when it is odd");
            check (sizes.riff == 36 + sizes.data + sizes.pad,
                   "the RIFF size counts the pad and the chunk ahead of the samples");

            if (channels == 1)
                check (sizes.pad == (frames & 1),
                       "one channel pads on an odd frame count and only then");
            else
                check (sizes.pad == 0, "two channels never pad, whatever the length");

            check (sizes.riff % 2 == 0, "so the file is always an even number of bytes");
        }

    // And the user visible claim of the change: half the bytes, plus at most
    // one for the pad. Stated as an assertion rather than left in the release
    // notes as an anecdote.
    for (int frames : { 1, 2, 3, 48000, 48001, 1234567 })
    {
        WavSizes one, two;

        if (! wavSizes (frames, 1, one) || ! wavSizes (frames, 2, two))
        {
            check (false, "both shapes of that length are describable");
            return;
        }

        const long long monoFile   = 44 + one.data + one.pad;
        const long long stereoFile = 44 + two.data + two.pad;

        check (monoFile == 44 + 3LL * frames + ((3LL * frames) & 1),
               "a mono take is 44 bytes of header, three bytes a frame and any pad");
        check (stereoFile - 44 == 2 * (monoFile - 44 - one.pad),
               "which is half the samples the same take used to carry");
    }
}

/** Interleave and byte order within a sample. A symmetric test signal cannot
    see a reversed sample, so this uses a value whose three bytes are all
    different and whose channels differ. */
static void testWavSampleLayout()
{
    std::printf ("Interleave and byte order\n");

    juce::disk().reset();

    const int wanted = 0x123456;
    const float left  = (float) ((double) wanted / 8388607.0);
    const float right = -1.0f;

    juce::AudioBuffer<float> audio;
    audio.setSize (2, 1);
    audio.copyFrom (0, 0, &left, 1);
    audio.copyFrom (1, 0, &right, 1);

    check (writeWavFile (takeFile(), audio, 48000.0), "one frame writes");

    const auto& b = fileBytes (kTakePath);
    if (b.size() < 50) { check (false, "a frame was written"); return; }

    check (b[44] == 0x56 && b[45] == 0x34 && b[46] == 0x12,
           "a sample's least significant byte comes first");
    check (int24At (b, 44) == wanted, "and reads back as the value that went in");
    check (int24At (b, 47) == -8388607, "the right channel follows the left in the same frame");
}

/** The property that catches a missing clamp, which is the one failure in
    here that would be heard: a sample above full scale wrapping to full scale
    negative is a click on exactly the material where it matters.
    No standard defines the float to integer scale, so what is asserted is
    monotonicity and the endpoints rather than a particular constant. */
static void testWavClippingIsMonotonic()
{
    std::printf ("Clipping is monotonic and does not wrap\n");

    const int steps = 4001;
    juce::AudioBuffer<float> audio;
    audio.setSize (1, steps);

    for (int i = 0; i < steps; ++i)
    {
        const float v = -1.5f + 3.0f * (float) i / (float) (steps - 1);
        audio.copyFrom (0, i, &v, 1);
    }

    juce::disk().reset();
    check (writeWavFile (takeFile(), audio, 48000.0), "the sweep writes");

    const auto& b = fileBytes (kTakePath);
    if (b.size() < 44 + (size_t) steps * 3) { check (false, "the sweep was written"); return; }

    int previous = int24At (b, 44);
    int drops = 0, outOfRange = 0;

    for (int i = 1; i < steps; ++i)
    {
        const int code = int24At (b, 44 + (size_t) i * 3);
        if (code < previous) ++drops;
        if (code > 8388607 || code < -8388608) ++outOfRange;
        previous = code;
    }

    check (drops == 0, "the written code never falls as the input rises");
    check (outOfRange == 0, "and never leaves the 24 bit range");

    // The ends, which is where a wrap would land.
    juce::disk().reset();
    juce::AudioBuffer<float> ends;
    ends.setSize (1, 6);
    const float values[6] { 1.0f, 2.0f, 1.0e9f, -1.0f, -2.0f, -1.0e9f };
    for (int i = 0; i < 6; ++i)
        ends.copyFrom (0, i, &values[i], 1);

    check (writeWavFile (takeFile(), ends, 48000.0), "the endpoints write");
    const auto& e = fileBytes (kTakePath);

    if (e.size() >= 44 + 18)
    {
        check (int24At (e, 44) > 8000000, "full scale positive is near the top of the range");
        check (int24At (e, 47) == int24At (e, 44), "twice full scale clamps to the same code");
        check (int24At (e, 50) == int24At (e, 44), "and so does anything larger");
        check (int24At (e, 53) < -8000000, "full scale negative is near the bottom");
        check (int24At (e, 56) == int24At (e, 53), "twice full scale negative clamps");
        check (int24At (e, 59) == int24At (e, 53), "and so does anything smaller");
    }

    // The check above has to be able to fail, or its passes mean nothing.
    // This is the packing a missing clamp gives: the scale that maps one onto
    // 2^23 with nothing holding it there.
    {
        int drops2 = 0, previous2 = 0;
        bool first = true;

        for (int i = 0; i < steps; ++i)
        {
            const double v = -1.5 + 3.0 * (double) i / (double) (steps - 1);
            const int whole = (int) std::nearbyint (v * 8388608.0);
            const uint32_t raw = (uint32_t) whole & 0xffffffu;
            const int code = (raw & 0x800000u) != 0 ? (int) (raw | 0xff000000u) : (int) raw;

            if (! first && code < previous2) ++drops2;
            previous2 = code;
            first = false;
        }

        check (drops2 > 0, "the monotonicity check notices a packer with no clamp");
    }
}

/** Every code the writer can produce, read back. A dropped bit, a byte swap
    or an off by one in the sign would show here and nowhere else. */
static void testWavRoundTripsEveryCode()
{
    std::printf ("Round trip through the packing\n");

    const int steps = 8192;
    juce::AudioBuffer<float> audio;
    audio.setSize (1, steps);

    for (int i = 0; i < steps; ++i)
    {
        const float v = -1.0f + 2.0f * (float) i / (float) (steps - 1);
        audio.copyFrom (0, i, &v, 1);
    }

    juce::disk().reset();
    check (writeWavFile (takeFile(), audio, 48000.0), "the ramp writes");

    const auto& b = fileBytes (kTakePath);
    if (b.size() < 44 + (size_t) steps * 3) { check (false, "the ramp was written"); return; }

    double worst = 0.0;
    for (int i = 0; i < steps; ++i)
    {
        const float v = audio.getSample (0, i);
        const double back = (double) int24At (b, 44 + (size_t) i * 3) / 8388607.0;
        worst = std::max (worst, std::abs (back - (double) v));
    }

    // One code of 24 bits, with room for the rounding.
    check (worst < 2.0 / 8388607.0, "every sample comes back within a code of itself");
    std::printf ("  worst round trip error %.3g of full scale\n", worst);
}

/** A file the writer did not finish writing must not be reported as written.
    This is a full disk: JUCE's FileOutputStream returns false for a short
    write and leaves the stream's status ok, so a writer that asks the status
    alone says a truncated take was saved. The take is still in memory, so the
    session sounds perfect and the loss appears when the project is reopened. */
static void testShortWriteIsReported()
{
    std::printf ("A file that did not fit is not reported as written\n");

    juce::AudioBuffer<float> audio;
    audio.setSize (2, 4096);

    // Enough room for the header and a little of the audio, and no more.
    juce::disk().reset();
    juce::disk().writeLimit = 100;

    const bool ok = writeWavFile (takeFile(), audio, 48000.0);
    const auto written = fileBytes (kTakePath).size();

    std::printf ("  %d bytes accepted of %d wanted\n",
                 (int) written, (int) (44 + 4096 * 6));

    check (! ok, "a short write is reported as a failure");
    check (written < 44 + (size_t) 4096 * 6, "the file really was short");

    juce::disk().reset();
}

/** A take too long for the format. The data chunk and the RIFF size are
    unsigned 32 bit fields, so there is a length past which no WAV can say how
    long it is. Writing one anyway overflows the arithmetic and stamps a
    negative size into the header, which is a file that looks fine and is
    wrong. It has to be refused, and refused before anything is written. */
static void testOverlongTakeIsRefused()
{
    std::printf ("A take too long for a WAV\n");

    juce::disk().reset();

    // Four and a half hours of 48 kHz stereo, which is past the four hours
    // eight minutes the format can address.
    juce::AudioBuffer<float> audio;
    audio.setReportedSize (2, (int) (48000.0 * 60.0 * 270.0));

    const bool ok = writeWavFile (takeFile(), audio, 48000.0);

    check (! ok, "a take past what a WAV can address is refused");
    check (fileBytes (kTakePath).empty(), "and nothing is written before refusing it");

    juce::disk().reset();
}

/** If the file that is there cannot be removed, JUCE opens it and seeks to
    the end, so the new take is appended to the old one and the result is a
    WAV whose header describes a fraction of its contents. */
static void testExistingFileThatCannotBeRemoved()
{
    std::printf ("An existing file that cannot be removed\n");

    juce::disk().reset();
    fileBytes (kTakePath) = std::vector<juce::uint8> (1000, 0xab);
    juce::disk().deleteShouldFail = true;

    juce::AudioBuffer<float> audio;
    audio.setSize (2, 64);

    const bool ok = writeWavFile (takeFile(), audio, 48000.0);
    const auto& b = fileBytes (kTakePath);

    check (! ok, "a take that could not replace the file there is reported as a failure");
    check (! (b.size() > 1000 && b[0] == 0xab),
           "and is not appended to whatever was there");

    juce::disk().reset();
}

/** Where the length limit actually falls. Asked of the boundary rather than
    of a file, because a file at the boundary is 4 GB of samples.

    The two assertions are the two ways to get it wrong. Nothing describable
    may be refused, and nothing undescribable may be accepted, and both are
    checked against what the format can hold rather than against the
    expression that decides it. */
static void testLengthLimitFallsWhereTheFormatDoes()
{
    std::printf ("Where the length limit falls\n");

    const long long fieldMax = 4294967295LL;      // an unsigned 32 bit size

    auto describable = [] (long long frames, int channels)
    {
        WavSizes sizes;
        return wavSizes ((int) frames, channels, sizes);
    };

    for (int channels : { 1, 2 })
    {
        // The largest frame count that is accepted, found by asking rather
        // than by recomputing the arithmetic that decides it.
        // In 64 bits, because the top of the range is INT_MAX and a midpoint
        // taken in int would overflow before the search even started.
        long long low = 0, high = 2147483647;

        if (! describable (low, channels))
        {
            check (false, "an empty take is describable");
            return;
        }

        while (low < high)
        {
            const long long mid = low + (high - low + 1) / 2;

            if (describable (mid, channels))
                low = mid;
            else
                high = mid - 1;
        }

        const long long accepted = low * channels * 3;
        const long long oneMore  = (low + 1) * channels * 3;

        check (36 + accepted + (accepted & 1) <= fieldMax,
               "the longest take accepted is one a WAV can state the size of");
        check (36 + oneMore + (oneMore & 1) > fieldMax,
               "and one frame more genuinely cannot be stated, so nothing describable is refused");

        if (channels == 2)
        {
            // The figure the header's comment quotes, so that the claim is
            // reproducible rather than remembered.
            const double hours = (double) low / 48000.0 / 3600.0;
            std::printf ("  %lld frames of stereo, which is %.4f hours at 48 kHz\n", low, hours);
            check (hours > 4.0 && hours < 4.2, "four hours and about eight minutes of 48 kHz stereo");
        }
    }
}

/** A stream that failed on its own terms rather than on a write's.

    The small writes of the header sit in the stream's buffer and go out when
    it is flushed, and flush reports nothing: a failure there sets the
    stream's status and is invisible to every write that returned true. So the
    status has to be asked as well, which is the half of the verdict that the
    per write checks cannot cover. */
static void testFailureAtFlushIsReported()
{
    std::printf ("A stream that failed when it was flushed\n");

    juce::disk().reset();
    juce::disk().flushShouldFail = true;

    juce::AudioBuffer<float> audio;
    audio.setSize (2, 64);

    check (! writeWavFile (takeFile(), audio, 48000.0),
           "a stream that failed on flush is not reported as a written file");

    juce::disk().reset();
}

static void testOpenFailureIsReported()
{
    std::printf ("A file that will not open\n");

    juce::disk().reset();
    juce::disk().openShouldFail = true;

    juce::AudioBuffer<float> audio;
    audio.setSize (2, 64);

    check (! writeWavFile (takeFile(), audio, 48000.0), "a file that will not open is reported");

    juce::disk().reset();
}

//=============================================================================

int main()
{
    // Line buffered, so the checks printed before a sanitizer abort are not
    // lost with the buffer.
    setvbuf (stdout, nullptr, _IOLBF, 0);

    testRoundTrip();
    testRingWrap();
    testCaptureChannelCount();
    testTheRingSurvivesAChangeOfSource();
    testLoopPassesDoNotDependOnTheChannelCount();
    testShorteningIsReported();
    testDeviceRestartMidTake();
    testLoopPasses();
    testWrapOffsetIsClamped();
    testPassCountFitsATakeFolder();
    testLifecycle();
    testJoinAfterAnOverrun();
    testBeginTwiceWithoutEnding();
    testPreRollIsReported();
    testBeginResetsEverything();
    testRingHoldsFourSeconds();
    testRandomisedCaptures();

    testWavHeaderIsByteExact();
    testWavHeaderIsSelfConsistent();
    testWavSampleLayout();
    testPadByteFollowsTheParity();
    testWavClippingIsMonotonic();
    testWavRoundTripsEveryCode();
    testShortWriteIsReported();
    testOverlongTakeIsRefused();
    testExistingFileThatCannotBeRemoved();
    testLengthLimitFallsWhereTheFormatDoes();
    testFailureAtFlushIsReported();
    testOpenFailureIsReported();

    if (failures > 0)
    {
        std::printf ("\n%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("\nRecorder: all checks passed.\n");
    return 0;
}
