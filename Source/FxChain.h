#pragma once
#include "FxMove.h"
#include "SlotMix.h"

//==============================================================================
/** An insert's whole effect rack, saved to a file and loaded back.

    The studio can already save one plugin's settings as a real `.vstpreset`.
    What a person actually builds is not one plugin: a vocal chain is four of
    them in an order, two blended and one bypassed, and until this header that
    arrangement existed inside one `.ahp` file and nowhere else. Carrying it to
    the next song meant opening the old project and rebuilding the rack slot by
    slot.

    Everything in here is arithmetic over which slot holds what, so it carries no
    JUCE and a test can sweep it. The XML, the file and the plugins are at the
    call site, the same division `PluginPreset.h` draws: the part that decides
    what happens is tested, the part that applies it is a few lines.

    WHAT A CHAIN PRESET IS, AND WHAT IT DELIBERATELY IS NOT

    It is the insert rack and nothing else. The references closest to this
    feature say so in their own words. Steinberg's `.fxchainpreset` saves "all
    insert rack settings" (Cubase/Nuendo 12 Operation Manual, "Saving/Loading FX
    Chain Presets"). PreSonus: an FX Chain lets you "save the exact setup of the
    Inserts on a Channel, so that the entire chain of effects, ... including all
    settings, can be recalled instantly for later re-use" (Studio One 5 Reference
    Manual, "FX Chains"). And seventy real `.RfxChain` files carry no track level
    token at all: no `VOLPAN`, no `AUXRECV`, no `MAINSEND`.

    So the fader, the pan, the sends, the input trim and the routing are not in
    here. They belong to a larger tier that Cubase calls a track preset
    (documented as inserts, EQ, "Volume and pan", "Input gain and phase") and
    Ardour calls a route template. Putting them in a chain preset means a recall
    that moves the mix, which is not what somebody reaching for a vocal chain is
    asking for.

    THERE IS NO INTERCHANGE FORMAT FOR A CHAIN, AND THAT IS STATED RATHER THAN
    IMPLIED. Every reference invented a private one: `.RfxChain`,
    `.fxchainpreset`, `.trackpreset`, `.cst`, `.adg`, Ardour's `.template`, and
    none of them opens in any of the others. Steinberg's preset format cannot be
    one, and its own reference implementation is what says so: the header carries
    exactly one 32 byte class ID (`public.sdk/source/vst/vstpresetfile.h`, the
    format diagram at lines 30-57), the five chunk types
    (`vstpresetfile.cpp:26-32`) all belong to that one class, `savePreset` takes
    a single `IComponent*`, and the sanctioned preset directories are per plugin
    by construction. Nothing in `moduleinfo` knows what a chain is. That is why
    the single plugin preset is a real `.vstpreset` and this is the studio's own
    format: for one plugin a published standard exists and is worth obeying, and
    for a chain there is nothing to obey.

    The file is written as the same `<FX>` and `<HOSTED>` elements an `.ahp`
    carries, through `ProjectIO`'s own `writePlugin`, so there is one
    description of how a hosted plugin is serialised and a chain inherits the
    placeholder a project already has for a plugin this computer cannot start.

    **It does not read them by the same route, and that is a real limitation
    rather than a detail.** `ProjectIO`'s `readPlugin` takes a `PluginFactory`,
    and the one `MainComponent` supplies resolves a saved description against
    this computer's scanned plugins first, by identifier and then by name and
    maker, because the same plugin lives at a different path on a different
    machine. A chain loader cannot use it: it creates its plugins
    asynchronously, for the reason `ProjectIO.h` gives, and the list it would
    need to resolve against lives in `PluginManager`, which the mixer has no
    reach to. So a chain carried to another computer holds its slots instead of
    filling them, even where the plugins are installed and scanned: the state
    survives, the order survives, nothing is dropped, and saving the project
    and opening it again resolves them. That is the safe direction to fail in
    and it is not the intended one. Recorded in `Research/BACKLOG.md` as the
    next step on this feature.

    THE SLOT INDEX IS THE PROPERTY THIS WHOLE FEATURE IS ABOUT

    A chain recalled on a machine that does not have one of its plugins must
    keep that slot. All three references that document the case agree, and they
    are the only unanimous answer in the research:

    - Avid, "Making Inserts Inactive": "When a plug-in insert is inactive it
      retains its assignment, position, and related automation data", and
      inserts are made inactive automatically when the plugin is not installed.
      Quoted for the position, which is what this header is about. Automation
      is a separate question and this code answers it by leaving every lane
      exactly where it is: see `MixerComponent::applyChainFile`, which says
      what that means for a replace and why no better answer was invented
      here.
    - Cockos, REAPER User Guide 7.26 section 6.20: "You can still load the
      project file, the FX will still be listed in the track FX chain but it
      will not be available."
    - Ardour ships a class for it. `unknown_processor.h`: "The main utility of
      the UnknownProcessor is that it allows state to be preserved, so that, for
      example, loading and re-saving a session on a machine without a particular
      plugin will not corrupt the session."

    The reason is this project's recurring fault in another costume. A dropped
    slot silently shifts every slot after it, so the de-esser ends up where the
    compressor was and the EQ after that: the chain still loads, still plays,
    and is wrong in a way nothing about it looks. It is the same sentence
    `Synth/ModMatrix.h` states about a modulation routing, and the naive
    `if (! found) continue;` is how it arrives.

    This studio already has the mechanism and that is the reason the format is
    what it is. `Project::missingFx` holds a missing plugin's `<HOSTED>` element
    verbatim against the same `insert * kNumFxSlots + slot` key,
    `ProjectIO::save` writes it back out, and `MixerComponent::rackFor` already
    counts such a slot as occupied so that no move can land on top of it. A
    chain therefore needs no placeholder of its own: an entry whose plugin will
    not start lands in `missingFx` at the slot this header assigned it.

    WHY THERE ARE TWO COMMANDS AND NOT ONE

    The references disagree about replace against add, deliberately and in
    print, which means a single command called "load" would behave differently
    from whichever studio the user came from:

    - Cubase replaces, and says so: "Any inserts that have previously been
      loaded are overwritten" (Loading FX Chain Presets).
    - REAPER adds, and the menu item is named for it: "Add FX Chain". Replacing
      is a modifier on a drag, not a menu item.
    - Studio One lets the drop target decide, and documents both halves:
      dragging a chain "on top of the device to be replaced" replaces it, while
      dragging it "between plug-ins or to an open spot in the Device Rack"
      inserts it "without affecting existing device assignments".
    - Ardour replaces every plugin insert and never the internal processors
      (`Route::import_state`, which removes any plugin insert not in the
      template and leaves `amp` and `trim` in place, re-valued).

    So both are offered, under names that say which is which, and the thing not
    done is one command whose behaviour has to be guessed at.
*/
namespace FxChain
{
    /** The rack model is `FxMove`'s, not a second one.

        A parallel notion of what a rack is would be the same mistake as a
        parallel representation of a step: two places to fix when the rack
        changes shape, and one of them forgotten. `FxMove::Rack` already
        distinguishes a slot holding a plugin from a slot holding a missing
        one's state, because `MixerComponent::rackFor` fills it from both. */
    using Rack = FxMove::Rack;

    inline constexpr int kMaxEntries = FxMove::maxSlots;

    /** Bumped only when the layout changes in a way an older reader would get
        wrong. A reader that does not know a version refuses the file rather
        than reading it as the version it does know, which is the discipline
        `PluginPreset::Problem::unknownVersion` states for the same reason. */
    inline constexpr int kFormatVersion = 1;

    /** Extension and folder. The folder is the studio's own, because the chain
        format is the studio's own: there is nowhere sanctioned to file it, the
        way `PluginPreset` has `$COMPANY/$PLUGIN-NAME` to file a `.vstpreset`
        in. Both references that name a location put chains in one folder of
        their own under the application's data: REAPER in `FXChains` under the
        resource path, Cubase in `FX Chain Presets` under Documents or Library.
        Spelled out rather than abbreviated because a person browsing for one
        reads the folder name. */
    /** The most a chain file may expand to when it is decompressed.

        A chain is eight plugin states and a handful of attributes, so a real
        one is kilobytes and a large one, from a sampler or a convolution
        reverb with its impulse inside its state, is megabytes. 64 of them is
        far past anything honest and far below a file that would take the
        studio down trying to hold it, which is the same trade `applyPreset`
        makes for a single preset and the reason it is made here: a chain
        arrives from wherever somebody got it, and a small file of compressed
        nothing expands without limit unless a reader says where to stop. */
    inline constexpr long long kMaxFileBytes = 64ll * 1024 * 1024;

    inline constexpr const char* kExtension  = "ahfx";
    inline constexpr const char* kFolderName = "Effect Chains";

    /** What the file's root element and its children are called. Here rather
        than at the call site so that the writer and the reader cannot disagree
        about them, which is the one kind of format bug that cannot be caught by
        reading either half on its own. `FX` and `HOSTED` are deliberately the
        same tags an `.ahp` uses for the same things. */
    inline constexpr const char* kRootTag = "AHPFXCHAIN";
    inline constexpr const char* kSlotTag = "FX";

    //==========================================================================
    /** How a chain meets a rack that already holds something. */
    enum class Mode
    {
        replace,   /**< the rack becomes the file's rack, and nothing of the old one survives */
        add        /**< the file's effects go after everything already there, which is left alone */
    };

    /** One slot, as the file describes it.

        No plugin and no state in here: this header does not know what either of
        those is. What it holds is what decides where the slot lands and what
        the slot is worth when it gets there.

        There is no flag for "this entry's plugin was missing when the chain was
        saved", and that absence is deliberate. Such a slot is occupied exactly
        like any other, lands exactly like any other, and its state travels
        verbatim; a flag would be a declared thing nothing reads. */
    struct Entry
    {
        /** The slot it sat in when it was saved. Used as a position by
            `Mode::replace` and as an order by `Mode::add`. */
        int slot = 0;

        bool bypassed = false;

        /** The dry proportion, which is what the engine stores and what
            `SlotMix.h` explains. `SlotMix::noDry` is the absent value: see
            `defaultDry` for why the default is this end and not the middle. */
        float dry = SlotMix::noDry;
    };

    /** A chain as read from a file, before it has met a rack.

        Fixed size and no allocation, because the count cannot exceed the number
        of slots a rack has and a fixed array says so more plainly than a vector
        that could hold any number. */
    struct Chain
    {
        Entry entries[kMaxEntries] {};
        int   count = 0;
    };

    /** Why a chain was refused, so the studio can say which of these it was
        rather than reporting one failure for nine different faults. Somebody
        looking at a chain that will not load needs to know whether it is not a
        chain, is a chain from a later version of the studio, is damaged, or is
        a perfectly good chain that does not fit where they asked for it. */
    enum class Problem
    {
        none = 0,
        notAChain,        /**< the root element is not a chain at all */
        unknownVersion,   /**< a format version whose layout we do not know */
        noSlots,          /**< a chain of nothing, which is not worth a file */
        tooManySlots,     /**< more slots than any rack has */
        slotOutOfRange,   /**< a slot number no rack could hold */
        duplicateSlot,    /**< two entries claiming one slot */
        unsortedSlots,    /**< slots that do not ascend, so the chain's order is not its own */
        slotPastRack,     /**< a chain saved from a deeper rack than this one */
        notEnoughRoom     /**< nowhere for the whole chain to go */
    };

    /** Plain words, for a box the user reads. Not a sentence fragment each:
        every one of these ends up after "This effect chain couldn't be
        loaded:", so each reads as the rest of that sentence. */
    inline const char* describe (Problem p) noexcept
    {
        switch (p)
        {
            case Problem::none:           return "nothing is wrong with it";
            case Problem::notAChain:      return "it isn't an effect chain file";
            case Problem::unknownVersion: return "it was saved by a newer version of the studio";
            case Problem::noSlots:        return "it holds no effects";
            case Problem::tooManySlots:   return "it holds more effects than a rack has slots";
            case Problem::slotOutOfRange: return "it names a slot that no rack has";
            case Problem::duplicateSlot:  return "two of its effects claim the same slot";
            case Problem::unsortedSlots:  return "its effects are not in slot order";
            case Problem::slotPastRack:   return "it was saved from a rack with more slots than this one";
            case Problem::notEnoughRoom:  return "there aren't enough free slots for it";
        }

        return "it couldn't be read";
    }

    //==========================================================================
    /** The blend a slot has when the file does not say.

        `SlotMix::noDry` is no dry signal at all, which is the whole of the
        processed signal: the state every slot in every project was in before
        the blend control existed, and what `ProjectIO` already reads an absent
        `dry` attribute as.

        Worth a named function rather than a default member, because getting it
        wrong is quiet and expensive and a reference already demonstrates the
        trap. REAPER omits its `WET` token at unity, so a reader that defaults
        the mix to nothing recalls a chain in which every effect is inaudible,
        and one that defaults it to half recalls a chain at half strength. Both
        look like a chain that loaded. */
    inline constexpr float defaultDry() noexcept { return SlotMix::noDry; }

    /** Whatever came out of the file, made safe to hand to the engine.

        `AudioEngine::setFxDry` clamps as well, so this is belt and braces for a
        hand edited file rather than the only guard. It is here so that a chain
        read in one place and applied in another cannot differ about what the
        figure meant, and so that the test can say what a file claiming a dry of
        seventeen, or of NaN, turns into. */
    inline float sanitiseDry (double dry) noexcept
    {
        return (float) SlotMix::clampDry (dry);
    }

    //==========================================================================
    /** Whether a chain is a chain at all, before it is asked to fit anywhere.

        Separate from `plan` because the two questions have different answers
        and a person needs to be told which one they have hit: a damaged file is
        a damaged file wherever it is pointed, while "there isn't room" is about
        this rack at this moment and is fixed by emptying a slot.

        `rackSlots` is still needed here for `slotPastRack`, which is the one
        structural check that depends on the destination: a chain saved from a
        sixteen slot rack names slots an eight slot rack does not have, and that
        is a property of the file rather than of what is in the rack today. */
    inline Problem validate (const Chain& chain, int rackSlots) noexcept
    {
        if (chain.count <= 0)
            return Problem::noSlots;

        if (chain.count > kMaxEntries)
            return Problem::tooManySlots;

        // A rack that could not hold anything is reported as the room problem
        // it is rather than as a fault in the file, which is not a distinction
        // any caller here can reach (`rack.slots` comes from the engine and is
        // `kNumFxSlots`) and is the honest answer if one ever does. Saying
        // "saved from a deeper rack" about a rack of no slots would be a
        // sentence that is present, plausible and wrong.
        if (rackSlots <= 0 || rackSlots > FxMove::maxSlots)
            return Problem::notEnoughRoom;

        bool seen[FxMove::maxSlots] {};

        for (int i = 0; i < chain.count; ++i)
        {
            const int slot = chain.entries[i].slot;

            if (slot < 0 || slot >= FxMove::maxSlots)
                return Problem::slotOutOfRange;

            if (seen[slot])
                return Problem::duplicateSlot;

            seen[slot] = true;

            // ASCENDING, because `Mode::add` lays the chain down in the order
            // the entries are in and an entry's slot is what says where it sat
            // in the chain that was saved. A writer always produces them in
            // order: `MixerComponent::saveChain` walks the rack upward. A file
            // whose slots descend is therefore hand made, and laying it down
            // in document order would reverse the signal path while every
            // other property about it held. Refused rather than sorted, for
            // the reason this header refuses everything else: a chain whose
            // order had been decided for it is not the chain in the file, and
            // nothing about the result would say so.
            //
            // An audit found this: the sweep builds its chains from a bit mask
            // and so could only ever produce ascending ones, which is how a
            // property nothing was testing came to look tested.
            if (i > 0 && slot <= chain.entries[i - 1].slot)
                return Problem::unsortedSlots;

            // Checked after the range and the duplicate, so that a file naming
            // slot 99 twice is reported as the nonsense it is rather than as a
            // rack mismatch. This one is last because it is the only refusal
            // here that a bigger rack would accept.
            if (slot >= rackSlots)
                return Problem::slotPastRack;
        }

        return Problem::none;
    }

    //==========================================================================
    /** What loading a chain does to a rack: nothing carried out, only decided.

        Both arrays are addressed by the rack's own slot numbers except
        `landing`, which is addressed by entry. Keeping them apart matters: an
        entry's index is its order in the file and its landing is where it ends
        up, and those are the same number only in the easy case. */
    struct Plan
    {
        Problem problem = Problem::notAChain;

        /** Where entry `i` lands, or -1 if it lands nowhere. A plan that is not
            `ok()` lands nothing at all, rather than landing what fits: see
            `plan` for why a chain that does not fit is refused whole. */
        int landing[kMaxEntries] {};

        /** Which slots are emptied before anything is laid down. True only for
            slots that hold something now, so a caller can hand every one of
            them to the same removal path without asking again. */
        bool clear[FxMove::maxSlots] {};

        int count = 0;

        bool ok() const noexcept { return problem == Problem::none; }
    };

    /** The first slot an added chain may use: one past everything in the rack.

        Not the first free slot, and the difference is audible. Effects process
        in slot order, so dropping an added chain into a gap at slot 1 of a rack
        occupied at 0 and 2 puts it between two effects that were in series, and
        the existing chain sounds different afterwards while every assignment in
        it is untouched. "Add" is Cockos' own verb for this command and what it
        adds goes after, which is also what PreSonus promises by "without
        affecting existing device assignments".

        Returns `rack.slots`, which is not a valid slot, whenever the rack's last
        occupied slot is its last slot. That is not the same as the rack being
        full: a rack holding one effect in slot 7 and nothing else has seven
        free slots and no room after it at all. Anything asking whether a chain
        can be added has to ask this and not how many slots are free, and an
        audit caught the menu doing the second. */
    inline int firstSlotAfterRack (const Rack& rack) noexcept
    {
        int after = 0;

        for (int slot = 0; slot < rack.slots && slot < FxMove::maxSlots; ++slot)
            if (rack.occupied[slot])
                after = slot + 1;

        return after;
    }

    /** Plans a load.

        `Mode::replace` reproduces the rack the file was saved from: each entry
        lands in the slot it was saved in, gaps included, and every slot the
        rack holds now is emptied first. The gaps are kept because in this mode
        the file is the rack, and a rack whose effects sat at 0 and 3 is a rack
        with two empty slots between them.

        `Mode::add` lays the chain down after everything already in the rack, in
        the order the entries are in, compacted. The gaps are dropped here for
        the opposite reason: this is not the rack, it is a chain being added to
        one, and a gap carried in would be a slot of eight spent on nothing
        audible. That the two modes treat a gap differently is a decision rather
        than an oversight, and it follows from what each of them means.

        A chain that will not fit is refused whole rather than trimmed. Keeping
        the three of five that fit is the same class of fault as dropping a slot
        whose plugin is missing: the rack that results is not the chain, and
        nothing about it says which two are absent. Ardour is the precedent for
        refusing loudly: `ProcessorBox` reports "Processor Drag/Drop failed"
        rather than taking what fits. */
    inline Plan plan (const Chain& chain, const Rack& rack, Mode mode) noexcept
    {
        Plan out;

        for (int i = 0; i < kMaxEntries; ++i)
            out.landing[i] = -1;

        out.problem = validate (chain, rack.slots);

        if (out.problem != Problem::none)
            return out;

        if (mode == Mode::replace)
        {
            for (int i = 0; i < chain.count; ++i)
                out.landing[i] = chain.entries[i].slot;

            // Emptied whether or not something lands there. A slot the file
            // does not mention is a slot the saved rack had nothing in, so
            // leaving its current occupant would mean the rack is neither the
            // file's nor what it was: an effect nobody asked for, sitting in a
            // chain somebody recalled to get away from exactly that.
            for (int slot = 0; slot < rack.slots && slot < FxMove::maxSlots; ++slot)
                out.clear[slot] = rack.occupied[slot];
        }
        else
        {
            const int first = firstSlotAfterRack (rack);

            if (first + chain.count > rack.slots)
            {
                out.problem = Problem::notEnoughRoom;

                // Landings are already -1 and nothing is cleared, so a refused
                // plan carried out by a caller that ignored `ok()` does
                // nothing at all rather than half of something.
                return out;
            }

            for (int i = 0; i < chain.count; ++i)
                out.landing[i] = first + i;
        }

        out.count = chain.count;
        return out;
    }
}
