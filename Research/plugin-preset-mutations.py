#!/usr/bin/env python3
"""
Mutation testing for the plugin preset container: Source/PluginPreset.h against
Tests/PluginPresetTest.cpp.

Each mutation is one deliberate, individually plausible mistake: a comparison
weakened by one, a guard dropped, a refusal turned into the reference's clamp,
a byte order reversed, a character left out of the forbidden set. The kind of
thing somebody writes believing it.

Why this header needs it. Every claim it makes fails quietly. A bounds check
written the obvious way, `offset + size > fileSize`, overflows before it
compares and hands a plugin a window onto whatever follows the buffer; nothing
errors and nothing crackles. A class ID comparison that is one character short
matches a plugin it should not, and the only symptom is somebody else's
serialised state going into a `setState` that is under no obligation to survive
it. A forbidden character left out of `legalise` puts the preset folder
somewhere else entirely. None of those announces itself, so the only evidence
that the test can see them is a run where they are put there on purpose.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, float-cast-overflow and _GLIBCXX_ASSERTIONS included.
CLAUDE.md records that four deliberate breakages of bounds checks elsewhere in
this project looked like they survived and every one of them was an out of
bounds read that the sanitized suite catches and a plain -O2 build does not. A
mutation harness weaker than the real test run reports gaps that are not there
and hides the ones that are. That matters more here than almost anywhere else
in the project, because half of what this header does is refuse to read memory
it was not given, so half of what a mutation does is read it.

The whole of Source is copied and the mutation applied in the copy, rather than
putting one mutated header on an include path ahead of the real tree: a quoted
include resolves against the directory of the including file before any -I
path, so a shadowed header is invisible to anything beside it.

    python3 Research/plugin-preset-mutations.py          all mutations
    python3 Research/plugin-preset-mutations.py 3 11     just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Exactly Tests/run.sh's flags. float-cast-overflow is named separately there
# because GCC leaves it out of -fsanitize=undefined, and _GLIBCXX_ASSERTIONS is
# what catches a subscript one past the end of a std::array that is a member of
# an object, which address sanitizer cannot see.
FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined,float-cast-overflow", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined,float-cast-overflow",
    "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

TESTS = ["PluginPresetTest.cpp"]

# (short name, what it breaks, text to find, text to put there)
MUTATIONS = [
    # ---- read(): the entry loop's bounds, which are the whole point --------
    # Four comparisons stand between a plugin and a window onto memory past the
    # end of the buffer. Each is weakened in both directions and each is
    # dropped, because a reader of the line cannot tell a redundant clause from
    # a load bearing one by looking.
    ('chunk may start in the header', 'a chunk pointed into the 48 byte header',
     '            if (chunk.offset < kHeaderSize || chunk.size < 0',
     '            if (chunk.size < 0'),

    ('chunk may not start at the header end', 'the first legal offset, which every real file uses',
     '            if (chunk.offset < kHeaderSize || chunk.size < 0',
     '            if (chunk.offset <= kHeaderSize || chunk.size < 0'),

    ('negative chunk size allowed', 'a size of -1, which passes every other clause',
     '            if (chunk.offset < kHeaderSize || chunk.size < 0\n'
     '                || chunk.offset > size || chunk.size > size - chunk.offset)',
     '            if (chunk.offset < kHeaderSize\n'
     '                || chunk.offset > size || chunk.size > size - chunk.offset)'),

    ('zero chunk size refused', 'an absent controller state, which is ordinary',
     '            if (chunk.offset < kHeaderSize || chunk.size < 0\n',
     '            if (chunk.offset < kHeaderSize || chunk.size <= 0\n'),

    ('offset past the end allowed', 'the clause that short circuits before the subtraction',
     '                || chunk.offset > size || chunk.size > size - chunk.offset)',
     '                || chunk.size > size - chunk.offset)'),

    ('offset at the end refused', 'a zero length chunk sitting at the last byte',
     '                || chunk.offset > size || chunk.size > size - chunk.offset)',
     '                || chunk.offset >= size || chunk.size > size - chunk.offset)'),

    ('the naive bounds check', 'the overflow the header says it is written to avoid',
     '                || chunk.offset > size || chunk.size > size - chunk.offset)',
     '                || chunk.offset + chunk.size > size)'),

    ('chunk may end one past the file', 'the last byte, off by one',
     '                || chunk.offset > size || chunk.size > size - chunk.offset)',
     '                || chunk.offset > size || chunk.size > size - chunk.offset + 1)'),

    ('chunk must end before the last byte', 'a chunk that ends exactly on the last byte',
     '                || chunk.offset > size || chunk.size > size - chunk.offset)',
     '                || chunk.offset > size || chunk.size >= size - chunk.offset)'),

    ('no bounds check on an entry at all', 'every one of the four comparisons',
     '            if (chunk.offset < kHeaderSize || chunk.size < 0\n'
     '                || chunk.offset > size || chunk.size > size - chunk.offset)\n'
     '                return Problem::chunkOutOfRange;',
     '            (void) size;'),

    ('the entry loop runs one too far', 'the entry count as a bound',
     '        for (int i = 0; i < count; ++i)\n'
     '        {\n'
     '            const auto* e = list + kListHeaderSize + (long long) i * kEntrySize;',
     '        for (int i = 0; i <= count; ++i)\n'
     '        {\n'
     '            const auto* e = list + kListHeaderSize + (long long) i * kEntrySize;'),

    ('entries are 16 bytes', 'the four byte id a reader who forgot it would leave out',
     '    inline constexpr long long kEntrySize      = 4 + kOffsetSize + kOffsetSize;',
     '    inline constexpr long long kEntrySize      = kOffsetSize + kOffsetSize;'),

    ('the size is read from the offset field', 'the second int64 of an entry',
     '            chunk.size   = readInt64 (e + 4 + kOffsetSize);',
     '            chunk.size   = readInt64 (e + 4);'),

    # ---- read(): where the chunk list is ----------------------------------
    ('the list may sit in the header', 'the lower bound on the list offset',
     '        if (listOffset < kHeaderSize || listOffset > size - kListHeaderSize)',
     '        if (listOffset > size - kListHeaderSize)'),

    ('the list may not sit at the header end', 'a list written straight after the header',
     '        if (listOffset < kHeaderSize || listOffset > size - kListHeaderSize)',
     '        if (listOffset <= kHeaderSize || listOffset > size - kListHeaderSize)'),

    ('the list header may straddle the end', 'the eight bytes of id and count',
     '        if (listOffset < kHeaderSize || listOffset > size - kListHeaderSize)',
     '        if (listOffset < kHeaderSize)'),

    ('the list header may end one past the file', 'the straddle, off by one',
     '        if (listOffset < kHeaderSize || listOffset > size - kListHeaderSize)',
     '        if (listOffset < kHeaderSize || listOffset > size - kListHeaderSize + 1)'),

    ('the list header may not end on the last byte', 'the straddle check, one too strict',
     '        if (listOffset < kHeaderSize || listOffset > size - kListHeaderSize)',
     '        if (listOffset < kHeaderSize || listOffset >= size - kListHeaderSize)'),

    ('the list range check added instead of subtracted', 'the overflow a file can ask for',
     '        if (listOffset < kHeaderSize || listOffset > size - kListHeaderSize)',
     '        if (listOffset < kHeaderSize || listOffset + kListHeaderSize > size)'),

    ('the entries themselves are not bounded', 'the check that the count fits in the file',
     '        if (listOffset > size - kListHeaderSize - (long long) count * kEntrySize)\n'
     '            return Problem::listOutOfRange;',
     '        (void) 0;'),

    ('the entries are bounded without their id bytes', 'four bytes an entry',
     '        if (listOffset > size - kListHeaderSize - (long long) count * kEntrySize)',
     '        if (listOffset > size - kListHeaderSize - (long long) count * kOffsetSize * 2)'),

    ('the list id is not checked', 'the four bytes that say a list is there',
     '        if (list[0] != \'L\' || list[1] != \'i\' || list[2] != \'s\' || list[3] != \'t\')\n'
     '            return Problem::noChunkList;',
     '        (void) 0;'),

    # ---- read(): the entry count ------------------------------------------
    # The reference clamps and reads on. The header refuses, and says why: one
    # of the two would otherwise read 128 of 200 entries and call the result
    # valid while this read all 200.
    ('too many entries clamped, as the reference does', 'the refusal the header argues for',
     '        const std::int32_t count = readInt32 (list + 4);\n'
     '\n'
     '        if (count <= 0)\n'
     '            return Problem::noEntries;',
     '        std::int32_t count = readInt32 (list + 4);\n'
     '\n'
     '        if (count <= 0)\n'
     '            return Problem::noEntries;\n'
     '\n'
     '        if (count > kMaxEntries)\n'
     '            count = kMaxEntries;'),

    ('a list of nothing is allowed', 'the zero count the reference also refuses',
     '        if (count <= 0)\n            return Problem::noEntries;',
     '        if (count < 0)\n            return Problem::noEntries;'),

    ('the entry cap is not enforced', 'every bound on the count above zero',
     '        if (count > kMaxEntries)\n            return Problem::tooManyEntries;',
     '        (void) 0;'),

    ('the cap is off by one', 'a count of exactly the cap, which the array holds',
     '        if (count > kMaxEntries)\n            return Problem::tooManyEntries;',
     '        if (count >= kMaxEntries)\n            return Problem::tooManyEntries;'),

    ('the cap is one too lax', 'the last slot of the fixed array',
     '        if (count > kMaxEntries)\n            return Problem::tooManyEntries;',
     '        if (count > kMaxEntries + 1)\n            return Problem::tooManyEntries;'),

    # ---- read(): identity and version -------------------------------------
    ('the format version is not checked', 'a version 99 file parsed under version 1\'s map',
     '        if (readInt32 (data + kHeaderIdSize) != kFormatVersion)\n'
     '            return Problem::unknownVersion;',
     '        (void) 0;'),

    ('the class ID is not checked for hex', 'the field that says which plugin this came from',
     '        for (long long i = 0; i < kClassIdSize; ++i)\n'
     '            if (! isHexDigit ((char) data[kHeaderIdSize + kVersionSize + i]))\n'
     '                return Problem::badClassId;',
     '        (void) 0;'),

    ('the class ID hex check stops a character early', 'the last of the 32 characters',
     '        for (long long i = 0; i < kClassIdSize; ++i)\n'
     '            if (! isHexDigit ((char) data[kHeaderIdSize + kVersionSize + i]))',
     '        for (long long i = 0; i < kClassIdSize - 1; ++i)\n'
     '            if (! isHexDigit ((char) data[kHeaderIdSize + kVersionSize + i]))'),

    ('the class ID is copied from the version field', 'where in the header the identity sits',
     '            parsed.classId[(std::size_t) i] = (char) data[kHeaderIdSize + kVersionSize + i];',
     '            parsed.classId[(std::size_t) i] = (char) data[kHeaderIdSize + i];'),

    ('the header id is not checked', 'the four bytes that say this is a preset',
     '        if (data[0] != \'V\' || data[1] != \'S\' || data[2] != \'T\' || data[3] != \'3\')\n'
     '            return Problem::notAPreset;',
     '        (void) 0;'),

    ('a buffer shorter than a header is read', 'the one check that makes the rest safe',
     '        if (data == nullptr || size < kHeaderSize)',
     '        if (data == nullptr)'),

    # ---- read(): a preset with nothing to restore -------------------------
    ('a preset with no component state loads', 'the chunk that IS the preset',
     '        if (comp == nullptr)\n            return Problem::noComponentState;',
     '        if (comp == nullptr && false)\n            return Problem::noComponentState;'),

    ('an empty component state loads', 'the zero length chunk the reference calls a success',
     '        if (comp->size == 0)\n            return Problem::emptyComponentState;',
     '        if (comp->size < 0)\n            return Problem::emptyComponentState;'),

    ('out is filled before the entries are checked', 'filling out only on success',
     '        Contents parsed;\n        parsed.count = count;',
     '        Contents parsed;\n        parsed.count = count;\n        out = parsed;'),

    # ---- Contents::find ----------------------------------------------------
    ('find compares three of the four id bytes', 'Comp against Cont, which differ only at the last',
     '                if (c.id[0] == wanted[0] && c.id[1] == wanted[1]\n'
     '                    && c.id[2] == wanted[2] && c.id[3] == wanted[3])',
     '                if (c.id[0] == wanted[0] && c.id[1] == wanted[1]\n'
     '                    && c.id[2] == wanted[2])'),

    ('find reads one entry past the count', 'the fixed array\'s last slot',
     '            for (int i = 0; i < count; ++i)\n'
     '            {\n'
     '                const auto& c = chunks[(std::size_t) i];',
     '            for (int i = 0; i <= count; ++i)\n'
     '            {\n'
     '                const auto& c = chunks[(std::size_t) i];'),

    # ---- classIdMatches ----------------------------------------------------
    ('class IDs always match', 'the only thing standing between two plugins\' states',
     '        for (std::size_t i = 0; i < (std::size_t) kClassIdSize; ++i)\n'
     '            if (fold (a[i]) != fold (b[i]))\n'
     '                return false;',
     '        (void) fold;'),

    ('the case fold is dropped', 'equivalence with a comparison of sixteen raw bytes',
     '            if (fold (a[i]) != fold (b[i]))',
     '            if (a[i] != b[i])'),

    ('the fold only folds half the alphabet', 'the letters a class ID is actually made of',
     '            return (c >= \'a\' && c <= \'z\') ? (char) (c - \'a\' + \'A\') : c;',
     '            return (c >= \'a\' && c <= \'e\') ? (char) (c - \'a\' + \'A\') : c;'),

    ('the fold shifts the wrong way', 'upper case folded out of the hex range',
     '            return (c >= \'a\' && c <= \'z\') ? (char) (c - \'a\' + \'A\') : c;',
     '            return (c >= \'A\' && c <= \'Z\') ? (char) (c - \'A\' + \'a\') : c;'),

    ('31 characters are compared', 'the last character of the class ID',
     '        for (std::size_t i = 0; i < (std::size_t) kClassIdSize; ++i)',
     '        for (std::size_t i = 0; i < (std::size_t) kClassIdSize - 1; ++i)'),

    ('33 characters are compared', 'the bound that says the field is not terminated',
     '        for (std::size_t i = 0; i < (std::size_t) kClassIdSize; ++i)',
     '        for (std::size_t i = 0; i <= (std::size_t) kClassIdSize; ++i)'),

    ('a null class ID matches', 'the guard before either pointer is read',
     '        if (a == nullptr || b == nullptr)\n            return false;',
     '        if (a == nullptr && b == nullptr)\n            return false;'),

    # ---- readInt32 / readInt64 --------------------------------------------
    ('readInt32 is big endian', 'the byte order the format fixes',
     '        return (std::int32_t) ((std::uint32_t) p[0]\n'
     '                             | ((std::uint32_t) p[1] << 8)\n'
     '                             | ((std::uint32_t) p[2] << 16)\n'
     '                             | ((std::uint32_t) p[3] << 24));',
     '        return (std::int32_t) ((std::uint32_t) p[3]\n'
     '                             | ((std::uint32_t) p[2] << 8)\n'
     '                             | ((std::uint32_t) p[1] << 16)\n'
     '                             | ((std::uint32_t) p[0] << 24));'),

    ('readInt32 shifts its top byte 23', 'one bit of the most significant byte',
     '                             | ((std::uint32_t) p[3] << 24));',
     '                             | ((std::uint32_t) p[3] << 23));'),

    ('readInt32 shifts through a signed int', 'the unsigned cast that keeps the shift defined',
     '                             | ((std::uint32_t) p[3] << 24));',
     '                             | ((std::int32_t) p[3] << 24));'),

    ('readInt64 is big endian', 'the byte order the format fixes',
     '        for (int i = 7; i >= 0; --i)',
     '        for (int i = 0; i < 8; ++i)'),

    ('readInt64 shifts by seven', 'a byte is eight bits',
     '            v = (v << 8) | (std::uint64_t) p[i];',
     '            v = (v << 7) | (std::uint64_t) p[i];'),

    ('readInt64 reads seven bytes', 'the top byte of an int64',
     '        for (int i = 7; i >= 0; --i)',
     '        for (int i = 6; i >= 0; --i)'),

    # ---- isHexDigit --------------------------------------------------------
    ('lower case hex is not a hex digit', 'the case the header accepts on purpose',
     '        return (c >= \'0\' && c <= \'9\') || (c >= \'A\' && c <= \'F\') || (c >= \'a\' && c <= \'f\');',
     '        return (c >= \'0\' && c <= \'9\') || (c >= \'A\' && c <= \'F\');'),

    ('hex stops at E', 'the last digit of the alphabet',
     '(c >= \'A\' && c <= \'F\')',
     '(c >= \'A\' && c <= \'E\')'),

    ('hex stops at 8', 'the last decimal digit',
     'return (c >= \'0\' && c <= \'9\')',
     'return (c >= \'0\' && c <= \'8\')'),

    ('G is a hex digit', 'the upper end of the alphabet',
     '(c >= \'A\' && c <= \'F\')',
     '(c >= \'A\' && c <= \'G\')'),

    # ---- legalise: a name from a plugin cannot escape the folder -----------
    ('forward slash survives', 'the separator that moves the folder elsewhere',
     '                                || c == \'/\' || c == \'\\\\\' || c == \'|\' || c == \'?\'',
     '                                || c == \'\\\\\' || c == \'|\' || c == \'?\''),

    ('backslash survives', 'the separator one of the three platforms uses',
     '                                || c == \'/\' || c == \'\\\\\' || c == \'|\' || c == \'?\'',
     '                                || c == \'/\' || c == \'|\' || c == \'?\''),

    ('a colon survives', 'the drive separator on Windows',
     '            const bool forbidden = c == \'<\' || c == \'>\' || c == \':\' || c == \'"\'',
     '            const bool forbidden = c == \'<\' || c == \'>\' || c == \'"\''),

    ('a double quote survives', 'Ardour\'s addition to the SDK\'s own list',
     '            const bool forbidden = c == \'<\' || c == \'>\' || c == \':\' || c == \'"\'',
     '            const bool forbidden = c == \'<\' || c == \'>\' || c == \':\''),

    ('an asterisk survives', 'a wildcard in a folder name',
     '                                || c == \'*\' || (unsigned char) c < 0x20;',
     '                                || (unsigned char) c < 0x20;'),

    ('control characters survive', 'the mangled string from a plugin',
     '                                || c == \'*\' || (unsigned char) c < 0x20;',
     '                                || c == \'*\';'),

    ('the control character test is off by one', 'the space, which is not a control character',
     '                                || c == \'*\' || (unsigned char) c < 0x20;',
     '                                || c == \'*\' || (unsigned char) c < 0x1f;'),

    ('the control character test is signed', 'every byte above 0x7f, which is ordinary UTF-8',
     '                                || c == \'*\' || (unsigned char) c < 0x20;',
     '                                || c == \'*\' || c < 0x20;'),

    ('a trailing dot is kept', 'the name that legalises to ".." one level up',
     '        while (! out.empty() && (out.back() == \' \' || out.back() == \'.\'))',
     '        while (! out.empty() && out.back() == \' \')'),

    ('a trailing space is kept', 'the character Windows will not keep at the end',
     '        while (! out.empty() && (out.back() == \' \' || out.back() == \'.\'))',
     '        while (! out.empty() && out.back() == \'.\')'),

    ('only one trailing character is stripped', 'a while loop, which "..." needs all of',
     '        while (! out.empty() && (out.back() == \' \' || out.back() == \'.\'))',
     '        if (! out.empty() && (out.back() == \' \' || out.back() == \'.\'))'),

    ('leading spaces are kept', 'a folder that sorts before everything for no visible reason',
     '        std::size_t first = 0;\n'
     '        while (first < out.size() && out[first] == \' \')\n'
     '            ++first;\n'
     '\n'
     '        return out.substr (first);',
     '        return out;'),

    ('the leading strip runs past the end', 'the bound on a loop over a string',
     '        while (first < out.size() && out[first] == \' \')',
     '        while (first <= out.size() && out[first] == \' \')'),

    # ---- folderFor ---------------------------------------------------------
    ('an unusable vendor name gets a folder', 'the refusal that keeps the nameless apart',
     '        if (v.empty() || p.empty() || relative == nullptr || *relative == 0)',
     '        if (p.empty() || relative == nullptr || *relative == 0)'),

    ('an unusable plugin name gets a folder', 'the same refusal for the other name',
     '        if (v.empty() || p.empty() || relative == nullptr || *relative == 0)',
     '        if (v.empty() || relative == nullptr || *relative == 0)'),

    ('a null location is dereferenced', 'the order of the null check and the read through it',
     '        if (v.empty() || p.empty() || relative == nullptr || *relative == 0)',
     '        if (v.empty() || p.empty() || *relative == 0 || relative == nullptr)'),

    ('the folder is one level deep', 'the vendor folder the layout puts above the plugin',
     '        return std::string (relative) + "/" + v + "/" + p;',
     '        return std::string (relative) + "/" + p;'),

    ('the folder is built with a backslash', 'the separator every platform\'s file layer takes',
     '        return std::string (relative) + "/" + v + "/" + p;',
     '        return std::string (relative) + "\\\\" + v + "\\\\" + p;'),

    ('the names are used unlegalised', 'the boundary this header exists to be',
     '        const auto v = legalise (vendor);\n        const auto p = legalise (plugin);',
     '        const auto v = vendor;\n        const auto p = plugin;'),

    # ---- searchOrder -------------------------------------------------------
    ('the first Windows place is read only', 'every save failing, silently',
     '            { Base::documents,      "VST3 Presets",  true  },',
     '            { Base::documents,      "VST3 Presets",  false },'),

    ('the first Windows place is Cubase\'s spelling', 'the spelling the format defines',
     '            { Base::documents,      "VST3 Presets",  true  },\n'
     '            { Base::roamingAppData, "VST3 Presets",  true  },\n'
     '            { Base::documents,      "VST 3 Presets", false },',
     '            { Base::documents,      "VST 3 Presets", true  },\n'
     '            { Base::roamingAppData, "VST3 Presets",  true  },\n'
     '            { Base::documents,      "VST3 Presets",  false },'),

    ('Cubase\'s spelling is not searched', 'the preset that exists and is not found',
     '            { Base::documents,      "VST 3 Presets", false },\n',
     ''),

    ('the capacity clamp is gone', 'a caller with a smaller array',
     '        if (n > capacity)\n            n = capacity;',
     '        (void) 0;'),

    ('the clamp is off by one', 'a prefix one longer than the array',
     '        if (n > capacity)\n            n = capacity;',
     '        if (n > capacity + 1)\n            n = capacity;'),

    ('the null destination is written to', 'the guard before the copy',
     '        if (out == nullptr || capacity <= 0)\n            return 0;',
     '        (void) 0;'),

    ('a non positive capacity is not refused', 'the guard on a capacity of zero or less',
     '        if (out == nullptr || capacity <= 0)\n            return 0;',
     '        if (out == nullptr)\n            return 0;'),

    ('the mac table is returned for Linux', 'which platform gets which layout',
     '        else if (platform == Platform::linuxOs)\n'
     '        {\n'
     '            table = linuxTable;',
     '        else if (platform == Platform::linuxOs)\n'
     '        {\n'
     '            table = mac;'),

    # ---- describe ----------------------------------------------------------
    ('every refusal says nothing', 'the words a person can act on',
     '            case Problem::tooShort:            return "That file is too small to be a plug-in preset.";',
     '            case Problem::tooShort:            return "";'),

    ('success has something to say', 'the empty string a successful load shows',
     '            case Problem::none:                return "";',
     '            case Problem::none:                return "Loaded.";'),

    # ---- a second pass, aimed at what the first pass left uncovered --------
    ('the length check is one byte short', 'the last byte of the list offset field',
     '        if (data == nullptr || size < kHeaderSize)',
     '        if (data == nullptr || size < kHeaderSize - 1)'),

    ('an entry is found without the list header', 'the eight bytes of id and count before the entries',
     '            const auto* e = list + kListHeaderSize + (long long) i * kEntrySize;',
     '            const auto* e = list + (long long) i * kEntrySize;'),

    ('out is never filled', 'the one assignment the caller reads its answer from',
     '        out = parsed;\n        return Problem::none;',
     '        return Problem::none;'),

    ('the forbidden test is inverted', 'which characters are the usable ones',
     '            out += forbidden ? \'_\' : c;',
     '            out += forbidden ? c : \'_\';'),

    ('an empty location builds a folder', 'the refusal on a location with no name',
     '        if (v.empty() || p.empty() || relative == nullptr || *relative == 0)',
     '        if (v.empty() || p.empty() || relative == nullptr)'),

    ('the location cap is smaller than a table', 'the array every caller sizes by this',
     '    inline constexpr int kMaxLocations = 6;',
     '    inline constexpr int kMaxLocations = 4;'),
]


def run_one(index):
    name, breaks, old, new = MUTATIONS[index]

    with tempfile.TemporaryDirectory() as work:
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(source, "PluginPreset.h")
        text = open(path).read()

        if text.count(old) != 1:
            return (index, name, breaks, "ANCHOR",
                    "the text to mutate appears %d times" % text.count(old))

        open(path, "w").write(text.replace(old, new, 1))

        env = dict(os.environ)
        env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1"

        noticed = []

        for test in TESTS:
            binary = os.path.join(work, test.replace(".cpp", ""))

            compiled = subprocess.run(
                [os.environ.get("CXX", "g++")] + FLAGS
                + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
                   "-I", source,
                   "-o", binary, os.path.join(ROOT, "Tests", test)],
                capture_output=True, text=True)

            if compiled.returncode != 0:
                return (index, name, breaks, "NO BUILD",
                        (compiled.stderr.strip().splitlines() or [""])[-1])

            try:
                ran = subprocess.run([binary], capture_output=True, text=True,
                                     timeout=900, env=env)
            except subprocess.TimeoutExpired:
                noticed.append(test.replace("Test.cpp", "") + " did not finish")
                continue

            if ran.returncode != 0:
                lines = [l for l in ran.stdout.splitlines() if "FAIL" in l]
                if not lines:
                    # A sanitizer abort prints to stderr and never reaches a
                    # check at all, which is a catch and is worth saying so.
                    lines = [l for l in ran.stderr.splitlines()
                             if "runtime error" in l or "ERROR: " in l or "Assertion" in l]
                detail = lines[0].strip() if lines else "exited %d" % ran.returncode
                noticed.append("%s: %s" % (test.replace("Test.cpp", ""), detail[:120]))

        if noticed:
            return (index, name, breaks, "CAUGHT", " | ".join(noticed))

        return (index, name, breaks, "SURVIVED", "")


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(len(MUTATIONS)))

    print("running %d mutation(s) against %s\n" % (len(wanted), ", ".join(TESTS)))

    results = []

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for result in pool.map(run_one, wanted):
            results.append(result)
            index, name, breaks, verdict, detail = result
            print("%-10s %2d  %-46s  %s" % (verdict, index, name, detail))
            sys.stdout.flush()

    caught = sum(1 for r in results if r[3] == "CAUGHT")
    nobuild = sum(1 for r in results if r[3] == "NO BUILD")
    survived = [r for r in results if r[3] == "SURVIVED"]
    anchor = [r for r in results if r[3] == "ANCHOR"]

    print("\n%d tried, %d caught, %d did not build, %d survived"
          % (len(results), caught, nobuild, len(survived)))

    if anchor:
        print("\n%d anchor(s) no longer match the header:" % len(anchor))
        for index, name, breaks, _, detail in anchor:
            print("  %2d  %-46s  %s" % (index, name, detail))

    if survived:
        print("\nsurvivors, each of which is either a gap in the test or a"
              " genuine no-op:")
        for index, name, breaks, _, _ in survived:
            print("  %2d  %-46s  breaks: %s" % (index, name, breaks))

    return 1 if survived or anchor else 0


if __name__ == "__main__":
    sys.exit(main())
