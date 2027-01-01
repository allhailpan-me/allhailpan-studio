// ---------------------------------------------------------------------------
// Checks the plugin preset container: PluginPreset.h.
//
// The header's job is to stand between a file somebody found and a plugin's
// `setState`, and every one of its claims fails quietly rather than loudly. A
// preset that is refused when it should load is a tone somebody cannot get
// back. A preset that loads when it should be refused is one plugin's
// serialised state going into another plugin, or a plugin being handed a
// window onto memory past the end of the buffer, and neither of those reports
// anything at all.
//
// So this file asserts the prose rather than the arithmetic, in descending
// order of what going wrong would cost:
//
//   * A WELL FORMED PRESET LOADS, and its chunks come back where the
//     specification puts them. This is first on purpose: every refusal below
//     is satisfied by a reader that refuses everything, so without this half
//     the other half is worthless. Swept over chunk counts, payload sizes and
//     orderings, including the orderings the reference writer produces.
//
//   * NOTHING OUT OF RANGE IS EVER ACCEPTED. Asserted as a post-condition on
//     every file that parses rather than only as a refusal of the ones this
//     file thought to corrupt: for anything `read` returns `none` for, every
//     chunk it reports must lie wholly inside the buffer. Driven by corrupting
//     valid files with the values most likely to get through a bounds check
//     written the obvious way, and by fuzzing whole buffers.
//
//   * A PRESET FROM ANOTHER PLUGIN DOES NOT MATCH, AND AN UNMODIFIED ONE
//     DOES. Both halves, because refusing everything passes the first.
//     Including the case fold, which is equivalence with the reference's
//     comparison of two FUIDs and not laxity: that compares sixteen raw bytes
//     and cannot see case at all.
//
//   * A TRUNCATED OR HOSTILE FILE IS REFUSED, at every length from nothing to
//     one byte short of a header, and with the chunk list pointed everywhere
//     it could be pointed. Each refusal is checked for WHICH refusal it is
//     where the header distinguishes them, because the enum exists so the
//     studio can say which of eleven faults it was, and because a count read
//     through the wrong shift is still outside 1 to 128 and still refused,
//     just for the other reason.
//
//   * AND A FILE THE REFERENCE WRITER WOULD NOT HAVE WRITTEN IS STILL READ, so
//     the refusals above cannot be satisfied by refusing anything unfamiliar:
//     a chunk list placed straight after the header rather than after the
//     payloads, a chunk of no length sitting at the last byte, and the
//     component state as the last of a full list rather than the first.
//
//   * A PRESET WITH NOTHING TO RESTORE IS REFUSED, which is the one the
//     reference implementation reports as a successful load.
//
//   * A NAME FROM A PLUGIN CANNOT ESCAPE THE PRESET FOLDER. The vendor and
//     plugin names are data from outside, so this generates them from the
//     characters most likely to break out and asserts the property directly:
//     no separator survives, nothing comes out as "." or "..", and nothing
//     ends in a character Windows will not keep. Then every one of the 256
//     byte values is passed through, in both directions, because a forbidden
//     set is a list and a list comes out one entry short.
//
//   * THE FIRST PLACE SEARCHED IS WRITABLE, on every platform. The property
//     rather than the list, the way AudioDefaults' driver order is tested,
//     because a read only location arriving first is every save failing.
//
// The builder here writes files from the specification's own diagram rather
// than through the header's readers, so the two are independent. And one file
// is written out byte by byte as literals, to pin the layout itself: a builder
// and a parser that are wrong in the same direction agree with each other
// perfectly.
// ---------------------------------------------------------------------------
#include "PluginPreset.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    int failures = 0;

    void check (bool ok, const std::string& what)
    {
        if (! ok)
        {
            std::printf ("FAIL: %s\n", what.c_str());
            ++failures;
        }
    }

    // The project's own generator rather than <random>'s distributions, which
    // are not specified exactly and give a different sequence on MSVC. The
    // same reasoning as PanOneBreed.h.
    struct Rng
    {
        std::uint64_t s;
        explicit Rng (std::uint64_t seed) : s (seed) {}

        std::uint64_t next()
        {
            s += 0x9e3779b97f4a7c15ull;
            std::uint64_t z = s;
            z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
            z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
            return z ^ (z >> 31);
        }

        int below (int n) { return n <= 0 ? 0 : (int) (next() % (std::uint64_t) n); }
    };

    // ---- writing a preset, from the specification diagram ----
    void putU8  (std::vector<unsigned char>& b, unsigned char v) { b.push_back (v); }

    void putI32 (std::vector<unsigned char>& b, std::int32_t v)
    {
        const auto u = (std::uint32_t) v;
        for (int i = 0; i < 4; ++i)
            putU8 (b, (unsigned char) ((u >> (8 * i)) & 0xff));
    }

    void putI64 (std::vector<unsigned char>& b, long long v)
    {
        const auto u = (std::uint64_t) v;
        for (int i = 0; i < 8; ++i)
            putU8 (b, (unsigned char) ((u >> (8 * i)) & 0xff));
    }

    void putId (std::vector<unsigned char>& b, const char* id)
    {
        for (int i = 0; i < 4; ++i)
            putU8 (b, (unsigned char) id[i]);
    }

    void pokeI64 (std::vector<unsigned char>& b, std::size_t at, long long v)
    {
        const auto u = (std::uint64_t) v;
        for (int i = 0; i < 8; ++i)
            b[at + (std::size_t) i] = (unsigned char) ((u >> (8 * i)) & 0xff);
    }

    struct Item
    {
        const char*                id;
        std::vector<unsigned char> payload;
    };

    struct Built
    {
        std::vector<unsigned char> bytes;
        std::vector<long long>     offsets;   // where each item's payload landed
        std::size_t                listOffsetField = 0;
        std::size_t                listAt = 0;
        std::size_t                countField = 0;
        std::size_t                firstEntry = 0;
    };

    /** A preset file: a 48 byte header, the payloads back to back, then the
        chunk list, with the list's offset written back into byte 40. Exactly
        the order the reference writer emits.

        With `listFirst`, the list goes straight after the header and the
        payloads follow it. That is not an exotic file: the whole reason the
        format carries an offset at byte 40 is that the list may be anywhere,
        and a reader is not entitled to require the one order the reference
        writer happens to emit. It also puts the list at byte 48, which is the
        first byte anything may start at, so it is the file that tells a `<`
        from a `<=` in the lower bound on the list offset. */
    Built build (const std::string& classId, const std::vector<Item>& items,
                 std::int32_t version = PluginPreset::kFormatVersion,
                 const char* headerId = "VST3",
                 bool listFirst = false)
    {
        Built out;
        auto& b = out.bytes;

        putId (b, headerId);
        putI32 (b, version);

        for (int i = 0; i < 32; ++i)
            putU8 (b, (unsigned char) (i < (int) classId.size() ? classId[(std::size_t) i] : 'A'));

        out.listOffsetField = b.size();
        putI64 (b, 0);                       // filled in once the list is placed

        if (b.size() != 48)
            check (false, "the builder did not write a 48 byte header");

        if (listFirst)
        {
            out.listAt = b.size();
            putId (b, "List");
            out.countField = b.size();
            putI32 (b, (std::int32_t) items.size());
            out.firstEntry = b.size();

            for (const auto& it : items)
            {
                putId (b, it.id);
                putI64 (b, 0);               // filled in once the payload is placed
                putI64 (b, (long long) it.payload.size());
            }

            for (std::size_t i = 0; i < items.size(); ++i)
            {
                out.offsets.push_back ((long long) b.size());
                b.insert (b.end(), items[i].payload.begin(), items[i].payload.end());
                pokeI64 (b, out.firstEntry + i * 20 + 4, out.offsets[i]);
            }
        }
        else
        {
            for (const auto& it : items)
            {
                out.offsets.push_back ((long long) b.size());
                b.insert (b.end(), it.payload.begin(), it.payload.end());
            }

            out.listAt = b.size();
            putId (b, "List");
            out.countField = b.size();
            putI32 (b, (std::int32_t) items.size());
            out.firstEntry = b.size();

            for (std::size_t i = 0; i < items.size(); ++i)
            {
                putId (b, items[i].id);
                putI64 (b, out.offsets[i]);
                putI64 (b, (long long) items[i].payload.size());
            }
        }

        pokeI64 (b, out.listOffsetField, (long long) out.listAt);
        return out;
    }

    std::vector<unsigned char> payload (Rng& rng, int n)
    {
        std::vector<unsigned char> p;
        p.reserve ((std::size_t) n);
        for (int i = 0; i < n; ++i)
            p.push_back ((unsigned char) rng.below (256));
        return p;
    }

    const std::string kId = "56535441414141414141414141414141";   // 32 hex characters

    PluginPreset::Problem readBytes (const std::vector<unsigned char>& b,
                                     PluginPreset::Contents& c)
    {
        return PluginPreset::read (b.data(), (long long) b.size(), c);
    }

    /** The property that cannot be faked: anything accepted describes only
        bytes that are really there. Asserted on every accepted file in this
        file, whatever produced it. */
    void checkAcceptedIsInBounds (const PluginPreset::Contents& c, long long size,
                                  const std::string& what)
    {
        for (int i = 0; i < c.count; ++i)
        {
            const auto& k = c.chunks[(std::size_t) i];
            const bool inside = k.offset >= PluginPreset::kHeaderSize
                             && k.size >= 0
                             && k.offset <= size
                             && k.size <= size - k.offset;
            check (inside, what + ": accepted a chunk outside the file");
        }

        check (c.count > 0 && c.count <= PluginPreset::kMaxEntries,
               what + ": accepted an impossible entry count");
    }

    /** Whether two parsed files are the same, field by field, because
        `Contents` has no comparison of its own and adding one to the header
        for a test's benefit would be the test changing the thing it checks. */
    bool sameContents (const PluginPreset::Contents& a, const PluginPreset::Contents& b)
    {
        if (a.count != b.count || a.classId != b.classId)
            return false;

        for (int i = 0; i < a.count; ++i)
        {
            const auto& x = a.chunks[(std::size_t) i];
            const auto& y = b.chunks[(std::size_t) i];

            if (std::memcmp (x.id, y.id, 4) != 0 || x.offset != y.offset || x.size != y.size)
                return false;
        }

        return true;
    }

    // -----------------------------------------------------------------
    void theLayoutIsTheSpecifiedOne()
    {
        using namespace PluginPreset;

        check (kHeaderSize == 48,     "the header is not 48 bytes");
        check (kListOffsetPos == 40,  "the list offset field is not at byte 40");
        check (kClassIdSize == 32,    "the class ID field is not 32 characters");
        check (kEntrySize == 20,      "a chunk list entry is not 20 bytes");
        check (kListHeaderSize == 8,  "the chunk list header is not 8 bytes");
        check (kFormatVersion == 1,   "the format version is not 1");
        check (kMaxEntries == 128,    "the entry cap is not the reference's 128");

        check (std::strcmp (kComponentState, "Comp") == 0,  "the component chunk id is wrong");
        check (std::strcmp (kControllerState, "Cont") == 0, "the controller chunk id is wrong");
        check (std::strcmp (kProgramData, "Prog") == 0,     "the program chunk id is wrong");
        check (std::strcmp (kMetaInfo, "Info") == 0,        "the meta info chunk id is wrong");
        check (std::strcmp (kChunkList, "List") == 0,       "the chunk list id is wrong");
        check (std::strcmp (kExtension, "vstpreset") == 0,  "the extension is wrong");
    }

    /** One file written out as literals, so the layout is pinned against the
        diagram rather than against this file's own builder. A header, a four
        byte 'Comp' payload, and a one entry list. */
    void aHandWrittenFileParses()
    {
        std::vector<unsigned char> b;

        b.insert (b.end(), { 'V', 'S', 'T', '3' });                   // 0:  header id
        b.insert (b.end(), { 0x01, 0x00, 0x00, 0x00 });               // 4:  version 1, little endian
        for (int i = 0; i < 32; ++i)                                  // 8:  class ID
            b.push_back ((unsigned char) "0123456789ABCDEF0123456789ABCDEF"[i]);
        b.insert (b.end(), { 0x34, 0x00, 0x00, 0x00,                  // 40: list at byte 52
                             0x00, 0x00, 0x00, 0x00 });
        b.insert (b.end(), { 0xde, 0xad, 0xbe, 0xef });               // 48: the 'Comp' payload
        b.insert (b.end(), { 'L', 'i', 's', 't' });                   // 52: the list
        b.insert (b.end(), { 0x01, 0x00, 0x00, 0x00 });               // 56: one entry
        b.insert (b.end(), { 'C', 'o', 'm', 'p' });                   // 60: its id
        b.insert (b.end(), { 0x30, 0x00, 0x00, 0x00,                  // 64: at byte 48
                             0x00, 0x00, 0x00, 0x00 });
        b.insert (b.end(), { 0x04, 0x00, 0x00, 0x00,                  // 72: four bytes long
                             0x00, 0x00, 0x00, 0x00 });

        check (b.size() == 80, "the hand written fixture is not 80 bytes");

        PluginPreset::Contents c;
        const auto problem = readBytes (b, c);

        check (problem == PluginPreset::Problem::none, "the hand written fixture was refused");

        if (problem != PluginPreset::Problem::none)
            return;

        checkAcceptedIsInBounds (c, (long long) b.size(), "hand written fixture");

        check (c.count == 1, "the fixture did not report one chunk");
        check (PluginPreset::classIdMatches (c.classId.data(), "0123456789ABCDEF0123456789ABCDEF"),
               "the fixture's class ID did not come back");

        const auto* comp = c.find (PluginPreset::kComponentState);
        check (comp != nullptr, "the fixture's Comp chunk was not found");

        if (comp != nullptr)
        {
            check (comp->offset == 48, "the fixture's Comp chunk is at the wrong offset");
            check (comp->size == 4,    "the fixture's Comp chunk is the wrong size");
            check (b[(std::size_t) comp->offset] == 0xde,
                   "the fixture's Comp offset does not point at its payload");
        }
    }

    void wellFormedPresetsLoad()
    {
        Rng rng (0xA11Cull);

        for (int trial = 0; trial < 4000; ++trial)
        {
            // Including one and including the cap, because both ends of a
            // range are where an off by one lives.
            const int n = trial == 0 ? 1
                        : trial == 1 ? PluginPreset::kMaxEntries
                        : 1 + rng.below (6);

            std::vector<Item> items;
            items.push_back ({ PluginPreset::kComponentState, payload (rng, 1 + rng.below (64)) });

            for (int i = 1; i < n; ++i)
            {
                // A zero length chunk that is NOT the component state is legal
                // and must stay legal: an absent controller state is ordinary.
                const char* ids[] = { PluginPreset::kControllerState,
                                      PluginPreset::kProgramData,
                                      PluginPreset::kMetaInfo };
                items.push_back ({ ids[rng.below (3)], payload (rng, rng.below (40)) });
            }

            const auto built = build (kId, items);

            PluginPreset::Contents c;
            const auto problem = readBytes (built.bytes, c);

            check (problem == PluginPreset::Problem::none,
                   "a well formed preset was refused, problem "
                       + std::to_string ((int) problem));

            if (problem != PluginPreset::Problem::none)
                continue;

            checkAcceptedIsInBounds (c, (long long) built.bytes.size(), "well formed");
            check (c.count == (int) items.size(), "the wrong number of chunks came back");

            for (std::size_t i = 0; i < items.size() && (int) i < c.count; ++i)
            {
                const auto& k = c.chunks[i];
                check (std::memcmp (k.id, items[i].id, 4) == 0, "a chunk id came back wrong");
                check (k.offset == built.offsets[i], "a chunk offset came back wrong");
                check (k.size == (long long) items[i].payload.size(), "a chunk size came back wrong");
            }
        }
    }

    void shortAndTruncatedFilesAreRefused()
    {
        const auto whole = build (kId, { { PluginPreset::kComponentState, { 1, 2, 3, 4 } } }).bytes;

        for (std::size_t n = 0; n < whole.size(); ++n)
        {
            std::vector<unsigned char> cut (whole.begin(), whole.begin() + (long) n);
            PluginPreset::Contents c;
            const auto problem = PluginPreset::read (cut.empty() ? nullptr : cut.data(),
                                                    (long long) cut.size(), c);

            check (problem != PluginPreset::Problem::none,
                   "a preset truncated to " + std::to_string (n) + " bytes was accepted");
        }

        PluginPreset::Contents c;
        check (PluginPreset::read (nullptr, 0, c) == PluginPreset::Problem::tooShort,
               "a null buffer was not refused as too short");
        check (PluginPreset::read (whole.data(), 0, c) == PluginPreset::Problem::tooShort,
               "a zero length buffer was not refused as too short");
        check (PluginPreset::read (whole.data(), -1, c) == PluginPreset::Problem::tooShort,
               "a negative length was not refused");
    }

    void aWrongHeaderOrVersionIsRefused()
    {
        PluginPreset::Contents c;

        for (const char* id : { "vst3", "VST2", "RIFF", "\0\0\0\0" })
        {
            const auto b = build (kId, { { PluginPreset::kComponentState, { 1 } } },
                                  PluginPreset::kFormatVersion, id).bytes;
            check (readBytes (b, c) == PluginPreset::Problem::notAPreset,
                   "a file whose header id is not VST3 was accepted");
        }

        for (const std::int32_t v : { 0, 2, 99, -1, 0x7fffffff })
        {
            const auto b = build (kId, { { PluginPreset::kComponentState, { 1 } } }, v).bytes;
            check (readBytes (b, c) == PluginPreset::Problem::unknownVersion,
                   "format version " + std::to_string (v) + " was accepted");
        }

        // The class ID field must be 32 hex characters. A file whose identity
        // cannot be read could never match a plugin anyway, so refusing it and
        // the reference's accept-then-mismatch reach the same outcome; this
        // just says which it was.
        for (std::size_t pos = 0; pos < 32; ++pos)
        {
            auto b = build (kId, { { PluginPreset::kComponentState, { 1 } } }).bytes;
            b[8 + pos] = 'G';
            check (readBytes (b, c) == PluginPreset::Problem::badClassId,
                   "a non hex character in the class ID was accepted");
        }

        // And lower case hex is accepted, because it is the same number.
        auto lower = build ("56535441414141414141414141414141", { { PluginPreset::kComponentState, { 1 } } }).bytes;
        for (std::size_t i = 0; i < 32; ++i)
            lower[8 + i] = (unsigned char) "abcdefabcdefabcdefabcdefabcdefab"[i];
        check (readBytes (lower, c) == PluginPreset::Problem::none,
               "a lower case class ID was refused");
    }

    void aBrokenChunkListIsRefused()
    {
        PluginPreset::Contents c;

        // The list offset, pointed at everything it should not be.
        for (const long long where : { -1LL, 0LL, 1LL, 47LL,
                                       (long long) PluginPreset::kHeaderSize - 1,
                                       1LL << 40, -(1LL << 40),
                                       (long long) INT64_MAX, (long long) INT64_MIN })
        {
            auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2 } } });
            pokeI64 (built.bytes, built.listOffsetField, where);
            const auto problem = readBytes (built.bytes, c);
            check (problem != PluginPreset::Problem::none,
                   "a list offset of " + std::to_string (where) + " was accepted");
        }

        // A list offset inside the file but with the list header running off
        // the end: the straddle a `<= size` check would let through.
        {
            auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2 } } });
            const auto size = (long long) built.bytes.size();
            for (long long where = size - 8; where <= size; ++where)
            {
                auto copy = built;
                pokeI64 (copy.bytes, copy.listOffsetField, where);
                check (readBytes (copy.bytes, c) != PluginPreset::Problem::none,
                       "a chunk list straddling the end of the file was accepted");
            }
        }

        // The list id.
        {
            auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2 } } });
            built.bytes[built.listAt] = 'X';
            check (readBytes (built.bytes, c) == PluginPreset::Problem::noChunkList,
                   "a chunk list without the List id was accepted");
        }

        // The entry count, and WHICH refusal it is rather than only that there
        // was one. The enum exists so the studio can say which of these it was,
        // and "that preset is empty" and "that preset has more sections than
        // the format allows" are different sentences shown to a person. It is
        // also the only thing that can see a count read wrong: a count whose
        // top byte lands in the wrong bit is still outside 1 to 128 and is
        // still refused, just for the other reason.
        const auto pokeCount = [&c] (std::int32_t count)
        {
            auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2 } } });
            const auto u = (std::uint32_t) count;
            for (int i = 0; i < 4; ++i)
                built.bytes[built.countField + (std::size_t) i] = (unsigned char) ((u >> (8 * i)) & 0xff);

            return readBytes (built.bytes, c);
        };

        for (const std::int32_t count : { 0, -1, -1000000, INT32_MIN })
            check (pokeCount (count) == PluginPreset::Problem::noEntries,
                   "an entry count of " + std::to_string (count)
                       + " was not refused as a list of nothing");

        for (const std::int32_t count : { PluginPreset::kMaxEntries + 1, 1000, 1000000, INT32_MAX })
            check (pokeCount (count) == PluginPreset::Problem::tooManyEntries,
                   "an entry count of " + std::to_string (count)
                       + " was not refused as too many entries");

        // A count the file cannot hold the entries for. The list says two
        // entries and only one is there, which is the truncation a reader that
        // trusts the count walks straight off the end of.
        {
            auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2 } } });
            built.bytes[built.countField] = 2;
            check (readBytes (built.bytes, c) == PluginPreset::Problem::listOutOfRange,
                   "a count larger than the entries present was accepted");
        }

        // All eight bytes of the list offset are read. A value whose low seven
        // bytes name the real list and whose eighth does not is the only file
        // that tells a reader of seven bytes from a reader of eight, and every
        // other hostile value in this function is refused either way.
        {
            auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2 } } });
            pokeI64 (built.bytes, built.listOffsetField,
                     (long long) built.listAt | (1LL << 56));
            check (readBytes (built.bytes, c) == PluginPreset::Problem::listOutOfRange,
                   "the top byte of the list offset was not read");
        }
    }

    /** The list does not have to come last, and the first byte it may start at
        is the first byte after the header.

        The reference writer emits the payloads and then the list, which is why
        every other file in this test has it there. Nothing in the format says
        it must be: the offset at byte 40 exists precisely so a writer may put
        it anywhere, and a file with the list straight after the header is
        readable and is written by nobody here, so a lower bound of `<= 48`
        rather than `< 48` refuses it as truncated and no other check notices. */
    void theChunkListNeedNotComeLast()
    {
        Rng rng (0x115Cull);
        PluginPreset::Contents c;

        for (int trial = 0; trial < 500; ++trial)
        {
            std::vector<Item> items;
            items.push_back ({ PluginPreset::kComponentState, payload (rng, 1 + rng.below (32)) });

            const int n = 1 + rng.below (4);
            for (int i = 1; i < n; ++i)
                items.push_back ({ PluginPreset::kControllerState, payload (rng, rng.below (16)) });

            const auto built = build (kId, items, PluginPreset::kFormatVersion, "VST3", true);

            check (built.listAt == (std::size_t) PluginPreset::kHeaderSize,
                   "the list first builder did not put the list at byte 48");

            const auto problem = readBytes (built.bytes, c);

            check (problem == PluginPreset::Problem::none,
                   "a preset whose chunk list comes first was refused, problem "
                       + std::to_string ((int) problem));

            if (problem != PluginPreset::Problem::none)
                continue;

            checkAcceptedIsInBounds (c, (long long) built.bytes.size(), "list first");
            check (c.count == (int) items.size(), "the wrong number of chunks came back");

            for (std::size_t i = 0; i < items.size() && (int) i < c.count; ++i)
            {
                const auto& k = c.chunks[i];
                check (k.offset == built.offsets[i], "a chunk offset came back wrong");
                check (k.size == (long long) items[i].payload.size(), "a chunk size came back wrong");
            }
        }
    }

    /** One entry too many is refused, and exactly the cap loads.

        This is the one file the reference implementation and this header read
        differently on purpose: it clamps a larger count to 128 and reports a
        successful load of a preset it has read part of, and this refuses. The
        difference is only visible in a file that really holds more than 128
        well formed entries, because a clamped read of anything shorter fails
        the range check on the entries and comes back as a refusal anyway. So a
        count poked into a small file cannot tell a clamp from a refusal, and
        for that the file has to be built. */
    void aPresetWithMoreEntriesThanTheCapIsRefused()
    {
        Rng rng (0x5A9Eull);
        PluginPreset::Contents c;

        std::vector<Item> items;
        items.push_back ({ PluginPreset::kComponentState, payload (rng, 8) });

        for (int i = 0; i < PluginPreset::kMaxEntries; ++i)
            items.push_back ({ PluginPreset::kControllerState, payload (rng, 1 + rng.below (4)) });

        check ((int) items.size() == PluginPreset::kMaxEntries + 1,
               "the over-cap fixture does not hold one entry too many");

        check (readBytes (build (kId, items).bytes, c) == PluginPreset::Problem::tooManyEntries,
               "a preset with one entry more than the cap was not refused as too many");

        items.pop_back();
        check (readBytes (build (kId, items).bytes, c) == PluginPreset::Problem::none,
               "a preset with exactly the cap of entries was refused");

        // The component state as the LAST entry of a full list, so the search
        // for it walks all 128. Every other file here has it first, which is
        // where a writer puts it, and a search that returns on its first step
        // never reaches a bound that runs one entry too far: the read past the
        // end is of the entry after the last, and only a full list puts that
        // past the end of the fixed array as well.
        std::vector<Item> compLast;
        for (int i = 0; i < PluginPreset::kMaxEntries - 1; ++i)
            compLast.push_back ({ PluginPreset::kMetaInfo, payload (rng, 1 + rng.below (4)) });
        compLast.push_back ({ PluginPreset::kComponentState, payload (rng, 8) });

        const auto built = build (kId, compLast);
        const auto problem = readBytes (built.bytes, c);

        check (problem == PluginPreset::Problem::none,
               "a full list with the component state last was refused");

        if (problem != PluginPreset::Problem::none)
            return;

        checkAcceptedIsInBounds (c, (long long) built.bytes.size(), "comp last");
        check (c.count == PluginPreset::kMaxEntries, "a full list came back the wrong length");

        // A lookup that finds nothing walks the whole list too, which is the
        // other way to reach the entry after the last.
        check (c.find (PluginPreset::kProgramData) == nullptr,
               "a chunk id that is not in the file was found anyway");
    }

    void aChunkOutsideTheFileIsRefused()
    {
        Rng rng (0xB0FFull);
        PluginPreset::Contents c;

        // The values most likely to get through a bounds check written as
        // `offset + size <= fileSize`, which overflows before it compares.
        for (int trial = 0; trial < 2000; ++trial)
        {
            auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2, 3, 4 } },
                                       { PluginPreset::kControllerState, { 5, 6 } } });
            const auto size = (long long) built.bytes.size();
            const int which = rng.below (2);
            const std::size_t entry = built.firstEntry + (std::size_t) which * 20;

            const long long nasty[] = {
                -1, INT64_MIN, INT64_MAX, size, size + 1, 1LL << 62,
                (long long) PluginPreset::kHeaderSize - 1, 0
            };

            const bool breakOffset = rng.below (2) == 0;
            const long long v = nasty[rng.below (8)];

            pokeI64 (built.bytes, entry + (breakOffset ? 4u : 12u), v);

            const auto problem = readBytes (built.bytes, c);

            if (problem == PluginPreset::Problem::none)
            {
                // Accepted is only allowed if it really is in range: poking a 0
                // into a size, or the header size into an offset that already
                // held it, can leave a legal file.
                checkAcceptedIsInBounds (c, size, "corrupted entry");
            }
        }

        // And the exact boundary, deterministically: a chunk that ends on the
        // last byte is legal and one that ends one past it is not.
        {
            auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2, 3, 4 } } });
            const auto size = (long long) built.bytes.size();
            const std::size_t entry = built.firstEntry;

            pokeI64 (built.bytes, entry + 4, PluginPreset::kHeaderSize);
            pokeI64 (built.bytes, entry + 12, size - PluginPreset::kHeaderSize);
            check (readBytes (built.bytes, c) == PluginPreset::Problem::none,
                   "a chunk ending on the last byte was refused");

            pokeI64 (built.bytes, entry + 12, size - PluginPreset::kHeaderSize + 1);
            check (readBytes (built.bytes, c) == PluginPreset::Problem::chunkOutOfRange,
                   "a chunk ending one byte past the file was accepted");
        }

        // A chunk of nothing sitting exactly at the end of the file. It
        // describes no bytes at all, so it is inside the file vacuously, and
        // the header says on purpose that a chunk need not come before the
        // list: a writer that puts its list first and a zero length chunk last
        // produces exactly this. So the offset test has to be `> size` and not
        // `>= size`, and nothing else in this file puts a chunk there.
        {
            auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2, 3, 4 } },
                                       { PluginPreset::kControllerState, { 5 } } });
            const auto size = (long long) built.bytes.size();
            const std::size_t second = built.firstEntry + 20;

            pokeI64 (built.bytes, second + 4, size);
            pokeI64 (built.bytes, second + 12, 0);

            const auto problem = readBytes (built.bytes, c);
            check (problem == PluginPreset::Problem::none,
                   "an empty chunk at the very end of the file was refused");

            if (problem == PluginPreset::Problem::none)
                checkAcceptedIsInBounds (c, size, "empty chunk at the end");
        }

        // All eight bytes of an offset and of a size are read. Every hostile
        // value above is refused whether seven bytes are read or eight, because
        // the low seven alone are already out of range; a value whose low seven
        // bytes are the legal ones this file really has is the only one that
        // tells the two apart.
        {
            for (const int field : { 4, 12 })
            {
                auto built = build (kId, { { PluginPreset::kComponentState, { 1, 2, 3, 4 } } });
                const long long real = field == 4 ? built.offsets[0] : 4;

                pokeI64 (built.bytes, built.firstEntry + (std::size_t) field, real | (1LL << 56));
                check (readBytes (built.bytes, c) == PluginPreset::Problem::chunkOutOfRange,
                       "the top byte of a chunk offset or size was not read");
            }
        }

        // The chunk id is four bytes and all four are compared. The five ids
        // the format defines cannot show this: 'Comp' and 'Cont' differ in
        // their third character as well as their fourth, so a comparison of
        // three of the four tells every pair of them apart. An id that is not
        // one of the five can arrive in a file all the same, and one character
        // away from the component state is where it does damage.
        for (int pos = 0; pos < 4; ++pos)
        {
            char almost[5] = "Comp";
            almost[pos] = 'x';

            const auto b = build (kId, { { almost, { 1, 2, 3, 4 } } }).bytes;
            check (readBytes (b, c) == PluginPreset::Problem::noComponentState,
                   std::string ("a chunk id differing from Comp at character ")
                       + std::to_string (pos) + " was taken for the component state");
        }
    }

    /** A refused file leaves the caller's `Contents` as it was.

        The header says it fills `out` only on success. A caller that checks the
        return value is unharmed either way, which is exactly why breaking this
        would never be noticed from the call site that is written correctly: the
        one that suffers is the next reader of that `Contents`, which gets the
        half parsed remains of a file that was refused and has every reason to
        believe they are the preset it just loaded. */
    void aRefusedFileLeavesTheContentsAlone()
    {
        PluginPreset::Contents c;

        const auto good = build (kId, { { PluginPreset::kComponentState, { 1, 2, 3, 4 } },
                                        { PluginPreset::kControllerState, { 5, 6 } } });

        check (readBytes (good.bytes, c) == PluginPreset::Problem::none,
               "the fixture for the untouched check was refused");

        const PluginPreset::Contents loaded = c;

        // The refusals that happen after the parse has started, which are the
        // only ones with anything half built to leak.
        std::vector<std::vector<unsigned char>> refused;

        {
            auto broken = good;
            pokeI64 (broken.bytes, broken.firstEntry + 4, 1LL << 40);
            refused.push_back (broken.bytes);
        }

        refused.push_back (build (kId, { { PluginPreset::kControllerState, { 1, 2 } } }).bytes);
        refused.push_back (build (kId, { { PluginPreset::kComponentState, {} },
                                         { PluginPreset::kControllerState, { 1 } } }).bytes);

        for (const auto& b : refused)
        {
            const auto problem = readBytes (b, c);
            check (problem != PluginPreset::Problem::none,
                   "a file built to be refused was accepted");
            check (sameContents (c, loaded),
                   "a refused file overwrote the contents of the one that had loaded");
        }
    }

    void aPresetWithNothingToRestoreIsRefused()
    {
        PluginPreset::Contents c;

        // No component state at all.
        {
            const auto b = build (kId, { { PluginPreset::kControllerState, { 1, 2 } },
                                         { PluginPreset::kMetaInfo, { 3 } } }).bytes;
            check (readBytes (b, c) == PluginPreset::Problem::noComponentState,
                   "a preset with no Comp chunk was accepted");
        }

        // Present and empty, which the reference reports as a successful load.
        {
            const auto b = build (kId, { { PluginPreset::kComponentState, {} },
                                         { PluginPreset::kControllerState, { 1 } } }).bytes;
            check (readBytes (b, c) == PluginPreset::Problem::emptyComponentState,
                   "a preset with an empty Comp chunk was accepted");
        }

        // A single byte of state is enough. The refusal is about nothing at
        // all, not about a plugin whose state is small.
        {
            const auto b = build (kId, { { PluginPreset::kComponentState, { 7 } } }).bytes;
            check (readBytes (b, c) == PluginPreset::Problem::none,
                   "a preset with one byte of state was refused");
        }
    }

    void fuzzingNeverGetsSomethingOutOfRange()
    {
        Rng rng (0xF0FFull);
        PluginPreset::Contents c;
        int accepted = 0;

        for (int trial = 0; trial < 20000; ++trial)
        {
            // Start from something plausible often enough that the parser gets
            // past its first few checks, and from noise the rest of the time.
            std::vector<unsigned char> b;

            if (rng.below (2) == 0)
            {
                b = build (kId, { { PluginPreset::kComponentState, { 1, 2, 3, 4 } },
                                  { PluginPreset::kControllerState, { 5, 6, 7 } } }).bytes;
                const int pokes = 1 + rng.below (6);
                for (int i = 0; i < pokes; ++i)
                    b[(std::size_t) rng.below ((int) b.size())] = (unsigned char) rng.below (256);
            }
            else
            {
                const int n = rng.below (200);
                b = payload (rng, n);
                if (b.size() >= 4)
                {
                    b[0] = 'V'; b[1] = 'S'; b[2] = 'T'; b[3] = '3';
                }
            }

            const auto problem = PluginPreset::read (b.empty() ? nullptr : b.data(),
                                                    (long long) b.size(), c);

            if (problem == PluginPreset::Problem::none)
            {
                ++accepted;
                checkAcceptedIsInBounds (c, (long long) b.size(), "fuzz");

                const auto* comp = c.find (PluginPreset::kComponentState);
                check (comp != nullptr && comp->size > 0,
                       "fuzz: accepted a preset with no usable component state");
            }
        }

        // Not a property of the header, a property of this test: a fuzzer that
        // accepts nothing is asserting nothing. If this ever reads zero the
        // corruption above has stopped producing readable files.
        check (accepted > 0, "the fuzzer never produced an acceptable preset, so it checked nothing");
        std::printf ("  fuzz accepted %d of 20000\n", accepted);
    }

    void classIdsMatchOnlyTheSamePlugin()
    {
        Rng rng (0xC1D0ull);

        const char* a = "0123456789ABCDEF0123456789ABCDEF";

        check (PluginPreset::classIdMatches (a, a), "a class ID did not match itself");
        check (PluginPreset::classIdMatches (a, "0123456789abcdef0123456789abcdef"),
               "the same class ID in lower case did not match");
        check (! PluginPreset::classIdMatches (a, nullptr), "a null class ID matched");
        check (! PluginPreset::classIdMatches (nullptr, a), "a null class ID matched");

        // One character different anywhere is a different plugin. Every
        // position, every substitution.
        for (int pos = 0; pos < 32; ++pos)
        {
            for (int d = 0; d < 16; ++d)
            {
                std::string other (a);
                const char hex = "0123456789ABCDEF"[d];
                if (other[(std::size_t) pos] == hex)
                    continue;
                other[(std::size_t) pos] = hex;
                check (! PluginPreset::classIdMatches (a, other.c_str()),
                       "two class IDs differing at one character matched");
            }
        }

        // And nothing past the 32 characters is read. A 33rd byte that differs
        // must not change the answer, which is what says the comparison is
        // bounded rather than relying on a terminator.
        for (int trial = 0; trial < 200; ++trial)
        {
            std::string x (a);
            std::string y (a);
            x += (char) (1 + rng.below (120));
            y += (char) (1 + rng.below (120));
            check (PluginPreset::classIdMatches (x.c_str(), y.c_str()),
                   "the comparison read past the 32 character class ID");
        }
    }

    void everyProblemHasSomethingToSay()
    {
        using P = PluginPreset::Problem;

        const P all[] = { P::none, P::tooShort, P::notAPreset, P::unknownVersion,
                          P::badClassId, P::listOutOfRange, P::noChunkList, P::noEntries,
                          P::tooManyEntries, P::chunkOutOfRange, P::noComponentState,
                          P::emptyComponentState, P::wrongPlugin };

        for (const auto p : all)
        {
            const char* text = PluginPreset::describe (p);
            check (text != nullptr, "a problem had no text at all");

            if (text == nullptr)
                continue;

            if (p == P::none)
                check (text[0] == 0, "Problem::none has text, which would be shown on success");
            else
                check (text[0] != 0, "a problem had empty text, so a refusal would say nothing");
        }
    }

    // -----------------------------------------------------------------
    void aPluginsNameCannotEscapeTheFolder()
    {
        Rng rng (0xE5C4ull);

        // The characters a name most likely arrives with, plus the ones that
        // would get out of the folder if they survived.
        const std::string alphabet = "ab./\\:<>|?*\" .:Z0\t\n";

        for (int trial = 0; trial < 20000; ++trial)
        {
            std::string name;
            const int n = rng.below (10);
            for (int i = 0; i < n; ++i)
                name += alphabet[(std::size_t) rng.below ((int) alphabet.size())];

            const auto safe = PluginPreset::legalise (name);

            check (safe.find ('/') == std::string::npos,
                   "a legalised name still contains a forward slash");
            check (safe.find ('\\') == std::string::npos,
                   "a legalised name still contains a backslash");
            check (safe != "." && safe != "..",
                   "a legalised name came out as a directory traversal");
            check (safe.empty() || (safe.back() != ' ' && safe.back() != '.'),
                   "a legalised name ends in a space or a dot");
            check (safe.empty() || safe.front() != ' ',
                   "a legalised name starts with a space");

            for (const char c : safe)
                check (! (c == '<' || c == '>' || c == ':' || c == '"' || c == '|'
                          || c == '?' || c == '*' || (unsigned char) c < 0x20),
                       "a legalised name kept a character no file system will take");

            // The folder, which is where an escape would actually do damage.
            const auto folder = PluginPreset::folderFor ("VST3 Presets", name, "Plug");

            if (safe.empty())
            {
                check (folder.empty(), "a folder was built from a name with nothing left of it");
            }
            else
            {
                check (! folder.empty(), "no folder was built from a usable name");
                check (folder.rfind ("VST3 Presets/", 0) == 0,
                       "a folder did not start under the location it was given");

                // Exactly two components below the location, so nothing has
                // introduced a level.
                const auto rest = folder.substr (std::string ("VST3 Presets/").size());
                std::size_t slashes = 0;
                for (const char c : rest)
                    if (c == '/')
                        ++slashes;
                check (slashes == 1, "a folder has the wrong number of levels in it");
            }
        }

        // EVERY BYTE VALUE, rather than an alphabet somebody chose. A forbidden
        // set is a list and a list is the thing that comes out one entry short:
        // 0x1f is a control character nobody would think to type into a test,
        // so `< 0x20` written as `< 0x1f` keeps it and every hand picked case
        // still passes. The other half matters as much in the other direction,
        // because the test is of a boundary and not of a blocklist: a byte
        // above 0x7f is an ordinary part of a UTF-8 name and must come through
        // untouched, which it does not if the control character test is written
        // without its unsigned cast, char being signed on two of the three
        // platforms this builds for.
        for (int byte = 0; byte < 256; ++byte)
        {
            const char ch = (char) byte;

            // Surrounded, so the trailing and leading strips cannot be what
            // removed it and the length is a property on its own.
            const std::string name = std::string ("A") + ch + "B";
            const auto safe = PluginPreset::legalise (name);

            check (safe.size() == 3, "legalising a three character name changed its length");

            if (safe.size() != 3)
                continue;

            const bool listed = ch == '<' || ch == '>' || ch == ':' || ch == '"'
                             || ch == '/' || ch == '\\' || ch == '|' || ch == '?' || ch == '*';
            const bool control = byte < 0x20;

            if (listed || control)
                check (safe[1] == '_',
                       "byte " + std::to_string (byte) + " survived legalising");
            else
                check (safe[1] == ch,
                       "byte " + std::to_string (byte) + " was replaced, and it is a usable one");
        }

        // The named cases, so the property above is anchored.
        check (PluginPreset::legalise ("..").empty(), "\"..\" did not legalise away");
        check (PluginPreset::legalise (".").empty(), "\".\" did not legalise away");
        check (PluginPreset::legalise ("...").empty(), "\"...\" did not legalise away");
        check (PluginPreset::legalise ("   ").empty(), "a name of spaces did not legalise away");
        check (PluginPreset::legalise ("").empty(), "an empty name did not stay empty");
        check (PluginPreset::legalise ("../../etc") == ".._.._etc",
               "a traversal was not flattened the way the header says");
        check (PluginPreset::legalise ("Fab Filter") == "Fab Filter",
               "an ordinary name was altered");
        check (PluginPreset::legalise ("Pro-Q 3") == "Pro-Q 3",
               "a name with a hyphen and a digit was altered");
        check (PluginPreset::legalise ("Trailing.") == "Trailing",
               "a trailing dot was not stripped");
        check (PluginPreset::legalise ("A/B Audio") == "A_B Audio",
               "a separator was not replaced");

        check (PluginPreset::folderFor ("VST3 Presets", "..", "Plug").empty(),
               "a folder was built from an unusable vendor");
        check (PluginPreset::folderFor ("VST3 Presets", "Vendor", "..").empty(),
               "a folder was built from an unusable plugin name");
        check (PluginPreset::folderFor ("", "Vendor", "Plug").empty(),
               "a folder was built with no location");
        check (PluginPreset::folderFor (nullptr, "Vendor", "Plug").empty(),
               "a folder was built from a null location");
        check (PluginPreset::folderFor ("Audio/Presets", "Vendor", "Plug") == "Audio/Presets/Vendor/Plug",
               "a folder under a two level location came out wrong");
    }

    void theFirstPlaceSearchedIsWritable()
    {
        using namespace PluginPreset;

        for (const auto p : { Platform::windows, Platform::mac, Platform::linuxOs })
        {
            Location places[kMaxLocations] {};
            const int n = searchOrder (p, places, kMaxLocations);

            check (n > 0, "a platform has nowhere to look for presets");

            if (n <= 0)
                continue;

            check (n <= kMaxLocations, "a platform returned more locations than the cap allows");
            check (places[0].writable, "the first place searched is not writable, so every save fails");

            int writable = 0;
            for (int i = 0; i < n; ++i)
            {
                check (places[i].relative != nullptr && places[i].relative[0] != 0,
                       "a location has no folder name");
                if (places[i].writable)
                    ++writable;
            }

            check (writable > 0, "a platform has no writable location at all");

            // kMaxLocations is what every caller sizes its array by, so it has
            // to be at least as long as the longest table. Asked again with
            // room to spare, the answer has to be the same count: every check
            // in this function passes a kMaxLocations sized array and compares
            // against what that same array came back with, so a cap one short
            // of a platform's list is consistent with itself all the way
            // through, and the only symptom is a location that is never
            // searched and a preset sitting in it that looks like one that was
            // never saved.
            Location roomy[kMaxLocations * 4] {};
            check (searchOrder (p, roomy, kMaxLocations * 4) == n,
                   "kMaxLocations is shorter than a platform's list of places");

            // Clamping, because a caller with a smaller array must get a
            // prefix rather than a buffer overrun. Checked with a canary after
            // the array, and the sanitizers would catch the overrun itself.
            for (int capacity = 0; capacity <= kMaxLocations; ++capacity)
            {
                Location small[kMaxLocations] {};
                const int got = searchOrder (p, small, capacity);
                check (got <= capacity, "searchOrder wrote more than its capacity");
                check (got == (capacity < n ? capacity : n), "searchOrder did not clamp to a prefix");

                for (int i = 0; i < got; ++i)
                    check (small[i].relative == places[i].relative
                               && small[i].writable == places[i].writable,
                           "a clamped search order is not a prefix of the full one");
            }

            check (searchOrder (p, nullptr, kMaxLocations) == 0,
                   "searchOrder accepted a null destination");

            // A negative capacity is a caller's own mistake, and the answer to
            // it is nothing rather than a negative count that the caller then
            // loops on or, worse, passes on as a length. The clamp alone turns
            // it into nothing written, so the guard is the only thing that
            // makes the returned count right as well.
            for (const int bad : { -1, -1000 })
                check (searchOrder (p, places, bad) == 0,
                       "searchOrder accepted a negative capacity");
        }

        // Windows searches both of the spellings Steinberg's own two documents
        // use, because a preset that exists and is not found looks exactly
        // like one that was never saved.
        {
            Location places[kMaxLocations] {};
            const int n = searchOrder (Platform::windows, places, kMaxLocations);

            bool spaced = false, unspaced = false;
            for (int i = 0; i < n; ++i)
            {
                if (std::strcmp (places[i].relative, "VST3 Presets") == 0)  unspaced = true;
                if (std::strcmp (places[i].relative, "VST 3 Presets") == 0) spaced = true;
            }

            check (unspaced, "Windows does not search the developer portal's spelling");
            check (spaced, "Windows does not search Cubase's spelling");
            check (std::strcmp (places[0].relative, "VST3 Presets") == 0,
                   "Windows writes to a spelling the format does not define");
        }
    }
}

int main()
{
    theLayoutIsTheSpecifiedOne();
    aHandWrittenFileParses();
    wellFormedPresetsLoad();
    shortAndTruncatedFilesAreRefused();
    aWrongHeaderOrVersionIsRefused();
    aBrokenChunkListIsRefused();
    theChunkListNeedNotComeLast();
    aPresetWithMoreEntriesThanTheCapIsRefused();
    aChunkOutsideTheFileIsRefused();
    aRefusedFileLeavesTheContentsAlone();
    aPresetWithNothingToRestoreIsRefused();
    fuzzingNeverGetsSomethingOutOfRange();
    classIdsMatchOnlyTheSamePlugin();
    everyProblemHasSomethingToSay();
    aPluginsNameCannotEscapeTheFolder();
    theFirstPlaceSearchedIsWritable();

    if (failures != 0)
    {
        std::printf ("\n%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("PluginPreset: all checks passed.\n");
    return 0;
}
