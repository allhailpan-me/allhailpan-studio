#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

// What a plugin preset file is, and where it lives. No JUCE in here, so the
// part that decides whether a file may be handed to a plugin is tested.
//
// The format is Steinberg's VST 3 Preset File Format, the one a `.vstpreset`
// carries, taken from the normative diagram in the SDK's own
// public.sdk/source/vst/vstpresetfile.h and the constants in its .cpp rather
// than from anybody's description of it. Writing the studio's own container
// instead was never on the table: a preset nobody else can open is half a
// feature, and the format is published, stable at version 1 since VST 3.0 and
// read by Cubase, Ardour and Studio One.
//
// THE FILE IS PARSED HERE AND APPLIED ELSEWHERE, which is the division that
// matters. Nothing in this header knows what a plugin is. What it decides is
// whether a run of bytes is a preset at all, which of its chunks are where, and
// whether the plugin being asked to swallow it is the plugin it was saved from.
// Applying it is three lines of JUCE at the call site.
//
// WHY THE IDENTITY CHECK IS THE POINT OF THE WHOLE FORMAT. A chunk payload is
// whatever `IComponent::getState` wrote: opaque bytes with nothing
// self-describing in them. So the 32 characters of class ID in the header are
// the only thing standing between somebody and handing one plugin's serialised
// state to a different plugin's `setState`. Best case that returns false; there
// is no guarantee it does not crash. Three independent implementations refuse
// on a mismatch rather than trying: the SDK's own `PresetFile::loadPreset`
// compares before it does anything else, Ardour's `VST3PI::load_state` logs
// "class ID mismatch" and returns false, and JUCE passes `nullptr` for the
// parameter that would allow an exception, so it refuses unconditionally. This
// is the same rule `Synth/ModMatrix.h` states for a modulation routing: losing
// one is a patch that is less than it was, redirecting one is a patch that is
// wrong, and the second is much worse because nothing about it looks broken.
//
// The one sanctioned exception is a plugin that publishes a compatibility list
// mapping superseded class IDs onto a new one, through `moduleinfo.json`'s
// "Compatibility" array or `IPluginCompatibility`. The mechanism is documented
// and the SDK's own sample host does not wire it up. Not implemented here
// either, and named rather than left to be discovered: a plugin that changed
// its class ID loses its old presets in this studio, which is the safe
// direction to fail in.
namespace PluginPreset
{
    // ---- the layout, as the specification fixes it ----
    // Field widths rather than round numbers, so the header size is derived the
    // way the reference derives it and a reader of this can check it against
    // the diagram without counting bytes.
    inline constexpr long long kHeaderIdSize   = 4;    // 'V','S','T','3'
    inline constexpr long long kVersionSize    = 4;    // int32
    inline constexpr long long kClassIdSize    = 32;   // ASCII-encoded FUID
    inline constexpr long long kOffsetSize     = 8;    // int64, the SDK's TSize

    inline constexpr long long kHeaderSize     = kHeaderIdSize + kVersionSize + kClassIdSize + kOffsetSize;
    inline constexpr long long kListOffsetPos  = kHeaderSize - kOffsetSize;

    inline constexpr std::int32_t kFormatVersion = 1;

    // Four bytes of id and two int64s, which is what makes an entry 20 bytes
    // and not the 16 a reader who forgot the id would expect.
    inline constexpr long long kEntrySize      = 4 + kOffsetSize + kOffsetSize;
    inline constexpr long long kListHeaderSize = 4 + 4;   // 'List' and an int32 count

    // The reference reader's own cap. It clamps to this and carries on; this
    // refuses instead, for the reason given on Problem::tooManyEntries.
    inline constexpr int kMaxEntries = 128;

    static_assert (kHeaderSize == 48,    "the VST 3 preset header is 48 bytes");
    static_assert (kListOffsetPos == 40, "the offset to the chunk list sits at byte 40");

    /** Why a file was refused, so the studio can say which of these it was
        rather than reporting one failure for eleven different faults. A person
        looking at a preset that will not load needs to know whether it is not a
        preset, is a preset for something else, or is a preset that was
        truncated on the way here. */
    enum class Problem
    {
        none = 0,
        tooShort,             /**< fewer bytes than a header */
        notAPreset,           /**< the first four bytes are not 'VST3' */
        unknownVersion,       /**< a format version whose layout we do not know */
        badClassId,           /**< the class ID field is not 32 hex characters */
        listOutOfRange,       /**< the chunk list is not inside the file */
        noChunkList,          /**< where the list should be, 'List' is not */
        noEntries,            /**< a list of nothing, which the reference also refuses */
        tooManyEntries,       /**< more entries than the reference implementation reads */
        chunkOutOfRange,      /**< an entry describing bytes outside the file */
        noComponentState,     /**< no 'Comp' chunk, so there is no state to restore */
        emptyComponentState,  /**< a 'Comp' chunk of no length */
        wrongPlugin           /**< a valid preset, saved from something else */
    };

    /** One entry of the chunk list: which chunk, and the bytes it covers. */
    struct Chunk
    {
        char      id[4] {};
        long long offset = 0;
        long long size   = 0;
    };

    /** What a verified file holds. Fixed size and no allocation, because the
        entry count is capped by the format and a fixed array says so more
        plainly than a vector that could hold any number. */
    struct Contents
    {
        std::array<char, (std::size_t) kClassIdSize> classId {};
        std::array<Chunk, (std::size_t) kMaxEntries> chunks {};
        int count = 0;

        /** The chunk with this id, or nullptr. Four characters rather than a
            string, because that is what the file stores and a NUL terminator
            would be a fifth byte that is not there. */
        const Chunk* find (const char (&wanted)[5]) const noexcept
        {
            for (int i = 0; i < count; ++i)
            {
                const auto& c = chunks[(std::size_t) i];
                if (c.id[0] == wanted[0] && c.id[1] == wanted[1]
                    && c.id[2] == wanted[2] && c.id[3] == wanted[3])
                    return &c;
            }
            return nullptr;
        }
    };

    // The chunk ids, verbatim from the reference's `commonChunks` table. As
    // five character literals so they can be passed to `find` by reference and
    // the compiler checks the length for us.
    inline constexpr char kComponentState[5]  = "Comp";   // the processor's state
    inline constexpr char kControllerState[5] = "Cont";   // the controller's, optional
    inline constexpr char kProgramData[5]     = "Prog";
    inline constexpr char kMetaInfo[5]        = "Info";
    inline constexpr char kChunkList[5]       = "List";

    // ---- reading ----
    // Little endian, unconditionally. The reference swaps only
    // `#if BYTEORDER == kBigEndian`, and of the three platforms this studio
    // builds for, on x86-64 and ARM64 alike, none is. Written as a byte at a
    // time rather than as a cast through a pointer, which would be an unaligned
    // read and would also be wrong the day somebody builds this big endian.
    inline std::int32_t readInt32 (const unsigned char* p) noexcept
    {
        return (std::int32_t) ((std::uint32_t) p[0]
                             | ((std::uint32_t) p[1] << 8)
                             | ((std::uint32_t) p[2] << 16)
                             | ((std::uint32_t) p[3] << 24));
    }

    inline long long readInt64 (const unsigned char* p) noexcept
    {
        std::uint64_t v = 0;
        for (int i = 7; i >= 0; --i)
            v = (v << 8) | (std::uint64_t) p[i];
        return (long long) v;
    }

    /** True for one of the 32 characters a class ID may be made of.

        The reference writes them with `%08X` and `toString8`, so they come out
        uppercase, and lowercase is accepted here anyway: see `classIdMatches`
        for why case carries no information in this field. */
    inline bool isHexDigit (char c) noexcept
    {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
    }

    /** Whether two class IDs name the same plugin.

        CASE INSENSITIVE, and that is equivalence with the reference rather than
        laxity. `PresetFile::loadPreset` compares two `FUID`s, which is a
        comparison of sixteen raw bytes and so cannot see case at all. The file
        stores the ASCII form of those bytes, so 'a' and 'A' are the same
        nibble; a case sensitive compare here would refuse a file whose identity
        is right, which is a preset lost for nothing.

        THE FIELD IS ASCII RATHER THAN THE RAW BYTES ON PURPOSE, and that is
        worth knowing before anybody decides to compare raw TUIDs instead.
        `FUID::toString` is conditional on `COM_COMPATIBLE`, which is 1 on
        Windows and 0 on macOS and Linux, because the sixteen bytes are laid out
        differently on Windows. The 32 characters are the portable form and the
        bytes are not, so a preset index keyed on raw bytes would not match
        between a Windows build and a macOS one of the same plugin. Ardour
        carries the same split in its own `RAMStream::write_TUID`. */
    inline bool classIdMatches (const char* a, const char* b) noexcept
    {
        if (a == nullptr || b == nullptr)
            return false;

        const auto fold = [] (char c) noexcept
        {
            return (c >= 'a' && c <= 'z') ? (char) (c - 'a' + 'A') : c;
        };

        for (std::size_t i = 0; i < (std::size_t) kClassIdSize; ++i)
            if (fold (a[i]) != fold (b[i]))
                return false;

        return true;
    }

    /** Reads and checks a whole preset file, filling `out` only on success.

        EVERY ENTRY IS CHECKED AGAINST THE LENGTH OF THE FILE, which the
        reference does not do. `readChunkList` there checks that the header id
        matches, that the list offset is positive and that the seek landed, and
        then hands the plugin a stream over an offset and a size that have never
        been compared against anything. A preset arriving in a shared project
        folder or a download is then a plugin being given a window onto whatever
        follows the buffer in memory. No document calls that a hazard and this
        comment does not claim one does: it is a reading of the reference's own
        code, and the check is four comparisons.

        The comparisons are written so they cannot overflow on the way to
        finding out, the way `wavSizes` in Recorder.h is: `size` is bounded
        against what is left of the file rather than added to `offset` first,
        because both came out of the file and both can be enormous. */
    inline Problem read (const unsigned char* data, long long size, Contents& out) noexcept
    {
        if (data == nullptr || size < kHeaderSize)
            return Problem::tooShort;

        if (data[0] != 'V' || data[1] != 'S' || data[2] != 'T' || data[3] != '3')
            return Problem::notAPreset;

        // REFUSED RATHER THAN IGNORED, which is where this parts company with
        // the reference on purpose. `readChunkList` reads the version into a
        // local and never compares it, so a file claiming version 99 loads as
        // though it were version 1. The only layout anybody has published is
        // version 1's, so reading another one would be guessing at where its
        // fields are. A preset refused with a reason beats a preset parsed
        // under the wrong map.
        if (readInt32 (data + kHeaderIdSize) != kFormatVersion)
            return Problem::unknownVersion;

        for (long long i = 0; i < kClassIdSize; ++i)
            if (! isHexDigit ((char) data[kHeaderIdSize + kVersionSize + i]))
                return Problem::badClassId;

        const long long listOffset = readInt64 (data + kListOffsetPos);

        if (listOffset < kHeaderSize || listOffset > size - kListHeaderSize)
            return Problem::listOutOfRange;

        const auto* list = data + listOffset;

        if (list[0] != kChunkList[0] || list[1] != kChunkList[1]
            || list[2] != kChunkList[2] || list[3] != kChunkList[3])
            return Problem::noChunkList;

        const std::int32_t count = readInt32 (list + 4);

        if (count <= 0)
            return Problem::noEntries;

        // The reference clamps a larger count to kMaxEntries and reads on, so
        // it and this would otherwise disagree about one file: it reading 128
        // of 200 entries and calling the result valid, this reading all 200.
        // One of those two is somebody's preset quietly losing its controller
        // state. Refusing is the only answer that cannot be silently different
        // from what the rest of the world sees.
        if (count > kMaxEntries)
            return Problem::tooManyEntries;

        if (listOffset > size - kListHeaderSize - (long long) count * kEntrySize)
            return Problem::listOutOfRange;

        Contents parsed;
        parsed.count = count;

        for (int i = 0; i < count; ++i)
        {
            const auto* e = list + kListHeaderSize + (long long) i * kEntrySize;
            auto& chunk = parsed.chunks[(std::size_t) i];

            for (int c = 0; c < 4; ++c)
                chunk.id[c] = (char) e[c];

            chunk.offset = readInt64 (e + 4);
            chunk.size   = readInt64 (e + 4 + kOffsetSize);

            // A chunk may not start inside the header and may not run past the
            // end of the file. It is deliberately NOT required to end before
            // the chunk list, even though the format's own diagram puts the
            // data area first and the reference writer requires entries sorted
            // ascending by offset: that is a property of how files are written
            // rather than a rule a reader may hold somebody to, and refusing on
            // it would reject a file that is perfectly safe to read.
            // THE ORDER OF THESE FOUR IS LOAD BEARING, which mutation testing
            // established rather than the author. `chunk.offset > size` is
            // redundant today: the two clauses in front of it short circuit
            // first, so by the time the subtraction runs the offset is at least
            // the header size and the size is not negative, and the last clause
            // is then true for any offset past the end. Removing it changes
            // nothing, which is why it reads as dead weight. Reordering it is a
            // different matter: with `chunk.offset < kHeaderSize` moved after
            // the subtraction, an offset of INT64_MIN evaluates
            // `size - INT64_MIN` and that is signed overflow, which the
            // sanitized suite catches and a release build does not. Defensive
            // redundancy that is only redundant because of where it sits.
            if (chunk.offset < kHeaderSize || chunk.size < 0
                || chunk.offset > size || chunk.size > size - chunk.offset)
                return Problem::chunkOutOfRange;
        }

        // A PRESET WITH NOTHING TO RESTORE IS REFUSED, because the alternative
        // is telling somebody their preset loaded when it did not. The
        // reference's success test is `result == kResultOk || result ==
        // kNotImplemented`, and `restoreControllerState` ends `|| e->size == 0`,
        // so a plugin that implements nothing and a zero length chunk both
        // report success having done nothing at all. The processor's state is
        // the preset; a file without it is a header and a list.
        const auto* comp = parsed.find (kComponentState);

        if (comp == nullptr)
            return Problem::noComponentState;
        if (comp->size == 0)
            return Problem::emptyComponentState;

        for (long long i = 0; i < kClassIdSize; ++i)
            parsed.classId[(std::size_t) i] = (char) data[kHeaderIdSize + kVersionSize + i];

        out = parsed;
        return Problem::none;
    }

    /** Reads only the class ID out of a preset, checking just enough of the
        file to know the field is where it should be and is a class ID at all.

        Separate from `read` because the two questions are different and
        conflating them reports the wrong refusal. Asking "whose preset is
        this" of a plugin's own freshly written preset must not be refused for
        the reasons a *file* is refused: a VST3 with no persistent state, which
        an analyser or a utility plugin is, writes a structurally valid preset
        with a zero length component chunk, because
        `PresetFile::storeComponentState` passes `getState` through a `verify`
        that accepts `kNotImplemented`. Run through `read`, such a plugin comes
        back `emptyComponentState`, and a caller using that to learn the
        plugin's identity would refuse every preset load for it while the 32
        characters sat correctly in bytes 8 to 39. An audit found exactly that.

        So this checks the header and nothing past it. The chunk list is not
        consulted, because the class ID does not live there. */
    inline Problem readClassId (const unsigned char* data, long long size,
                                std::array<char, (std::size_t) kClassIdSize>& out) noexcept
    {
        if (data == nullptr || size < kHeaderSize)
            return Problem::tooShort;

        if (data[0] != 'V' || data[1] != 'S' || data[2] != 'T' || data[3] != '3')
            return Problem::notAPreset;

        if (readInt32 (data + kHeaderIdSize) != kFormatVersion)
            return Problem::unknownVersion;

        for (long long i = 0; i < kClassIdSize; ++i)
            if (! isHexDigit ((char) data[kHeaderIdSize + kVersionSize + i]))
                return Problem::badClassId;

        for (long long i = 0; i < kClassIdSize; ++i)
            out[(std::size_t) i] = (char) data[kHeaderIdSize + kVersionSize + i];

        return Problem::none;
    }

    /** What to tell somebody, in words they can act on. One printer, because
        three places showing the same refusal differently is two of them going
        stale. */
    inline const char* describe (Problem p) noexcept
    {
        switch (p)
        {
            case Problem::none:                return "";
            case Problem::tooShort:            return "That file is too small to be a plug-in preset.";
            case Problem::notAPreset:          return "That isn't a VST3 preset file.";
            case Problem::unknownVersion:      return "That preset was written in a newer format than this studio can read.";
            case Problem::badClassId:          return "That preset doesn't say which plug-in it came from.";
            case Problem::listOutOfRange:      return "That preset looks truncated: part of it is missing.";
            case Problem::noChunkList:         return "That preset is damaged: its contents list is missing.";
            case Problem::noEntries:           return "That preset is empty.";
            case Problem::tooManyEntries:      return "That preset has more sections than the format allows.";
            case Problem::chunkOutOfRange:     return "That preset is damaged: part of it points outside the file.";
            case Problem::noComponentState:    return "That preset carries no settings to load.";
            case Problem::emptyComponentState: return "That preset carries no settings to load.";
            case Problem::wrongPlugin:         return "That preset was saved from a different plug-in.";
        }

        return "That preset couldn't be read.";
    }

    // ---- where presets live ----
    // The folder layout is Steinberg's, from the Preset Locations page of the
    // VST 3 developer portal: per vendor, per plugin, one file per preset, and
    // no bank file anywhere in the format. Following it is the whole point of
    // writing a real `.vstpreset`, because a correct file in a folder nobody
    // looks in is still a preset only this studio can open.

    // `linuxOs` rather than `linux`, which is not a spelling choice. GCC
    // predefines `linux` as 1 in every GNU dialect, and CMake leaves
    // CMAKE_CXX_EXTENSIONS on by default, so the application is compiled as
    // gnu++20 and `Platform::linux` becomes `Platform::1`. The test suite
    // builds with -std=c++20, where the macro is absent, so this compiles and
    // passes here and fails on exactly one of the three platform builds: the
    // shape of fault CLAUDE.md opens with. Do not tidy it back.
    enum class Platform { windows, mac, linuxOs };

    /** A directory this studio cannot work out for itself. The JUCE side turns
        each of these into a real path, so the arithmetic over them stays here
        and testable and the one line that knows what "Documents" means does
        not. */
    enum class Base
    {
        documents,        /**< the user's Documents folder */
        roamingAppData,   /**< Windows: AppData/Roaming */
        commonAppData,    /**< Windows: ProgramData, read only */
        userHome,         /**< $HOME */
        userLibrary,      /**< macOS: ~/Library */
        sharedLibrary,    /**< macOS: /Library, read only */
        usrShare,         /**< Linux: /usr/share, read only */
        usrLocalShare     /**< Linux: /usr/local/share, read only */
    };

    struct Location
    {
        Base        base     = Base::documents;
        const char* relative = "";   /**< under `base`, above the vendor folder */
        bool        writable = false;
    };

    inline constexpr int kMaxLocations = 6;

    /** Every folder to look in, best first, with the writable ones marked.

        THE FIRST ENTRY IS THE ONE WRITTEN TO, which is the convention Ardour
        states outright beside its own copy of this list: "first listed is used
        to save custom user-presets". The test asserts that property rather than
        the list, the way AudioDefaults' driver order is tested, because what
        must never happen is a read only location ending up first and every save
        failing.

        BOTH SPELLINGS OF THE WINDOWS FOLDER ARE SEARCHED, because Steinberg's
        own two documents disagree: the developer portal's Preset Locations page
        says "VST3 Presets" and Cubase's manual says "VST 3 Presets". Ardour
        searches a lowercase variant as well, for plugins whose installers wrote
        their factory presets with the wrong case. So this writes to the
        developer portal's spelling, which is the one the format defines, and
        reads all three. A preset that exists and is not found is
        indistinguishable from one that was never saved. */
    inline int searchOrder (Platform platform, Location* out, int capacity) noexcept
    {
        const Location windows[] = {
            { Base::documents,      "VST3 Presets",  true  },
            { Base::roamingAppData, "VST3 Presets",  true  },
            { Base::documents,      "VST 3 Presets", false },
            { Base::documents,      "vst3 presets",  false },
            { Base::commonAppData,  "VST3 Presets",  false },
        };

        const Location mac[] = {
            { Base::userLibrary,   "Audio/Presets", true  },
            { Base::sharedLibrary, "Audio/Presets", false },
        };

        const Location linuxTable[] = {
            { Base::userHome,      ".vst3/presets", true  },
            { Base::usrShare,      "vst3/presets",  false },
            { Base::usrLocalShare, "vst3/presets",  false },
        };

        const Location* table = windows;
        int n = (int) (sizeof (windows) / sizeof (windows[0]));

        if (platform == Platform::mac)
        {
            table = mac;
            n = (int) (sizeof (mac) / sizeof (mac[0]));
        }
        else if (platform == Platform::linuxOs)
        {
            table = linuxTable;
            n = (int) (sizeof (linuxTable) / sizeof (linuxTable[0]));
        }

        // A table that outgrew the cap would be truncated here in silence, and
        // a location never searched is a preset that exists and is not found,
        // which is the failure this function's own comment is about. Asserted
        // rather than tested, because the sizes are known at compile time and a
        // test derives its own bound from this function and so cannot see it.
        static_assert (sizeof (windows) / sizeof (windows[0]) <= (std::size_t) kMaxLocations,
                       "the Windows preset locations do not fit in kMaxLocations");
        static_assert (sizeof (mac) / sizeof (mac[0]) <= (std::size_t) kMaxLocations,
                       "the macOS preset locations do not fit in kMaxLocations");
        static_assert (sizeof (linuxTable) / sizeof (linuxTable[0]) <= (std::size_t) kMaxLocations,
                       "the Linux preset locations do not fit in kMaxLocations");

        if (out == nullptr || capacity <= 0)
            return 0;

        if (n > capacity)
            n = capacity;

        for (int i = 0; i < n; ++i)
            out[i] = table[i];

        return n;
    }

    /** A vendor or plugin name made safe to be a folder name.

        THIS IS A BOUNDARY AND NOT A TIDY UP. The two names come from the
        plugin, by way of whatever its maker typed into its class info, so they
        are data from outside the studio. A name carrying a separator would
        otherwise put the preset folder somewhere else entirely, and a name of
        ".." would put it one level up. The test generates names from the
        characters most likely to do that and asserts the property directly:
        nothing that comes out of here contains a separator, and nothing that
        comes out of here is "." or "..".

        STRICTER THAN THE SDK PAGE, WHICH IS ARDOUR'S CHOICE AND IS RIGHT. The
        page lists `\ * ? / : < > |`. Ardour's `legalize_for_universal_path`
        replaces those and the double quote, then strips trailing spaces and
        dots, because a Windows filename cannot end with either: a plugin whose
        name ends in a dot would otherwise name a folder that silently does not
        exist on one of the three platforms and does on the others.

        Returns empty where nothing usable is left, and the caller must refuse
        to build a path from it rather than writing into a folder with no name.
        That is reachable rather than theoretical: a plugin reporting "..." as
        its vendor legalises to nothing at all. */
    inline std::string legalise (const std::string& name)
    {
        std::string out;
        out.reserve (name.size());

        for (const char c : name)
        {
            // Control characters go too. They are not on anybody's list because
            // no sane name holds one, which is exactly why a name that does
            // would be the one to arrive from a plugin with a mangled string.
            const bool forbidden = c == '<' || c == '>' || c == ':' || c == '"'
                                || c == '/' || c == '\\' || c == '|' || c == '?'
                                || c == '*' || (unsigned char) c < 0x20;

            out += forbidden ? '_' : c;
        }

        while (! out.empty() && (out.back() == ' ' || out.back() == '.'))
            out.pop_back();

        // Leading spaces go as well. They are not a path hazard, and a folder
        // that sorts before everything else in somebody's file dialog for no
        // visible reason is a defect of its own.
        std::size_t first = 0;
        while (first < out.size() && out[first] == ' ')
            ++first;

        return out.substr (first);
    }

    /** The folder a vendor's plugin keeps its presets in, under one of the
        locations above: `<relative>/<vendor>/<plugin>`, with forward slashes,
        which every platform's file layer accepts.

        Empty where either name legalises to nothing, so that a plugin with an
        unusable name gets no presets rather than a shared folder with the other
        unusable ones in it. */
    inline std::string folderFor (const char* relative,
                                  const std::string& vendor,
                                  const std::string& plugin)
    {
        const auto v = legalise (vendor);
        const auto p = legalise (plugin);

        if (v.empty() || p.empty() || relative == nullptr || *relative == 0)
            return {};

        return std::string (relative) + "/" + v + "/" + p;
    }

    /** The extension, without a dot, and the one place it is spelled. Ardour's
        own filter is `str.find (".vstpreset") == (str.length () - 10)`, which is
        the same ten characters; getting it wrong by a character writes files
        that only this studio can find. */
    inline constexpr const char* kExtension = "vstpreset";
}
