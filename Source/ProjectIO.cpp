#include "ProjectIO.h"

namespace
{
    const juce::String rootTag  { "ALLHAILPAN_PROJECT" };
    // Version 2 added automation clips on the playlist. Version 3 added take
    // folders, the comp over them, and the playlist loop range. Version 4
    // added the pan mode on each insert and the project's pan law. Version 5
    // added a fade in and a fade out on every clip, with a shape for each, and
    // the project's automatic de-click length. Older files load unchanged:
    // they simply have no TAKES or LOOP in them, an audio clip without a
    // folder is still an ordinary audio clip, an insert without a pan mode is
    // a balance control, which is what every version up to 3 did to every
    // insert, and a clip without a fade takes the automatic one.
    //
    // 6 adds solo and solo isolate on each insert. Older files load unchanged:
    // an insert with neither attribute is not soloed and is not isolated,
    // which is what every version up to 5 did to every insert, because there
    // was no solo at all.
    //
    // Only those two are saved and not what they add up to. Ardour saves its
    // propagation counters as well, and that is the one thing in its model
    // deliberately not copied: restoring a derived quantity means a file can
    // be inconsistent with its own routing, and the project would then load
    // audibly wrong with nothing to say why. These two are the user's own
    // instructions and the rest is recomputed on load, which is the same
    // discipline WarpMap.h encodes by normalising its markers on load.
    //
    // The bump is unconditional, as 2, 3, 4 and 5 were, so the previous
    // release refuses a project saved by this build rather than opening it.
    // An older loader would ignore both attributes without complaint, and a
    // solo isolate somebody set on their reverb returns would be silently
    // gone, so solo would then behave differently from the way they set it up
    // with nothing to say that the file had said otherwise.
    // 7 changes what a stored fader position means. Up to 6 it was a number
    // in 0..1.25 whose gain was (v / 0.8)^2, so unity sat at 0.640 of the
    // travel and the ceiling was +7.75 dB. It is now a position in 0..1 under
    // the law in FaderLaw.h, where unity is exactly 0.75 and the ceiling is
    // +10 dB.
    //
    // This is the one bump so far where older files do **not** load unchanged,
    // and that is the whole difficulty of it. Two things carry the old
    // meaning and both have to be translated: each insert's `volume`, and the
    // value of every automation curve aimed at one, because a curve is stored
    // 0..1 and was multiplied by the old travel of 1.25 to reach a position.
    //
    // Both go through gain, never through the fraction of the travel. Going
    // through the travel fraction looks right and is a silent disaster: old
    // unity is 0.640 of the travel and new unity is 0.75, so a fader saved at
    // 0 dB would come back at position 0.640, which is -4.40 dB. Every
    // track of every existing project would come back quieter, by an amount
    // depending on where its fader happened to be, and it would present as
    // "my old mixes all sound wrong and the balance has moved" with nothing
    // anywhere in the audio path to blame for it. FaderLaw::legacyToPosition and
    // FaderLaw::legacyCurveValueToPosition are that translation, and they are
    // tested without JUCE because this loader is not.
    //
    // A curve's points are translated and the line between two of them is not,
    // because the two laws interpolate differently. A migrated fade therefore
    // keeps its ends and changes shape in between. See FaderLaw.h for the
    // figures: nothing over a fade of 20 dB or less, and real over a long one.
    //
    // The bump is unconditional, as 2 to 6 were, and here it has to be: an
    // older loader reading a file saved by this build would read every fader
    // position through the old law, and the damage that does is a balance
    // change rather than a level change, which is the worse of the two. A
    // strip left at unity comes back 1.12 dB quieter, one at the top of the
    // travel 6.12 dB quieter, and one down at -60 dB 15.71 dB louder, so
    // every fader moves by a different amount and no move of the master puts
    // the mix back. Refusing to open it is the only honest answer.
    //
    // Those three figures are asserted in FaderLawTest so this paragraph
    // cannot drift, which it already had: it used to say "+3.5 dB on every
    // strip at once", a figure nothing in the repository produced and which
    // was wrong in size, in sign and in being uniform at all.
    // 8 adds the punch flag: whether recording replaces what is inside the
    // loop range instead of laying another take over it. Older files load
    // unchanged, because a file with no flag in it is not punching, which is
    // what every version up to 7 did.
    //
    // This bump is the one that could have been argued either way, so the
    // reasoning is written down rather than left implied. A previous release
    // reading a file saved by this build would ignore the flag and record an
    // ordinary take where a punch was set up, which is the behaviour that was
    // there before punch existed and does nothing destructive. Against that:
    // the flag changes what the record button does to a performance already on
    // the track, and a studio where the record button means two different
    // things depending on which build opened the file is worse than one that
    // says the file is too new. Every bump from 2 onward has been
    // unconditional and this one follows them.
    // 9 adds the time signature. A file with no signature in it is 4/4, which
    // is what every version up to 8 was everywhere, so old projects open
    // unchanged.
    //
    // Bumped unconditionally, like every bump from 2 onward, and the reasoning
    // is worth the paragraph because nothing moves if it is ignored. Positions
    // are stored in quarter notes, so an older build opening a 7/8 project
    // plays it correctly and puts every note where it belongs. What it gets
    // wrong is everything around the notes: bar lines in fours, a click
    // accenting every fourth beat, the song looping at the end of a bar that
    // is not a bar, and a MIDI export that tells the next studio the piece is
    // in 4/4. That is a project which looks subtly wrong and plays right,
    // which is harder to diagnose than one that refuses to open.
    // 10 adds the point each send is tapped at, and the project's mute point
    // for the pre fader tap. A send with no tap attribute is post fader, which
    // is what every version up to 9 did to every send, because there was no
    // choice, so old projects open unchanged and mix identically.
    //
    // Bumped unconditionally, like every bump from 2 onward. An older loader
    // would ignore the attribute without complaint, so every pre fader send
    // would come back as a post fader one: a reverb that had been set to sit
    // still would follow the fader again and die on a mute, and a mix balanced
    // around that would be wrong everywhere the fader was not at the position
    // it happened to be mixed at. It would open, play, and sound plausible,
    // which is the shape of failure this file keeps refusing.
    // 11 adds the monitoring rule: what an armed strip hears while the
    // transport is moving. No rule attribute means the rule the studio had
    // before there was a choice, which is also this one's default, so old
    // projects open monitoring exactly as they always did.
    //
    // Bumped like the rest, and the first draft of this did not bump at all,
    // on the argument that the setting changes nothing anybody can hear in a
    // file: not the mix, not a clip, not a take, not a bounce. An audit is
    // what sent it back, and it is right. The argument was already made and
    // already rejected at version 8, in the same words it would have been
    // made in here, and version 6 is the case: an older build opening a tape
    // machine project would ignore the rule, monitor the way it always did,
    // and then write the file back without it, so the setting is silently
    // gone and the next take is recorded with the player hearing something
    // they had asked not to hear.
    // 12 adds the input stage of each strip: the trim in decibels and the
    // polarity of each of its channels. No trim attribute is 0 dB and no
    // polarity attribute is nothing inverted, which is what every version up to
    // 11 did to every strip because there was no control, so old projects open
    // and mix identically.
    //
    // Bumped like the rest, and the case for it here is the strongest of any of
    // them rather than the weakest. An older build opening a project where
    // somebody had fixed a polarity error would ignore the attribute, play the
    // blend thin again, and then write the file back without it, so the fix is
    // silently gone and the only sign is a mix that sounds the way it did
    // before anybody corrected it. A trim lost the same way is a strip at the
    // wrong level feeding a plugin that was set up around it.
    // 13 adds each strip's own monitoring override: whether it follows the
    // project rule, is always heard, or is never heard. No attribute is
    // Override::automatic, which is the project rule, which is what every
    // version up to 12 did to every strip because there was no control, so old
    // projects open and monitor identically.
    //
    // Bumped like the rest, and the version 6 case applies to it with one
    // addition that makes it worse. An older build opening a project would
    // ignore the attribute, monitor every strip off the project rule, and then
    // write the file back without it: so a strip somebody had set to never is
    // live again in their headphones, and a strip set to always has gone
    // silent, and in both cases the setting is gone rather than overridden.
    //
    // The addition is that this one also moves the delay compensation graph,
    // which the rule does not. A strip forced never is compensated and a strip
    // forced always is exempt, so an older build silently dropping the
    // attribute does not only monitor differently: it aligns differently, by an
    // amount that depends on which plugins happen to be loaded. That is the
    // failure CLAUDE.md calls the one least able to announce that it is wrong.
    //
    // Version 14 adds the per insert media setting, which says whether an
    // insert's own clips are heard underneath a monitored input. The version 6
    // case applies again and this one is the mildest of the three. An older
    // build drops the attribute and writes the file back without it, so a
    // strip somebody had set to silence its arrangement plays it again. That
    // is the behaviour every build before 14 had, so nothing sounds broken and
    // nothing is misaligned: unlike the override above, this setting does not
    // move the compensation graph, because it cannot change whether an input
    // is audible. The loss is a preference rather than a correctness matter,
    // which is why the note is this short.
    //
    // Version 15 adds each strip's metering point: where on the strip its
    // meter reads. No attribute is the output position, which is after the
    // fader, the pan and the mute, and is the only tap any version up to 14
    // had, so old projects open with their meters reading exactly what they
    // read before. See MeterTap.h.
    //
    // Bumped like the rest, and this is the mildest case of the lot, milder
    // than 14. An older build drops the attribute and writes the file back
    // without it, so a strip somebody had set to meter its input meters its
    // output again. Nothing sounds different, nothing is misaligned and no
    // signal moves, because a meter is an observation and this setting is the
    // only one in this list that cannot reach the audio at all. What is lost
    // is a reading, and the reading it falls back to is the one the studio
    // always gave.
    //
    // Worth saying plainly rather than leaving as the reason the note is
    // short: the whole point of the feature is that the output reading is the
    // wrong one to set a recording level by, so an older build does take
    // something real away. It takes away a better view of the same signal, not
    // a change to the signal, and that is the distinction this list is for.
    // Version 16 adds the VCA masters: four of them, each with a fader
    // position, and on each strip the master that scales it. See VcaGroup.h.
    //
    // Old projects open exactly as they were. No strip carries an assignment,
    // so every strip is under no master, and the four masters themselves
    // default to unity, which is a factor of exactly one rather than nearly
    // one. So a file written before this version mixes to the same numbers it
    // always did, which matters more here than in most of this list: a VCA
    // multiplies the fader, so a default a fraction off unity would move every
    // strip of every mix anybody has ever saved, by an amount nothing in the
    // file would explain.
    //
    // Both halves are saved and neither is derived. The assignment alone would
    // not be enough, and the masters alone would not be either: a file holding
    // one without the other opens as a mix whose balance is right and whose
    // group levels are not, which is the kind of wrong that sounds like a
    // mixing decision.
    //
    // What an older build does with it is the thing to be clear about, and it
    // is the worst case in this list rather than the mildest. It drops both
    // attributes, so every strip comes back unassigned and every master comes
    // back at unity, and **a mix that was being held 6 dB down by a VCA comes
    // back 6 dB up on every strip that master was scaling.** That is not a
    // preference being lost, as in 14 and 15: it is a balance change, and it
    // is audible. The bump is what stops it, by refusing the file in the
    // previous release rather than opening it and sounding wrong.
    //
    // Not stored per strip as a baked gain, which would survive an older
    // build, and that is a deliberate refusal rather than an oversight. Baking
    // the master into each strip's own fader is exactly what `Vca::bakeIn`
    // does when somebody unassigns a strip on purpose, and doing it on save
    // would mean a file that cannot be reopened as the group it was: the
    // grouping would be gone and only its effect would remain, so the next
    // session could no longer move the four strips together. A file should
    // hold what was set up, not what it added up to, which is the same reason
    // the solo note above gives for saving the two instructions and not their
    // answer.
    // 17 adds a width per mixer strip: how much of the difference between the
    // two legs survives, from mono through unchanged to the difference signal
    // alone. StereoWidth.h has the matrix.
    //
    // Unity by default, and exactly unity, which is the identity on both the
    // mid and the side signal rather than nearly it, so a file written before
    // this version mixes to the numbers it always did. The same argument as 16
    // above and it matters for the same reason: this multiplies a signal
    // component, so a default a fraction off would move the image of every
    // mix anybody has ever saved.
    //
    // What an older build does with it, which is the question this list
    // exists to answer: it drops the attribute, so every strip comes back at
    // unity and a mix that was being held in mono on one strip comes back
    // wide. That is a balance change and it is audible, like 16 and unlike 14
    // and 15, so the bump is what stops the previous release opening the file
    // and sounding wrong rather than refusing it.
    //
    // Written for every insert including the master, because unlike the trim
    // and the polarity this control applies to insert 0: a width on a master
    // is not placing a source, it is narrowing a summed image. See
    // AudioEngine::setInsertWidth.
    // 18 adds a mix per effect slot: how much of the slot's unprocessed signal
    // is blended back into it, which is how parallel compression and a blended
    // saturator are set up. SlotMix.h has the law and the sources.
    //
    // Saved as the dry proportion, the same figure the engine holds, and no
    // attribute means none of it, which is the whole of the processed signal.
    // That is what every version up to 17 did to every slot because there was
    // no control, so an older project opens and mixes identically, exactly and
    // not nearly: no dry at all is a multiply by one on the wet and by nothing
    // on the dry.
    //
    // What an older build does with it is the 16 and 17 case rather than the
    // 14 and 15 one. It drops the attribute, so a compressor somebody had
    // blended in at a third comes back at the whole of its output, which on a
    // parallel compression setup is the difference between a vocal sitting up
    // and a vocal squashed flat. That is audible and it is not a preference,
    // so the bump is what stops the previous release opening the file and
    // sounding plausible.
    //
    // Written for every insert including the master, like the width and unlike
    // the trim, because the master has effect slots of its own and a blend on a
    // bus compressor is the most ordinary use of this control there is.
    // 19 adds a pan per send, and the link to the strip's own pan that decides
    // whether it is used. SendPan.h has the four references, the three ways
    // they spell the link, and the question this engine had to answer that none
    // of them asks.
    //
    // Two attributes, and both are written for every send that has a
    // destination. The position is saved even while the send is following the
    // strip, so that unlinking tomorrow finds the position the send was left at
    // rather than centre; Ardour keeps its unlinked position in state for the
    // same reason (Delivery::get_state, delivery.cc:494-497). Both absent,
    // which is every project written before this existed, is a send following
    // the strip from centre, which is exactly what those sends were doing:
    // following the strip reproduces each tap's own behaviour rather than
    // approximating it, so an older project opens and sends identically.
    //
    // What an older build does with it is the 16, 17 and 18 case. It drops both
    // attributes, so a reverb send somebody had placed off to one side comes
    // back nailed to wherever the strip is panned, which on a hard panned
    // guitar is the whole width of the image. That is audible and it is not a
    // preference, so the bump is what stops the previous release opening the
    // file and sounding plausible. It is the fourth setting in a row in that
    // position, which is worth knowing when the notes are written.
    //
    // Not written for insert 0, because the master has no send of its own:
    // ProjectIO writes a send element only for a send with a destination and
    // insert 0 has none, which is the same reason updateSolo leaves its row
    // empty.
    //
    // 20 adds the switch on each send: whether it is delivering at all, which
    // is separate from the level it would deliver at. SendEnable.h has what the
    // references call it, why it is a gain of zero rather than a route removal,
    // why it beats solo, and why a send switched off is still in the latency
    // graph where Ardour's would not be.
    //
    // Written for every send that has a destination, in the sense the strip
    // shows. Absent, which is every project written before this, is a send that
    // delivers, and that is the only reading that leaves those projects
    // sounding as they did.
    //
    // What an older build does with it is the 16 through 19 case again, and the
    // audible direction is the opposite one this time: the attribute is
    // dropped, so a send somebody had switched OFF comes back on, at its saved
    // level, feeding its bus. A reverb that was muted for a chorus returns
    // across the whole song. That is audible and it is not a preference, so the
    // bump is what stops the previous release opening the file and sounding
    // plausible. It is the fifth setting in a row in that position, which is
    // worth knowing when the notes are written.
    //
    // 21 adds the time offset on each insert: how far the arrangement audio on
    // that strip is shifted, in milliseconds, positive for later. TrackOffset.h
    // has what the references call it, why it is stored as time rather than as
    // a sample count, and why a live input never passes through it.
    //
    // Written for every insert including the master, which is the one place
    // this differs from the trim beside it, and the reason is at
    // AudioEngine::setInsertTimeOffsetMs rather than repeated here.
    //
    // What an older build does with it is the sixth case in a row in this
    // position, and the audible direction is the clearest of the six: the
    // attribute is dropped, so a cabinet microphone aligned against a direct
    // signal comes back out of alignment and the two comb filter against each
    // other, which is a hole in the middle of a guitar. That is audible and it
    // is not a preference, so the bump is what stops the previous release
    // opening the file and sounding plausible.
    // 22 adds the MIDI remote mappings and the takeover rule.
    //
    // **A bump here refuses the file in the previous release**, it does not
    // degrade it: `load` fails outright on a version above its own, a few
    // hundred lines down, with "made with a newer version". An audit caught
    // this note saying the opposite, that such a project would open with its
    // mix intact and simply no mappings, which is the behaviour this list
    // does not have and the entry for 21 just above says so in as many words.
    // Worth correcting rather than softening, because the next person reading
    // the list would otherwise take a bump for a soft signal and add one
    // casually.
    //
    // So the cost of this bump is real and is stated: a song saved after this
    // change cannot be opened by the release before it. It is taken anyway,
    // for the reason every bump in this list is taken. A v21 reader does not
    // know the REMOTE element and would drop every mapping in the file, then
    // save the project back without them, so a control surface would be gone
    // and the file would carry no sign it had ever been there. Refusing the
    // file says that; opening it and quietly discarding half of it does not.
    constexpr int formatVersion = 22;

    juce::String num (double v) { return juce::String (v, 9); }

    /** An attribute read as a number, where "present but not a number" means
        the same as "absent" rather than meaning zero.

        `getDoubleAttribute` cannot express that distinction and the difference
        matters wherever zero is a meaningful setting rather than a null one.
        `XmlElement::getDoubleAttribute` returns the caller's default only when
        the attribute is **absent**; when it is present it returns
        `String::getDoubleValue`, and that returns a quiet NaN for text
        beginning `nan`, an INFINITY for text beginning `inf`, and 0.0 for
        everything else that is not a number. So `width="wide"`, `width=""`, a
        `width="100%"` left with its sign by some tool, or any garbled bytes
        all arrive as 0.0, while `width="infinite"` arrives as an infinity.

        The infinity was missing from this comment until an audit of the time
        offset found it, and the omission had already been copied into that
        change: `readDoubleValue` consumes a sign and then matches `inf` as a
        literal (`juce_CharacterFunctions.h:267-278`, read at 9.0.3), so any
        attribute beginning with those three letters is an infinity rather than
        a zero. It is named here because every reader of this comment is
        deciding whether their attribute needs this helper, and "the only odd
        case is `nan`" is the premise that makes them decide it does not.

        For a pan or a volume that is survivable, because zero is their own
        neutral. For the stereo width it is not: zero is mono, so a file that
        round tripped through an editor which blanked an attribute would open
        with that strip's image collapsed, the knob reading 0 %, nothing
        erroring, and no way to tell it from a width somebody set. Found by an
        audit, which also found three comments asserting the NaN that JUCE does
        not in fact return.

        Numeric enough is deliberately generous: anything made only of the
        characters a number can contain, carrying at least one digit. The point
        is to catch the attribute that is not a number at all rather than to
        reimplement a parser, and a half numeric string like `1.2.3` resolving
        to JUCE's own reading of it is a far smaller fault than a blank one
        resolving to mono. */
    double numericAttribute (const juce::XmlElement& e, juce::StringRef name, double fallback)
    {
        if (! e.hasAttribute (name))
            return fallback;

        const auto text = e.getStringAttribute (name).trim();

        if (text.isEmpty() || ! text.containsOnly ("0123456789+-.eE"))
            return fallback;

        if (! text.containsAnyOf ("0123456789"))
            return fallback;

        return text.getDoubleValue();
    }

    // ---- plugins ----

    std::unique_ptr<juce::AudioPluginInstance> readPlugin (const juce::XmlElement& hosted,
                                                           const ProjectIO::PluginFactory& factory,
                                                           juce::String& error)
    {
        juce::PluginDescription description;
        if (! ProjectIO::describedPlugin (hosted, description))
        {
            error = "the saved plugin details are damaged";
            return {};
        }

        auto plugin = factory (description, error);
        if (plugin == nullptr)
            return {};

        // Written through the same two accessors the chain loader uses, so a
        // change to where the state lives cannot reach one of them and not the
        // other.
        juce::MemoryBlock state;
        if (ProjectIO::hostedState (hosted, state))
            plugin->setStateInformation (state.getData(), (int) state.getSize());
        return plugin;
    }

    // ---- samples ----

    juce::File findByName (const juce::File& folder, const juce::String& fileName)
    {
        if (! folder.isDirectory() || fileName.isEmpty())
            return {};
        for (const auto& entry : juce::RangedDirectoryIterator (folder, true, fileName, juce::File::findFiles))
            return entry.getFile();
        return {};
    }

    juce::File resolveSample (const juce::XmlElement& e, const juce::File& projectDir)
    {
        const juce::File absolute (e.getStringAttribute ("path"));
        if (absolute.existsAsFile())
            return absolute;

        const auto relative = e.getStringAttribute ("relative");
        if (relative.isNotEmpty())
        {
            const auto f = projectDir.getChildFile (relative);
            if (f.existsAsFile())
                return f;
        }

        // Moved computers or drives: look beside the project by file name
        return findByName (projectDir, absolute.getFileName());
    }

    juce::String notesToText (const std::vector<MidiNote>& notes)
    {
        juce::StringArray parts;
        for (auto& n : notes)
            parts.add (num (n.start) + "," + num (n.length) + "," + juce::String (n.note) + "," + juce::String (n.velocity, 4));
        return parts.joinIntoString (";");
    }

    std::vector<MidiNote> notesFromText (const juce::String& text)
    {
        std::vector<MidiNote> notes;
        for (auto& part : juce::StringArray::fromTokens (text, ";", {}))
        {
            auto f = juce::StringArray::fromTokens (part, ",", {});
            if (f.size() < 4) continue;
            MidiNote n;
            n.start    = f[0].getDoubleValue();
            n.length   = std::max (1.0 / 256.0, f[1].getDoubleValue());
            n.note     = juce::jlimit (0, 127, f[2].getIntValue());
            n.velocity = juce::jlimit (0.0f, 1.0f, f[3].getFloatValue());
            notes.push_back (n);
        }
        return notes;
    }

    // Warp markers, as source seconds and beats, in the same compact form the
    // notes and automation points use, and to the same precision, which is far
    // finer than a sample: a marker reloads exactly where it was put.
    juce::String warpToText (const std::vector<WarpMarker>& markers)
    {
        juce::StringArray parts;
        for (auto& m : markers)
            parts.add (num (m.source) + "," + num (m.beat));
        return parts.joinIntoString (";");
    }

    std::vector<WarpMarker> warpFromText (const juce::String& text)
    {
        std::vector<WarpMarker> markers;
        for (auto& part : juce::StringArray::fromTokens (text, ";", {}))
        {
            auto f = juce::StringArray::fromTokens (part, ",", {});
            if (f.size() < 2) continue;
            markers.push_back ({ f[0].getDoubleValue(), f[1].getDoubleValue() });
        }
        return markers;
    }

    // ---- comps ----
    //
    // A comp is a short list of "from here, this take", so it is written the
    // way the warp markers above are rather than as an element each: a vocal
    // comped bar by bar has a few dozen of them and an element apiece would
    // be most of the file.

    juce::String compToText (const std::vector<CompSegment>& segments)
    {
        juce::StringArray parts;
        for (auto& c : segments)
            parts.add (num (c.at) + "," + juce::String (c.take));
        return parts.joinIntoString (";");
    }

    std::vector<CompSegment> compFromText (const juce::String& text)
    {
        std::vector<CompSegment> segments;
        for (auto& part : juce::StringArray::fromTokens (text, ";", {}))
        {
            auto f = juce::StringArray::fromTokens (part, ",", {});
            if (f.size() < 2) continue;
            segments.push_back ({ f[0].getDoubleValue(), f[1].getIntValue() });
        }
        return segments;
    }

    // ---- automation targets and curves ----
    //
    // The kind is written as a word rather than as the enumeration's number so
    // that a project file stays readable and so that reordering the enumeration
    // cannot silently re-aim every curve in every saved project.

    const char* targetKindName (AutoTargetKind k)
    {
        switch (k)
        {
            case AutoTargetKind::channelParam:  return "channelParam";
            case AutoTargetKind::insertVolume:  return "insertVolume";
            case AutoTargetKind::insertPan:     return "insertPan";
            case AutoTargetKind::insertFxParam: return "insertFxParam";
        }
        return "channelParam";
    }

    void writeTarget (juce::XmlElement& e, const AutoTarget& t)
    {
        e.setAttribute ("kind", targetKindName (t.kind));
        e.setAttribute ("channel", t.channel);
        e.setAttribute ("insert", t.insert);
        e.setAttribute ("fxSlot", t.fxSlot);
        e.setAttribute ("param", t.paramIndex);
        e.setAttribute ("paramName", t.paramName);
    }

    AutoTarget readTarget (const juce::XmlElement& e)
    {
        AutoTarget t;

        // Missing means a file written before anything but a channel parameter
        // could be automated, which is exactly what that default is.
        const auto kind = e.getStringAttribute ("kind", "channelParam");
        if      (kind == "insertVolume")  t.kind = AutoTargetKind::insertVolume;
        else if (kind == "insertPan")     t.kind = AutoTargetKind::insertPan;
        else if (kind == "insertFxParam") t.kind = AutoTargetKind::insertFxParam;
        else                              t.kind = AutoTargetKind::channelParam;

        t.channel    = juce::jlimit (0, kNumChannels - 1, e.getIntAttribute ("channel"));
        t.insert     = juce::jlimit (0, kNumInserts - 1, e.getIntAttribute ("insert"));
        t.fxSlot     = juce::jlimit (0, kNumFxSlots - 1, e.getIntAttribute ("fxSlot"));
        t.paramIndex = std::max (0, e.getIntAttribute ("param"));
        t.paramName  = e.getStringAttribute ("paramName");
        return t;
    }

    juce::String curveToText (const std::vector<AutoCurvePoint>& points)
    {
        juce::StringArray parts;
        for (auto& p : points)
            parts.add (num (p.beat) + "," + juce::String (p.value, 6) + "," + juce::String (p.bend, 6));
        return parts.joinIntoString (";");
    }

    std::vector<AutoCurvePoint> curveFromText (const juce::String& text)
    {
        std::vector<AutoCurvePoint> points;
        for (auto& part : juce::StringArray::fromTokens (text, ";", {}))
        {
            auto f = juce::StringArray::fromTokens (part, ",", {});
            if (f.size() < 2) continue;

            // A missing bend is a straight line, which is what a point written
            // by anything that does not know about bends would have meant.
            points.push_back ({ f[0].getDoubleValue(),
                                f[1].getDoubleValue(),
                                f.size() > 2 ? f[2].getDoubleValue() : 0.0 });
        }
        return points;
    }

    juce::String pointsToText (const std::vector<AutoPoint>& points)
    {
        juce::StringArray parts;
        for (auto& p : points)
            parts.add (num (p.beat) + "," + juce::String (p.value, 6));
        return parts.joinIntoString (";");
    }

    std::vector<AutoPoint> pointsFromText (const juce::String& text)
    {
        std::vector<AutoPoint> points;
        for (auto& part : juce::StringArray::fromTokens (text, ";", {}))
        {
            auto f = juce::StringArray::fromTokens (part, ",", {});
            if (f.size() < 2) continue;
            points.push_back ({ f[0].getDoubleValue(), juce::jlimit (0.0f, 1.0f, f[1].getFloatValue()) });
        }
        return points;
    }
}

void ProjectIO::writePlugin (juce::XmlElement& parent, juce::AudioPluginInstance* plugin,
                             const std::shared_ptr<juce::XmlElement>& missing)
{
    if (plugin != nullptr)
    {
        auto* hosted = parent.createNewChildElement (hostedTag);
        hosted->addChildElement (plugin->getPluginDescription().createXml().release());

        juce::MemoryBlock state;
        plugin->getStateInformation (state);
        hosted->setAttribute ("state", state.toBase64Encoding());
    }
    else if (missing != nullptr)
    {
        parent.addChildElement (new juce::XmlElement (*missing));   // keep what we couldn't load
    }
}

bool ProjectIO::describedPlugin (const juce::XmlElement& hosted, juce::PluginDescription& description)
{
    auto* descXml = hosted.getFirstChildElement();
    return descXml != nullptr && description.loadFromXml (*descXml);
}

bool ProjectIO::hostedState (const juce::XmlElement& hosted, juce::MemoryBlock& state)
{
    // Empty is not a failure to report and is not nothing to do either: a
    // plugin that writes nothing from getStateInformation restores at its
    // defaults, which is what it already does through a project. What this
    // says is only whether there are bytes worth handing over.
    return state.fromBase64Encoding (hosted.getStringAttribute ("state")) && state.getSize() > 0;
}

juce::String ProjectIO::pluginName (const juce::XmlElement& hosted)
{
    if (auto* d = hosted.getFirstChildElement())
        return d->getStringAttribute ("name", "Unknown plugin");
    return "Unknown plugin";
}

juce::File ProjectIO::autosaveFile()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("ALLHAILPAN Studio").getChildFile ("Autosave").getChildFile ("autosave" + extension);
}

void ProjectIO::resetEngine (AudioEngine& engine)
{
    // The pan law belongs to the project, so a new project starts on the
    // default rather than keeping whatever the last one was open with. This is
    // the one of the four that survives testing: a law left behind would make
    // the same session sound different depending on what was loaded before it.
    engine.setPanLaw (PanLaw::defaultLaw);

    // The mute point goes with it, and for the same reason: it is a project
    // setting, so a new project must start on the default rather than
    // inheriting whichever answer the last session was mixed under. Left
    // behind, soloing a vocal would or would not let a pre fader send through
    // depending on what had been open before, which is the sort of difference
    // nobody would think to blame on the previous project.
    engine.setMuteAffectsPreFaderSends (true);

    // And the monitoring rule, for the reason the two above it are reset: a
    // rule left behind would mean the same strip, armed, with the same input,
    // either hears itself during playback or does not, depending on which
    // project was open before this one. Monitoring is the one setting somebody
    // diagnoses by unplugging cables, so it is the worst one to leak.
    engine.setMonitorRule (MonitorRule::defaultRule);

    // And every strip's own monitoring override, which is the one of these
    // that is per insert rather than per project. Missing the reset is the
    // failure CLAUDE.md says survives testing: a strip set to never in one
    // project would stay silent in the next one, with a project file that says
    // nothing about it and a menu that says it is following the rule.
    //
    // Through the setter, so the graph is recomputed as each one goes back to
    // automatic. Insert 0 is refused by the setter, which is why this starts
    // at 1 and the loop is not hiding anything.
    for (int i = 1; i < kNumInserts; ++i)
        engine.setInsertMonitorOverride (i, MonitorRule::defaultOverride);

    // And the media setting beside it, for the same reason and with a milder
    // consequence if it is forgotten: a strip set to silence its arrangement
    // in one project would go on silencing it in the next one whenever its
    // input was monitored, with a project file that says nothing about it.
    // CLAUDE.md names the missing reset as the one that survives testing, and
    // it survives it here too, because every test opens one project.
    for (int i = 1; i < kNumInserts; ++i)
        engine.setInsertMonitorMedia (i, MonitorRule::defaultMedia);

    // And the signature, for the same reason: the engine holds its own copy
    // for the click and the play head, so one left behind would click a new
    // project in the last one's meter. Both callers happen to set it from the
    // project a moment later, so nothing leaks today. The third will.
    engine.setTimeSignature (Meter::kDefault);

    // The VCA masters, back to unity. Outside the per insert loop because
    // there are four of them and sixteen inserts, and because an assignment
    // and a master's position are two different pieces of state: resetting
    // only the assignments would leave a project whose strips are all
    // unassigned and whose masters are all pulled down, which is harmless
    // today and stops being harmless the moment somebody assigns one.
    for (int v = 0; v < Vca::numVcas; ++v)
        engine.setVcaPosition (v, Vca::unityPosition);

    // The mappings, gone, and the rule back to its default. This is the reset
    // CLAUDE.md names as the one that survives testing and then leaks between
    // projects: without it, a new song would open with the last song's knobs
    // still wired to its strips, and the first thing a hand did would move a
    // control nobody had asked it to.
    engine.clearRemoteMappings();

    for (int c = 0; c < kNumChannels; ++c)
    {
        engine.setChannelPlugin (c, nullptr);
        engine.setChannelInsert (c, c + 1);
    }
    for (int i = 0; i < kNumInserts; ++i)
    {
        for (int k = 0; k < kNumFxSlots; ++k)
            engine.setFx (i, k, nullptr);

        auto& ctl = engine.insert (i);
        ctl.name = i == 0 ? juce::String ("Master") : "Insert " + juce::String (i);
        ctl.volume.store ((float) FaderLaw::unityPosition);
        ctl.pan.store (0.0f);
        ctl.panMode.store (PanLaw::defaultMode);

        // Reset, which CLAUDE.md names as the one of the four that survives
        // testing and then leaks between projects. A strip left in mono to
        // check one session's overheads, inherited by a project that has no
        // overheads in it, is an image that has collapsed for no reason
        // anybody can see, and the control that did it is on a strip nobody is
        // looking at. Through the engine for the same reason the loader is.
        engine.setInsertWidth (i, StereoWidth::unity);

        // And the time offset, which is the same leak one more time and a
        // quieter one than most: an alignment set up for one session's pair of
        // microphones, inherited by a project that never had those microphones
        // in it, is a strip playing a few milliseconds away from everything
        // else for a reason that is nowhere near it. CLAUDE.md names the
        // missing reset as the one of the four that survives testing.
        engine.setInsertTimeOffsetMs (i, TrackOffset::defaultMs);

        // The input stage too, and it is exactly the shape of leak CLAUDE.md
        // names as the one of the four that survives testing: a polarity left
        // inverted to fix one session's microphone, inherited by a project that
        // never had that microphone in it, is a strip that cancels against
        // everything else for no reason anybody can see. A trim left at +14 dB
        // is the same fault wearing a level.
        ctl.trimDb.store (0.0f);
        ctl.polarity.store (0u);

        // Through the engine rather than through the atomic, because what an
        // insert is multiplied by now depends on every other insert's solo
        // and on the send matrix. See AudioEngine::setMute.
        engine.setMute (i, false);

        // Reset, which is the one of the four that survives testing and then
        // leaks between projects: a strip still wired to a microphone in a
        // project that never mentioned one, or a vocal left soloed in the
        // last session so that a new project comes up with fifteen inserts
        // silent.
        if (i > 0)
        {
            engine.setInsertInput (i, {});
            engine.setInsertArmed (i, false);
            engine.setSolo (i, false);
            engine.setSoloIsolate (i, false);

            // The metering point too. CLAUDE.md names the missing reset as the
            // one of the four that survives testing and then leaks between
            // projects, and a strip left metering its input from the last
            // session is exactly that: the next project's meter on that strip
            // would read an input nothing in it has.
            engine.setInsertMeterPoint (i, MeterTap::defaultPoint);

            // The VCA assignment, and it is the same leak again. A strip left
            // under a master that the new project has never heard of, with
            // that master's fader still 6 dB down from the last session, is a
            // strip that is quiet for a reason nobody can find: the control
            // doing it is not on the strip.
            engine.setInsertVca (i, Vca::none);
        }

        for (int k = 0; k < kNumSends; ++k)
        {
            ctl.sendTo[(size_t) k].store (0);
            ctl.sendLevel[(size_t) k].store (0.0f);

            // The tap as well. CLAUDE.md names the missing reset as the one of
            // the four that survives testing and then leaks between projects,
            // and this is exactly the shape of it: a pre fader send set up in
            // one session, left behind on a strip with no destination, and
            // inherited by the next project the moment somebody points that
            // send somewhere.
            ctl.sendTap[(size_t) k].store (SendTap::defaultTap);

            // And the pan, which leaks exactly as far: a send moved off the
            // strip's pan in one session, left on a strip with no destination,
            // and inherited by the next project the moment somebody points that
            // send somewhere. Both halves of it, because following the strip
            // from a position of centre is what a new project means.
            ctl.sendPan[(size_t) k].store ((float) SendPan::centre);
            ctl.sendPanOwn[(size_t) k].store (SendPan::Control{}.ownPanner);

            // And the switch, which leaks furthest of the three, because the
            // state it leaks is silence. A send switched off in one session and
            // left on a strip with no destination would be inherited switched
            // off, so the next project's reverb would be wired, at a level, on
            // the right bus, and delivering nothing, with no control anywhere
            // near the strip saying why.
            //
            // Stored rather than written through setSendEnabled because this
            // is the engine's own reset and the inversion is the engine's: see
            // AudioEngine::isSendEnabled for the one place the two senses meet.
            ctl.sendOff[(size_t) k].store (! SendEnable::defaultEnabled);
        }
        for (auto& b : ctl.bypass)
            b.store (false);

        // And every slot's blend. CLAUDE.md names the missing reset as the one
        // of the four that survives testing and then leaks between projects,
        // and this is the shape of it again: a slot blended back to a third in
        // one session, inherited by the next project the moment somebody loads
        // an effect into that slot, which would then be a third of itself for
        // no visible reason.
        //
        // The loop at the top of this function clears every slot through
        // AudioEngine::setFx, which now clears the blend itself, so this is the
        // second of two rather than the only one. Kept because the reset this
        // function owes a new project should not depend on what another
        // function happens to do about a plugin, which is exactly how the
        // first version of setFx came to be missing it.
        for (auto& d : ctl.fxDry)
            d.store (SlotMix::noDry);
    }

    // AND WHAT THE METER IS SHOWING, which is not the same thing as where it
    // reads and which an audit found missing here.
    //
    // The held peak would have healed itself in about thirteen seconds,
    // because the marker tracks the bar once its hold expires. The over
    // latch would not have healed at all: nothing sets it false except a
    // clear, so an over from the project somebody just closed would sit
    // red on that strip for the whole of the next session, over a signal
    // that never went anywhere near full scale, saying in the tooltip that
    // the signal went over. A statement about a session that is no longer
    // open, with no way to tell it from a true one.
    //
    // Exactly the fault CLAUDE.md names twice over: the reset is the one of
    // the four that survives testing and then leaks between projects, and
    // the leak is a number that is present, plausible and wrong. The old
    // meter could not have it, because a decaying peak was gone in ten
    // blocks; a latch is the price of being able to see an over you were
    // not watching for, and this is what pays it.
    //
    // OUTSIDE THE LOOP ABOVE AND NOT INSIDE IT, which a second audit had to
    // point out: both of these already cover every insert, so inside the per
    // insert loop they ran seventeen times each and the inner loop's own
    // counter shadowed the outer one. Idempotent, so it was never a wrong
    // answer, which is precisely why it would have stayed.
    //
    // Asynchronous, like every other clear of this state: the audio thread
    // does the clearing between blocks. clearAllInsertMeters covers insert
    // 0 as well, which the loop above cannot reach.
    engine.clearAllInsertMeters();

    // And the published readings zeroed from here as well, which is the
    // one place that is worth doing and is safe to do. Safe because these
    // are the atomics the interface reads and not the mixing thread's own
    // state, which is the thing the message thread must never touch. Worth
    // doing because the request above is only consumed while something is
    // mixing, and a project opened with no audio device, which is what
    // happens when the studio starts and the device fails to open, would
    // otherwise sit there showing the last session's over with nothing
    // coming to clear it.
    //
    // The cost is that if a device is running, it republishes this block's
    // real figures at the end of the block and the request is consumed at
    // the top of the next one, so the old reading can appear for a single
    // block. One block on a project load against a permanent wrong latch
    // with no device is not a close decision.
    for (int i = 0; i < kNumInserts; ++i)
    {
        auto& m = engine.insert (i);
        m.peakL.store (0.0f); m.peakR.store (0.0f);
        m.holdL.store (0.0f); m.holdR.store (0.0f);
        m.overL.store (false); m.overR.store (false);
    }
}

// ---------------------------------------------------------------------------

juce::Result ProjectIO::save (const juce::File& file, Project& project, AudioEngine& engine, const SaveOptions& options)
{
    const auto projectDir = file.getParentDirectory();
    if (! projectDir.createDirectory())
        return juce::Result::fail ("Couldn't create the folder " + projectDir.getFullPathName());

    juce::XmlElement root (rootTag);
    root.setAttribute ("version", formatVersion);
    root.setAttribute ("app", JUCE_APPLICATION_VERSION_STRING);
    root.setAttribute ("bpm", engine.getBpm());
    root.setAttribute ("songStart", engine.getSongStart());

    // ---- time signature ----
    // Written as the two numbers as notated rather than as the MIDI
    // denominator byte, which is a logarithm: a file somebody opens in a text
    // editor should say 6 and 8 rather than 6 and 3.
    root.setAttribute ("timeSigNumerator", project.meter.firstSignature().numerator);
    root.setAttribute ("timeSigDenominator", project.meter.firstSignature().denominator);

    // ---- loop range ----
    // Where you were working. Not part of the undo history, for the same
    // reason arming is not, but worth coming back to.
    root.setAttribute ("loopStart", project.loopStart);
    root.setAttribute ("loopEnd", project.loopEnd);

    // The punch is saved with the range it is taken from, because the two are
    // one setting from the player's point of view. See Project::punchEnabled.
    root.setAttribute ("punch", project.punchEnabled);

    // ---- VCA masters ----
    // Where each of the four masters sits, as a position on the fader's own
    // law. See VcaGroup.h.
    //
    // Written as attributes on the root rather than as four elements, because
    // a position is one number and an element per number is a shape this file
    // uses for things that have more than one. The strips' assignments are
    // written on the strips, since that is where they belong: a master does
    // not know who is under it, and a list on the master would be a second
    // representation of the same fact, free to disagree with the first.
    //
    // Written unconditionally, unlike a strip's assignment, because a master
    // pulled down with nothing under it is still a position somebody set and
    // will expect to find where they left it.
    for (int v = 0; v < Vca::numVcas; ++v)
        root.setAttribute ("vca" + juce::String (v), num (engine.getVcaPosition (v)));

    // ---- channel rack ----
    root.setAttribute ("rackStart", project.rackStart);
    root.setAttribute ("rackBars", project.rackBars);
    root.setAttribute ("rackStepsPerBar", project.rackStepsPerBar);

    // ---- groove ----
    // What a build that does not know about a feel should make of this song.
    //
    // A feel supplies the timing in place of the swing, so a project carrying
    // one is routinely saved with the groove on and the swing left straight.
    // An older build ignores `grooveFeel` and would then open that song with
    // the groove on, a straight swing and the humanise running, which is both
    // audible and, because its swing control reads "Straight" in that state
    // and re-choosing the current item sends no change, not something it has
    // a control to turn off. So a feel that is doing the timing on its own is
    // written down as the groove being off, which is what it means to a build
    // with no feel to apply, and the load side switches it back on whenever a
    // feel actually arrives.
    const bool feelIsDoingTheTiming = ! project.groove.feel.isEmpty()
                                   && project.groove.swing == 0.5;

    root.setAttribute ("grooveOn", project.groove.enabled && ! feelIsDoingTheTiming);
    root.setAttribute ("grooveBase", (int) project.groove.base);
    root.setAttribute ("grooveSwing", project.groove.swing);
    root.setAttribute ("grooveAmount", project.groove.amount);
    root.setAttribute ("grooveVelocity", project.groove.velocity);
    root.setAttribute ("grooveRandom", project.groove.random);

    // A feel read out of a performance, if there is one. Written as its own
    // attribute rather than as a bump of the format version, the way autoFade
    // below is: a build that does not know about it ignores it and opens the
    // project with the swing it does understand, where bumping the version
    // would make that build refuse the file outright. Losing a feel is worse
    // than keeping it and better than not opening the song at all.
    //
    // The text is built in GrooveTemplate.h rather than here, because that is
    // where it can be round tripped by a test that runs in a second.
    if (! project.groove.feel.isEmpty())
        root.setAttribute ("grooveFeel", juce::String (project.groove.feel.toString()));

    // The automatic de-click fade length. What makes a project written by an
    // older build open sensibly is the default on the load side rather than
    // anything here, since an older build cannot write this attribute at all.
    root.setAttribute ("autoFade", project.autoFadeSeconds);

    // ---- modulators ----
    if (! project.modulators.empty())
    {
        auto* modsXml = root.createNewChildElement ("MODULATORS");

        for (const auto& m : project.modulators)
        {
            auto* e = modsXml->createNewChildElement ("MOD");
            e->setAttribute ("name", m.name);
            e->setAttribute ("shape", (int) m.shape);
            e->setAttribute ("rate", m.rateBeats);
            e->setAttribute ("phase", m.phase);
            e->setAttribute ("bipolar", m.bipolar);
            e->setAttribute ("enabled", m.enabled);

            for (const auto& t : m.targets)
            {
                auto* target = e->createNewChildElement ("TARGET");
                writeTarget (*target, t);
                target->setAttribute ("depth", (double) t.depth);
            }
        }
    }

    // ---- tracks ----
    auto* tracksXml = root.createNewChildElement ("TRACKS");
    for (auto& t : project.tracks)
    {
        auto* e = tracksXml->createNewChildElement ("TRACK");
        e->setAttribute ("name", t.name);
        e->setAttribute ("muted", t.muted);
        e->setAttribute ("insert", t.insert);
    }

    // ---- mixer ----
    auto* mixerXml = root.createNewChildElement ("MIXER");

    // The law belongs to the project rather than to a strip, the way Logic and
    // Reaper both keep it, so it is written once here rather than sixteen
    // times below.
    mixerXml->setAttribute ("panLaw", PanLaw::lawToStored (engine.getPanLaw()));

    // ---- MIDI remote control ----
    //
    // In the project and not beside the preferences, which is the split
    // Ardour makes and the only one of the references whose reasoning is
    // visible: it writes a *learned* binding into the session file and keeps
    // only its device binding maps installation wide. A mapping here names
    // insert 7's fader, which means nothing in another song, so it is project
    // data. The other half of Ardour's split, a map describing what a given
    // controller's knobs send, is not implemented and is recorded as deferred
    // in Research/BACKLOG.md rather than half built.
    //
    // Deliberately not part of `Project::capture` and `restore`, so Ctrl+Z
    // does not undo a mapping. Ardour does not make its bindings undoable
    // either, and a mapping is a statement about the hardware on the desk
    // rather than an edit to the music. Said out loud because CLAUDE.md's
    // four things for new state include a decision about the history, and
    // this is that decision rather than an omission.
    mixerXml->setAttribute ("remoteTakeover",
                            MidiRemote::takeoverToStored (engine.getRemoteTakeover()));
    mixerXml->setAttribute ("remoteThreshold", engine.getRemoteThreshold());

    for (int i = 0, n = engine.numRemoteMappings(); i < n; ++i)
    {
        int channel = 0, controller = 0, insert = 0;
        auto target = MidiRemote::Target::fader;

        if (! engine.remoteMappingAt (i, channel, controller, target, insert))
            continue;

        auto* remote = mixerXml->createNewChildElement ("REMOTE");
        remote->setAttribute ("channel", channel);
        remote->setAttribute ("cc", controller);

        // By name, never by number. An enumerator inserted in the middle would
        // leave every mapping anybody had saved pointing at the control next
        // door, and the project would still open and the knob would still
        // work, which is what makes it the worse failure. The same discipline
        // Synth/ModMatrix.h states for a modulation routing.
        remote->setAttribute ("target", MidiRemote::targetToStored (target));
        remote->setAttribute ("insert", insert);
    }

    // Ardour's mute point for the pre fader tap, and here for the same reason
    // the law is: it is one answer for the whole project rather than one per
    // strip.
    mixerXml->setAttribute ("muteAffectsPreFaderSends", engine.getMuteAffectsPreFaderSends());

    // What "armed" means while the transport moves, which Ardour also keeps
    // per session rather than per application. Stored as its number, the way
    // the law and the send tap are, and the numbers are fixed: MonitorRule.h
    // says so at ruleToStored.
    //
    // Behind a version bump, like every other attribute added since 2, and
    // the reasoning is at formatVersion rather than repeated here.
    mixerXml->setAttribute ("monitorRule", MonitorRule::ruleToStored (engine.getMonitorRule()));

    for (int i = 0; i < kNumInserts; ++i)
    {
        auto& ctl = engine.insert (i);
        auto* e = mixerXml->createNewChildElement ("INSERT");
        e->setAttribute ("index", i);
        e->setAttribute ("name", ctl.name);
        e->setAttribute ("volume", (double) ctl.volume.load());
        e->setAttribute ("pan", (double) ctl.pan.load());
        e->setAttribute ("panMode", PanLaw::modeToStored (ctl.panMode.load()));
        e->setAttribute ("width", (double) ctl.width.load());

        // The time offset, written for every strip rather than only when it is
        // not zero, the way the fader, the pan and the width above are: a row
        // that says what the strip is beats a row that says only what is
        // unusual about it, and an absent attribute and an offset of nothing
        // mean the same thing on the way back in.
        //
        // In milliseconds, which is how it is stored and how the control reads,
        // rather than as the sample count the audio thread uses. A sample count
        // in the file would mean a different amount of time at every rate, so a
        // project written at 48 kHz and opened at 96 kHz would have every
        // offset in it halved, with nothing on screen to say so. TrackOffset.h
        // has that argument and Reaper's own storage agrees with it.
        e->setAttribute ("offsetMs", engine.getInsertTimeOffsetMs (i));

        e->setAttribute ("mute", ctl.mute.load());

        // The input stage. Written for every strip that has one rather than
        // only when it is doing something, the way the fader and the pan are:
        // an absent attribute and a stage at rest mean the same thing, and
        // writing them keeps the row saying what the strip is rather than only
        // what is unusual about it.
        //
        // Insert 0 has no input stage, so its row carries neither, and a file
        // that says otherwise is refused by the loader below rather than
        // honoured. That is the same shape as the solo attributes above.
        if (i > 0)
        {
            e->setAttribute ("trim", (double) engine.getInsertTrimDb (i));

            // A character per channel, channel 0 first, and deliberately not an
            // index into a list of the four combinations: an index is the
            // failure this file keeps refusing, where a later version inserting
            // one entry leaves every saved project meaning something else. Here
            // it would move an inversion from one microphone to the other,
            // which is a mix that is wrong rather than a mix that is missing
            // something. StripInput.h has the order, and why it is that way
            // round rather than Ardour's, which reads the opposite way.
            e->setAttribute ("polarity", juce::String (engine.getInsertPolarity (i).toStored()));

            // This strip's own monitoring answer. Written for every strip
            // rather than only when it is not the default, for the reason the
            // stage above is: a row that says what the strip is beats a row
            // that says only what is unusual about it.
            //
            // Its number rather than its name, which is the same discipline
            // the rule, the law and the send tap use, and Ardour's own loader
            // carries a comment explaining why it reads the number for exactly
            // this control: it writes a name beside it, and because one of its
            // values is the OR of two others its name reader collapses every
            // nonzero value onto that one. The numbers here are plain ordinals
            // and are fixed for ever. MonitorRule.h says so at
            // overrideToStored.
            e->setAttribute ("monitorOverride",
                             MonitorRule::overrideToStored (engine.getInsertMonitorOverride (i)));

            // Its number too, and the numbers are fixed for ever for the same
            // reason: MonitorRule.h says so at mediaToStored, including the
            // warning that they are not Reaper's numbers even though they look
            // like them.
            e->setAttribute ("monitorMedia",
                             MonitorRule::mediaToStored (engine.getInsertMonitorMedia (i)));
        }

        // The two instructions, and not the answer: see the note on the
        // format version. Insert 0 is never soloed or isolated, so its row
        // does not carry either, and a file that says otherwise is refused by
        // the engine rather than by the loader.
        if (i > 0)
        {
            e->setAttribute ("solo", engine.isSoloed (i));
            e->setAttribute ("soloIsolate", engine.isSoloIsolated (i));

            // Where this strip's meter reads. The chosen position and never
            // the one in use: while a strip is hearing its live input the
            // meter follows the input whatever was chosen, and saving that
            // would mean a project that happened to be saved with a
            // microphone plugged in reopened with its meters moved. See
            // MeterTap.h, and resolve in particular, for why the override is
            // computed per block rather than stored at all.
            //
            // Insert 0 has only one position, so its row does not carry the
            // attribute, the way it carries neither solo instruction.
            e->setAttribute ("meterPoint",
                             MeterTap::pointToStored (engine.getInsertMeterPoint (i)));

            // Which VCA master scales this strip. Insert 0 never carries it,
            // the way it carries neither solo instruction and no metering
            // point: the master is what every other insert is summed into, so
            // there is no group of strips there to scale.
            //
            // Written only when there is one, so a strip under no master
            // carries no attribute at all rather than sixteen strips each
            // carrying a "none". Said precisely, because an audit caught the
            // first version of this sentence overstating it: the strips are
            // unchanged, the file is not, since the root carries the four
            // master positions and the version unconditionally.
            // One based on the way out, so that nothing in the file is zero
            // and zero means none. VcaGroup.h has why: getIntAttribute gives 0
            // for text that is not a number, so an unshifted numbering would
            // open a corrupted file with that strip under the first master
            // rather than unassigned, which is the one thing the load side
            // says it prevents.
            if (const int vca = engine.getInsertVca (i); Vca::isVca (vca))
                e->setAttribute ("vca", Vca::toStored (vca));
        }

        // Which socket feeds this strip, and whether it records. Saved with
        // the project rather than the application, because which microphone
        // is on which strip is part of a session rather than a preference,
        // and reopening a session to find the routing gone would mean setting
        // it up again every time.
        if (i > 0)
        {
            const auto assignment = engine.getInsertInput (i);

            if (assignment.assigned)
            {
                e->setAttribute ("input", InputSource::assignmentToStored (assignment));
                e->setAttribute ("armed", engine.isInsertArmed (i));
            }
        }

        for (int k = 0; k < kNumSends; ++k)
            if (ctl.sendTo[(size_t) k].load() > 0)
            {
                auto* send = e->createNewChildElement ("SEND");
                send->setAttribute ("index", k);
                send->setAttribute ("to", ctl.sendTo[(size_t) k].load());
                send->setAttribute ("level", (double) ctl.sendLevel[(size_t) k].load());

                // Written always rather than only when it is not the default,
                // because a send element is already only written for a send
                // that has a destination, and an attribute that appears only
                // sometimes is one more thing a reader has to know about. The
                // absent case is still handled on load, which is what every
                // project saved before this existed looks like.
                send->setAttribute ("tap", SendTap::tapToStored (ctl.sendTap[(size_t) k].load()));

                // The pan, always and both halves of it, for the reason above
                // and one of its own: the position is saved even while the send
                // is following the strip, so that unlinking a send in a project
                // reopened tomorrow finds the position it was left at rather
                // than centre. Ardour saves its unlinked position separately
                // from the link flag for the same reason (Delivery::get_state,
                // delivery.cc:494-497).
                send->setAttribute ("pan", (double) ctl.sendPan[(size_t) k].load());
                send->setAttribute ("pan-own", ctl.sendPanOwn[(size_t) k].load() ? 1 : 0);

                // The switch, written in the sense the strip shows rather than
                // the sense the engine stores, so that a file somebody opens in
                // a text editor says what the mixer says. The inversion exists
                // for the value initialiser and has no business in the format.
                send->setAttribute ("enabled", ctl.sendOff[(size_t) k].load() ? 0 : 1);
            }

        for (int k = 0; k < kNumFxSlots; ++k)
        {
            auto* plugin = engine.getFx (i, k);
            std::shared_ptr<juce::XmlElement> missing;
            if (auto it = project.missingFx.find (i * kNumFxSlots + k); it != project.missingFx.end())
                missing = it->second;
            if (plugin == nullptr && missing == nullptr)
                continue;

            auto* slot = e->createNewChildElement ("FX");
            slot->setAttribute ("slot", k);
            slot->setAttribute ("bypass", ctl.bypass[(size_t) k].load());

            // Written only when there is any, so a project full of ordinary
            // slots carries no attribute at all and reads the same as one
            // written before this existed. The figure is the dry proportion,
            // which is what the engine stores and what SlotMix.h explains.
            if (ctl.fxDry[(size_t) k].load() > SlotMix::noDry)
                slot->setAttribute ("dry", (double) ctl.fxDry[(size_t) k].load());

            writePlugin (*slot, plugin, missing);
        }
    }

    // ---- channels ----
    auto* channelsXml = root.createNewChildElement ("CHANNELS");
    for (int c = 0; c < kNumChannels; ++c)
    {
        const auto& info = project.channels[(size_t) c];
        auto* e = channelsXml->createNewChildElement ("CHANNEL");
        e->setAttribute ("index", c);
        e->setAttribute ("name", info.name);
        e->setAttribute ("insert", info.insert);
        e->setAttribute ("rackNote", info.rackNote);
        e->setAttribute ("rackTrack", info.rackTrack);
        e->setAttribute ("sumOutputs", engine.getChannelSumsOutputs (c));
        e->setAttribute ("splitBuses", engine.getChannelSplitsBuses (c));

        for (int b = 0; b < kMaxOutBuses; ++b)
            if (const int to = engine.getBusInsert (c, b); to > 0)
            {
                auto* bus = e->createNewChildElement ("BUS");
                bus->setAttribute ("index", b);
                bus->setAttribute ("insert", to);
            }
        writePlugin (*e, engine.getChannelPlugin (c), info.missingPlugin);
    }

    // ---- samples ----
    std::map<const SampleData*, int> sampleIds;
    const auto samplesDir = projectDir.getChildFile (file.getFileNameWithoutExtension() + " Samples");
    auto* samplesXml = root.createNewChildElement ("SAMPLES");

    // Every take in a folder has its own file, so the list of audio a project
    // depends on is the clips' samples plus the folders' takes. Missing one
    // here is how a project collected into a folder loses nine of its ten
    // passes and keeps the comp that points at them.
    std::vector<std::shared_ptr<SampleData>> audioInUse;
    for (auto& clip : project.clips)
    {
        if (clip.folder != nullptr)
            for (auto& take : clip.folder->takes)
                audioInUse.push_back (take.sample);
        if (clip.isAudio() && clip.sample != nullptr)
            audioInUse.push_back (clip.sample);
    }

    for (auto& held : audioInUse)
    {
        if (held == nullptr || sampleIds.count (held.get()))
            continue;

        auto& sample = *held;
        if (options.collectSamples && ! options.isAutosave && ! sample.isMissing()
            && sample.file.existsAsFile() && ! sample.file.isAChildOf (projectDir))
        {
            samplesDir.createDirectory();
            auto dest = samplesDir.getNonexistentChildFile (sample.file.getFileNameWithoutExtension(),
                                                            sample.file.getFileExtension(), false);
            if (sample.file.copyFileTo (dest))
                sample.file = dest;
        }

        const int id = (int) sampleIds.size() + 1;
        sampleIds[held.get()] = id;

        auto* e = samplesXml->createNewChildElement ("SAMPLE");
        e->setAttribute ("id", id);
        e->setAttribute ("name", sample.isMissing() ? sample.file.getFileNameWithoutExtension() : sample.name);
        e->setAttribute ("path", sample.file.getFullPathName());
        e->setAttribute ("relative", sample.file.getRelativePathFrom (projectDir));
        e->setAttribute ("seconds", sample.durationSeconds());
    }

    // ---- clips ----
    auto* clipsXml = root.createNewChildElement ("CLIPS");
    for (auto& clip : project.clips)
    {
        auto* e = clipsXml->createNewChildElement ("CLIP");
        e->setAttribute ("type", clip.isAudio() ? "audio"
                                 : clip.isAutomation() ? "automation" : "midi");
        e->setAttribute ("track", clip.track);
        e->setAttribute ("start", clip.start);
        e->setAttribute ("offset", clip.offset);
        e->setAttribute ("length", clip.length);
        e->setAttribute ("gain", (double) clip.gainDb);
        e->setAttribute ("muted", clip.muted);

        // The fades somebody drew. Written for every clip type rather than
        // only for audio, so that the four fields travel together and a later
        // change that gives another clip type a fade does not have to find
        // this. Zero is the common case and means the edge takes the
        // project's automatic fade.
        //
        // The shape is saved by its id and read back through
        // `ClipFade::shapeFromId`, so an id this build does not know lands on
        // `linear` rather than off the end of the enum. Named ids would be
        // better still, the way a modulation routing is named, but a fade
        // shape is not a routing: there are three of them, nothing points at
        // them, and the fallback loses a curve rather than redirecting one.
        e->setAttribute ("fadeIn",       clip.fadeIn);
        e->setAttribute ("fadeOut",      clip.fadeOut);
        e->setAttribute ("fadeInShape",  ClipFade::idOfShape (clip.fadeInShape));
        e->setAttribute ("fadeOutShape", ClipFade::idOfShape (clip.fadeOutShape));

        if (clip.isAudio())
        {
            e->setAttribute ("sample", clip.sample != nullptr ? sampleIds[clip.sample.get()] : 0);
            e->setAttribute ("stretch", clip.stretch);
            e->setAttribute ("sourceBpm", clip.sourceBpm);
            e->setAttribute ("followTempo", clip.followTempo);
            e->setAttribute ("pitch", clip.pitch);
            if (! clip.warp.empty())
                e->createNewChildElement ("WARP")->addTextElement (warpToText (clip.warp));

            if (clip.folder != nullptr && ! clip.folder->takes.empty())
            {
                auto* takesXml = e->createNewChildElement ("TAKES");
                takesXml->setAttribute ("crossfadeMs", clip.folder->crossfadeMs);
                takesXml->setAttribute ("comp", compToText (clip.folder->comp));

                for (auto& take : clip.folder->takes)
                {
                    auto* t = takesXml->createNewChildElement ("TAKE");
                    t->setAttribute ("name", take.name);
                    t->setAttribute ("sample", take.sample != nullptr ? sampleIds[take.sample.get()] : 0);
                    t->setAttribute ("start", take.start);
                    t->setAttribute ("offset", take.offset);
                    t->setAttribute ("length", take.length);
                }
            }
        }
        else if (clip.pattern != nullptr)
        {
            e->setAttribute ("channel", clip.channel);
            e->createNewChildElement ("NOTES")->addTextElement (notesToText (clip.pattern->notes));
            for (auto& lane : clip.pattern->lanes)
            {
                auto* l = e->createNewChildElement ("LANE");
                l->setAttribute ("param", lane.paramIndex);
                l->setAttribute ("name", lane.name);
                l->addTextElement (pointsToText (lane.points));
            }
        }
        else if (clip.isAutomation() && clip.curve != nullptr)
        {
            auto* a = e->createNewChildElement ("AUTO");
            writeTarget (*a, clip.curve->target);
            a->addTextElement (curveToText (clip.curve->points));
        }
    }

    // ---- write safely (temp file, then swap) ----
    juce::TemporaryFile temp (file);
    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk())
            return juce::Result::fail ("Couldn't write to " + file.getFullPathName());
        {
            juce::GZIPCompressorOutputStream zipped (out, 6);
            root.writeTo (zipped);
            zipped.flush();
        }
        out.flush();
        if (out.getStatus().failed())
            return out.getStatus();
    }
    if (! temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("Couldn't replace " + file.getFullPathName() + ". Is it open somewhere else?");

    return juce::Result::ok();
}

// ---------------------------------------------------------------------------

juce::Result ProjectIO::load (const juce::File& file, Project& project, AudioEngine& engine, SampleCache& cache,
                              const PluginFactory& factory, LoadReport& report)
{
    std::unique_ptr<juce::XmlElement> root;
    {
        juce::FileInputStream in (file);
        if (! in.openedOk())
            return juce::Result::fail ("Couldn't open " + file.getFullPathName());

        juce::GZIPDecompressorInputStream unzipped (&in, false);
        root = juce::parseXML (unzipped.readEntireStreamAsString());
    }
    if (root == nullptr)
        root = juce::parseXML (file);   // uncompressed, in case someone edited it by hand

    if (root == nullptr || ! root->hasTagName (rootTag))
        return juce::Result::fail (file.getFileName() + " isn't an ALLHAILPAN Studio project, or it's damaged.");
    if (root->getIntAttribute ("version", 1) > formatVersion)
        return juce::Result::fail ("This project was made with a newer version of ALLHAILPAN Studio. Please update.");

    // Read before anything is restored, because two things in this file carry
    // a meaning that changed at version 7 and both need to know whether they
    // are reading an older one. See the note on formatVersion.
    const int fileVersion = root->getIntAttribute ("version", 1);

    const auto projectDir = file.getParentDirectory();

    resetEngine (engine);
    project.clearAll();

    report.bpm       = root->getDoubleAttribute ("bpm", 128.0);

    // A missing signature is 4/4, which is what the MIDI file format says an
    // absent signature means and what every version up to 8 of this one was.
    // Anything out of range falls back to 4/4 rather than being clamped: see
    // Meter::validated for why a 4/3 that arrived as 4/4 is better than one
    // that arrived as 4/2.
    project.meter.setFirst (Meter::validated ({ root->getIntAttribute ("timeSigNumerator", 4),
                                                root->getIntAttribute ("timeSigDenominator", 4) }));

    project.setLoopRange (root->getDoubleAttribute ("loopStart", 0.0),
                          root->getDoubleAttribute ("loopEnd", 0.0));

    // No attribute means not punching, which is what every version before 8
    // did, so a project made before the punch existed opens with the record
    // button meaning what it has always meant.
    project.punchEnabled = root->getBoolAttribute ("punch", false);

    // The VCA masters. No attribute is unity, which is a factor of exactly
    // one, so a project from any earlier version mixes to the numbers it
    // always did. See the note on formatVersion for why that exactness is
    // worth stating: a default a fraction off unity would move every strip of
    // every mix anybody has saved.
    //
    // Clamped by the setter rather than here, which is also what keeps a
    // hand edited file off the end of a fader that has two physical ends.
    for (int v = 0; v < Vca::numVcas; ++v)
        engine.setVcaPosition (v, root->getDoubleAttribute ("vca" + juce::String (v),
                                                            Vca::unityPosition));

    project.rackStart       = std::max (0.0, root->getDoubleAttribute ("rackStart", 0.0));
    project.rackBars        = juce::jlimit (1, 4, root->getIntAttribute ("rackBars", 1));
    project.rackStepsPerBar = juce::jlimit (1, 32, root->getIntAttribute ("rackStepsPerBar", 16));

    project.groove.enabled  = root->getBoolAttribute ("grooveOn", false);
    project.groove.base     = (Groove::Base) juce::jlimit (0, 2, root->getIntAttribute ("grooveBase", 1));
    project.groove.swing    = juce::jlimit (0.3, 0.8, root->getDoubleAttribute ("grooveSwing", 0.5));
    project.groove.amount   = juce::jlimit (0.0, 1.0, root->getDoubleAttribute ("grooveAmount", 1.0));
    project.groove.velocity = juce::jlimit (0.0, 1.0, root->getDoubleAttribute ("grooveVelocity", 0.0));
    project.groove.random   = juce::jlimit (0.0, 1.0, root->getDoubleAttribute ("grooveRandom", 0.0));

    // Anything the parser does not like comes back empty, which leaves the
    // project with the swing number it also saved rather than with a feel
    // that is partly somebody else's.
    project.groove.feel = GrooveTemplate::fromString (
        root->getStringAttribute ("grooveFeel").toStdString());

    // A feel is only ever stored because somebody asked for one, so its
    // arrival is what says the groove is on. This is the other half of the
    // `grooveOn` note on the save side: that attribute is written false for a
    // feel doing the timing on its own, so a build without feels opens the
    // song quiet, and this line is what stops this build doing the same.
    if (! project.groove.feel.isEmpty())
        project.groove.enabled = true;

    // A project written before fades existed has no attribute here and gets
    // the default, so every old project opens de-clicked. The upper bound is
    // a second, which is far longer than a de-click fade has any business
    // being and is there so that a corrupt or hand-edited file cannot fade a
    // whole clip out: `ClipFade::resolve` would honour it.
    project.autoFadeSeconds = juce::jlimit (0.0, 1.0,
        root->getDoubleAttribute ("autoFade", ClipFade::defaultAutoSeconds));

    project.modulators.clear();
    if (auto* modsXml = root->getChildByName ("MODULATORS"))
        for (auto* e : modsXml->getChildWithTagNameIterator ("MOD"))
        {
            Modulator m;
            m.name      = e->getStringAttribute ("name", "LFO");
            m.shape     = (ModShape) juce::jlimit (0, 6, e->getIntAttribute ("shape", 0));
            m.rateBeats = juce::jlimit (0.0625, 128.0, e->getDoubleAttribute ("rate", 4.0));
            m.phase     = juce::jlimit (0.0, 1.0, e->getDoubleAttribute ("phase", 0.0));
            m.bipolar   = e->getBoolAttribute ("bipolar", true);
            m.enabled   = e->getBoolAttribute ("enabled", true);

            for (auto* t : e->getChildWithTagNameIterator ("TARGET"))
            {
                ModTarget target;
                static_cast<AutoTarget&> (target) = readTarget (*t);
                target.depth = (float) juce::jlimit (-1.0, 1.0, t->getDoubleAttribute ("depth", 0.5));
                m.targets.push_back (std::move (target));
            }

            project.modulators.push_back (std::move (m));
        }
    report.songStart = root->getDoubleAttribute ("songStart", 0.0);
    engine.setBpm (report.bpm);
    engine.setSongStart (report.songStart);
    project.bpm = engine.getBpm();

    // ---- tracks ----
    if (auto* tracksXml = root->getChildByName ("TRACKS"))
    {
        int i = 0;
        for (auto* e : tracksXml->getChildWithTagNameIterator ("TRACK"))
        {
            if (i >= (int) project.tracks.size()) break;
            auto& t = project.tracks[(size_t) i++];
            t.name   = e->getStringAttribute ("name", t.name);
            t.muted  = e->getBoolAttribute ("muted");
            t.insert = juce::jlimit (0, kNumInserts - 1, e->getIntAttribute ("insert", t.insert));
        }
    }

    // ---- mixer ----
    if (auto* mixerXml = root->getChildByName ("MIXER"))
    {
        // A project written before version 4 has no law in it, and every
        // insert in it was a balance control, so the law it gets back cannot
        // change how it sounds whatever it is.
        engine.setPanLaw (PanLaw::lawFromStored (
            mixerXml->getIntAttribute ("panLaw", PanLaw::lawToStored (PanLaw::defaultLaw))));

        // Defaulting to the shipped answer rather than to Ardour's, so a
        // project written before this existed opens mixing the way this
        // version mixes. It cannot change how one of those sounds either way:
        // every send in it is post fader, which this setting has nothing to say
        // about.
        engine.setMuteAffectsPreFaderSends (
            mixerXml->getBoolAttribute ("muteAffectsPreFaderSends", true));

        // A project written before this existed has no rule in it and opens
        // monitoring exactly as it always did, because the default is the
        // behaviour that was there before the rule was. ruleFromStored drops
        // anything it does not recognise onto that same answer, so a garbled
        // attribute cannot take a player's input away either.
        engine.setMonitorRule (MonitorRule::ruleFromStored (
            mixerXml->getIntAttribute ("monitorRule",
                                       MonitorRule::ruleToStored (MonitorRule::defaultRule))));

        // A project written before version 22 has no rule in it, and
        // takeoverFromStored resolves anything it does not recognise onto the
        // default, which is the rule that cannot throw a fader. There is
        // nothing for it to act on in such a project anyway, since it has no
        // mappings either.
        engine.setRemoteTakeover (MidiRemote::takeoverFromStored (
                                      mixerXml->getStringAttribute ("remoteTakeover").toRawUTF8()),
                                  mixerXml->getIntAttribute ("remoteThreshold",
                                                             MidiRemote::defaultThreshold));

        for (auto* remote : mixerXml->getChildWithTagNameIterator ("REMOTE"))
        {
            auto target = MidiRemote::Target::fader;

            // An id nobody recognises drops the mapping rather than resolving
            // it to whatever happens to be first. Losing a mapping is a knob
            // that has stopped working, which is obvious and is one gesture to
            // put back; resolving it is a knob that silently moves the wrong
            // control. addRemoteMapping drops it again if the insert or the
            // controller is out of range, or if it is a solo on the master,
            // which has none.
            if (! MidiRemote::targetFromStored (remote->getStringAttribute ("target").toRawUTF8(),
                                                target))
                continue;

            engine.addRemoteMapping (remote->getIntAttribute ("channel", -1),
                                     remote->getIntAttribute ("cc", -1),
                                     target,
                                     remote->getIntAttribute ("insert", -1));
        }

        for (auto* e : mixerXml->getChildWithTagNameIterator ("INSERT"))
        {
            const int i = e->getIntAttribute ("index", -1);
            if (! juce::isPositiveAndBelow (i, kNumInserts)) continue;

            auto& ctl = engine.insert (i);
            ctl.name = e->getStringAttribute ("name", ctl.name);
            // A file older than 7 stores a position over 0..1.25 under the
            // old (v / 0.8)^2 law, so it is translated through gain rather
            // than read. A missing attribute is unity either way, which is
            // what a file that never had a fader in it meant.
            //
            // The jlimit is a backstop for a file at version 7 or later, and
            // for a legacy file it does nothing: legacyPositionToGain clamps
            // the old position to the old travel itself, so a hand edited file
            // claiming a position of 9 goes through the old law as 1.25 and
            // comes back at 0.943820, which is the old ceiling of +7.75 dB and
            // is inside the new travel. That is the same answer the old loader
            // gave, which clamped to 0..1.25 before applying the law.
            //
            // Said this way round because the inner clamp is what is doing the
            // work. A reader who takes this comment to mean the jlimit handles
            // it would be free to delete the inner clamp, and then a stored 9
            // would go through the old law unclamped to a gain of 126.5625 and
            // come back saturated at the top of the new travel, +10 dB rather
            // than the +7.75 dB the old loader gave. The jlimit cannot catch
            // that, because 1.0 is inside its own range. An earlier version of
            // this warning quoted 0.943820 as the consequence of the deletion,
            // which is the answer the clamp already gives, so checking the
            // comment against the code argued for removing the clamp.
            const double storedVolume = e->getDoubleAttribute ("volume",
                                            fileVersion < 7 ? FaderLaw::legacyUnityPosition
                                                            : FaderLaw::unityPosition);
            const double faderPosition = fileVersion < 7
                                           ? FaderLaw::legacyToPosition (storedVolume)
                                           : storedVolume;
            ctl.volume.store ((float) juce::jlimit (FaderLaw::minPosition,
                                                    FaderLaw::maxPosition, faderPosition));
            ctl.pan.store ((float) juce::jlimit (-1.0, 1.0, e->getDoubleAttribute ("pan", 0.0)));
            // Insert 0 is always a balance control whatever the file says.
            // The master is what every other insert is summed into, so there
            // is no source on it to place, and a law there would move the
            // level of the whole mix. The menu does not offer it either; this
            // is the half that a hand edited or newer file cannot get past.
            ctl.panMode.store (i == 0 ? PanLaw::defaultMode
                                      : PanLaw::modeFromStored (
                                            e->getIntAttribute ("panMode",
                                                PanLaw::modeToStored (PanLaw::defaultMode))));

            // The width, through the engine so that a file carrying one
            // outside the range is resolved by the one function that owns the
            // range rather than clamped here with jlimit, which hands a NaN
            // straight back. A file older than 17 carries no attribute and
            // comes back at unity, which is what it meant: unchanged.
            //
            // And through `numericAttribute` rather than `getDoubleAttribute`,
            // because zero is a real width here and it is mono. An attribute
            // that is present and not a number reads back as 0.0 from JUCE, so
            // the plain reader would open an edited or truncated file with that
            // strip folded, looking exactly like a setting somebody chose. See
            // the helper for what JUCE actually returns and why this is the one
            // attribute in this loop that cannot use the ordinary reader.
            engine.setInsertWidth (i, numericAttribute (*e, "width", StereoWidth::unity));

            // The time offset, through the engine so that a figure outside the
            // travel is resolved by the one function that owns the travel. A
            // file older than 21 carries no attribute and comes back at no
            // offset, which is what it meant: exactly the positions this studio
            // has always read.
            //
            // THROUGH `numericAttribute`, and the first version of this line
            // did not and was wrong, which is worth keeping rather than
            // quietly fixing. It read the attribute with `getDoubleAttribute`
            // on the argument that zero is the default here, so JUCE's reading
            // of unparseable text lands exactly where an absent attribute
            // lands and there is nothing for the helper to protect. The
            // premise was false and an audit measured it:
            // `String::getDoubleValue` returns an INFINITY for text beginning
            // `inf`, not a zero, and `TrackOffset::clampMs` deliberately
            // clamps an infinity to the end of the travel. So
            // `offsetMs="inf"`, which is what a tool that writes `Infinity`
            // or a hand edit leaves behind, opened that strip at half a
            // second of shift, with its control reading +500.00 as though
            // somebody had typed it.
            //
            // The helper refuses anything carrying a letter, so it returns the
            // fallback and the strip opens where it was. `nan` is refused the
            // same way, and `clampMs` inside the setter is the second line of
            // defence rather than the only one.
            engine.setInsertTimeOffsetMs (i, numericAttribute (*e, "offsetMs", TrackOffset::defaultMs));

            // The input stage, through the engine so that insert 0 is refused
            // here as well as in the menu, and so the trim is clamped by the
            // one function that owns its range. A file older than 12 carries
            // neither attribute and comes back as a stage at rest, which is
            // what it meant.
            if (i > 0)
            {
                engine.setInsertTrimDb (i, e->getDoubleAttribute ("trim", 0.0));

                const auto stored = StripInput::Polarity::fromStored (
                                        e->getStringAttribute ("polarity").toStdString());

                for (int c = 0; c < StripInput::numChannels; ++c)
                    engine.setInsertPolarity (i, c, stored.inverted (c));

                // Through the engine rather than into the atomic, and here the
                // reason is the compensation graph rather than only insert 0:
                // the setter recomputes it under the graph lock, because a
                // strip forced always is exempt and one forced never is not.
                // Stored straight, a project would load with its overrides set
                // and its alignment computed as though they were not, until
                // somebody happened to move a send.
                //
                // A file older than 13 carries no attribute and comes back as
                // automatic, which is the project rule, which is what it meant.
                // An unreadable value lands there too: MonitorRule.h has why
                // that is the right place for it to land rather than either of
                // the other two.
                engine.setInsertMonitorOverride (
                    i, MonitorRule::overrideFromStored (
                           e->getIntAttribute ("monitorOverride",
                               MonitorRule::overrideToStored (MonitorRule::defaultOverride))));

                // A file older than 14 carries no attribute and comes back as
                // heard, which is what every build before 14 did, so an old
                // project sounds exactly as it did. An unreadable value lands
                // there too. Through the setter like the rest, although this
                // one takes no graph lock and does not have to: going through
                // it anyway is what keeps insert 0 refused in one place rather
                // than in two.
                engine.setInsertMonitorMedia (
                    i, MonitorRule::mediaFromStored (
                           e->getIntAttribute ("monitorMedia",
                               MonitorRule::mediaToStored (MonitorRule::defaultMedia))));
            }
            // All three through the engine so the solo closure is recomputed
            // afterwards, the way the sends and the inputs below already are.
            // Stored straight into the atomics instead, a project would load
            // with its solos set and its mixer still mixing as though none of
            // them were, until the next time somebody happened to move a send.
            engine.setMute (i, e->getBoolAttribute ("mute"));

            if (i > 0)
            {
                engine.setSolo (i, e->getBoolAttribute ("solo"));
                engine.setSoloIsolate (i, e->getBoolAttribute ("soloIsolate"));

                // A project saved before this existed carries no attribute and
                // comes back on the output position, which is the only tap the
                // studio has ever had, so its meters read exactly what they
                // read before. An unreadable number lands there too rather
                // than on a neighbouring position, which is the rule
                // MeterTap::pointFromStored states and the reason it states
                // it: losing a choice is a strip metered where it has always
                // been metered, and redirecting it is a strip metered
                // somewhere nobody asked for.
                //
                // Through the setter like the rest. It takes no graph lock and
                // must not, because a meter is an observation, but going
                // through it is what keeps insert 0 refused in one place.
                engine.setInsertMeterPoint (
                    i, MeterTap::pointFromStored (
                           e->getIntAttribute ("meterPoint",
                               MeterTap::pointToStored (MeterTap::defaultPoint))));

                // Which VCA master scales this strip. No attribute is no
                // master, which is what every version up to 15 did to every
                // strip, so an older project opens with nothing grouped and
                // mixes exactly as it did.
                //
                // Through the setter, which resolves the figure rather than
                // trusting it, so a file naming a master this build does not
                // have opens unassigned instead of landing on a neighbouring
                // one. That is the same rule as the metering point above and
                // for the same reason: losing a grouping is a mix that is
                // less than it was, and redirecting one is a mix that is
                // wrong with nothing about it that looks broken.
                // Through fromStored, which is what makes an unreadable
                // attribute land on none rather than on the first master:
                // getIntAttribute gives 0 for text that is not a number, and 0
                // is what the file writes for "no master". An audit found the
                // first version of this line reading a typo as VCA 1 while the
                // comment above it claimed the opposite, which is the shape of
                // fault this project keeps meeting.
                engine.setInsertVca (i, Vca::fromStored (e->getIntAttribute ("vca", 0)));
            }

            // Routed through the engine so the delay compensation is
            // recomputed: an insert carrying a live input is exempt from it.
            if (i > 0)
            {
                const auto assignment = InputSource::assignmentFromStored (e->getIntAttribute ("input", 0));
                engine.setInsertInput (i, assignment);
                engine.setInsertArmed (i, assignment.assigned && e->getBoolAttribute ("armed", true));
            }

            for (auto* send : e->getChildWithTagNameIterator ("SEND"))
            {
                const int k = send->getIntAttribute ("index", -1);
                if (! juce::isPositiveAndBelow (k, kNumSends))
                    continue;

                // Routed through the engine so it is validated and the delay
                // compensation is recomputed.
                engine.setSend (i, k, send->getIntAttribute ("to", 0),
                                (float) send->getDoubleAttribute ("level", 0.0));

                // The tap afterwards rather than as a fourth argument to
                // setSend, because the two are not the same kind of change:
                // setSend recomputes the compensation and the solo closure, and
                // a tap changes neither. An absent attribute, which is every
                // project written before this existed, reads as post fader,
                // which is what those projects were doing. SendTap::tapFromStored
                // is also what refuses a tap from a newer file that this
                // version cannot model.
                engine.setSendTap (i, k, SendTap::tapFromStored (
                    send->getIntAttribute ("tap", SendTap::tapToStored (SendTap::defaultTap))));

                // The pan, afterwards and for the same reason: it recomputes
                // nothing either. Both attributes absent, which is every
                // project written before this existed, reads as a send
                // following the strip from centre, which is exactly what those
                // projects were doing.
                //
                // The position goes through the engine, which makes it sound
                // before it is stored: getDoubleAttribute hands back the
                // caller's default only when the attribute is ABSENT, and
                // String::getDoubleValue gives a quiet NaN for text beginning
                // "nan", so a hand typed one arrives here as a NaN and a clamp
                // in front of it would be a pair of comparisons that are all
                // false. SendPan::sanitise is what refuses it. See the open
                // question in Research/BACKLOG.md about the rest of this loop,
                // which this attribute deliberately does not wait for.
                engine.setSendPan (i, k, (float) send->getDoubleAttribute ("pan", SendPan::centre));
                engine.setSendPanOwn (i, k, send->getBoolAttribute ("pan-own", SendPan::Control{}.ownPanner));

                // The switch, afterwards and for the same reason as the two
                // above: it recomputes nothing, and deliberately so, which is
                // the decision at AudioEngine::setSendEnabled. Absent, which is
                // every project written before version 20, is a send that
                // delivers, and that is the only reading under which those
                // projects sound the same as they always did.
                //
                // An attribute present but unreadable lands on OFF rather than
                // on the default, because getBoolAttribute returns its default
                // only when the attribute is absent and reads anything it
                // cannot parse as false. Verified against JUCE 9.0.3,
                // juce_XmlElement.cpp:596-608, rather than assumed.
                //
                // That is left rather than worked around, and the reason is
                // NOT the one first written here. This comment used to borrow
                // SoloGraph::safeSoloMuteGain's argument that silence is the
                // safe reading of a figure that means nothing, and an audit
                // pointed out that the argument does not transfer: that one
                // holds because a cut on a monitoring aid is audible
                // immediately, and this change says twice, in this file and in
                // MixerComponent.h, that a send delivering nothing is the one
                // state of a mixer that looks entirely correct. Landing on the
                // hardest state to notice is not the conservative choice.
                //
                // The argument that does hold is that this state is visible on
                // the strip and one click undoes it, which is not true of a
                // NaN pan or an unreadable mute gain: the switch says off, the
                // amount beside it is intact, and turning it back on costs
                // nothing. A hand edited attribute nobody can parse is worth a
                // button press.
                engine.setSendEnabled (i, k, send->getBoolAttribute ("enabled", SendEnable::defaultEnabled));
            }

            for (auto* fx : e->getChildWithTagNameIterator ("FX"))
            {
                const int k = fx->getIntAttribute ("slot", -1);
                auto* hosted = fx->getChildByName (hostedTag);
                if (! juce::isPositiveAndBelow (k, kNumFxSlots) || hosted == nullptr) continue;

                juce::String error;
                if (auto plugin = readPlugin (*hosted, factory, error))
                {
                    engine.setFx (i, k, std::move (plugin));
                    engine.setFxBypass (i, k, fx->getBoolAttribute ("bypass"));

                    // Absent means none of it, which is the whole of the
                    // processed signal and is what every version up to 17 did.
                    //
                    // Read through numericAttribute, which for this attribute
                    // is belt and braces rather than the necessity it is for
                    // the width: garbage reads as 0.0 and 0.0 is this one's
                    // default anyway, so getDoubleAttribute would land in the
                    // same place. It is used because the attribute may not
                    // always default to the safe end and because one reader
                    // for every numeric attribute is one fewer thing to get
                    // wrong, and the distinction is written down so the width's
                    // reason is not read as applying here unexamined.
                    //
                    // setFxDry clamps whatever comes out, so a figure typed
                    // into the file by hand cannot reach the audio thread as a
                    // gain.
                    engine.setFxDry (i, k, (float) numericAttribute (*fx, "dry",
                                                                    (double) SlotMix::noDry));
                }
                else
                {
                    project.missingFx[i * kNumFxSlots + k] = std::make_shared<juce::XmlElement> (*hosted);

                    // The blend is read here too, which the bypass beside it
                    // still is not, and an audit is what separated the two.
                    // Save writes this attribute from the live control for a
                    // missing plugin as well as a loaded one, so a blend not
                    // read back here is a blend written away: a compressor
                    // blended at 30 per cent, opened on a machine without it
                    // and saved again, comes back to the machine that has it
                    // as a serial compressor. The plugin's own state survives
                    // that trip through missingFx and this would not.
                    //
                    // The bypass has the same fault and is left alone, because
                    // changing what a bypass does to a missing plugin is a
                    // change to behaviour this project already shipped rather
                    // than a gap in what is being added. It is recorded in
                    // Research/BACKLOG.md.
                    engine.setFxDry (i, k, (float) numericAttribute (*fx, "dry",
                                                                     (double) SlotMix::noDry));
                    report.missingPlugins.add (pluginName (*hosted) + " (" + ctl.name + ", slot " + juce::String (k + 1) + "): " + error);
                }
            }
        }
    }

    // ---- channels ----
    if (auto* channelsXml = root->getChildByName ("CHANNELS"))
    {
        for (auto* e : channelsXml->getChildWithTagNameIterator ("CHANNEL"))
        {
            const int c = e->getIntAttribute ("index", -1);
            if (! juce::isPositiveAndBelow (c, kNumChannels)) continue;

            auto& info = project.channels[(size_t) c];
            info.insert = juce::jlimit (0, kNumInserts - 1, e->getIntAttribute ("insert", c + 1));
            info.rackNote  = juce::jlimit (0, 127, e->getIntAttribute ("rackNote", 60));
            info.rackTrack = e->getIntAttribute ("rackTrack", -1);
            engine.setChannelInsert (c, info.insert);

            info.splitBuses = e->getBoolAttribute ("splitBuses", false);
            info.busInsert.fill (0);

            for (auto* bus : e->getChildWithTagNameIterator ("BUS"))
            {
                const int b = bus->getIntAttribute ("index", -1);
                if (juce::isPositiveAndBelow (b, kMaxOutBuses))
                    info.busInsert[(size_t) b] =
                        juce::jlimit (0, kNumInserts - 1, bus->getIntAttribute ("insert", 0));
            }

            if (auto* hosted = e->getChildByName (hostedTag))
            {
                juce::String error;
                if (auto plugin = readPlugin (*hosted, factory, error))
                {
                    info.name = e->getStringAttribute ("name", pluginName (*hosted));
                    engine.setChannelPlugin (c, std::move (plugin));
                    if (e->hasAttribute ("sumOutputs"))
                        engine.setChannelSumsOutputs (c, e->getBoolAttribute ("sumOutputs"));

                    // After the plugin, not before: loading one discovers the
                    // bus layout afresh and clears any routing already set.
                    for (int b = 0; b < kMaxOutBuses; ++b)
                        if (info.busInsert[(size_t) b] > 0)
                            engine.setBusInsert (c, b, info.busInsert[(size_t) b]);

                    engine.setChannelSplitsBuses (c, info.splitBuses);
                }
                else
                {
                    info.name = "(missing) " + pluginName (*hosted);
                    info.missingPlugin = std::make_shared<juce::XmlElement> (*hosted);
                    report.missingPlugins.add (pluginName (*hosted) + " (channel " + juce::String (c + 1) + "): " + error);
                }
            }
        }
    }

    // ---- samples ----
    std::map<int, std::shared_ptr<SampleData>> samples;
    if (auto* samplesXml = root->getChildByName ("SAMPLES"))
    {
        for (auto* e : samplesXml->getChildWithTagNameIterator ("SAMPLE"))
        {
            const int id = e->getIntAttribute ("id");
            const juce::File saved (e->getStringAttribute ("path"));
            const auto name = e->getStringAttribute ("name", saved.getFileNameWithoutExtension());

            std::shared_ptr<SampleData> sample;
            const auto found = resolveSample (*e, projectDir);
            if (found.existsAsFile())
            {
                juce::String error;
                sample = cache.load (found, error);
            }
            if (sample == nullptr)
            {
                sample = cache.placeholder (saved, name, e->getDoubleAttribute ("seconds", 1.0));
                report.missingSamples.add (saved.getFullPathName());
            }
            samples[id] = sample;
        }
    }

    // ---- clips ----
    if (auto* clipsXml = root->getChildByName ("CLIPS"))
    {
        for (auto* e : clipsXml->getChildWithTagNameIterator ("CLIP"))
        {
            Clip clip;
            const auto typeWord = e->getStringAttribute ("type");
            clip.type   = typeWord == "midi"       ? ClipType::midi
                        : typeWord == "automation" ? ClipType::automation
                                                   : ClipType::audio;
            clip.track  = juce::jlimit (0, (int) project.tracks.size() - 1, e->getIntAttribute ("track"));
            clip.start  = std::max (0.0, e->getDoubleAttribute ("start"));
            clip.offset = std::max (0.0, e->getDoubleAttribute ("offset"));
            clip.length = std::max (0.0, e->getDoubleAttribute ("length"));
            clip.gainDb = (float) e->getDoubleAttribute ("gain");
            clip.muted  = e->getBoolAttribute ("muted");

            // Negative is refused rather than clamped into meaning, because a
            // negative length is not a short fade: `ClipFade::resolve` reads
            // anything at or below zero as "this edge has no fade of its own"
            // and hands it the automatic one, which is the right answer for a
            // file that has written nonsense here.
            clip.fadeIn       = std::max (0.0, e->getDoubleAttribute ("fadeIn"));
            clip.fadeOut      = std::max (0.0, e->getDoubleAttribute ("fadeOut"));
            clip.fadeInShape  = ClipFade::shapeFromId (e->getIntAttribute ("fadeInShape",
                                                       ClipFade::idOfShape (ClipFade::defaultShape)));
            clip.fadeOutShape = ClipFade::shapeFromId (e->getIntAttribute ("fadeOutShape",
                                                       ClipFade::idOfShape (ClipFade::defaultShape)));

            if (clip.isAudio())
            {
                // A take folder has no sample of its own: its audio is in its
                // takes. Skipping the clip for want of one would drop the
                // whole folder and everything comped from it.
                auto* takesXml = e->getChildByName ("TAKES");
                auto  it = samples.find (e->getIntAttribute ("sample"));
                if (it == samples.end() && takesXml == nullptr)
                    continue;
                if (it != samples.end())
                    clip.sample = it->second;
                clip.stretch = juce::jlimit (0.1, 10.0, e->getDoubleAttribute ("stretch", 1.0));
                clip.sourceBpm = juce::jlimit (0.0, 400.0, e->getDoubleAttribute ("sourceBpm", 0.0));
                clip.followTempo = e->getBoolAttribute ("followTempo", false);
                clip.pitch   = juce::jlimit (-24.0, 24.0, e->getDoubleAttribute ("pitch", 0.0));

                // Markers are normalised on the way in rather than trusted, so
                // a hand edited or truncated project cannot produce a map that
                // reads backwards.
                if (auto* warp = e->getChildByName ("WARP"))
                    clip.warp = warpFromText (warp->getAllSubText());
                clip.tidyWarp();

                if (takesXml != nullptr)
                {
                    auto folder = std::make_shared<TakeFolder>();
                    folder->crossfadeMs = juce::jlimit (0.0, 250.0,
                                                        takesXml->getDoubleAttribute ("crossfadeMs", 10.0));

                    for (auto* t : takesXml->getChildWithTagNameIterator ("TAKE"))
                    {
                        Take take;
                        take.name   = t->getStringAttribute ("name");
                        take.start  = std::max (0.0, t->getDoubleAttribute ("start"));
                        take.offset = std::max (0.0, t->getDoubleAttribute ("offset"));
                        take.length = std::max (0.0, t->getDoubleAttribute ("length"));

                        // A take whose audio could not be found still has a
                        // placeholder behind it, exactly as a missing clip
                        // does, so the comp survives the file coming back.
                        if (auto found = samples.find (t->getIntAttribute ("sample")); found != samples.end())
                            take.sample = found->second;
                        if (take.sample == nullptr)
                            continue;

                        if (take.name.isEmpty())
                            take.name = "Take " + juce::String (folder->size() + 1);

                        folder->takes.push_back (std::move (take));

                        if ((size_t) folder->size() >= kMaxCompTakes)
                            break;
                    }

                    if (! folder->takes.empty())
                    {
                        folder->comp = compFromText (takesXml->getStringAttribute ("comp"));
                        clip.folder  = std::move (folder);
                        clip.sample.reset();      // a folder reads its takes

                        // Through the same function every other path to a
                        // folder goes through, rather than repeating the part
                        // of it that sizes the clip. This loader was
                        // repeating three of its lines and leaving out the
                        // ones that turn warping, stretching and tempo
                        // following off, so a file that carried both a comp
                        // and a set of warp markers loaded as a folder with
                        // live markers on it. This program writes no such
                        // file, but a hand edited or hand merged one is
                        // exactly what the normalising here exists for, and
                        // the renderer deliberately does not guard against
                        // it: see Project::tidyFolder and CLAUDE.md.
                        project.tidyFolder (clip);
                    }
                }
            }
            else if (clip.isAutomation())
            {
                clip.curve = std::make_shared<AutoCurve>();
                if (auto* a = e->getChildByName ("AUTO"))
                {
                    clip.curve->target = readTarget (*a);
                    clip.curve->points = curveFromText (a->getAllSubText());

                    // A curve aimed at a fader is stored as a position, and
                    // what a position means changed at version 7, so every
                    // point in an older one is translated. Translating the
                    // fader and leaving the curves would leave every drawn
                    // fade pointing somewhere else: a curve sitting at unity
                    // would play back at -4.40 dB, which is the same fault
                    // as an untranslated fader and harder to notice, because
                    // it is only audible where the automation is.
                    //
                    // What this preserves is each point, not the line between
                    // two of them. The two laws interpolate differently, so a
                    // migrated fade keeps its ends and changes shape in
                    // between: nothing worth hearing over a fade of 20 dB or
                    // less, and 13.6 dB at worst over one of 60 dB. FaderLaw.h
                    // has the table and the reason subdividing the segment was
                    // not done here.
                    //
                    // Done here rather than in curveFromText because only
                    // this one target kind means a fader position: a pan curve
                    // and a plugin parameter curve are unaffected, and a
                    // translation applied to all of them would quietly bend
                    // every automation lane in the project.
                    if (fileVersion < 7 && clip.curve->target.kind == AutoTargetKind::insertVolume)
                        for (auto& point : clip.curve->points)
                            point.value = FaderLaw::legacyCurveValueToPosition (point.value);
                }

                // Normalised on the way in rather than trusted, so a hand
                // edited or truncated project cannot hand the audio thread a
                // list that is out of order or out of range.
                clip.curve->tidy();

                // A curve with nothing in it reads as nothing automated, which
                // is a clip whose effect cannot be seen. One point at the
                // bottom is at least honest about what it is doing.
                if (clip.curve->points.empty())
                    clip.curve->points.push_back ({ 0.0, 0.0, 0.0 });
            }
            else
            {
                clip.channel = juce::jlimit (0, kNumChannels - 1, e->getIntAttribute ("channel"));
                clip.pattern = std::make_shared<MidiPattern>();
                if (auto* notes = e->getChildByName ("NOTES"))
                    clip.pattern->notes = notesFromText (notes->getAllSubText());
                for (auto* l : e->getChildWithTagNameIterator ("LANE"))
                {
                    AutoLane lane;
                    lane.paramIndex = l->getIntAttribute ("param");
                    lane.name       = l->getStringAttribute ("name");
                    lane.points     = pointsFromText (l->getAllSubText());
                    lane.sort();
                    clip.pattern->lanes.push_back (std::move (lane));
                }
            }
            project.addClip (clip);
        }
    }

    project.selection.clear();
    project.resetHistory();
    project.changed();
    return juce::Result::ok();
}

// ---------------------------------------------------------------------------

// Every piece of audio a project points at, clips and takes alike. Both of
// the functions below used to walk the clips only, which would have reported
// nine of a folder's ten passes as present and relinked none of them.
namespace
{
    template <typename ProjectRef, typename Fn>
    void forEachHeldSample (ProjectRef& project, Fn&& fn)
    {
        for (auto& c : project.clips)
        {
            if (c.folder != nullptr)
                for (auto& take : c.folder->takes)
                    if (take.sample != nullptr)
                        fn (take.sample);

            if (c.isAudio() && c.sample != nullptr)
                fn (c.sample);
        }
    }
}

juce::StringArray ProjectIO::missingSampleNames (const Project& project)
{
    juce::StringArray names;
    forEachHeldSample (project, [&names] (auto& s)
    {
        if (s->isMissing())
            names.addIfNotAlreadyThere (s->file.getFileName());
    });
    return names;
}

int ProjectIO::relinkMissing (Project& project, SampleCache& cache, const juce::File& folder)
{
    std::map<SampleData*, std::shared_ptr<SampleData>> replacements;
    forEachHeldSample (project, [&] (auto& s)
    {
        if (! s->isMissing() || replacements.count (s.get()))
            return;

        std::shared_ptr<SampleData> found;
        const auto f = findByName (folder, s->file.getFileName());
        if (f.existsAsFile())
        {
            juce::String error;
            found = cache.load (f, error);
        }
        replacements[s.get()] = found;
    });

    int count = 0;
    for (auto& [missing, found] : replacements)
        if (found != nullptr)
            ++count;

    forEachHeldSample (project, [&replacements] (auto& s)
    {
        if (auto it = replacements.find (s.get()); it != replacements.end() && it->second != nullptr)
            s = it->second;
    });

    if (count > 0)
        project.changed();
    return count;
}
