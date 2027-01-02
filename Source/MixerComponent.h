#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "AudioEngine.h"
#include "PluginPreset.h"
#include "FxChain.h"
#include "ProjectIO.h"
#include "AhpLookAndFeel.h"
#include "ControlText.h"
#include "SendLevel.h"
#include <map>
#include <vector>
#include <set>

// What a MIDI remote mapping is called on screen. Here rather than in
// MidiRemote.h because that header carries no JUCE and no words for a person:
// it is the arithmetic, and these are the names this interface gives it.
inline const char* describeRemoteTarget (MidiRemote::Target t)
{
    switch (t)
    {
        case MidiRemote::Target::pan:   return "pan";
        case MidiRemote::Target::mute:  return "mute";
        case MidiRemote::Target::solo:  return "solo";
        case MidiRemote::Target::fader:
        default:                        return "fader";
    }
}

/** The channel counted from one, which is how every controller's own manual
    numbers it, while the table stores the nibble the status byte carries. */
inline juce::String describeRemoteController (int channel, int controller)
{
    return "CC " + juce::String (controller) + " on channel " + juce::String (channel + 1);
}

inline juce::String describeRemoteTakeover (MidiRemote::Takeover t)
{
    switch (t)
    {
        case MidiRemote::Takeover::jump:
            return "Move the control to the knob at once";

        case MidiRemote::Takeover::pickUp:
            return "Wait until the knob reaches the control";

        case MidiRemote::Takeover::crossover:
        default:
            return "Wait until the knob passes the control, slowly";
    }
}

// The mixer: the master on the left, the 16 inserts in a compact grid that
// wraps instead of stretching across the screen, and the effect rack for the
// selected insert on the right.
class MixerComponent : public juce::Component,
                       private juce::Timer
{
public:
    std::function<void (int insert, int slot)> onSlotClicked;   // add / open / replace / remove
    std::function<void()> onEdited;
    std::function<void()> onInteraction;

    /** `pluginFormats` and `pluginEdits` are only for duplicating an effect:
        a duplicate is a second instance of the same plugin, so this component
        has to be able to make one, and the new instance needs the same edit
        listener every other plugin in the studio gets or turning one of its
        knobs would not mark the project dirty.

        Passed in rather than reached for through a callback into the window,
        because the whole operation belongs together: the plan, the instance,
        the settings, the engine's half and the project's addresses are one
        edit, and splitting it across two files would be two chances for the
        rack and the addresses to be arranged differently. */
    MixerComponent (AudioEngine& e, Project& p,
                    juce::AudioPluginFormatManager& pluginFormats,
                    juce::AudioProcessorListener& pluginEdits)
        : engine (e), project (p), formats (pluginFormats), edits (pluginEdits)
    {
        master.reset (new Strip (*this, 0));
        addAndMakeVisible (master.get());

        // The only thing in this studio that polls a control value into the
        // mixer, and it exists because nothing else does: the window's 60 Hz
        // timer repaints meters, and `Strip::refresh` runs only from an
        // explicit edit, so a fader moved by a hardware knob would sit still
        // on screen with the mix changing underneath it. A counter rather
        // than a flag is what the engine publishes, so a move that happened
        // between two of these ticks cannot be missed and two moves cannot be
        // read as one.
        //
        // Fifty hertz, and it does nothing at all unless the count moved,
        // which it only does while a hand is on a knob. The refresh itself is
        // the whole mixer rather than one strip, because a solo arriving from
        // a footswitch changes what every other strip is multiplied by.
        startTimerHz (50);
        remoteSeen = engine.remoteMoveCount();

        controlRoom.reset (new ControlRoomPanel (*this));
        addAndMakeVisible (controlRoom.get());

        for (int i = 1; i < kNumInserts; ++i)
            grid.addAndMakeVisible (strips.add (new Strip (*this, i)));

        // Beside the master rather than in the grid: a VCA is not an insert.
        vcaPanel = std::make_unique<VcaPanel> (*this);
        addAndMakeVisible (*vcaPanel);

        viewport.setViewedComponent (&grid, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        rackTitle.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        rackTitle.setColour (juce::Label::textColourId, Ahp::bone);
        addAndMakeVisible (rackTitle);

        // On the rack rather than on a slot, because a chain is the rack and
        // because the most ordinary thing somebody does with one is load it
        // onto a strip that has nothing in it yet: a slot menu only opens on a
        // slot that holds an effect, so the empty rack could not be reached
        // from one at all.
        chainButton.setWantsKeyboardFocus (false);
        chainButton.setMouseClickGrabsKeyboardFocus (false);
        chainButton.setColour (juce::TextButton::buttonColourId, Ahp::panel3);
        chainButton.setTooltip ("Save or load the whole effect chain on this insert");
        chainButton.onClick = [this] { showChainMenu(); };
        addAndMakeVisible (chainButton);

        for (int k = 0; k < kNumFxSlots; ++k)
        {
            auto* row = slots.add (new SlotButton());
            row->setWantsKeyboardFocus (false);
            row->setMouseClickGrabsKeyboardFocus (false);
            row->setColour (juce::TextButton::buttonColourId, Ahp::panel3);
            // Through clicked() rather than onClick, because onClick cannot
            // tell which mouse button was used: see SlotButton.
            row->onClickWithMods = [this, k] (const juce::ModifierKeys& mods)
            {
                // A right click on a slot that holds an effect offers to move
                // it. An empty slot keeps the behaviour it has always had and
                // opens the picker on either button: there is nothing in it to
                // move, and a right click that did nothing at all would read as
                // the studio having stopped responding.
                if (mods.isPopupMenu() && rackFor (selected).isOccupied (k))
                {
                    showSlotMenu (k);
                    return;
                }

                if (onSlotClicked)
                    onSlotClicked (selected, k);
            };
            addAndMakeVisible (row);

            auto* power = powers.add (new juce::TextButton ("on"));
            power->setWantsKeyboardFocus (false);
            power->setMouseClickGrabsKeyboardFocus (false);
            power->setTooltip ("Bypass this effect");
            power->onClick = [this, k]
            {
                auto& b = engine.insert (selected).bypass[(size_t) k];
                engine.setFxBypass (selected, k, ! b.load());
                refresh();
                if (onEdited) onEdited();
            };
            addAndMakeVisible (power);

            // THE MIX, which is how much of this slot's unprocessed signal is
            // blended back into it: the whole of the processed signal at 100,
            // and, in REAPER's words for the same control, "the same sound as
            // setting the plug-in to bypass" at 0. It is what parallel
            // compression is set up with, and the only way to dial back a
            // plugin that has no mix control of its own.
            //
            // In per cent with a step of exactly one, printed by JUCE's own
            // printer through a suffix, which is what the width beside it does
            // and for the reason stated there: an integer per cent with a
            // suffix is one printer and there is no second place that prints
            // it. The figure shown is the mix, and what is stored is the dry
            // proportion, with SlotMix.h owning the one conversion between
            // them.
            auto* mix = mixes.add (new juce::Slider());
            mix->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            mix->setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, readoutH);
            styleReadout (*mix);
            mix->setRange (0.0, 100.0, 1.0);
            mix->setTextValueSuffix (" %");
            mix->setWantsKeyboardFocus (false);
            mix->setMouseClickGrabsKeyboardFocus (false);
            mix->setColour (juce::Slider::rotarySliderFillColourId, Ahp::bone);
            mix->setColour (juce::Slider::rotarySliderOutlineColourId, Ahp::panel3);
            mix->setTooltip ("How much of this effect is heard against the signal that went into "
                             "it. 100 % is the effect alone, which is what every slot does until "
                             "this is touched; lower blends the untreated signal back in, which "
                             "is how parallel compression and a blended saturator are set up. "
                             "The untreated side is delayed to match whatever the plugin reports, "
                             "so blending cannot thin the sound out.");

            // Back to the whole of the processed signal on a double click,
            // which is the position the slot costs nothing at all: the dry leg
            // is skipped on a plugin that reports no latency and the blend is
            // exactly a multiply by one. Same gesture as the width's return to
            // unity and the fader's to the position of unity gain.
            mix->setDoubleClickReturnValue (true, 100.0 * SlotMix::mixFromDry ((double) SlotMix::noDry));

            mix->onValueChange = [this, k]
            {
                // Through the engine rather than the atomic, so one function
                // owns the clamp and a figure that is not a number cannot
                // reach the audio thread as a gain. The conversion from the
                // mix shown to the dry proportion stored is SlotMix's, in the
                // one place that knows about it.
                engine.setFxDry (selected, k,
                                 (float) SlotMix::dryFromMix (mixes[k]->getValue() / 100.0));
                if (onEdited) onEdited();
            };
            addAndMakeVisible (mix);
        }

        sendsTitle.setText ("sends", juce::dontSendNotification);
        sendsTitle.setColour (juce::Label::textColourId, Ahp::muted);
        sendsTitle.setFont (juce::FontOptions (11.5f));
        addAndMakeVisible (sendsTitle);

        for (int k = 0; k < kNumSends; ++k)
        {
            auto* dest = sendDest.add (new juce::ComboBox());
            dest->setWantsKeyboardFocus (false);
            dest->setTooltip ("Feed a portion of this insert into another one. "
                              "Only later inserts can be chosen, which is what keeps the mixer free of loops.");
            dest->onChange = [this, k] { pushSend (k); };
            addAndMakeVisible (dest);

            // THE LEVEL, which is a position on the fader's own travel and is
            // read and typed in decibels. It was a raw linear amplitude on a
            // linear slider with no readout at all: half that travel went on
            // the top 6 dB, one per cent of it on everything below -40, and it
            // stopped at unity. SendLevel.h carries the law, the ceiling, the
            // references it comes from and the two edges of the readout.
            auto* amount = sendAmount.add (new SendLevelSlider());
            amount->setRange (FaderLaw::minPosition, FaderLaw::maxPosition, 0.0);

            // No step. A typed figure should be the figure, and a 0.001 step
            // would quietly round -6.3 dB to -6.28 while the readout went on
            // printing -6.3, which is this project's own named fault: a number
            // that is present, plausible and wrong. Dragging is pixel bound
            // either way, so nothing is lost.
            amount->setDoubleClickReturnValue (true, SendLevel::unityPosition());
            amount->setColour (juce::Slider::trackColourId, Ahp::bone);
            amount->setColour (juce::Slider::backgroundColourId, Ahp::panel3);
            amount->setColour (juce::Slider::textBoxTextColourId, Ahp::bone);
            amount->setColour (juce::Slider::textBoxOutlineColourId, Ahp::panel3);
            amount->setColour (juce::Slider::textBoxBackgroundColourId, Ahp::panel2);
            amount->setColour (juce::Slider::textBoxHighlightColourId, Ahp::panel3);

            // The readout is a text box rather than a label, so the figure can
            // be typed as well as read. Every reference allows that and this
            // mixer allows it nowhere else yet: the fader, the pan and the trim
            // are still drag only, and they are the next night in this corner.
            amount->setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);

            amount->setTooltip (
                "How much of this insert is fed to the destination, in decibels.\n"
                "Type a figure, or double click for 0 dB. Up to +10 dB, which is"
                " what the fader does, so a send off a quiet track can still"
                " drive a reverb.\n"
                "This is the send's own level, not what arrives at the"
                " destination: on a post fader send the strip's fader is in"
                " front of it.");

            // Keyboard focus stays off the slider itself, as it was, so arrow
            // keys in the mixer do not nudge a send. The text box takes focus
            // when it is clicked and gives it back on Enter or Escape, which is
            // JUCE's own behaviour and is what every reference's value field
            // does.
            amount->setWantsKeyboardFocus (false);
            amount->onValueChange = [this, k] { pushSend (k); };
            addAndMakeVisible (amount);

            // Where this send is tapped off the strip. Two taps, so a button
            // that says which one it is on rather than a menu to go and look
            // in: a reverb set to sit still while a fader moves is the kind of
            // thing somebody needs to be able to see at a glance while mixing,
            // not find out by opening something.
            //
            // Reaper's full names are on the tooltip rather than on the button,
            // because "post fader (post pan)" does not fit in a mixer row and
            // the parenthesis is the half worth reading once.
            auto* tap = sendTap.add (new juce::TextButton());
            tap->setWantsKeyboardFocus (false);
            tap->onClick = [this, k] { toggleSendTap (k); };
            addAndMakeVisible (tap);

            // WHERE THIS SEND SITS IN THE STEREO FIELD. The same slider class
            // the strip's own pan uses, so the two read and are typed into
            // identically: a send is placed in the same field by the same
            // words. SendPan.h has what the control means and where it came
            // from.
            auto* pan = sendPan.add (new PanSlider());
            pan->setSliderStyle (juce::Slider::LinearHorizontal);
            pan->setTextBoxStyle (juce::Slider::TextBoxRight, false, 42, 20);
            pan->setRange (-1.0, 1.0, ControlText::panStep);
            pan->setDoubleClickReturnValue (true, SendPan::centre);
            pan->setColour (juce::Slider::trackColourId, Ahp::bone);
            pan->setColour (juce::Slider::backgroundColourId, Ahp::panel3);
            pan->setColour (juce::Slider::textBoxTextColourId, Ahp::bone);
            pan->setColour (juce::Slider::textBoxOutlineColourId, Ahp::panel3);
            pan->setColour (juce::Slider::textBoxBackgroundColourId, Ahp::panel2);
            pan->setColour (juce::Slider::textBoxHighlightColourId, Ahp::panel3);
            pan->setWantsKeyboardFocus (false);
            pan->onValueChange = [this, k] { pushSendPan (k); };
            addAndMakeVisible (pan);

            // And whether it is used at all. A button rather than a menu item,
            // for the reason the tap button is one: a send stuck to a strip's
            // pan is something to see at a glance while mixing, not something
            // to go and find out.
            //
            // The direction is one way, which is three of the four references
            // against Ardour: while this is on, the slider beside it shows what
            // the strip is doing and cannot be moved. Pro Tools does exactly
            // that with its FMP button, whose own help says the send window's
            // pan controls "become unavailable".
            auto* link = sendPanLink.add (new juce::TextButton());
            link->setWantsKeyboardFocus (false);
            link->setClickingTogglesState (true);
            link->onClick = [this, k] { toggleSendPanLink (k); };
            addAndMakeVisible (link);

            // WHETHER THIS SEND IS DELIVERING AT ALL, which is the control the
            // level is not: pulling the level to nothing does the same thing to
            // the bus and loses the amount on the way. A reverb set up over
            // several minutes should come back at the amount it was set to.
            //
            // A button for the reason the tap and the pan link are buttons,
            // and it is the strongest case of the three: a send that is wired,
            // at a level, pointed at the right bus and delivering nothing is
            // the one state of a mixer that looks entirely correct.
            auto* on = sendOn.add (new juce::TextButton());
            on->setWantsKeyboardFocus (false);
            on->setClickingTogglesState (true);
            on->onClick = [this, k] { toggleSendEnabled (k); };
            addAndMakeVisible (on);
        }

        // THE TIME OFFSET ON THIS STRIP, which is in this panel rather than on
        // the strip itself for two reasons. The strip is full: it already
        // carries a name, a count, an input, an arm, a monitor override, a
        // trim, two polarity buttons, a width, a pan, a fader, a mute and a
        // solo, and a thirteenth control there would shorten every fader in
        // the mixer to make room for one that is set once and then left. And
        // the figure needs seven characters at its widest, "-500.00", which is
        // wider than the 40 pixel readout a strip's knobs print into.
        //
        // A horizontal slider with the figure on the right, which is exactly
        // what a send's pan is, so the two read and are typed into
        // identically.
        timingTitle.setText ("timing", juce::dontSendNotification);
        timingTitle.setColour (juce::Label::textColourId, Ahp::muted);
        timingTitle.setFont (juce::FontOptions (11.5f));
        addAndMakeVisible (timingTitle);

        offset.setSliderStyle (juce::Slider::LinearHorizontal);
        offset.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
        offset.setRange (-TrackOffset::limitMs, TrackOffset::limitMs, ControlText::offsetStepMs);
        offset.setDoubleClickReturnValue (true, TrackOffset::defaultMs);
        offset.setColour (juce::Slider::trackColourId, Ahp::bone);
        offset.setColour (juce::Slider::backgroundColourId, Ahp::panel3);
        offset.setColour (juce::Slider::textBoxTextColourId, Ahp::bone);
        offset.setColour (juce::Slider::textBoxOutlineColourId, Ahp::panel3);
        offset.setColour (juce::Slider::textBoxBackgroundColourId, Ahp::panel2);
        offset.setColour (juce::Slider::textBoxHighlightColourId, Ahp::panel3);

        // Keyboard focus stays off the slider itself, as it does on every other
        // control in this rack, so arrow keys in the mixer do not nudge a
        // figure somebody cannot see. The text box takes focus when clicked.
        offset.setWantsKeyboardFocus (false);
        offset.setTooltip (
            "How far this strip's arrangement is shifted in time, in milliseconds.\n"
            "Positive is later, negative is earlier. Type a figure or drag, and double click "
            "for none. This is what lines a cabinet microphone up against a direct signal "
            "taken from the same guitar, and what sets a double a few milliseconds off the "
            "part it doubles.\n"
            "It never delays what a player is monitoring, and a bounce carries it.\n"
            "A software instrument heard here is moved too, by playing its part early or "
            "late, so moving this while the transport is rolling can retrigger a note that "
            "was already sounding. One instrument has one part, so where its outputs are "
            "split across several strips they all move together, following the strip its "
            "first output is heard on: a figure on one of its other strips moves that "
            "strip's audio clips and none of the instrument.");

        // WRITTEN WHEN THE GESTURE FINISHES, NOT ON EVERY PIXEL OF IT, which is
        // the one control in this rack that needs the distinction and the
        // reason is in the signal rather than in the undo history.
        //
        // Every other control here is a gain, and a gain is ramped: moving it
        // under your finger costs nothing. This one moves a read position, and
        // a read position cannot be ramped, because moving it smoothly is
        // varispeeding the track. So each intermediate value is a splice in
        // that strip's playlist audio, and at 256 samples a block that is about
        // 190 splices a second for the length of the drag: a buzz rather than a
        // click, which an audit measured out of the first version of this.
        //
        // A typed figure still applies at once, because `onValueChange` fires
        // for it with no drag in progress, and that is also the way the
        // documented use of this control is reached: the rack is 240 to 320
        // pixels wide, so the track is 160 to 240 pixels for a travel of a
        // second, which is 4 to 6 ms a pixel. The figure is the control and the
        // slider is the coarse approach to it.
        //
        // The same shape as CLAUDE.md's rule that undo is one step per finished
        // edit rather than one per mouse movement, reached from the other
        // direction.
        const auto pushOffset = [this]
        {
            engine.setInsertTimeOffsetMs (selected, offset.getValue());
            if (onEdited) onEdited();
        };

        // Through a flag of its own rather than by asking the slider whether a
        // mouse button happens to be down, which is the version this was first
        // written as. JUCE's own gesture callbacks are exact about what a drag
        // is, and a double click to put the offset back to none arrives as a
        // value change inside a gesture followed by a drag end, so it is the
        // drag end that pushes it. Asking about the mouse instead leaves that
        // depending on which of the two JUCE sends first.
        offset.onDragStart = [this] { offsetDragging = true; };

        offset.onDragEnd = [this, pushOffset]
        {
            offsetDragging = false;
            pushOffset();
        };

        offset.onValueChange = [this, pushOffset]
        {
            if (! offsetDragging)
                pushOffset();
        };
        addAndMakeVisible (offset);

        routing.setColour (juce::Label::textColourId, Ahp::muted);
        routing.setFont (juce::FontOptions (11.5f));
        routing.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (routing);

        setWantsKeyboardFocus (false);
        refresh();
    }

    ~MixerComponent() override { viewport.setViewedComponent (nullptr, false); }

    void selectInsert (int index)
    {
        selected = juce::jlimit (0, kNumInserts - 1, index);
        refresh();
    }

    int getSelectedInsert() const noexcept { return selected; }

    /** Rebuilds every strip's input menu from the device that is open now.
        Called when the device changes, since an interface with eight inputs
        and one with two do not offer the same list. */
    void refreshInputs()
    {
        const auto names = inputChannelNames();

        // A studio with an interface attached and nothing wired to it cannot
        // record, and says so only once somebody presses the button. So the
        // first input gets the first strip, once, which is what somebody with
        // one instrument in one socket wanted anyway.
        //
        // Once per session and only when nothing at all is wired, so that
        // clearing every input stays cleared and a project that wires its own
        // strips is never second guessed.
        if (! names.isEmpty() && ! offeredADefaultInput && engine.countWiredInputs() == 0)
        {
            offeredADefaultInput = true;
            engine.setInsertInput (1, { InputSource::defaultChoice(), true });
            engine.setInsertArmed (1, true);
        }

        for (auto* s : strips)
            s->refreshInputs (names);

        refresh();
    }

    /** The device's own names for its active inputs, falling back to numbers
        when it gives none. */
    juce::StringArray inputChannelNames() const
    {
        auto names = engine.getActiveInputChannelNames();
        const int channels = engine.getInputChannelCount();

        // A device that names nothing still has to be selectable.
        while (names.size() < channels)
            names.add ("In " + juce::String (names.size() + 1));

        names.removeRange (channels, names.size() - channels);
        return names;
    }

    /** Gives every input on the device a strip of its own, from `firstInsert`
        upward, or clears them all. */
    void mapInputsFrom (int firstInsert, bool asPairs, bool clearInstead)
    {
        if (clearInstead)
        {
            for (int i = 1; i < kNumInserts; ++i)
            {
                engine.setInsertInput (i, {});
                engine.setInsertArmed (i, false);
            }
        }
        else
        {
            const auto mapped = InputSource::autoMap (firstInsert, kNumInserts,
                                                      engine.getInputChannelCount(), asPairs);

            for (int i = 1; i < (int) mapped.size() && i < kNumInserts; ++i)
            {
                // Only the strips the map reached. Clearing the rest would
                // throw away an input somebody wired by hand further along.
                if (! mapped[(size_t) i].assigned)
                    continue;

                engine.setInsertInput (i, mapped[(size_t) i]);
                engine.setInsertArmed (i, true);
            }
        }

        refreshInputs();
        refresh();
        edited();
    }

    void refresh()
    {
        auto& ctl = engine.insert (selected);
        rackTitle.setText (ctl.name + "   effects", juce::dontSendNotification);

        // The VCA column too, which has to follow a project being loaded as
        // well as an assignment being changed: its member counts are read off
        // the strips, so nothing else recomputes them.
        if (vcaPanel != nullptr)
            vcaPanel->refresh();

        for (int k = 0; k < kNumFxSlots; ++k)
        {
            auto* row   = slots[k];
            auto* power = powers[k];
            auto* mix   = mixes[k];
            const bool bypassed = ctl.bypass[(size_t) k].load();

            // Read back from the engine rather than remembered here, so that
            // loading a project, moving an effect to another slot and undoing
            // any of it all land on the figure the audio thread is using.
            // dontSendNotification, or setting it would write it straight back
            // and mark the project edited for nothing.
            mix->setValue (100.0 * SlotMix::mixFromDry ((double) engine.getFxDry (selected, k)),
                           juce::dontSendNotification);

            // Shown only where there is something to blend. On an empty slot
            // there is no signal path to put a figure on, and a control that
            // did nothing would read as one that was broken.
            //
            // A MISSING PLUGIN IS HIDDEN BY THE SAME TEST AND IS NOT AN EMPTY
            // SLOT, which an audit noticed and which is left as it is on
            // purpose. getFx returns nothing for one, so a project opened on a
            // machine without the plugin shows no knob while the control
            // genuinely holds whatever was saved. That figure is read back by
            // ProjectIO and written out again, which is the round trip the
            // loader's own note is about, so nothing is lost: it is invisible
            // rather than gone, and the row above it already says the plugin is
            // missing. Showing a live blend on a plugin that is not there would
            // invite somebody to change it, and a blend is the one thing about
            // that slot they cannot hear the effect of.
            mix->setVisible (engine.getFx (selected, k) != nullptr);

            if (auto* plugin = engine.getFx (selected, k))
            {
                row->setButtonText (plugin->getName());
                row->setColour (juce::TextButton::textColourOffId, bypassed ? Ahp::muted : Ahp::bone);
                row->setTooltip ("Click to open, replace or remove it. Right click to move it to "
                                 "another slot or another insert, which carries its settings, its "
                                 "window and anything automating it with it.");
                power->setVisible (true);
                power->setButtonText (bypassed ? "off" : "on");
                power->setToggleState (! bypassed, juce::dontSendNotification);
            }
            else if (auto it = project.missingFx.find (selected * kNumFxSlots + k); it != project.missingFx.end())
            {
                juce::String name = "plugin";
                if (auto* d = it->second->getFirstChildElement())
                    name = d->getStringAttribute ("name", name);
                row->setButtonText ("missing: " + name);
                row->setColour (juce::TextButton::textColourOffId, Ahp::rec);
                // Movable like any other effect. The state is all there is of
                // it on this computer and it travels with the slot, so a rack
                // can be arranged now and the plugin installed later.
                row->setTooltip ("This effect is not installed on this computer. Its settings are "
                                 "kept and come back when it is. Right click to move it.");
                power->setVisible (false);
            }
            else
            {
                row->setButtonText ("+  add effect");
                row->setColour (juce::TextButton::textColourOffId, Ahp::muted);
                row->setTooltip ("Click to load an effect into this slot");
                power->setVisible (false);
            }
        }

        refreshSends();

        juce::StringArray sources;
        for (int c = 0; c < kNumChannels; ++c)
            if (project.channels[(size_t) c].insert == selected && project.channels[(size_t) c].name.isNotEmpty())
                sources.add ("Channel " + juce::String (c + 1) + ": " + project.channels[(size_t) c].name);
        for (int t = 0; t < (int) project.tracks.size(); ++t)
            if (project.tracks[(size_t) t].insert == selected)
                for (const auto& clip : project.clips)
                    if (clip.isAudio() && clip.track == t)
                    {
                        sources.addIfNotAlreadyThere ("Audio on " + project.tracks[(size_t) t].name);
                        break;
                    }
        if (selected == 0)
            sources.add ("Every insert ends up here.");

        routing.setText (sources.isEmpty() ? juce::String ("Nothing plays through this insert yet.")
                                           : "Playing through here:\n" + sources.joinIntoString ("\n"),
                         juce::dontSendNotification);

        master->refresh();
        controlRoom->refresh();
        for (auto* s : strips)
            s->refresh();
        repaint();
    }

    /** Only inserts after this one can receive a send, so the list offers
        exactly those. */
    void refreshSends()
    {
        auto& ctl = engine.insert (selected);

        for (int k = 0; k < kNumSends; ++k)
        {
            auto* dest = sendDest[k];
            const int current = ctl.sendTo[(size_t) k].load();

            dest->clear (juce::dontSendNotification);
            dest->addItem ("no send", 1);
            for (int to = selected + 1; to < kNumInserts; ++to)
                dest->addItem (engine.insert (to).name, to + 1);

            const bool valid = current > selected && current < kNumInserts;
            dest->setSelectedId (valid ? current + 1 : 1, juce::dontSendNotification);
            dest->setEnabled (selected > 0 && selected + 1 < kNumInserts);

            // The stored level is a gain coefficient and always has been, so
            // this is the only place it becomes a position. Nothing in the
            // project file changed when the control did.
            sendAmount[k]->setValue (SendLevel::gainToPosition ((double) ctl.sendLevel[(size_t) k].load()),
                                     juce::dontSendNotification);
            sendAmount[k]->setEnabled (valid);

            const auto tap = engine.getSendTap (selected, k);

            // The short word on the button and the full name in the tooltip,
            // both out of SendTap.h, so that the words somebody reads and the
            // behaviour they describe come from one place.
            sendTap[k]->setButtonText (SendTap::shortName (tap));

            // Written here rather than once at construction because the last
            // sentence of it depends on a setting that can change while the
            // mixer is open. The first version of this tooltip said a pre fader
            // send is taken before the fader, the pan "and the mute", which is
            // true of Ardour's default and false of the one this studio ships:
            // mute and solo reach the pre fader tap unless somebody turns that
            // off on the strip menu. A control whose own tooltip describes a
            // configuration it is not in is worse than one with no tooltip.
            //
            // The second version then got the same setting wrong the other way
            // round. It said that a partial cut reaches a post fader send twice
            // and a pre fader one once, under the branch that runs when the
            // setting is ON, and once is what the setting being OFF buys: with
            // it on, SoloGraph hands the pre fader point the insert's own gain,
            // so the cut is applied to both taps here at the strip.
            //
            // THE THIRD VERSION THEN COUNTED, AND A COUNT IS NOT A PROPERTY OF
            // THE TAP. It said a partial cut reaches either kind twice, here
            // and again at the bus, so a wet path arrives at the square. That
            // is true only when the destination bus is cut as well, and the
            // ordinary reverb send is the case where it is not: a bus the solo
            // is keeping audible sits at unity, so the cut is met once with
            // this setting on and not at all with it off. SoloGraphTest prints
            // exactly that, in the test written to catch the second version.
            //
            // So these branches say what happens AT THIS STRIP, which is all
            // this control decides and is true in every configuration, and
            // leave the bus's own state to the bus. Three wrong versions of
            // one sentence, each of them a true statement about a case,
            // attached to a control that is in every case.
            sendTap[k]->setTooltip (
                juce::String ("This send is taken ") + SendTap::displayName (tap)
                + ". Post fader follows the fader and the pan, which is what a reverb that "
                  "belongs to the part wants. Pre fader is taken after this insert's effects "
                  "and before the fader and the pan, so its level stays where you put it "
                  "however the fader afterwards moves."
                + (engine.getMuteAffectsPreFaderSends()
                     ? " A mute silences either kind, and so does soloing something else: a "
                       "partial solo cut set in Preferences is applied to both kinds here at "
                       "the strip, and each send then meets whatever cut its destination bus "
                       "has of its own. That is the project setting on a strip's own menu, and "
                       "it is on."
                     : " A mute, or soloing something else, silences a post fader send and "
                       "applies nothing at all to a pre fader one, which therefore feeds its "
                       "bus at the level you put it at and meets only whatever cut that bus has "
                       "of its own, so this strip can still be heard through it. That is the "
                       "project setting on a strip's own menu, and it is off."));

            sendTap[k]->setEnabled (valid);

            // THE PAN, and the link that decides whether the slider is the
            // send's own position or a readout of the strip's.
            //
            // While the send follows the strip the slider shows the strip's
            // position rather than the send's, which is what a one way follow
            // looks like from outside and is why it is disabled rather than
            // merely recoloured. The send's own position is still in the
            // project all the while, so unlinking brings it back rather than
            // starting from centre: see SendPan.h, where that is recorded as a
            // decision taken the other way from Ardour.
            const auto sendPanControl = engine.getSendPan (selected, k);
            const bool follows = SendPan::followsStrip (sendPanControl);

            sendPan[k]->setValue (follows ? (double) ctl.pan.load() : sendPanControl.position,
                                  juce::dontSendNotification);

            // Enabled on the same test as everything else in the row, and then
            // on the link as well. A pre fader send is the case worth knowing
            // about: following the strip there means no pan at all rather than
            // the strip's, because a pre fader send is taken before the pan and
            // always has been, so the slider shows the strip's position and the
            // send is carrying none of it. The tooltip says so rather than
            // leaving somebody to work it out from a greyed control.
            sendPanLink[k]->setEnabled (valid);
            sendPanLink[k]->setToggleState (follows, juce::dontSendNotification);
            sendPanLink[k]->setButtonText (follows ? "link" : "own");
            sendPan[k]->setEnabled (valid && ! follows);

            sendPanLink[k]->setTooltip (
                follows
                  ? (SendTap::carriesPan (tap)
                       ? juce::String ("This send follows the strip's pan, which is what it has "
                                       "always done and what Ardour and Cubase ship. The slider "
                                       "beside it is showing the strip's position. Switch to own "
                                       "to place the send somewhere else, which is how a reverb "
                                       "comes off a hard panned part without arriving hard "
                                       "panned.")
                       : juce::String ("This send follows the strip, and at the pre fader tap that "
                                       "means it carries no pan at all: a pre fader send is taken "
                                       "before the pan. The slider is showing the strip's position, "
                                       "which this send is not using. Switch to own to place it."))
                  : juce::String ("This send has its own position, independent of the strip's pan. "
                                  "Switch back to link and it follows the strip again; the position "
                                  "you set here is kept and comes back when you switch to own."));

            sendPan[k]->setTooltip (
                "Where this send sits in the stereo field. Type a figure, or double click for "
                "centre. Balance or panner, and the law, are the strip's own: a send is a copy "
                "of the same source, so what that source is cannot differ between them.");

            // The switch. Enabled on the same test as the rest of the row, and
            // its own state read from the engine rather than from the button,
            // which is the discipline the link button next to it states: the
            // button toggles itself on click and this sets it from the engine,
            // and taking the button's word for it would be two opinions about
            // one bool.
            //
            // The level slider is deliberately LEFT ENABLED while a send is
            // off, which is the opposite of what the link does to the pan
            // beside it, and the difference is what each control means. A
            // linked pan slider is showing somebody else's figure, so it has
            // nothing to set; a switched off send's level is still its own
            // level, and setting it up before switching it in is how a send
            // gets used.
            const bool sending = engine.isSendEnabled (selected, k);

            sendOn[k]->setEnabled (valid);
            sendOn[k]->setToggleState (sending, juce::dontSendNotification);
            sendOn[k]->setButtonText (sending ? "on" : "off");

            sendOn[k]->setTooltip (
                sending
                  ? juce::String ("This send is delivering. Switch it off to stop it without "
                                  "losing the amount, the tap or the position: the level stays "
                                  "exactly where it is and the send fades out rather than "
                                  "cutting.")
                  : juce::String ("This send is switched off and delivering silence. The amount "
                                  "beside it is still this send's own and can be set while it is "
                                  "off. Switching it back on fades it in at that amount."));
        }

        sendsTitle.setText (selected == 0 ? "sends   (the master has nowhere to send to)"
                                          : "sends",
                            juce::dontSendNotification);

        // The offset, read from the engine rather than left at whatever the
        // last strip was showing. Every control in this rack is refreshed from
        // the engine when the selection changes and this is no different, but
        // it is worth a line of its own because the failure is quiet: a panel
        // still showing the previous strip's figure invites somebody to drag
        // the slider, which would then write that figure onto a strip that
        // never had it.
        //
        // dontSendNotification, so that showing a figure is not a change to
        // it. Without that, selecting a strip would write its own offset back
        // through the engine and mark the project edited for nothing, which is
        // the fault the rest of this function avoids the same way.
        offset.setValue (engine.getInsertTimeOffsetMs (selected), juce::dontSendNotification);
    }

    void toggleSendTap (int k)
    {
        if (! juce::isPositiveAndBelow (k, kNumSends))
            return;

        const auto now = engine.getSendTap (selected, k);

        engine.setSendTap (selected, k,
                           now == SendTap::Tap::preFader ? SendTap::Tap::postFader
                                                         : SendTap::Tap::preFader);
        refreshSends();

        if (onEdited)
            onEdited();
    }

    void toggleSendEnabled (int k)
    {
        if (! juce::isPositiveAndBelow (k, kNumSends))
            return;

        // Read back from the engine rather than taken from the button's own
        // toggle state, which is the discipline toggleSendPanLink states next
        // door and for the same reason: the button has already toggled itself
        // by the time this runs, and refreshSends sets it from the engine, so
        // taking the button's word for it would be two opinions about one bool.
        engine.setSendEnabled (selected, k, ! engine.isSendEnabled (selected, k));
        refreshSends();

        if (onEdited)
            onEdited();
    }

    void pushSend (int k)
    {
        const int id = sendDest[k]->getSelectedId();
        const int to = id > 1 ? id - 1 : 0;

        engine.setSend (selected, k, to,
                        (float) SendLevel::positionToGain (sendAmount[k]->getValue()));

        // Both controls, not just the amount. Wiring a destination is what
        // brings a send into existence, and it is also the moment somebody
        // would reach for the tap: updating only the amount left the tap button
        // greyed out on a send that was already audible, with no way out but
        // selecting another strip and coming back. The reverse was live too, a
        // tap button still clickable on a send just pointed at nothing.
        //
        // The two enablements rather than refreshSends, because nothing else
        // about the row can have changed: this function is what changed it.
        // Not for any reentrancy reason, which an earlier version of this
        // comment claimed and which is not true of JUCE 9: ComboBox::sendChange
        // goes through triggerAsyncUpdate, so onChange runs off the message
        // queue rather than inside setSelectedId, and refreshSends passes
        // dontSendNotification to both calls anyway.
        //
        // The same test refreshSends makes, rather than a shorter one that
        // happens to agree because the list only ever offers legal
        // destinations: two opinions about what a valid send is would be one
        // more thing to keep in step.
        const bool valid = to > selected && to < kNumInserts;

        sendAmount[k]->setEnabled (valid);
        sendTap[k]->setEnabled (valid);

        // And the pan row, for exactly the reason the tap is here: wiring a
        // destination is the moment somebody reaches for where the send sits,
        // and leaving these greyed out on an audible send would be the same
        // fault that one was.
        sendPanLink[k]->setEnabled (valid);
        sendPan[k]->setEnabled (valid && ! SendPan::followsStrip (engine.getSendPan (selected, k)));

        // And the switch, for the same reason again. A send wired to a bus with
        // its switch greyed out is the one control somebody reaches for first.
        sendOn[k]->setEnabled (valid);

        if (onEdited)
            onEdited();
    }

    void pushSendPan (int k)
    {
        engine.setSendPan (selected, k, (float) sendPan[k]->getValue());

        if (onEdited)
            onEdited();
    }

    void toggleSendPanLink (int k)
    {
        // Read back rather than taken from the button's own toggle state, so
        // that what is stored is what the engine has: the button toggles itself
        // on click and refreshSends sets it from the engine, and taking the
        // button's word for it would be two opinions about one bool.
        const bool follows = SendPan::followsStrip (engine.getSendPan (selected, k));

        engine.setSendPanOwn (selected, k, follows);

        // The whole row, because unlinking changes what the slider is showing
        // as well as whether it can be moved: linked it reads the strip's
        // position, unlinked it reads the send's own, and the two are different
        // numbers.
        refreshSends();

        if (onEdited)
            onEdited();
    }

    /** What the engine has moved from a controller since the last tick.

        `edited()` as well as `refresh()`, because a fader moved by hardware
        is a change to the mix exactly as a fader moved by hand is, and a
        project that closed without being told would lose it. */
    void timerCallback() override
    {
        const int moved = engine.remoteMoveCount();

        if (moved == remoteSeen)
            return;

        remoteSeen = moved;
        refresh();
        edited();
    }

    int remoteSeen = 0;

    void updateMeters()
    {
        master->repaintMeter();
        for (auto* s : strips)
            s->repaintMeter();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);

        auto rack = r.removeFromRight (juce::jlimit (240, 320, r.getWidth() / 4));
        r.removeFromRight (10);
        rackArea = rack;

        rack.reduce (12, 12);
        {
            // The title strip, shared. 58 is enough for "Chain" at this font
            // and leaves the narrowest rack 146 for the insert's name, which
            // is already elided at that width for the reason the slot row's
            // own note gives.
            auto titleRow = rack.removeFromTop (24);
            chainButton.setBounds (titleRow.removeFromRight (58).reduced (0, 2));
            titleRow.removeFromRight (6);
            rackTitle.setBounds (titleRow);
        }
        rack.removeFromTop (8);
        for (int k = 0; k < kNumFxSlots; ++k)
        {
            auto row = rack.removeFromTop (30);
            powers[k]->setBounds (row.removeFromRight (34).reduced (1, 2));
            row.removeFromRight (4);

            // The mix takes 62 of the row: 26 of knob and 36 of figure. The
            // rack is 240 to 320 wide and loses 24 to its own inset, so the
            // narrowest row is 216, which leaves 112 for the effect's name
            // after the bypass button and the two gaps. That is the same trade
            // the send row's note below sets out and it is made for the same
            // reason: a name is already elided at this width, while a figure
            // that can be read and typed is exact at any width.
            mixes[k]->setBounds (row.removeFromRight (62));
            row.removeFromRight (4);

            slots[k]->setBounds (row);
            rack.removeFromTop (5);
        }
        rack.removeFromTop (10);

        // The timing row above the sends, because it is a property of the strip
        // itself rather than of anything it feeds, and because a send's own row
        // is the one in this rack that is short of width.
        timingTitle.setBounds (rack.removeFromTop (18));
        rack.removeFromTop (2);
        offset.setBounds (rack.removeFromTop (22));
        rack.removeFromTop (10);

        sendsTitle.setBounds (rack.removeFromTop (18));
        rack.removeFromTop (2);
        for (int k = 0; k < kNumSends; ++k)
        {
            // The row's budget, which is tight and is worth writing down
            // because the readout had to come out of it. The rack is 240 to 320
            // wide and loses 24 to its own inset, so this row has 216 at its
            // narrowest. The destination and the tap each gave up 14 and 4
            // pixels, and the rest of the readout comes out of the slider's
            // track: 216 leaves 60 for the level, which is a 42 pixel readout
            // and 18 of track, and a mixer at any ordinary width leaves 70 or
            // more of track.
            //
            // That trade is deliberate. The track was already only 42 pixels
            // here at the narrowest, which is useless for setting a level by
            // dragging whatever law is under it, while a figure that can be
            // read and typed is exact at any width. The track is the part that
            // gives way.
            //
            // What "ordinary width" means, since an audit asked: the track is
            // the rack's width less 222, and the rack is a quarter of the
            // window clamped to 240 .. 320, so 70 pixels of track wants a rack
            // of 292 and therefore a window of about 1190. Between roughly
            // 1000 and 1190 the track is 30 to 69 pixels, and the readout is
            // the whole of how a level is set down there.
            auto row = rack.removeFromTop (26);
            sendDest[k]->setBounds (row.removeFromLeft (104).reduced (0, 2));
            row.removeFromLeft (6);
            sendTap[k]->setBounds (row.removeFromRight (40).reduced (0, 3));
            row.removeFromRight (6);
            sendAmount[k]->setBounds (row);
            rack.removeFromTop (2);

            // The pan on a row of its own under the level, rather than squeezed
            // into the one above it. That row is already down to 30 pixels of
            // track at an ordinary window width and a third control in it would
            // leave nothing draggable at all; the readout is what makes either
            // of them exact at any width, and two readouts do not fit on one
            // line next to a destination list.
            auto panRow = rack.removeFromTop (22);

            // The switch goes in the blank under the destination list rather
            // than in the row above, and that is a decision about the one
            // control in this rack that is already short of room. The top row
            // is the destination, the amount and the tap, and the comment above
            // works out that its track is 30 pixels at an ordinary window
            // width: a fourth control there would take another 46 and leave
            // nothing draggable at all. This space was empty, so the pan
            // slider's geometry does not move by a pixel.
            sendOn[k]->setBounds (panRow.removeFromLeft (44).reduced (0, 2));
            panRow.removeFromLeft (66);                   // under the amount, clear of the list
            sendPanLink[k]->setBounds (panRow.removeFromRight (40).reduced (0, 2));
            panRow.removeFromRight (6);
            sendPan[k]->setBounds (panRow);
            rack.removeFromTop (6);
        }

        rack.removeFromTop (8);
        routing.setBounds (rack);

        // The master column is wider than an insert's by the control room under
        // it, which needs two buttons side by side. The master is the one
        // strip that can afford it: there is one of it, and it is the only one
        // with something underneath.
        masterArea = r.removeFromLeft (masterW + 16);
        {
            auto column = masterArea.withTrimmedRight (16);
            controlRoom->setBounds (column.removeFromBottom (controlRoomH));
            column.removeFromBottom (6);
            master->setBounds (column);
        }
        r.removeFromLeft (6);

        // Between the master and the strips, because a VCA belongs with the
        // things that control other strips rather than with the strips.
        vcaPanel->setBounds (r.removeFromLeft (vcaW));
        r.removeFromLeft (6);

        viewport.setBounds (r);
        const int usable  = r.getWidth() - viewport.getScrollBarThickness() - 4;
        const int columns = std::max (2, (usable + gap) / (stripW + gap));
        const int rows    = ((kNumInserts - 1) + columns - 1) / columns;
        grid.setSize (usable, std::max (r.getHeight(), rows * (stripH + gap) - gap));

        for (int i = 0; i < strips.size(); ++i)
            strips[i]->setBounds ((i % columns) * (stripW + gap), (i / columns) * (stripH + gap), stripW, stripH);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Ahp::panel);
        g.setColour (Ahp::panel2);
        g.fillRoundedRectangle (rackArea.toFloat(), 4.0f);
        g.setColour (Ahp::line);
        g.drawRoundedRectangle (rackArea.toFloat().reduced (0.5f), 4.0f, 1.0f);
        g.fillRect (masterArea.getRight(), masterArea.getY(), 1, masterArea.getHeight());
    }

private:
    /** A send's level control: a position on the fader's travel, shown and
        typed in decibels.

        Only the text conversion is here. The law, the ceiling, the default and
        the two edges of the readout are in `SendLevel.h`, where they can be
        tested without JUCE, which is where a reader should go for why a level
        that rounds to zero prints `0.0` rather than `-0.0`, and for the one
        figure the readout prints that does not come back, which is `-90.0` at
        the very bottom of the continuous travel and not `-inf`. `-inf` round
        trips exactly. An audit found this sentence saying the opposite, which
        would have sent the next reader to fix a parser that is right.
    */
    struct SendLevelSlider  : public juce::Slider
    {
        SendLevelSlider()
            : juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight)
        {
        }

        juce::String getTextFromValue (double value) override
        {
            return juce::String (SendLevel::formatPosition (value));
        }

        double getValueFromText (const juce::String& text) override
        {
            // Anything that is not a figure leaves the control where it was,
            // which is what a mistyped entry has to do: there is no way for a
            // JUCE slider to refuse an edit, so the current value is how this
            // says no. Returning something else would set a send to a number
            // nobody asked for, and it had a perfectly good one already.
            if (const auto position = SendLevel::parsePosition (text.toStdString()))
                return *position;

            return getValue();
        }
    };

    //==========================================================================
    // The three controls that could not be read or typed into before this, and
    // the one printer they now share with the send above. Only the text
    // conversion is here. Everything about what the text means is in
    // `ControlText.h`, where it can be tested without JUCE: the pan
    // convention and the references that disagree about it, the negative zero
    // guard, the clamp, and which parts of all of it are this studio's choice
    // rather than a citation.
    //
    // All three answer a mistyped entry the same way the send does, by
    // returning the value the control already had. There is no way for a JUCE
    // slider to refuse an edit, so the current value is how these say no:
    // anything else sets a control to a figure nobody asked for, and it had a
    // perfectly good one already.

    /** The height every one of these readouts gets, which is not a free
        choice. JUCE's `Label` carries a 15 point font by default
        (`juce_Label.h:360`) and nothing in the slider or in
        `LookAndFeel_V2::createSliderTextBox` resizes it, read at 9.0.3
        rather than remembered, so a box shorter than this clips the digits
        rather than shrinking them. An audit on this file has already measured
        one smear, a 12 pixel font in 13 pixels of text, and chose legibility
        over compactness. This is the same trade and the strip is taller by
        it. */
    static constexpr int readoutH = 18;

    /** And the width, which is the send's 42 rather than 40. The longest
        string any of these prints is five glyphs, `-90.0` on the fader and
        `+24.0` on the trim, and a `Label` spends 5 pixels of its own border on
        each side (`juce_Label.cpp`, read at 9.0.3), so 40 leaves 30 pixels for
        something that wants about 33 and `drawFittedText` condenses it. An
        audit flagged the width as the dimension nobody had checked, which was
        fair: only the height had an argument behind it. Two more pixels is
        what the send next to these already takes for the same content. */
    static constexpr int readoutW = 42;

    /** The readout colours, which are the send's, so that a figure under a
        fader and a figure beside a send are plainly the same kind of thing. */
    static void styleReadout (juce::Slider& slider)
    {
        slider.setColour (juce::Slider::textBoxTextColourId,       Ahp::bone);
        slider.setColour (juce::Slider::textBoxOutlineColourId,    Ahp::panel3);
        slider.setColour (juce::Slider::textBoxBackgroundColourId, Ahp::panel2);
        slider.setColour (juce::Slider::textBoxHighlightColourId,  Ahp::panel3);
    }

    /** The fader. Shares its law, its printer and its parser with a send, and
        the strip's own `paint` no longer draws a figure of its own. */
    struct LevelSlider  : public juce::Slider
    {
        juce::String getTextFromValue (double value) override
        {
            return juce::String (ControlText::formatLevel (value));
        }

        double getValueFromText (const juce::String& text) override
        {
            if (const auto position = ControlText::parseLevel (text.toStdString()))
                return *position;

            return getValue();
        }
    };

    /** The pan, which showed no figure anywhere at all before this: not on the
        knob and not in its tooltip, which named the mode and the law and never
        the position. */
    struct PanSlider  : public juce::Slider
    {
        juce::String getTextFromValue (double value) override
        {
            return juce::String (ControlText::formatPan (value));
        }

        double getValueFromText (const juce::String& text) override
        {
            if (const auto position = ControlText::parsePan (text.toStdString()))
                return *position;

            return getValue();
        }
    };

    /** The input trim, which printed its figure into its tooltip with a
        printer of its own. */
    struct TrimSlider  : public juce::Slider
    {
        juce::String getTextFromValue (double value) override
        {
            return juce::String (ControlText::formatTrimDb (value));
        }

        double getValueFromText (const juce::String& text) override
        {
            if (const auto db = ControlText::parseTrimDb (text.toStdString(), StripInput::trimRangeDb))
                return *db;

            return getValue();
        }
    };

    /** The time offset on one strip, which prints and parses in milliseconds
        and is always signed. ControlText.h carries both and the reasons. */
    struct OffsetSlider  : public juce::Slider
    {
        juce::String getTextFromValue (double value) override
        {
            return juce::String (ControlText::formatOffsetMs (value));
        }

        double getValueFromText (const juce::String& text) override
        {
            if (const auto ms = ControlText::parseOffsetMs (text.toStdString(), TrackOffset::limitMs))
                return *ms;

            return getValue();
        }
    };

    class Strip : public juce::Component
    {
    public:
        Strip (MixerComponent& o, int i) : owner (o), index (i)
        {
            auto& ctl = owner.engine.insert (index);

            fader.setSliderStyle (juce::Slider::LinearVertical);
            // Under the fader, where this strip has drawn a figure all along.
            // What is new is that it can be typed into, which is what lets two
            // strips be matched exactly rather than by eye, and that the figure
            // comes through the same printer as the send beside it.
            fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, readoutW, readoutH);
            styleReadout (fader);

            // No step, which is a change the readout forced and which an audit
            // caught this change not making. JUCE quantises a typed value
            // after the parser has returned it: `Slider::textChanged` snaps
            // what `getValueFromText` gave back and then reprints the snapped
            // figure. With the 0.001 step this fader carried while it had no
            // text box, 351 of the 1001 figures the readout can print came
            // back as a different figure, because the law is piecewise linear
            // in decibels and 0.001 of travel is 0.04 dB at the top of it and
            // 0.48 dB in the bottom segment: typing -72.0 showed -71.8, and
            // typing -89.9 showed -inf.
            //
            // That is the fault the send beside it already names ten lines
            // above, in the same words this project uses for it: a number that
            // is present, plausible and wrong. The step also rounded what the
            // readout displayed, so a position loaded from an older project or
            // written by automation was shown up to 0.24 dB away from the gain
            // actually in use. Dragging is pixel bound either way, so nothing
            // is lost by removing it.
            fader.setRange (FaderLaw::minPosition, FaderLaw::maxPosition, ControlText::levelStep);
            fader.setValue (ctl.volume.load(), juce::dontSendNotification);
            // Back to exactly unity, which is what Logic's option click and
            // Ardour's set_default_value both do. Deliberately not a snap or a
            // detent: neither of them has one on the fader, and a snap at
            // unity would make -0.3 dB unreachable. Ardour's only detents are
            // on the panner and two monitor section knobs.
            fader.setDoubleClickReturnValue (true, FaderLaw::unityPosition);
            fader.setColour (juce::Slider::trackColourId, Ahp::panel3);
            fader.setColour (juce::Slider::thumbColourId, Ahp::bone);
            fader.onValueChange = [this]
            {
                owner.engine.insert (index).volume.store ((float) fader.getValue());
                repaint();
                owner.edited();
            };

            pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            pan.setTextBoxStyle (juce::Slider::TextBoxBelow, false, readoutW, readoutH);
            styleReadout (pan);
            pan.setRange (-1.0, 1.0, ControlText::panStep);
            pan.setValue (ctl.pan.load(), juce::dontSendNotification);
            pan.setDoubleClickReturnValue (true, 0.0);
            pan.setColour (juce::Slider::rotarySliderFillColourId, Ahp::bone);
            pan.setColour (juce::Slider::rotarySliderOutlineColourId, Ahp::panel3);
            pan.onValueChange = [this]
            {
                owner.engine.insert (index).pan.store ((float) pan.getValue());

                // A send that is following this strip shows this position
                // rather than its own, so moving this has to move that: without
                // it the slider underneath went on showing where the pan used
                // to be, while its own tooltip said it was showing the strip's
                // position. It corrected itself on the next strip selection,
                // which is the shape of stale readout this project keeps
                // finding. No reentrancy to guard: refreshSends sets the send
                // sliders with dontSendNotification.
                if (index == owner.selected)
                    owner.refreshSends();

                owner.edited();
            };

            // THE WIDTH OF THE IMAGE, above the pan knob, which puts the
            // strip's controls in the order the signal meets them: the matrix
            // runs before the pan and StereoWidth.h argues why.
            //
            // On every strip including the master, which is where this control
            // differs from the input stage above it. A width on a master is
            // not placing a source, it is narrowing a summed image, and the
            // master is the one bus whose mono fold the control room can
            // actually show you.
            //
            // In per cent, which is what Ardour ("Width: 100%"), Live and
            // Studio One all display, and with a step of exactly one per cent,
            // which is what all three show. Step and readout agreeing is the
            // point rather than a coincidence: the fader beside it had a step
            // coarser than its own readout, and the figure it printed was then
            // up to a quarter of a decibel from the gain in use, which is this
            // project's "present, plausible and wrong" again.
            //
            // JUCE's own printer and parser, through a suffix, rather than a
            // pair in ControlText.h. Not an exception to the one printer rule
            // this corner of the mixer was taken apart to establish: an integer
            // per cent with a suffix is one printer, and there is no second
            // place that prints it. The pan and the trim needed their own
            // because what their figures mean is contested between studios and
            // because they each had a tooltip printing the same number twice.
            width.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            width.setTextBoxStyle (juce::Slider::TextBoxBelow, false, readoutW, readoutH);
            styleReadout (width);
            width.setRange (100.0 * StereoWidth::minimum, 100.0 * StereoWidth::maximum, 1.0);
            width.setTextValueSuffix (" %");
            width.setValue (100.0 * owner.engine.getInsertWidth (index), juce::dontSendNotification);

            // Back to exactly unchanged, where the matrix is the identity and
            // the strip pays nothing for the control at all. Same gesture as
            // the fader's return to unity and the trim's to 0 dB, and for the
            // same reason: the three of them are the three places on this strip
            // where exactly one is a meaningful number rather than a round one.
            width.setDoubleClickReturnValue (true, 100.0 * StereoWidth::unity);

            width.setColour (juce::Slider::rotarySliderFillColourId, Ahp::bone);
            width.setColour (juce::Slider::rotarySliderOutlineColourId, Ahp::panel3);
            width.onValueChange = [this]
            {
                // Through the engine rather than the atomic, so one function
                // owns the range and a NaN cannot reach the audio thread. See
                // AudioEngine::setInsertWidth.
                owner.engine.setInsertWidth (index, width.getValue() / 100.0);
                owner.edited();
            };

            // THE INPUT STAGE, and it is at the top of the strip because that
            // is where it is in the signal path: ahead of the effect rack, the
            // fader, the sends and the meter. StripInput.h has the sources.
            //
            // Only on an insert, never on the master. A trim there is a gain on
            // the whole mix, which is what the master fader already is, and a
            // polarity invert on the whole mix is inaudible on its own while
            // being exactly the kind of switch somebody leaves on and later
            // cannot find. The engine refuses it as well, so this is the half a
            // hand edited file cannot get past.
            if (index > 0)
            {
                trim.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                trim.setTextBoxStyle (juce::Slider::TextBoxBelow, false, readoutW, readoutH);
                styleReadout (trim);
                trim.setRange (-StripInput::trimRangeDb, StripInput::trimRangeDb, ControlText::trimStepDb);
                trim.setValue (owner.engine.getInsertTrimDb (index), juce::dontSendNotification);

                // Back to exactly 0 dB on a double click, which is where the
                // gain is exactly one and the stage costs nothing at all.
                //
                // Deliberately not a snap, and deliberately not the detent the
                // references have. Ardour's knob carries one and Neve's line
                // gain has a centre detent, but both are a dead zone a drag can
                // pass through, which is a slider behaviour of its own rather
                // than a range setting. The thing that is easy to write instead,
                // a snap to zero, would repeat a fault this file already names
                // at the fader: "a snap at unity would make -0.3 dB
                // unreachable". A trim is exactly where a third of a decibel is
                // the point, so the detent is left for a night that writes the
                // dead zone properly.
                trim.setDoubleClickReturnValue (true, 0.0);

                // Set once rather than refreshed, because it no longer carries
                // the figure. It used to, "because the knob has no text box",
                // and the knob has one now, so the figure is on screen rather
                // than one hover away. Saying it in both places would be two
                // printers again, which is what this corner of the mixer was
                // just taken apart to stop, and the tooltip's own
                // `juce::String (db, 1)` had no negative zero guard either.
                trim.setTooltip ("Input trim, in decibels. Type a figure or drag.\n"
                                 "A gain in front of everything else on this strip, before the "
                                 "effects, the fader and the sends, so it is what matches two "
                                 "recordings of one source in level and what feeds a plugin a "
                                 "sensible level. Double click for exactly 0 dB, where it costs "
                                 "nothing.\n"
                                 "What is already recorded is untouched: this is the mix, not the take.");

                trim.setColour (juce::Slider::rotarySliderFillColourId, Ahp::bone);
                trim.setColour (juce::Slider::rotarySliderOutlineColourId, Ahp::panel3);
                trim.onValueChange = [this]
                {
                    owner.engine.setInsertTrimDb (index, trim.getValue());
                    owner.edited();
                };

                // The symbol every console uses for polarity, from its code
                // point rather than as a literal so the file stays ASCII, which
                // is what the control room panel below already does.
                const juce::String phi = juce::String::charToString ((juce::juce_wchar) 0x00d8);

                // One button per channel, which is what Ardour does and what
                // Studio One does, and the only arrangement that can fix the
                // fault the control exists for: one microphone of a pair, or
                // one side of a stereo recording that was wired up wrong. A
                // single switch for the strip flips both halves together and
                // changes nothing about how they sit against each other.
                auto wireInvert = [this, phi] (juce::TextButton& b, int channel, const char* side)
                {
                    b.setButtonText (phi + juce::String (side));
                    b.setClickingTogglesState (false);
                    b.setTooltip (juce::String ("Invert the polarity of this strip's ")
                                  + (channel == 0 ? "left" : "right") + " channel.\n"
                                  "This is what fixes a blend that sounds thin: a mic and a DI on "
                                  "one guitar, or two mics on one cabinet, where the two paths "
                                  "disagree about which way is up and cancel each other. Flip it "
                                  "while you play and listen for the blend coming good, and check "
                                  "it against the mono fold under the master.\n"
                                  "It is a polarity invert and not a phase shift: one takes time, "
                                  "the other does not. Nothing here is delayed, and what is already "
                                  "recorded is untouched, so a take can be fixed again tomorrow.");
                    b.onClick = [this, channel]
                    {
                        owner.engine.setInsertPolarity (index, channel,
                                                        ! owner.engine.getInsertPolarity (index).inverted (channel));
                        refresh();
                        owner.edited();
                    };
                };

                wireInvert (invertLeft,  0, "L");
                wireInvert (invertRight, 1, "R");
            }

            mute.setClickingTogglesState (false);

            // It had none at all until an audit noticed that the only
            // setTooltip for this button in the whole file was the one in
            // refreshRemoteTooltips, so with nothing mapped the mute's
            // tooltip was the empty string and with something mapped it was
            // the MIDI line alone. Said here, where the other three say
            // theirs, so there is a base for that line to be appended to.
            mute.setTooltip (index > 0
                                 ? "Silence this strip. What it sends to goes quiet with it.\n"
                                   "A strip dimmed with an outline is being held down by "
                                   "somebody else's solo rather than by this button."
                                 : "Silence the whole mix. The master is what every strip is "
                                   "summed into, so this is everything at once.");

            mute.onClick = [this]
            {
                // Through the engine, because what this strip is multiplied by
                // depends on every other strip's solo and on the send matrix.
                owner.engine.setMute (index, ! owner.engine.isMuted (index));
                owner.refresh();
                owner.edited();
            };

            solo.setClickingTogglesState (false);

            if (index > 0)
            {
                solo.setTooltip ("Hear this strip on its own.\n"
                                 "Anything it sends to stays audible, so soloing a vocal keeps its "
                                 "reverb, and soloing a reverb keeps what feeds it.\n"
                                 "Alt click to solo only this one. Alt click a lit solo to clear "
                                 "every solo.\n"
                                 "Right click the strip for Solo isolate, which keeps a strip "
                                 "audible when something else is soloed.");
                solo.onClick = [this]
                {
                    // juce::Button does not filter on which mouse button, and
                    // the strip is a mouse listener on this one, so a right
                    // click would otherwise solo the strip and open the menu at
                    // the same time. The tooltip above sends people here to
                    // right click for Solo isolate, so this is on a path the
                    // feature advertises.
                    const auto mods = juce::ModifierKeys::getCurrentModifiers();

                    if (mods.isPopupMenu())
                        return;

                    // Logic's modifier for both of its solo gestures, and the
                    // preference and the modifier go through one function so
                    // the two cannot drift apart. See SoloGraph::gestureFor.
                    owner.engine.applySoloGesture (index, mods.isAltDown());

                    // Every strip, not this one: a solo here changes what is
                    // audible on all of them, and the whole point of the three
                    // state button is that the other strips can say so.
                    owner.refresh();
                    owner.edited();
                };
            }
            else
            {
                // On the master, the same slot is the indicator that says
                // something is soloed and the button that clears it. Ardour
                // has one, internally called "rude solo", and its tooltip is
                // the whole argument for it: "When active, something is
                // soloed. Click to de-solo everything". Leaving a solo up and
                // then wondering where the mix went is the commonest mistake
                // anybody makes with solo.
                solo.setTooltip ("Lights when something is soloed. Click to clear every solo.");
                solo.onClick = [this]
                {
                    owner.engine.clearAllSolos();
                    owner.refresh();
                    owner.edited();
                };
            }

            // The master has nothing to record: it is where every insert is
            // summed, so a live input there would run through the whole
            // master chain and pick up its lookahead.
            if (index > 0)
            {
                inputBox.setTextWhenNothingSelected ("in");
                inputBox.setTooltip ("Which input on your audio interface feeds this strip.\n"
                                     "One instrument in one socket is a mono input and is heard in "
                                     "the middle. Pairs are for something genuinely stereo.\n"
                                     "Picking an input arms the strip, so pressing record captures it.\n"
                                     "Right click the strip for Map inputs from here, which gives every "
                                     "input on the interface its own strip in one go.");
                inputBox.onChange = [this]
                {
                    const int id = inputBox.getSelectedId();

                    if (id <= 0)
                        return;

                    const auto assignment = InputSource::assignmentFromStored (id - 1);
                    owner.engine.setInsertInput (index, assignment);

                    // Image-Line's manual: "Selecting an input will auto-arm
                    // the track for recording." Wiring a socket to a strip
                    // and then not recording it is almost never what somebody
                    // meant, and the alternative is a take that silently did
                    // not happen.
                    owner.engine.setInsertArmed (index, assignment.assigned);

                    refresh();
                    owner.edited();
                };

                arm.setClickingTogglesState (false);
                arm.setTooltip ("Record this strip's input when the record button is pressed.\n"
                                "Any number of strips can be armed at once, which is how several "
                                "players are recorded at the same time.");
                arm.onClick = [this]
                {
                    // The same guard as the solo button's and the override's,
                    // and this one was already missing before either of them
                    // was written. Fixed here rather than left, because the
                    // lesson recorded at the control room's guard is that this
                    // hazard gets fixed one control at a time and the one
                    // nobody looked at is the one that keeps it. A right click
                    // on this button armed or disarmed the strip and opened
                    // the menu together, which is a take that silently did not
                    // happen or one that silently did.
                    if (juce::ModifierKeys::getCurrentModifiers().isPopupMenu())
                        return;

                    owner.engine.setInsertArmed (index, ! owner.engine.isInsertArmed (index));
                    refresh();
                    owner.edited();
                };

                monitorOverride.setClickingTogglesState (false);
                monitorOverride.onClick = [this]
                {
                    // juce::Button does not filter on which mouse button and
                    // the strip is a mouse listener on this one, so without
                    // this a right click would cycle the override and open the
                    // menu at the same time. On this control that is worse
                    // than on the solo button next door, which carries the
                    // same guard: from automatic, one right click advances to
                    // always, which opens a live input, takes the insert out
                    // of delay compensation, and then shows a menu with
                    // "Always monitor this input" already ticked, so the state
                    // looks like it was asked for. Escape leaves the
                    // microphone open.
                    //
                    // And the tooltip below sends people here to right click,
                    // so it is a path this feature advertises rather than an
                    // unlikely one. An audit found it, which is the second
                    // time on this strip: the note on the control room's own
                    // guard records the first, where "the hazard was known and
                    // the guard written one control too narrowly".
                    if (juce::ModifierKeys::getCurrentModifiers().isPopupMenu())
                        return;

                    // Cycles in declaration order, which is menu order:
                    // automatic, always, never, and round. Through overrideAt
                    // rather than by casting the integer, so the one place that
                    // knows what the numbers mean stays the one place that
                    // knows: a cast here would make the enum's own values
                    // load-bearing, which is the fault this project keeps
                    // meeting at indices into lists.
                    const auto current = owner.engine.getInsertMonitorOverride (index);
                    const int next = (MonitorRule::overrideToStored (current) + 1)
                                         % MonitorRule::numOverrides;

                    owner.engine.setInsertMonitorOverride (index, MonitorRule::overrideAt (next));
                    refresh();
                    owner.edited();
                };

                for (auto* c : { static_cast<juce::Component*> (&inputBox),
                                 static_cast<juce::Component*> (&arm),
                                 static_cast<juce::Component*> (&monitorOverride),
                                 static_cast<juce::Component*> (&trim),
                                 static_cast<juce::Component*> (&invertLeft),
                                 static_cast<juce::Component*> (&invertRight) })
                {
                    c->setWantsKeyboardFocus (false);
                    c->setMouseClickGrabsKeyboardFocus (false);
                    c->addMouseListener (this, false);
                    addAndMakeVisible (c);
                }
            }

            for (auto* c : { static_cast<juce::Component*> (&fader), static_cast<juce::Component*> (&pan),
                             static_cast<juce::Component*> (&width),
                             static_cast<juce::Component*> (&mute), static_cast<juce::Component*> (&solo) })
            {
                c->setWantsKeyboardFocus (false);
                c->setMouseClickGrabsKeyboardFocus (false);
                c->addMouseListener (this, false);
                addAndMakeVisible (c);
            }
            refresh();
        }


        // On the fader, because the meter beside it is ten pixels wide and has
        // nowhere to put three characters, and because the fader is the thing
        // the reading may or may not have been through. A meter reading
        // somewhere other than where its control says is a meter somebody
        // stops trusting, so the strip says where it reads rather than leaving
        // it to be worked out.
        //
        // Both positions are named when they differ: the one in use and the
        // one chosen. Saying only the live one would look like the choice had
        // been forgotten, and saying only the choice is the thing that makes a
        // meter untrustworthy in the first place.
        /** Says on each control which controller is driving it, and which
            control is waiting for one.

            This is the whole of what the interface shows about a mapping, and
            it is thin on purpose rather than by accident: the studio's own
            status line is where an armed learn belongs as well, and reaching
            it is not this change's to make. So the assignment is on the
            control it belongs to, where somebody looking for it will hover,
            and the menu that made it says the same thing. Whoever adds the
            status line: `pendingRemoteLearn` is the figure to read and it is
            already published.

            Written as "take the tooltip back to the marker, then append"
            rather than as "append", because these four tooltips are not all
            built in the same place. The fader's and the pan's are rebuilt by
            `refresh` a few lines above this call, and the mute's and the
            solo's are set once in the constructor, so a plain append would
            stack a line onto the two static ones at every tick of the
            mixer's timer until the tooltip was a wall. The marker is what
            makes one function right for both kinds without caring which is
            which. */
        void refreshRemoteTooltips()
        {
            static constexpr const char* marker = "\n\nMIDI: ";

            const int waiting = owner.engine.pendingRemoteLearn();

            const auto describe = [&] (MidiRemote::Target target, const juce::String& tip)
            {
                const auto base = tip.upToFirstOccurrenceOf (marker, false, false);

                if (! MidiRemote::isValidTarget (target, index, kNumInserts))
                    return base;

                if (waiting == index * MidiRemote::numTargets + (int) target)
                    return base + marker + "waiting for a controller. Move a knob on your "
                                           "keyboard or surface to bind it, or right click the "
                                           "strip to stop waiting.";

                int channel = 0, controller = 0;

                if (owner.engine.remoteMappingFor (target, index, channel, controller))
                    return base + marker + describeRemoteController (channel, controller)
                                + ". Right click the strip to change it.";

                return base;
            };

            fader.setTooltip (describe (MidiRemote::Target::fader, fader.getTooltip()));
            pan.setTooltip (describe (MidiRemote::Target::pan, pan.getTooltip()));
            mute.setTooltip (describe (MidiRemote::Target::mute, mute.getTooltip()));
            solo.setTooltip (describe (MidiRemote::Target::solo, solo.getTooltip()));
        }

        void refreshMeterTooltip()
        {
            const auto chosen = owner.engine.getInsertMeterPoint (index);
            const auto live   = owner.engine.getInsertMeterPointInUse (index);

            shownMeterPoint = live;

            fader.setTooltip (
                juce::String ("The meter beside this fader reads the ")
                    + MeterTap::displayName (live)
                    + (live == chosen
                           ? juce::String (".")
                           : ", because this strip is recording or armed to: a meter on a "
                             "strip being captured shows what is going to the file. Set to "
                             "the " + juce::String (MeterTap::displayName (chosen)) + ".")
                    // Only off the master, because only off the master is it
                    // true. Insert 0 has one position and setInsertMeterPoint
                    // refuses it, so offering the menu there would be a
                    // control that does nothing. See MeterTap::resolve.
                    + (index > 0 ? juce::String (" Right click the strip to change it.")
                                 : juce::String (" The master has only this position: it is what"
                                                 " every strip is summed into, so there is no"
                                                 " input on it to read."))
                    // "Held for three seconds", and not "the loudest level of
                    // the last three seconds", which is what this said until a
                    // second audit read it against the code. The marker holds
                    // for three seconds FROM THE LAST NEW MAXIMUM and then
                    // snaps to the bar and tracks it down: it is not a rolling
                    // window. The two part company the moment the hold expires.
                    // After a single transient at -6 dBFS the rolling reading
                    // would be silence by 3.1 seconds while the marker reads
                    // about -47, so the wording over-read by 47 dB about the
                    // one thing it names. User facing text that says more than
                    // the code is the same fault as a comment that does, and
                    // worse, because the user cannot read the code to check it.
                    + "\n\nThe line across the meter is the loudest level the signal reached, "
                      "held for three seconds. The red mark at the top means the signal went "
                      "over full scale, and it stays lit until you clear it. Click the meter "
                      "to clear this strip, alt click to clear every strip."
                    + "\n\nNothing has clipped when that mark lights: this mixer works in "
                      "floating point and has the headroom. It means the signal will clip if "
                      "it reaches your interface or a 16 or 24 bit export at this level.");
        }

        void refresh()
        {
            auto& ctl = owner.engine.insert (index);
            fader.setValue (ctl.volume.load(), juce::dontSendNotification);
            pan.setValue (ctl.pan.load(), juce::dontSendNotification);
            width.setValue (100.0 * owner.engine.getInsertWidth (index), juce::dontSendNotification);

            if (index > 0)
            {
                trim.setValue (owner.engine.getInsertTrimDb (index), juce::dontSendNotification);

                // Read off the engine rather than off the button, so a project
                // that was just loaded shows what it loaded rather than what
                // was last clicked.
                const auto polarity = owner.engine.getInsertPolarity (index);

                for (int c = 0; c < StripInput::numChannels; ++c)
                {
                    auto& b = c == 0 ? invertLeft : invertRight;
                    const bool on = polarity.inverted (c);

                    b.setToggleState (on, juce::dontSendNotification);
                    b.setColour (juce::TextButton::textColourOnId,  Ahp::rec);
                    b.setColour (juce::TextButton::textColourOffId, Ahp::muted);
                }
            }

            // A pan control and a balance control do different things to the
            // level, and a strip set the wrong way is silent about it, so the
            // knob says which it is: a brighter ring in pan mode, and the
            // tooltip names the mode and the law it is running under.
            const auto mode = ctl.panMode.load();

            pan.setColour (juce::Slider::rotarySliderOutlineColourId,
                           mode == PanLaw::Mode::pan ? Ahp::muted : Ahp::panel3);

            pan.setTooltip (juce::String (PanLaw::name (mode))
                                + (mode == PanLaw::Mode::pan
                                       ? ", law " + juce::String (PanLaw::name (owner.engine.getPanLaw()))
                                       : juce::String())
                                + ". Right click the strip to change it.\n"
                                // What a typed figure means, said here because
                                // the references disagree about it and a reader
                                // arriving from another studio will have been
                                // taught one of the other answers. `ControlText.h`
                                // has the conflict and the sources; this is the
                                // one sentence a user needs.
                                  "The figure reads C at centre and L or R and the "
                                  "per cent off centre either side. Type L50, 50L, "
                                  "or -50 for half left, and 50 or R50 for half "
                                  "right.");

            // THE WIDTH IS LIVE ON EVERY STRIP, including one whose pan is set
            // to a mono panner. An earlier version disabled it there and the
            // argument for that was persuasive, which is why it is kept: a mono
            // source is the same signal in both halves of the buffer, so its
            // difference signal is identically zero and the matrix returns the
            // input bit for bit at every setting, so the control would do
            // nothing, and a knob that does nothing is the thing this project
            // likes least.
            //
            // Every word of that is true of a mono SOURCE and none of it is
            // true of this STRIP. **There are no mono channels here**: every
            // insert buffer is stereo, the pan mode is a declaration by the
            // user about what is feeding the strip, and nothing anywhere folds
            // a pan mode insert's buffer to mono. So a stereo chorus, reverb or
            // doubler in that strip's own rack, which is the ordinary way a
            // mono guitar DI becomes stereo, puts a real difference signal on
            // an insert the control had been switched off on. Disabled, the
            // knob goes on applying whatever it was last left at with nobody
            // able to reach it: a dead knob that is doing something, which is
            // strictly worse than the live knob that does nothing it was meant
            // to avoid. An audit found it, and found the tooltip asserting the
            // premise as though it were a property of the buffer.
            //
            // The references that disable it are not being departed from so
            // much as not reached. Ardour's mono to stereo panner has no width
            // parameter in it at all, Studio One's Binaural Pan prints "MONO
            // CHANNEL" and Cubase offers its panner only on channels with
            // stereo in and out, and all three of those are about a channel
            // that is mono the whole way through. This studio has none, so
            // there is nothing here for that rule to apply to.
            width.setTooltip ("Stereo width, in per cent. Type a figure or drag.\n"
                              "100 % is the recording as it is, 0 % folds it to mono, and above "
                              "100 % pushes the two sides further apart. Double click for exactly "
                              "100 %, where it does nothing at all.\n"
                              "This is the control for a mix that collapses when the control "
                              "room's mono button goes in. It fixes a stereo image made with pan "
                              "pots or a coincident pair; on a spaced pair, where the two "
                              "microphones disagree in time rather than in level, narrowing "
                              "trades the cancellation for a comb filter instead of curing it.\n"
                              "Above 100 % a leg can exceed full scale. The strip's own over "
                              "indicator shows that only while the strip is metering its output, "
                              "which is the default: a strip set to meter pre fader is reading "
                              "from in front of this control.");

            // On the fader, because the meter beside it is ten pixels wide and
            // has nowhere to put three characters, and because the fader is the
            // thing the reading may or may not have been through. A meter
            // reading somewhere other than where its control says is a meter
            // somebody stops trusting, so the strip says where it reads rather
            // than leaving it to be worked out.
            //
            // Both positions are named when they differ: the one in use and
            // the one chosen. Saying only the live one would look like the
            // choice had been forgotten, and saying only the choice is the
            // thing that makes a meter untrustworthy in the first place.
            // Including the master, which used to be left out of this, so the
            // one strip whose overs are the ones that reach the file was the
            // one strip with no explanation of the mark that says so. An audit
            // found it when the hold and the over were added to this text: the
            // gesture worked there all along, since mouseDown has no index
            // guard, and only the words were missing.
            refreshMeterTooltip();
            refreshRemoteTooltips();

            mute.setButtonText (ctl.mute.load() ? "muted" : "on");
            mute.setToggleState (! ctl.mute.load(), juce::dontSendNotification);

            // Three states, not two, which is Ardour's RouteUI::solo_active_state
            // and is not cosmetic: soloing a vocal lights nothing on the reverb
            // bus unless the bus can say it is soloed by propagation, and there
            // is then no way to tell why the reverb is still being heard.
            //
            // On the master the same button is the "something is soloed"
            // indicator, so it lights from the whole mixer rather than from
            // this strip.
            if (index > 0)
            {
                const bool selfSoloed = owner.engine.isSoloed (index);
                const bool byOthers   = owner.engine.isSoloedByOthers (index);
                const bool isolated   = owner.engine.isSoloIsolated (index);

                solo.setButtonText (isolated ? "iso" : "solo");
                solo.setToggleState (selfSoloed, juce::dontSendNotification);
                solo.setColour (juce::TextButton::textColourOnId, Ahp::rec);
                solo.setColour (juce::TextButton::textColourOffId,
                                byOthers ? Ahp::rec.withAlpha (0.55f)
                                         : (isolated ? Ahp::bone : Ahp::muted));
            }
            else
            {
                solo.setButtonText ("solo");
                solo.setToggleState (owner.engine.isAnySoloed(), juce::dontSendNotification);
                solo.setColour (juce::TextButton::textColourOnId, Ahp::rec);
                solo.setColour (juce::TextButton::textColourOffId, Ahp::muted.withAlpha (0.5f));
            }

            // Ardour draws the mute button outlined on a strip muted because
            // something else is soloed, with the preference that does it on by
            // default, and Logic flashes it instead. Same purpose either way:
            // a strip that has gone quiet has to be able to say why. The
            // outline is in paint(), which is the only place it can be: this
            // button's toggle state is inverted, true meaning not muted, so
            // setting its off colour from that state lights the wrong one of
            // the two. An audit found exactly that here.

            fxCount = 0;
            for (int k = 0; k < kNumFxSlots; ++k)
                if (owner.engine.getFx (index, k) != nullptr)
                    ++fxCount;

            if (index > 0)
            {
                const auto assignment = owner.engine.getInsertInput (index);
                const int  id = InputSource::assignmentToStored (assignment) + 1;

                if (inputBox.getSelectedId() != id)
                    inputBox.setSelectedId (inputBox.indexOfItemId (id) >= 0 ? id : 1,
                                            juce::dontSendNotification);

                const bool armed = owner.engine.isInsertArmed (index);
                arm.setButtonText (armed ? "rec" : "arm");
                arm.setToggleState (armed, juce::dontSendNotification);
                arm.setColour (juce::TextButton::textColourOffId,
                               assignment.assigned ? Ahp::bone : Ahp::muted);
                arm.setColour (juce::TextButton::textColourOnId, Ahp::rec);

                // The words and the behaviour both come out of MonitorRule.h,
                // so they cannot drift apart.
                const auto o = owner.engine.getInsertMonitorOverride (index);
                monitorOverride.setButtonText (MonitorRule::overrideShortName (o));

                // Lit only when this strip is overriding something, which is
                // Ardour's own distinction on these buttons: it draws an
                // explicit choice differently from the same state arrived at by
                // the rule, so somebody can see which of the two they are
                // looking at. A strip on automatic is the ordinary case and the
                // only one where the project wide setting is the answer, so it
                // is the one that does not light.
                const bool overriding = o != MonitorRule::Override::automatic;
                monitorOverride.setToggleState (overriding, juce::dontSendNotification);
                monitorOverride.setColour (juce::TextButton::textColourOffId,
                                           assignment.assigned ? Ahp::bone : Ahp::muted);
                //
                // Both overriding states are toggled on, so both take the
                // button's on fill, which is Ahp::bone: this look and feel
                // fills a toggled button with buttonOnColourId and nothing
                // here overrides it. So the text colour has to contrast with
                // bone, and the one that reads at all on it is the palette's
                // own answer, Ahp::black, which is what textColourOnId is set
                // to application wide.
                //
                // The first version of this wrote Ahp::bone for never, which
                // is bone on bone: a contrast ratio of exactly 1, so the word
                // was not dim, it was absent. An audit found it, and the
                // comment that stood here is why it got through. It reasoned
                // about the colour the border goes to when a button is
                // toggled and rejected Ahp::muted as "grey on grey", having
                // never looked at the fill, and the option it rejected is the
                // more legible of the two. Worth keeping the correction
                // visible, because of all the controls on this strip this is
                // the one that must be readable in exactly that state: the
                // argument for clearing it in "Reset this strip" below is that
                // a strip left on never is silent and somebody cannot see why,
                // and a blank button is the thing that would have told them.
                //
                // Red for always, because the palette's rule is red only for
                // what is live, and black for never, which is a deliberate
                // absence rather than an alert.
                monitorOverride.setColour (juce::TextButton::textColourOnId,
                                           o == MonitorRule::Override::always ? Ahp::rec : Ahp::black);

                // What this tooltip has to answer, and the first version of it
                // answered a different question. It said the support question
                // is "I set it to always and I still cannot hear myself" and
                // that the answer is the toolbar's monitoring control or the
                // project rule. An audit pointed out that those two are the
                // one pair of things that cannot be the cause under always,
                // since always outranks both by design. So the causes it names
                // now are the ones that really can silence a strip set to
                // always, in the order somebody should check them.
                //
                // The project rule is still printed, because it is the answer
                // to the other question this control generates, which is what
                // Automatic actually does on this strip, and that is genuinely
                // somewhere else.
                //
                // And it says plainly that always survives the toolbar's own
                // monitoring control, which is the behaviour every reference
                // that layers these two has and is the one somebody would
                // least expect. See the note in the pull request about the
                // toolbar end of that, which this cannot reach.
                monitorOverride.setTooltip (
                    juce::String ("Monitoring for this strip: ")
                        + MonitorRule::overrideName (o)
                        + ".\nClick to cycle, or right click the strip to choose."
                        + "\n\nAlways is heard whatever the transport, the arm, the project rule "
                          "and the toolbar's own monitoring control say, which is how you hear "
                          "yourself on a strip you have not armed. Use headphones: it stays open "
                          "even with monitoring switched off up there. Never is heard under "
                          "nothing at all, including while it is being recorded."
                        + "\n\nIf a strip set to Always is silent, it is not the monitoring "
                          "settings, which it overrides. Check that an input is selected above, "
                          "then the mute, the fader, whether something else is soloed, and the "
                          "monitor level."
                        + "\n\nThe project rule this strip follows on Automatic: "
                        + MonitorRule::name (owner.engine.getMonitorRule()) + "."

                        // The only place a strip says that its arrangement is
                        // being gated. Printed only when it is, because a line
                        // saying "the arrangement plays" on fifteen strips that
                        // were never touched is noise that hides the one strip
                        // where it does not. The strip has no room to draw this
                        // and the menu only shows it while it is open, so a
                        // take that stopped playing when the monitor opened
                        // would otherwise have nothing anywhere to explain it.
                        + (owner.engine.getInsertMonitorMedia (index) == MonitorRule::Media::silenced
                               ? juce::String ("\n\nThis strip's own clips are silenced whenever its "
                                               "input is heard, so a take on this strip stops playing "
                                               "when monitoring opens and comes back when it closes. "
                                               "Right click the strip to change it. A bounce is never "
                                               "gated this way.")
                               : juce::String()));
            }

            repaint();
        }

        /** Rebuilds the input menu from the device that is open now.

            Laid out the way Image-Line document FL Studio's, "an upper stereo
            list and lower mono list", because a musician should not have to
            learn a second set of rules for the same job. Nothing comes first,
            since most strips carry an instrument rather than a socket. */
        void refreshInputs (const juce::StringArray& channelNames)
        {
            if (index == 0)
                return;

            const int channels = channelNames.size();
            const auto wanted = owner.engine.getInsertInput (index);

            inputBox.clear (juce::dontSendNotification);
            inputBox.addItem ("No input", 1);

            const auto label = [&channelNames] (const InputSource::Choice& choice, int channels_)
            {
                const auto resolved = InputSource::resolve (choice, channels_);

                if (! resolved.valid)
                    return juce::String (InputSource::describe (choice));

                // The device's own names where it gives them, because "In 1"
                // is the first input the device hands over, which is the first
                // socket only while every channel is enabled.
                auto name = channelNames[resolved.left];

                if (! choice.stereo)
                    return name;

                return name + " + " + channelNames[resolved.right];
            };

            const auto all = InputSource::options (channels);

            if (channels >= 2)
            {
                inputBox.addSectionHeading ("Stereo");

                for (const auto& choice : all)
                    if (choice.stereo)
                        inputBox.addItem (label (choice, channels),
                                          InputSource::assignmentToStored ({ choice, true }) + 1);
            }

            if (channels >= 1)
            {
                inputBox.addSectionHeading ("Mono");

                for (const auto& choice : all)
                    if (! choice.stereo)
                        inputBox.addItem (label (choice, channels),
                                          InputSource::assignmentToStored ({ choice, true }) + 1);
            }

            // What was wired stays wired when the device still has it.
            const int wantedId = InputSource::assignmentToStored (wanted) + 1;
            const bool stillThere = inputBox.indexOfItemId (wantedId) >= 0;

            inputBox.setSelectedId (stillThere ? wantedId : 1, juce::dontSendNotification);

            // And when it does not, the engine is told as well, not just the
            // menu. Showing "No input" while the engine kept the old
            // assignment meant that swapping an eight input interface for a
            // two input one left a strip reading "No input", still armed, and
            // still recording: InputSource::resolve clamps, so it captured
            // input 2 under the name of insert 5.
            if (! stillThere && wanted.assigned)
            {
                owner.engine.setInsertInput (index, {});
                owner.engine.setInsertArmed (index, false);
            }
        }

        void repaintMeter()
        {
            // The live metering point moves without anything else on the strip
            // changing: arming it, pressing record and the transport rolling
            // all move it, and none of those refreshes a strip. So it is
            // checked here, on the one path that runs every frame, and the
            // tooltip is rebuilt only on the frames it has actually moved.
            //
            // An audit found the tooltip stale in exactly the moments it
            // exists for: under Rule::tapeMachine, arming a strip and pressing
            // play moved the live point and left the tooltip naming the old
            // one, which is worse than no tooltip at all.
            // No index guard here either, for the same reason as in refresh.
            // On the master this can never fire, because resolve pins insert 0
            // to the output position, so the master's text is built once in
            // refresh and then left alone, which is what it should be.
            if (owner.engine.getInsertMeterPointInUse (index) != shownMeterPoint)
                refreshMeterTooltip();

            repaint (meterArea.expanded (0, 1));
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (owner.onInteraction)
                owner.onInteraction();
            owner.selectInsert (index);

            if (e.mods.isPopupMenu())
            {
                showMenu();
                return;
            }

            // The rename first, which is ordering for a reader rather than
            // for the code: an audit checked the geometry and the two regions
            // do not touch. resized() puts the meter column below the name row,
            // the effect count, the pan knob and the solo and mute rows, so
            // meterArea starts around y=72 on the master and y=177 on a
            // channel strip, while the rename wants y < 22. An earlier version
            // of this comment said the name row's top right corner was also the
            // top of the meter column and built the ordering on that, which is
            // not true of this layout. The only thing the order actually
            // decides is that a double click inside the meter clears it twice,
            // which is harmless because clearing is idempotent.
            if (e.eventComponent == this && e.getNumberOfClicks() == 2 && e.y < 22)
            {
                rename();
                return;
            }

            // A CLICK ON THE METER CLEARS IT, which is the one gesture every
            // reference agrees on: Pro Tools says "Click anywhere on the
            // meter", and Ardour, Reaper, Logic and Bitwig all do the same.
            // Alt for every strip at once, which is Pro Tools' and Ardour's
            // modifier for it as well.
            //
            // It clears the held peak and the over together, because there is
            // one of them here and not Ardour's two: see
            // AudioEngine::clearInsertMeter for why its shorter clear is a
            // trap worth not copying.
            if (e.eventComponent == this && meterArea.contains (e.getPosition()))
            {
                if (e.mods.isAltDown())
                    owner.engine.clearAllInsertMeters();
                else
                    owner.engine.clearInsertMeter (index);

                // Not owner.edited(). Clearing a meter changes no project
                // state and must not mark the project dirty: a meter is an
                // observation, which is the same rule MeterTap.h states for
                // the metering point being saved but never undoable.
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (5, 6);
            r.removeFromTop (20);                                  // name
            r.removeFromTop (12);                                  // fx count

            if (index > 0)
            {
                inputBox.setBounds (r.removeFromTop (19));
                r.removeFromTop (2);
                arm.setBounds (r.removeFromTop (16));
                r.removeFromTop (2);

                // Directly under the arm because the two are read together:
                // whether this strip records, and whether the player hears
                // themselves through it. Every reference that has this control
                // puts it beside the record enable for the same reason, and in
                // Reaper it is literally on that button's own menu.
                monitorOverride.setBounds (r.removeFromTop (16));
                r.removeFromTop (3);

                // Above the pan knob, which puts the strip's controls in the
                // order the signal meets them.
                trim.setBounds (r.removeFromTop (26 + readoutH).withSizeKeepingCentre (readoutW + 2, 26 + readoutH));
                r.removeFromTop (2);

                // Side by side rather than stacked, which is the opposite of
                // what the mute and solo buttons do below, and for the reason
                // their own comment gives rather than against it: the audit
                // that stacked those measured a 12 pixel font smearing in 13
                // pixels of text. These carry two characters, so half a strip
                // is room enough, and left and right belong beside each other.
                auto polarityRow = r.removeFromTop (15);
                const int half = (polarityRow.getWidth() - 2) / 2;
                invertLeft .setBounds (polarityRow.removeFromLeft  (half));
                invertRight.setBounds (polarityRow.removeFromRight (half));
                r.removeFromTop (4);
            }

            // Wider than the knob, because the readout under it is `readoutW`
            // and the knob is drawn at the smaller of the two dimensions above
            // it, so the knob's bounds stay 30 across while the text gets the
            // room it needs. The strip is 56 pixels inside its margins, so
            // this is centred with 6 either side.
            // The width above the pan, in the order the signal meets them, and
            // laid out the same way for the same reason. The row is taken whether
            // or not the control is enabled, so every fader in the mixer has the
            // same travel: a strip set to a mono panner is not a strip with a
            // longer fader than the one beside it.
            width.setBounds (r.removeFromTop (30 + readoutH).withSizeKeepingCentre (readoutW + 2, 30 + readoutH));
            r.removeFromTop (4);

            pan.setBounds (r.removeFromTop (30 + readoutH).withSizeKeepingCentre (readoutW + 2, 30 + readoutH));
            r.removeFromTop (4);
            // Stacked rather than side by side, and the strip is taller by
            // the difference. A strip is 66 pixels wide and 56 after its
            // margins, so splitting that row in two leaves 27 pixels a button,
            // and JUCE's own button text indent is half the corner size at
            // each end: 13 pixels of text for a 12 pixel font, which is a
            // smear. An audit measured it. Full width each, one above the
            // other, keeps both words legible.
            solo.setBounds (r.removeFromBottom (18));
            r.removeFromBottom (2);
            mute.setBounds (r.removeFromBottom (18));
            // The fader owns the readout row now, rather than `paint` drawing
            // a figure into a row reserved for it, so the meter has to stop
            // above that row: a meter run down the side of a text box reads as
            // part of the box.
            meterArea = r.withTrimmedBottom (readoutH).removeFromRight (12).reduced (1, 2);
            fader.setBounds (r.withTrimmedRight (14));
        }

        void paint (juce::Graphics& g) override
        {
            const bool isSelected = owner.selected == index;
            const bool isMaster   = index == 0;
            auto& ctl = owner.engine.insert (index);
            auto r = getLocalBounds().toFloat();

            g.setColour (isMaster ? Ahp::panel3 : Ahp::panel2);
            g.fillRoundedRectangle (r, 4.0f);
            if (isSelected)
            {
                g.setColour (Ahp::bone.withAlpha (0.08f));
                g.fillRoundedRectangle (r, 4.0f);
            }
            g.setColour (isSelected ? Ahp::bone : Ahp::line);
            g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, isSelected ? 1.6f : 1.0f);

            g.setColour (ctl.mute.load() ? Ahp::muted : Ahp::bone);
            g.setFont (juce::FontOptions (11.5f, isMaster ? juce::Font::bold : juce::Font::plain));
            g.drawFittedText (ctl.name, getLocalBounds().reduced (4, 5).removeFromTop (18), juce::Justification::centred, 1);

            g.setColour (fxCount > 0 ? Ahp::bone.withAlpha (0.65f) : Ahp::muted.withAlpha (0.5f));
            g.setFont (juce::FontOptions (9.5f));
            g.drawText (fxCount > 0 ? juce::String (fxCount) + (fxCount == 1 ? " effect" : " effects") : juce::String ("no effects"),
                        getLocalBounds().reduced (4).withTop (23).withHeight (12), juce::Justification::centred);

            // No figure is drawn here any more. The fader's own text box
            // prints it, through `ControlText.h`, which is the whole point of
            // the change: what was drawn here had its own `%.1f` and its own
            // hand written `-inf`, so a fader a few hundredths under unity
            // printed `-0.0` where the send beside it printed `0.0`, and the
            // figure could be read and not set.

            // The outline Ardour draws on a strip that is quiet only because
            // something else is soloed, round the mute button, which is where
            // Ardour and Logic both put it.
            // An explicit mute wins the display, the way Ardour's
            // update_mute_display lets it: mutedByOthersSoloing is true on a
            // hand muted strip too, because it is about what the solo system
            // is doing and takes no account of mute, so without this a strip
            // the user muted would also be outlined and the outline would stop
            // meaning anything.
            if (owner.engine.isMutedByOthersSoloing (index) && ! owner.engine.isMuted (index))
            {
                g.setColour (Ahp::rec.withAlpha (0.55f));
                g.drawRoundedRectangle (mute.getBounds().toFloat().reduced (0.5f), 3.0f, 1.0f);
            }

            g.setColour (Ahp::black);
            g.fillRect (meterArea);

            // ONE NORMALISATION FOR THE BAR AND FOR THE HELD PEAK, which is
            // the only reason this is a lambda of its own. A second copy of
            // this expression would be a second chance for the marker to sit
            // somewhere other than where the bar's own top is for that level,
            // and a marker that disagrees with the thing it marks is worse
            // than no marker: it would read as the meter being wrong.
            //
            // -60 dBFS at the floor and +6 at the top, so 66 dB of scale.
            const auto norm = [] (float level)
            {
                return juce::jlimit (0.0f, 1.0f,
                                     (juce::Decibels::gainToDecibels (level, -60.0f) + 60.0f) / 66.0f);
            };

            // HOW MANY ROWS OF THE COLUMN A LEVEL FILLS, which is the question
            // both the bar and the marker have to ask, and asking it in one
            // place is what finally makes them agree. norm alone was not
            // enough: it is the same decibels for both, and the truncation to
            // whole rows afterwards was still written twice.
            const auto rows = [&] (juce::Rectangle<int> m, float level)
            {
                return (int) ((float) m.getHeight() * norm (level));
            };

            auto bar = [&] (juce::Rectangle<int> m, float level, float hold, bool over)
            {
                g.setColour (level >= 1.0f ? Ahp::rec : Ahp::bone.withAlpha (0.85f));
                g.fillRect (m.withTop (m.getBottom() - rows (m, level)));

                // The held peak as a line across the column, which is what
                // every reference that draws it draws: Cubase's own words are
                // "static horizontal lines", and Ardour and Pro Tools both
                // mark the bar rather than printing a number beside it. There
                // is no room for a number on a meter this wide.
                //
                // GUARDED AGAINST THE SCALE'S OWN FLOOR, NOT AGAINST ZERO, and
                // an audit measured what the difference costs. The marker sits
                // on the bar once its hold has expired, by design, so on a
                // quiet strip it is wherever the bar is. The bar is only forced
                // to exactly zero at -200 dBFS, while this scale ends at -60,
                // so a test for `hold > 0` passed everything in between and
                // drew a bright line in the bottom row with no bar under it:
                // 10.5 seconds of two dashes along the floor of all seventeen
                // meters after every single sound, which is the one thing that
                // would have made the whole feature look broken.
                //
                // GUARDED BY THE ROWS THE BAR WOULD FILL, NOT BY THE DECIBELS,
                // and the difference is one pixel that a second audit had to
                // find after the first audit fixed the obvious half.
                //
                // Guarding on `norm (hold) > 0.0f` asks whether the level is
                // above the bottom of the scale, which is the right question
                // in decibels and the wrong one in pixels. A level just above
                // -60 dBFS normalises to something positive that still
                // truncates to zero whole rows, and the marker was then drawn
                // at `m.getBottom()`, which is one past the last row of the
                // column: a bone coloured dash immediately BELOW the black
                // meter, outside the rectangle the meter owns.
                //
                // The band runs from just above -60.0000 dBFS up to -59.1316
                // on a channel strip's 76 pixel column, and up to -59.6354 on
                // the master's 181, and the bar crosses it coming down from
                // every sound, so every decay painted a dash under each of the
                // 34 columns for about 65 ms. A block landing in the band, room
                // noise on a live mic or a reverb tail, armed a full three
                // second hold there and parked the dash outside the meter for
                // the whole plateau. On a mixer window short enough to leave
                // the master 16 pixels of column the band is 4.1 dB wide.
                //
                // Asking for the rows closes it from both ends: the marker can
                // only exist where the bar has at least one row to sit on, and
                // it is placed by the same expression the bar's top edge is,
                // so the expiry case really is invisible rather than nearly
                // invisible. The bar needed no such guard because a height of
                // zero draws an empty rectangle, which is why this was the
                // half that survived.
                if (const int filled = rows (m, hold); filled > 0)
                {
                    const int y = std::max (m.getY(), m.getBottom() - filled);

                    g.setColour (Ahp::bone);
                    g.fillRect (m.getX(), y, m.getWidth(), 1);
                }

                // The over, latched until the meter is clicked, drawn as the
                // topmost segment of the column because that is where Pro
                // Tools puts it: "If clipping occurs, the topmost LED will
                // stay lit."
                //
                // Over the bar and the marker rather than under them, so it
                // cannot be hidden by a signal that is still loud: the whole
                // point of a latch is that it is visible after the fact.
                if (over)
                {
                    g.setColour (Ahp::rec);
                    g.fillRect (m.withHeight (2));
                }
            };

            bar (meterArea.withWidth (meterArea.getWidth() / 2).reduced (1, 0),
                 ctl.peakL.load(), ctl.holdL.load(), ctl.overL.load());
            bar (meterArea.withLeft (meterArea.getCentreX()).reduced (1, 0),
                 ctl.peakR.load(), ctl.holdR.load(), ctl.overR.load());
        }

    private:
        void rename()
        {
            auto* w = new juce::AlertWindow ("Rename " + owner.engine.insert (index).name, {}, juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", owner.engine.insert (index).name);
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

            juce::Component::SafePointer<Strip> safe (this);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
            {
                if (result != 1 || safe == nullptr)
                    return;
                const auto name = w->getTextEditorContents ("name").trim().substring (0, 18);
                if (name.isNotEmpty())
                {
                    safe->owner.engine.insert (safe->index).name = name;
                    safe->owner.refresh();
                    safe->owner.edited();
                }
            }), true);
        }

        void showMenu()
        {
            juce::PopupMenu m;
            m.addSectionHeader (owner.engine.insert (index).name);
            m.addItem (1, "Rename...");
            // Named for everything it does. It used to say "Reset volume and
            // pan" while also clearing mute, and it now clears solo and solo
            // isolate as well. Solo isolate is the one setting here whose loss
            // is silent and deferred: reset a reverb return's fader, and the
            // next time somebody solos a vocal the return is cut and the vocal
            // is dry, with nothing anywhere to say the solo isolate went.
            m.addItem (2, "Reset this strip");
            m.addItem (3, "Remove all effects", fxCount > 0);

            // Ardour, Cubase and Reaper all let the panner be chosen rather
            // than inferred from the audio, and all three put the choice on
            // the pan control's own context menu.
            //
            // Inferring it would be wrong for most of what reaches an insert.
            // A strip fed from a socket does know, because `InputSource.h`
            // knows whether that choice was mono, and Logic and Cubase would
            // use it. But an insert also carries playlist audio, an instrument
            // channel's output and the sum of several of those, and for all of
            // those the buffer is two channels whatever is on it, so the
            // studio cannot tell a centred mono take from a stereo recording
            // that happens to be quiet on one side. A control that changed the
            // level depending on the material would be worse than one that
            // needs telling.
            //
            // Not offered on insert 0. The master is what every other insert
            // is summed into after each has been lined up, so there is no
            // source on it to place: under an uncompensated law it would drop
            // the whole mix by the law's own figure, and a compensated one
            // would raise the ends of a bus that has no headroom to give.
            // Insert 0 is carved out of input routing for the same shape of
            // reason.
            const auto mode = owner.engine.insert (index).panMode.load();

            if (index > 0)
            {
                m.addSeparator();

                // Ardour calls it Solo Isolate, Pro Tools calls it Solo Safe
                // and Logic calls it solo-safe, and all three manuals describe
                // the same behaviour. Avid's own caution is worth passing on
                // in the tooltip: "Don't apply Solo Safe to every track, since
                // that defeats the purpose of soloing."
                m.addItem (4, "Solo isolate", true, owner.engine.isSoloIsolated (index));

                m.addSeparator();
                m.addSectionHeader ("Pan control");
                m.addItem (20, PanLaw::name (PanLaw::Mode::balance), true, mode == PanLaw::Mode::balance);
                m.addItem (21, PanLaw::name (PanLaw::Mode::pan),     true, mode == PanLaw::Mode::pan);
            }

            // One law for the project, which is where Logic and Reaper keep
            // it. Said so on the item rather than left to be discovered after
            // somebody has set it on eight strips in turn.
            juce::PopupMenu laws;
            const auto current = owner.engine.getPanLaw();

            if (index == 0)
                m.addSeparator();

            for (int i = 0; i < PanLaw::numLaws; ++i)
            {
                const auto law = PanLaw::lawAt (i);
                laws.addItem (30 + i, PanLaw::name (law), true, law == current);
            }

            m.addSubMenu ("Pan law, for the whole project", laws);

            // Beside the pan law because it is the same kind of setting: one
            // answer for the project rather than one per strip, and said so on
            // the item.
            //
            // Ardour's name for it, and Ardour's exact meaning: the one flag
            // governs a mute and somebody else's solo together, because in
            // Ardour both ask the same mute point. Its default is the opposite
            // of Ardour's, and the reason is at
            // SoloGraph::Settings::muteAffectsPreFaderSends.
            m.addItem (40, "Mute and solo reach pre fader sends, for the whole project",
                       true, owner.engine.getMuteAffectsPreFaderSends());

            // And beside those two for the same reason: one answer for the
            // project, said so on the item rather than discovered after
            // setting it on eight strips in turn.
            //
            // Here rather than in the preferences window, which says in its
            // own header that monitoring stays on the toolbar because it is
            // "a decision made while working, several times a session". That
            // is right about the monitoring control and not about this: the
            // rule is set once and then left, which is where Cubase
            // (Preferences > VST > Auto Monitoring) and Ardour (session
            // properties, plus a transport menu toggle) both keep it.
            //
            // The names come out of MonitorRule.h so that the words somebody
            // reads here and the behaviour they get cannot drift apart.
            juce::PopupMenu monitoring;
            const auto currentRule = owner.engine.getMonitorRule();

            for (int i = 0; i < MonitorRule::numRules; ++i)
            {
                const auto r = MonitorRule::ruleAt (i);
                monitoring.addItem (50 + i, MonitorRule::name (r), true, r == currentRule);
            }

            // This strip's own answer, above the project wide one, because
            // that is the order they are consulted in: the strip's answer
            // outranks the project's. The first version of this added it
            // below, under a comment claiming it was above, which an audit
            // found. A menu draws in insertion order, so it goes first.
            //
            // Offered as well as the button because a three state button
            // cannot tell you which way round it cycles, and because a menu
            // can carry the full sentence for each state where a 66 pixel
            // strip cannot.
            //
            // Not offered on insert 0, which takes no input, so there is
            // nothing on it to monitor. The engine refuses it too: this is the
            // half that stops it being offered rather than the half that stops
            // it happening.
            if (index > 0)
            {
                juce::PopupMenu perStrip;
                const auto currentOverride = owner.engine.getInsertMonitorOverride (index);

                for (int i = 0; i < MonitorRule::numOverrides; ++i)
                {
                    const auto o = MonitorRule::overrideAt (i);
                    perStrip.addItem (60 + i, MonitorRule::overrideName (o), true,
                                      o == currentOverride);
                }

                m.addSubMenu ("Input monitoring, for this strip", perStrip);

                // The other half of monitoring, and its own submenu rather
                // than two more items in the one above, because it is a
                // different question about the same strip: that one says
                // whether the input is heard, this one says what happens to
                // the arrangement underneath it. Folded together they would
                // read as five values of one control, which is the shape
                // Ardour's RecordMode has and the reason MonitorRule.h gives
                // for not copying it.
                //
                // Below rather than above, which is the order they are
                // consulted in: this one reads the input's answer and never
                // the reverse.
                juce::PopupMenu media;
                const auto currentMedia = owner.engine.getInsertMonitorMedia (index);

                for (int i = 0; i < MonitorRule::numMedia; ++i)
                {
                    const auto v = MonitorRule::mediaAt (i);
                    media.addItem (70 + i, MonitorRule::mediaName (v), true, v == currentMedia);
                }

                m.addSubMenu ("The arrangement on this strip, while monitoring", media);

                // Where this strip's meter reads. Per strip and not per
                // project, against a count of five references to two: see
                // MeterTap.h, which carries the count and the three reasons
                // for departing from it, one of which is that a global switch
                // would want a toolbar control.
                //
                // Offered in chain order rather than in the order the enum
                // declares them, read off MeterTap::pointAt, which derives it
                // from where each position taps. A menu that listed them in
                // the stored order would put the output tap first and read as
                // an arbitrary list rather than as a walk down the strip.
                //
                // Not offered on insert 0, which has no input stage to read
                // and takes no live input, so two of the three positions would
                // be readings of a strip that does not exist there. The engine
                // refuses it too: this is the half that stops it being offered.
                juce::PopupMenu metering;
                const auto chosenPoint = owner.engine.getInsertMeterPoint (index);

                // The input position reads the device channels this strip is
                // wired to, so on a strip with no input assigned it reads
                // silence, which is true and is not useful. An audit found the
                // case that makes it worth refusing rather than explaining: a
                // strip fed by an instrument has no device input at all, so
                // choosing it there is two clicks to a meter that sits at zero
                // for ever while a take is being captured off that strip.
                // MeterTap.h says why the instrument recorder's own tap is
                // metered by no position.
                const bool hasInput = owner.engine.getInsertInput (index).assigned;

                for (int i = 0; i < MeterTap::numPoints; ++i)
                {
                    const auto p = MeterTap::pointAt (i);
                    const bool reachable = hasInput || p != MeterTap::Point::input;

                    metering.addItem (80 + MeterTap::pointToStored (p),
                                      MeterTap::displayName (p), reachable, p == chosenPoint);
                }

                m.addSubMenu ("The meter on this strip reads", metering);
            }

            m.addSubMenu ("Input monitoring, for the whole project", monitoring);

            // Image-Line's manual calls this Auto-map: "This will
            // automatically map each input on your audio device to a unique
            // Mixer Track Input, starting on the Mixer track where the
            // Auto-map was initiated and working to the right." It is the
            // difference between wiring an eight input interface in one
            // action and in eight.
            const int channels = owner.engine.getInputChannelCount();

            // Which VCA master scales this strip.
            //
            // On the strip's own menu, which is where Ardour, Avid and
            // PreSonus all put a group assignment: it is a property of the
            // strip, and the master does not know who is under it. A list on
            // the master would be a second representation of the same fact.
            //
            // Not offered on insert 0, and the engine refuses it there too.
            // The master is what every other insert is summed into, so there
            // is no group of strips there to scale: a VCA on it would move the
            // level of the whole mix, which is what its own fader already is.
            // Ardour refuses the master bus from a group in the same place and
            // for the same reason. This is the half that stops it being
            // offered, exactly as with the pan control and the metering point.
            if (index > 0)
            {
                const int assigned = owner.engine.getInsertVca (index);

                m.addSeparator();
                m.addSectionHeader ("Scaled by");
                m.addItem (100, "No VCA master", true, ! Vca::isVca (assigned));

                for (int v = 0; v < Vca::numVcas; ++v)
                    m.addItem (101 + v, "VCA " + juce::String (v + 1), true, assigned == v);
            }

            // ---- MIDI remote control ----
            //
            // On the strip's own menu rather than in a window of its own,
            // because a mapping is a property of one control on one strip and
            // this is where every other property of one control on one strip
            // already lives. Learning is armed here and taken by the next
            // controller message to arrive, which is what "move the knob"
            // means and is how both readable references do it.
            {
                m.addSeparator();
                m.addSectionHeader ("MIDI control");

                const int waiting = owner.engine.pendingRemoteLearn();

                for (int t = 0; t < MidiRemote::numTargets; ++t)
                {
                    const auto target = MidiRemote::targetAt (t);

                    if (! MidiRemote::isValidTarget (target, index, kNumInserts))
                        continue;

                    const bool armed = waiting == index * MidiRemote::numTargets + t;
                    int channel = 0, controller = 0;
                    const bool mapped = owner.engine.remoteMappingFor (target, index,
                                                                       channel, controller);

                    juce::String text = juce::String ("Learn ") + describeRemoteTarget (target);

                    if (armed)
                        text = "Waiting for a controller for the "
                                 + juce::String (describeRemoteTarget (target)) + "...";
                    else if (mapped)
                        text << ": " << describeRemoteController (channel, controller);

                    m.addItem (200 + t, text, true, armed);

                    if (mapped)
                        m.addItem (210 + t, juce::String ("Forget the ")
                                               + describeRemoteTarget (target) + "'s controller");
                }

                if (waiting >= 0)
                    m.addItem (220, "Stop waiting for a controller");

                juce::PopupMenu takeover;

                for (int r = 0; r < MidiRemote::numTakeovers; ++r)
                    takeover.addItem (230 + r, describeRemoteTakeover (MidiRemote::takeoverAt (r)),
                                      true,
                                      owner.engine.getRemoteTakeover() == MidiRemote::takeoverAt (r));

                m.addSubMenu ("When a knob and a control disagree, for the whole project", takeover);

                if (owner.engine.numRemoteMappings() > 0)
                    m.addItem (221, "Forget every controller in this project");
            }

            if (index > 0 && channels > 0)
            {
                m.addSeparator();
                m.addItem (10, "Map inputs from here");
                m.addItem (11, "Map inputs from here, in pairs", channels >= 2);
                m.addItem (12, "Clear every input");
            }

            juce::Component::SafePointer<Strip> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int result)
            {
                if (safe == nullptr || result == 0)
                    return;
                auto& ctl = safe->owner.engine.insert (safe->index);

                if (result == 1) { safe->rename(); return; }

                if (result == 4 && safe->index > 0)
                {
                    safe->owner.engine.setSoloIsolate (safe->index,
                                                       ! safe->owner.engine.isSoloIsolated (safe->index));
                    safe->owner.refresh();
                    safe->owner.edited();
                    return;
                }

                if (result == 10 || result == 11 || result == 12)
                {
                    safe->owner.mapInputsFrom (safe->index, result == 11, result == 12);
                    return;
                }

                if (result >= 100 && result <= 100 + Vca::numVcas && safe->index > 0)
                {
                    // 100 is none and 101 upward are the masters, so the
                    // offset is subtracted rather than the id cast: which
                    // number a master has stays something only this menu and
                    // VcaGroup.h agree on, the same discipline the monitoring
                    // items above keep with overrideAt and mediaAt.
                    const int wanted = result == 100 ? Vca::none : result - 101;
                    const int had    = safe->owner.engine.getInsertVca (safe->index);

                    // TAKING A MASTER AWAY BAKES ITS CONTRIBUTION INTO THIS
                    // STRIP'S OWN FADER, so what you hear does not change.
                    //
                    // Without this, unassigning a strip from a master that is
                    // 6 dB down makes it 6 dB louder the instant the menu
                    // closes, slewed over the ramp so it does not even click
                    // to announce itself, and a strip under a master at the
                    // bottom of its travel goes from silent to full level.
                    // Ardour does the same thing in remove_master, "when
                    // un-assigning we apply the master-value permanently", and
                    // Avid's coalescing is the same idea.
                    //
                    // **Except on a strip whose own fader is being automated,
                    // where it does not hold and cannot be made to from here.**
                    // Said plainly because the sentence above is in capitals
                    // and would otherwise be read as covering every strip. The
                    // bake in writes the fader position, and a volume lane
                    // writes the same atomic once a block from the audio
                    // thread, in playback and in renderOffline alike
                    // (AudioEngine::applyCurve, the insertVolume case). So on
                    // a strip with a volume lane under the play head the baked
                    // position survives less than a block: the fader shows the
                    // right answer, the next refresh snaps it back to the
                    // curve, and the level jumps by what the master was
                    // contributing after all.
                    //
                    // Not fixed here, because every way of fixing it is a
                    // decision about what automation means rather than a
                    // repair: offsetting the whole lane, refusing the bake in
                    // and saying so, or letting the lane win silently are
                    // three different studios' answers and the references do
                    // not settle it. An automated fader behaving as the lane
                    // says is also the established behaviour everywhere else
                    // in this studio, including when somebody drags the fader
                    // itself. It is in Research/BACKLOG.md with the figures.
                    //
                    // An audit caught this missing. `Vca::bakeIn` was written,
                    // documented at length and tested over forty thousand
                    // cases, and nothing called it, so three comments and the
                    // longest section of the test described a behaviour the
                    // studio did not have. That is precisely the fault
                    // CLAUDE.md keeps warning about, and it is worse in a test
                    // than in a comment: the test passed, because the property
                    // was true of the function and the function was reachable
                    // from nothing.
                    //
                    // Only when a master is being taken away, not when one is
                    // being swapped for another. Moving a strip from one group
                    // to the next is choosing a different group, and baking
                    // the old master's figure into the fader on the way would
                    // mean the strip never sounds like the group it has just
                    // joined. The asymmetry that leaves is worth saying
                    // plainly rather than hiding: assigning a strip to a
                    // master that is not at unity IS audible, because this
                    // studio takes Avid's and Cockos' reading where a master's
                    // position applies at once, and unassigning is not.
                    // Ardour buys symmetry here by snapshotting the master's
                    // value per member, which VcaGroup.h explains why this
                    // does not copy.
                    if (wanted == Vca::none && Vca::isVca (had))
                    {
                        const auto baked = Vca::bakeIn (
                            (double) ctl.volume.load(),
                            safe->owner.engine.getVcaPosition (had));

                        // The new fader position and the cleared assignment go
                        // in together, because the audio thread multiplies
                        // them in one expression. Written as two stores, a
                        // block landing between them latches the baked fader
                        // against the master that is still assigned, which is
                        // the master's contribution applied twice. An audit
                        // measured it at a dip reaching 50 dB, and found this
                        // branch to be the worst case rather than the rare
                        // one: the box below takes longer to build than a
                        // block lasts, so on exactly these strips the
                        // intermediate was certain to be heard. A strip at
                        // +0.5 dB under a master at +10 dB sat at +20 dB while
                        // the box said it had lost 0.5 dB. See
                        // AudioEngine::setInsertVolumeAndVca.
                        safe->owner.engine.setInsertVolumeAndVca (
                            safe->index, baked.position, Vca::none);

                        // What the ceiling cost, said out loud. It is the one
                        // case where what you hear cannot be preserved: a
                        // strip at +6 dB under a master at +6 dB is at +12 dB
                        // and no fader here reaches it. Ardour clamps there and
                        // says nothing, and Avid state that coalesced tracks
                        // play back exactly as they did, which cannot hold.
                        // Rare enough to be worth a box rather than a line
                        // somebody has to go looking for, and a silent 2 dB
                        // drop is exactly the present, plausible and wrong
                        // number this project keeps meeting.
                        if (baked.lostDb > 0.0)
                            juce::AlertWindow::showMessageBoxAsync (
                                juce::MessageBoxIconType::InfoIcon,
                                "This strip was louder than a fader can go",
                                ctl.name + " was at "
                                    + juce::String (FaderLaw::ceilingDb + baked.lostDb, 1)
                                    + " dB with its VCA master, which is past the +"
                                    + juce::String (FaderLaw::ceilingDb, 0)
                                    + " dB a fader stops at. Its own fader is now at the top, "
                                      "so it is "
                                    + juce::String (baked.lostDb, 1)
                                    + " dB quieter than it was. Nothing else moved.");
                    }
                    else
                    {
                        // Assigning, or swapping one master for another, is a
                        // single store and needs nothing holding it together:
                        // the fader is not being written at all.
                        safe->owner.engine.setInsertVca (safe->index, wanted);
                    }

                    // The whole mixer, not this strip. The VCA column counts
                    // its members off the strips, so assigning one changes a
                    // label that is not on this strip, and the bake in above
                    // moves this strip's own fader, which its own refresh is
                    // what redraws.
                    safe->owner.refresh();
                    safe->owner.edited();
                    return;
                }

                if ((result == 20 || result == 21) && safe->index > 0)
                {
                    ctl.panMode.store (result == 21 ? PanLaw::Mode::pan : PanLaw::Mode::balance);
                }
                else if (result == 40)
                {
                    // Every strip's own quiet reason can change, since this
                    // decides what a solo anywhere does to every pre fader
                    // send, so the whole mixer is refreshed rather than this
                    // strip.
                    safe->owner.engine.setMuteAffectsPreFaderSends (
                        ! safe->owner.engine.getMuteAffectsPreFaderSends());
                    safe->owner.refresh();
                    safe->owner.edited();
                    return;
                }
                else if (result >= 60 && result < 60 + MonitorRule::numOverrides
                         && safe->index > 0)
                {
                    // overrideAt rather than a cast of the offset, for the
                    // reason the cycling button gives: the enum's own numbers
                    // stay something only MonitorRule.h depends on.
                    safe->owner.engine.setInsertMonitorOverride (
                        safe->index, MonitorRule::overrideAt (result - 60));

                    // This strip is refreshed rather than the whole mixer,
                    // which is the opposite of what the project rule below
                    // does: the rule reaches every strip's tooltip, and this
                    // reaches one strip's button.
                    safe->refresh();
                    safe->owner.edited();
                    return;
                }
                else if (result >= 70 && result < 70 + MonitorRule::numMedia
                         && safe->index > 0)
                {
                    // mediaAt rather than a cast of the offset, which is the
                    // same discipline the override above uses: the enum's own
                    // numbers stay something only MonitorRule.h depends on.
                    safe->owner.engine.setInsertMonitorMedia (
                        safe->index, MonitorRule::mediaAt (result - 70));

                    // This strip rather than the whole mixer, like the
                    // override and unlike the project rule: nothing on any
                    // other strip draws it. edited() because it is saved in
                    // the project.
                    safe->refresh();
                    safe->owner.edited();
                    return;
                }
                else if (result >= 80 && result < 80 + MeterTap::numPoints
                         && safe->index > 0)
                {
                    // The item carries the stored number rather than an offset
                    // into the chain order, so pointFromStored decodes it: the
                    // menu is built in one order and the items identify
                    // themselves in another, and this is the one place the two
                    // meet. Doing it by subtracting 80 and calling pointAt
                    // would work only while the two orders happen to agree,
                    // which they do not.
                    safe->owner.engine.setInsertMeterPoint (
                        safe->index, MeterTap::pointFromStored (result - 80));

                    // This strip rather than the whole mixer, like the
                    // override and the media setting: nothing on any other
                    // strip draws it. edited() because it is saved in the
                    // project.
                    safe->refresh();
                    safe->owner.edited();
                    return;
                }
                else if (result >= 50 && result < 50 + MonitorRule::numRules)
                {
                    // The whole mixer is refreshed now, where this used to
                    // refresh nothing on the argument that no strip draws the
                    // rule. Every strip's monitoring tooltip names the rule it
                    // follows, so they all do draw it, and a tooltip naming the
                    // rule somebody has just changed away from is worse than no
                    // tooltip at all.
                    //
                    // edited() because it is saved in the project, so a rule
                    // chosen and not saved would come back as the old one.
                    safe->owner.engine.setMonitorRule (MonitorRule::ruleAt (result - 50));
                    safe->owner.refresh();
                    safe->owner.edited();
                    return;
                }
                else if (result >= 30 && result < 30 + PanLaw::numLaws)
                {
                    // Every strip's tooltip names the law, and a law reaches
                    // every strip set to pan, so the whole mixer is refreshed
                    // rather than this one.
                    safe->owner.engine.setPanLaw (PanLaw::lawAt (result - 30));
                }

                if (result == 2)
                {
                    // Insert 0 takes no VCA, so its fader is the only one here
                    // that can be put back on its own. Every other strip's
                    // goes back through the engine together with its
                    // assignment, below, for the reason that comment gives.
                    if (safe->index == 0)
                        ctl.volume.store ((float) FaderLaw::unityPosition);

                    ctl.pan.store (0.0f);

                    // And the width, which is the sixth instance of the
                    // argument this function already makes five times, and
                    // unlike the metering point it is not the weakest of them:
                    // a strip left narrowed is a strip whose image has
                    // collapsed, which is exactly the kind of thing somebody
                    // reaches for a reset to undo. Outside the `index > 0`
                    // block below because the master takes a width like every
                    // other insert. Left out of the first version of this
                    // change and found by an audit quoting the paragraph below
                    // back at it, which is now the second time that has
                    // happened to this menu item.
                    safe->owner.engine.setInsertWidth (safe->index, StereoWidth::unity);

                    // Through the engine, and taking the solo state with it: a
                    // strip reset to its defaults and left solo isolated is a
                    // strip that behaves differently from every other one with
                    // nothing on it to say so.
                    safe->owner.engine.setMute (safe->index, false);

                    if (safe->index > 0)
                    {
                        safe->owner.engine.setSolo (safe->index, false);
                        safe->owner.engine.setSoloIsolate (safe->index, false);

                        // And the input stage, by the same argument one step
                        // further: a polarity invert is the one control on this
                        // strip whose effect is only audible against another
                        // strip, so a strip reset to its defaults and left
                        // inverted is the hardest of all of them to notice. An
                        // audit found this missing.
                        safe->owner.engine.setInsertTrimDb (safe->index, 0.0);

                        for (int c = 0; c < StripInput::numChannels; ++c)
                            safe->owner.engine.setInsertPolarity (safe->index, c, false);

                        // And the VCA assignment, by the same argument again
                        // and one step further still. A strip reset to its
                        // defaults and left under a master that is 6 dB down
                        // is quieter than unity with nothing anywhere on the
                        // strip to say why: the control doing it is not on
                        // this strip at all, which makes it the one setting
                        // here that cannot be found by looking at the strip
                        // that has it.
                        //
                        // Deliberately NOT baked in, unlike taking the master
                        // away from the menu above. A reset has just put this
                        // fader back to unity on purpose, and baking the old
                        // master's figure into it would leave the one control
                        // a reset is named for sitting somewhere other than
                        // where a reset puts it. Preserving what you hear is
                        // the right answer when somebody removes a master and
                        // the wrong one when they ask for the strip's defaults.
                        //
                        // The fader goes back to unity in this same call rather
                        // than at the top of the branch, and that is not
                        // tidiness. The two are read in one expression on the
                        // audio thread, and six lock taking engine calls used
                        // to sit between them, so a block landing in that gap
                        // latched a fader already at unity against a master
                        // still assigned: resetting a quiet strip under a
                        // master at +10 dB swelled it toward +10 dB before it
                        // settled at unity. An audit found it. See
                        // AudioEngine::setInsertVolumeAndVca.
                        safe->owner.engine.setInsertVolumeAndVca (
                            safe->index, FaderLaw::unityPosition, Vca::none);

                        // And the monitoring override, by the same argument
                        // again. The audit that found the input stage missing
                        // from here made the general point rather than the
                        // specific one: a strip reset to its defaults and left
                        // holding one setting nothing else holds is a strip
                        // that behaves differently with nothing on it to say
                        // so. This one is the easiest of the three to be caught
                        // by, because a strip left on never is silent and a
                        // reset is exactly what somebody does when a strip has
                        // gone quiet and they cannot see why.
                        safe->owner.engine.setInsertMonitorOverride (
                            safe->index, MonitorRule::defaultOverride);

                        // And the media setting, which is the fourth instance
                        // of the argument above and the strongest of them. A
                        // strip left on silenced goes quiet whenever its input
                        // is monitored, the only trace of it anywhere is a
                        // line in one small button's tooltip, and a reset is
                        // precisely what somebody reaches for when a take has
                        // stopped playing and they cannot see why. Left out of
                        // the first version of this change and found by an
                        // audit quoting this function's own comment back at
                        // it.
                        safe->owner.engine.setInsertMonitorMedia (
                            safe->index, MonitorRule::defaultMedia);

                        // And the metering point, which is the fifth instance
                        // of the argument above and the weakest of them,
                        // listed rather than argued for. A strip left metering
                        // its input shows a reading nobody asked for, and
                        // unlike the four above it changes no sound at all, so
                        // it could not be the reason somebody reached for a
                        // reset. It is here because the general point that
                        // audit made holds: a strip reset to its defaults and
                        // left holding one setting nothing else holds is a
                        // strip that behaves differently with nothing on it to
                        // say so. Leaving it out to save an argument is how
                        // the four above came to be missing one at a time.
                        safe->owner.engine.setInsertMeterPoint (
                            safe->index, MeterTap::defaultPoint);
                    }
                }
                else if (result == 3)
                {
                    for (int k = 0; k < kNumFxSlots; ++k)
                        if (safe->owner.engine.getFx (safe->index, k) != nullptr)
                            safe->owner.removeFx (safe->index, k);
                }
                else if (result >= 200 && result < 200 + MidiRemote::numTargets)
                {
                    safe->owner.engine.learnRemote (MidiRemote::targetAt (result - 200),
                                                    safe->index);
                }
                else if (result >= 210 && result < 210 + MidiRemote::numTargets)
                {
                    safe->owner.engine.forgetRemote (MidiRemote::targetAt (result - 210),
                                                     safe->index);
                }
                else if (result == 220)
                {
                    safe->owner.engine.cancelRemoteLearn();
                }
                else if (result == 221)
                {
                    safe->owner.engine.clearRemoteMappings();
                }
                else if (result >= 230 && result < 230 + MidiRemote::numTakeovers)
                {
                    safe->owner.engine.setRemoteTakeover (MidiRemote::takeoverAt (result - 230),
                                                          safe->owner.engine.getRemoteThreshold());
                }
                safe->owner.refresh();
                safe->owner.edited();
            });
        }

        MixerComponent& owner;
        const int index;
        int fxCount = 0;
        LevelSlider fader;
        PanSlider   pan;

        /** The width of the image, in per cent, which is why it is a plain
            slider where the pan and the trim are not: it needs no printer of
            its own. */
        juce::Slider width;
        TrimSlider  trim;
        juce::TextButton mute, solo;
        juce::TextButton invertLeft, invertRight;
        juce::ComboBox   inputBox;
        juce::TextButton arm { "arm" };

        // This strip's own monitoring answer, which outranks the project wide
        // one. Cycles on click and is settable outright from the strip's menu,
        // because a three state button cannot say which way round it goes and
        // the menu can. Ardour's own control is automatable as a three point
        // enumeration and drawn as buttons, so offering both is what the one
        // reference that publishes a model does.
        juce::TextButton monitorOverride { "auto" };
        juce::Rectangle<int> meterArea;

        // Which position the fader's tooltip currently names, so that the
        // frame by frame path can tell whether it has gone stale without
        // rebuilding the string sixty times a second. Seeded at the default,
        // which refresh() then overwrites on the first pass.
        MeterTap::Point shownMeterPoint = MeterTap::defaultPoint;
    };

    //==========================================================================
    /** The control room: what the speakers do with the mix, which is not the
        mix.

        Under the master and not a strip of its own, because it is not a strip:
        nothing here reaches a file, a meter or a take. ControlRoom.h carries
        the arithmetic and where every number came from, and the engine applies
        it in exactly one place on the way out.

        Six buttons rather than a mode switch, which is where the sources
        between them land. SSL and the Grace m908 ship one pair of per leg
        buttons that is a cut set or a solo set depending on a mode switch, and
        cut is the default state of that switch on every console that has it;
        Ardour offers cut and solo as separate columns and is the outlier. Cut
        is also the one that composes with the fold without surprise and the
        one where both halves can be engaged at once.
    */
    class ControlRoomPanel : public juce::Component
    {
    public:
        explicit ControlRoomPanel (MixerComponent& o) : owner (o)
        {
            title.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            title.setJustificationType (juce::Justification::centred);
            title.setText ("control room", juce::dontSendNotification);
            addAndMakeVisible (title);

            status.setFont (juce::FontOptions (9.5f));
            status.setJustificationType (juce::Justification::centredTop);

            // So a right click anywhere on the panel reaches the menu rather
            // than being eaten by whichever label it landed on.
            title .setInterceptsMouseClicks (false, false);
            status.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (status);

            // Each button reads the engine, changes the one thing it owns and
            // writes the whole state back, so the engine is the only place the
            // state lives. A copy held here as well would be two opinions
            // about what the speakers are doing, and the one on screen would
            // be the one that was wrong.
            auto wire = [this] (juce::TextButton& b, const juce::String& text,
                                const juce::String& tip, bool ControlRoom::State::* field)
            {
                b.setButtonText (text);
                b.setTooltip (tip);
                b.setWantsKeyboardFocus (false);
                b.setMouseClickGrabsKeyboardFocus (false);
                b.setClickingTogglesState (false);

                // Red fill when engaged, the way every other control in this
                // studio that means "something is not neutral" is drawn:
                // record, punch and the solo alert all set buttonOnColourId.
                // The look and feel draws its own off state and ignores
                // buttonColourId, so only the on colour is worth setting.
                b.setColour (juce::TextButton::buttonOnColourId, Ahp::rec);
                b.setColour (juce::TextButton::textColourOnId,   Ahp::black);

                b.onClick = [this, field]
                {
                    // juce::Button does not filter on which mouse button, so
                    // without this a right click on any of these would toggle
                    // a latch and the panel's own menu would be unreachable
                    // from five sixths of its area. The same thing a strip's
                    // solo button does, for the same reason. The first
                    // version of this filtered the dim button alone, which an
                    // audit found: the hazard was known and the guard written
                    // one control too narrowly.
                    if (juce::ModifierKeys::getCurrentModifiers().isPopupMenu())
                    {
                        offerDimAmounts();
                        return;
                    }

                    auto state = owner.engine.getControlRoom();
                    state.*field = ! (state.*field);
                    owner.engine.setControlRoom (state);
                    refresh();
                };
                addAndMakeVisible (b);
            };

            wire (mono, "mono",
                  "Fold the speakers to mono, to hear what survives a mono fold.\n"
                  "Centred sound keeps its level, so what changes is only what actually "
                  "changed. This is the check that finds two mics fighting each other.\n"
                  "The mix, the bounce and the loudness reading are untouched.",
                  &ControlRoom::State::mono);

            wire (dim, "dim",
                  "Drop the speakers by a set amount, to talk over or to rest your ears.\n"
                  "Right click for how far it dims.",
                  &ControlRoom::State::dim);

            wire (cutLeft,  "cut L", "Silence the left speaker.",  &ControlRoom::State::cutLeft);
            wire (cutRight, "cut R", "Silence the right speaker.", &ControlRoom::State::cutRight);

            // The symbol every console uses for polarity, built from its code
            // point rather than written as a literal so the file stays ASCII.
            const juce::String phi = juce::String::charToString ((juce::juce_wchar) 0x00d8);

            wire (invertLeft, phi + " L",
                  "Flip the polarity of the left speaker.\n"
                  "With mono engaged and this on one leg only, that is the difference "
                  "listen: everything centred cancels, so what is left is exactly what a "
                  "mono fold destroys. That is the loud half of the same check, and a "
                  "polarity problem between two mics shows up as the fold going thin and "
                  "this going loud.\n"
                  "On both legs, or with the other leg cut, it is not a difference listen, "
                  "and the panel says which of the two you have.",
                  &ControlRoom::State::invertLeft);

            wire (invertRight, phi + " R",
                  "Flip the polarity of the right speaker.\n"
                  "With mono engaged and this on one leg only, that is the difference "
                  "listen: everything centred cancels, so what is left is exactly what a "
                  "mono fold destroys.",
                  &ControlRoom::State::invertRight);

            refresh();
        }

        void refresh()
        {
            const int legs = owner.engine.getControlRoomLegs();

            // Everything shown here is read off the state as the speakers can
            // actually express it, not off the buttons that were pressed.
            // ControlRoom::asHeard is that reduction and carries why it is one
            // function rather than a case here: on a one output device the
            // engine applied one leg while this panel described two, so mono
            // lit the "this is not the mix" indicator and changed nothing, and
            // mono with the left leg cut said "mono, right leg only" over a
            // silent speaker. An audit found both. One reduction, and the
            // words, the light and the arithmetic cannot disagree.
            const auto heard = ControlRoom::asHeard (owner.engine.getControlRoom(), legs);

            mono       .setToggleState (heard.mono,        juce::dontSendNotification);
            dim        .setToggleState (heard.dim,         juce::dontSendNotification);
            cutLeft    .setToggleState (heard.cutLeft,     juce::dontSendNotification);
            cutRight   .setToggleState (heard.cutRight,    juce::dontSendNotification);
            invertLeft .setToggleState (heard.invertLeft,  juce::dontSendNotification);
            invertRight.setToggleState (heard.invertRight, juce::dontSendNotification);

            // Greyed rather than hidden, and the status line says why: a
            // control that is simply missing reads as a studio that cannot do
            // it, where this is a studio whose current output cannot.
            const bool twoLegs = legs != 1;
            mono       .setEnabled (twoLegs);
            cutRight   .setEnabled (twoLegs);
            invertRight.setEnabled (twoLegs);

            // The amount lives on the button that uses it, which is where a
            // console keeps it, and leaves the status line for what the
            // section is doing. Whole decibels, because the menu offers only
            // whole ones and a trailing ".0" on a forty pixel button is two
            // characters of nothing.
            dim.setButtonText ("dim " + juce::String (juce::roundToInt (
                                   -ControlRoom::clampDimDb (heard.dimDb))));

            // The words come from ControlRoom.h rather than being assembled
            // here, so they cannot describe a state the matrix does not have.
            // The first version of that function could, and the test that
            // pins the words against the actual cancellation is what found
            // it. Only the part after the colon, since the title above
            // already says which section this is.
            const juce::String said = ControlRoom::describe (heard);
            juce::String text = said.fromFirstOccurrenceOf (": ", false, false);

            if (text.isEmpty())
                text = said;

            if (! twoLegs)
                text += ", one output: nothing to fold";

            const bool neutral = ControlRoom::isNeutral (heard);

            status.setText (text, juce::dontSendNotification);
            status.setColour (juce::Label::textColourId, neutral ? Ahp::muted : Ahp::rec);
            title .setColour (juce::Label::textColourId, neutral ? Ahp::bone  : Ahp::rec);
            repaint();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
                offerDimAmounts();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (3, 2);
            title.setBounds (r.removeFromTop (14));
            // Two lines at this font, because the longest readings do not
            // fit on one and a single line of them compresses to something
            // nobody can read. Which reading is longest is deliberately not
            // named here: it was the difference listen, then the one output
            // note pushed past it, then the readings that name a cut leg
            // along with the surviving leg's polarity. A comment that picks a
            // winner goes stale every time a reading is added, and the
            // decision this is explaining is the two lines.
            status.setBounds (r.removeFromBottom (24));

            auto row = [&] (juce::TextButton& a, juce::TextButton& b)
            {
                auto line = r.removeFromTop (20);
                a.setBounds (line.removeFromLeft (line.getWidth() / 2).reduced (1));
                b.setBounds (line.reduced (1));
            };

            row (mono, dim);
            row (cutLeft, cutRight);
            row (invertLeft, invertRight);
        }

        void paint (juce::Graphics& g) override
        {
            const bool neutral = ControlRoom::isNeutral (
                ControlRoom::asHeard (owner.engine.getControlRoom(),
                                      owner.engine.getControlRoomLegs()));
            auto r = getLocalBounds().toFloat();

            g.setColour (Ahp::panel2);
            g.fillRoundedRectangle (r, 4.0f);

            // The indicator that says the speaker feed is not the mix, and it
            // is load bearing here rather than decoration. This is the
            // mitigation Ardour computes and then does not use: it has a
            // monitor_active() flag over exactly this question
            // (monitor_processor.cc:483-504) and its own monitor section
            // blinks only solo and audition (monitor_section.cc:1144-1151), so
            // nothing there ever tells the user the path is not neutral. Here
            // the latches are deliberately not saved, and this is the other
            // half of that answer: what says the speakers are not telling you
            // the truth right now.
            g.setColour (neutral ? Ahp::line : Ahp::rec);
            g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, neutral ? 1.0f : 1.6f);
        }

    private:
        /** How far the dim dims, as a menu rather than a number.

            On the panel rather than in Preferences because that is where a
            console keeps it, and the list is Ardour's own monitor section
            presets (monitor_section.cc:251-255) with this header's floor
            added. There is a list rather than one number because every source
            makes this adjustable and no two agree on the amount: Ardour ships
            -12 dB, UAD Console -17, the Digidesign C|24 documents a 20 dB
            reduction and PreSonus fixes its talkback cue dim at -20.

            It lasts as long as the studio is open and is not written to the
            settings file, which is a hold rather than a decision: the one
            place a stored preference is applied to the engine is in a file
            another change is holding. Research/BACKLOG.md has it as the first
            thing to finish in this corner. */
        void offerDimAmounts()
        {
            static constexpr double amounts[] = { 0.0, -3.0, -6.0, -12.0, -20.0,
                                                  ControlRoom::dimFloorDb };
            static constexpr int numAmounts = (int) (sizeof (amounts) / sizeof (amounts[0]));

            const double now = ControlRoom::clampDimDb (owner.engine.getControlRoom().dimDb);

            juce::PopupMenu menu;
            menu.addSectionHeader ("dim by");

            for (int i = 0; i < numAmounts; ++i)
                menu.addItem (i + 1, juce::String (amounts[i], 1) + " dB", true, amounts[i] == now);

            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&dim),
                                [this] (int chosen)
            {
                if (chosen < 1 || chosen > numAmounts)
                    return;

                auto next = owner.engine.getControlRoom();
                next.dimDb = amounts[chosen - 1];
                owner.engine.setControlRoom (next);
                refresh();
            });
        }

        MixerComponent& owner;
        juce::Label title, status;
        juce::TextButton mono, dim, cutLeft, cutRight, invertLeft, invertRight;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ControlRoomPanel)
    };

    void edited() { if (onEdited) onEdited(); }

    //=========================================================================
    // MOVING AN EFFECT
    //
    // The rules and the arithmetic are FxMove.h, which cites the manuals they
    // came from. The engine carries the plan out. What is here is the two
    // things only this class can do: see the whole of which slots are full, and
    // put the project's own addresses through the same plan.
    //=========================================================================

    /** Which slots of an insert's rack are spoken for.

        Not the same question as which ones hold a plugin. A project saved with
        an effect this computer has no copy of keeps that effect's state in
        `Project::missingFx` and gives the engine nothing, so the engine's rack
        reads the slot as free. It is not free: the mixer draws it as "missing:
        <name>", `ProjectIO` writes it back out from there, and installing the
        plugin brings it back. A move that treated it as a gap would drop an
        effect on top of it and that state would be gone, with nothing to say
        so, which is why the wider view is the one that plans. */
    FxMove::Rack rackFor (int insert) const
    {
        auto rack = engine.fxRack (insert);

        for (int slot = 0; slot < kNumFxSlots && slot < rack.slots; ++slot)
            if (project.missingFx.count (insert * kNumFxSlots + slot) > 0)
                rack.occupied[slot] = true;

        return rack;
    }

    /** Puts every address the project holds through a plan.

        An automation curve names an effect parameter by
        `(insert, fxSlot, paramIndex)`, and the missing plugin table is keyed on
        the same pair. So a plugin that changes slot takes both with it, or it
        leaves them aimed at whatever arrives in the slot it left, which is the
        fault `Synth/ModMatrix.h` states in one line: losing a routing is a
        patch that is less than it was, redirecting it is a patch that is wrong,
        and the second is much worse because nothing about it looks broken.

        **The modulator pass is defence and not a fix for anything today, and
        that is worth stating rather than implying.** A `ModTarget` carries the
        same fields and could name an effect slot, but nothing makes one that
        does: `Project::assignModulation` writes `channelParam` and nothing
        else, and `AudioEngine::applyModulation` reads nothing else, so a
        modulator reaches an instrument channel's plugin and never a mixer
        insert's. The pass costs nothing and is what stops this becoming a hole
        the day modulators do reach an insert. An audit found the comments here
        claiming it fixed a live fault; it does not.

        Avid is the only vendor that documents what happens to automation here
        and documents that it travels: "Inserts that are moved or duplicated
        retain their original settings and automation", for a move "to a
        different position on the same track or a different track".

        Only `insertFxParam` names a slot. A curve on a fader or a pan names an
        insert and nothing else, and moving an effect does not move those, so
        they are left exactly alone rather than passed through a remap that
        would happen to be the identity today. */
    void remapAddresses (const FxMove::Plan& plan, int fromInsert, int toInsert)
    {
        const auto remapTarget = [&] (AutoTarget& target)
        {
            if (target.kind != AutoTargetKind::insertFxParam)
                return;

            const auto to = FxMove::remap (plan, fromInsert, toInsert,
                                           { target.insert, target.fxSlot });
            target.insert = to.insert;
            target.fxSlot = to.slot;
        };

        // Once per curve, not once per clip holding one. Nothing in the studio
        // today puts the same `AutoCurve` on two live clips, because every path
        // that duplicates a clip goes through `Clip::deepCopy`, which gives the
        // copy its own. Relying on that would be relying on something a later
        // paste could change, and the cost of being wrong about it is a lane
        // remapped twice: a plugin dragged from slot 6 to slot 3 lands at 3,
        // and a second pass over the same curve reads 3 as a slot the shift
        // moved and sends the lane on to 4. Redirected, silently, by the code
        // written to stop exactly that.
        std::set<AutoCurve*> seen;
        for (auto& clip : project.clips)
            if (clip.curve != nullptr && seen.insert (clip.curve.get()).second)
                remapTarget (clip.curve->target);

        for (auto& modulator : project.modulators)
            for (auto& target : modulator.targets)
                remapTarget (target);

        // The missing plugin table is a map keyed by the same pair packed into
        // one integer, so it is rebuilt rather than edited in place: moving an
        // entry to a key that is still occupied by the entry about to move out
        // of it would drop one of the two.
        std::map<int, std::shared_ptr<juce::XmlElement>> remapped;
        for (auto& [key, state] : project.missingFx)
        {
            const int insert = key / kNumFxSlots;
            const int slot   = key % kNumFxSlots;
            const auto to    = FxMove::remap (plan, fromInsert, toInsert, { insert, slot });
            remapped[to.insert * kNumFxSlots + to.slot] = state;
        }
        project.missingFx = std::move (remapped);
    }

    /** One move: plan it over the whole truth, have the engine do it, and put
        the project's addresses through the same plan. One plan, made once, so
        the rack and the addresses cannot be arranged differently.

        @returns false when nothing happened at all. */
    bool moveFx (int fromInsert, int fromSlot, int toInsert, int toSlot)
    {
        const auto plan = fromInsert == toInsert
                            ? FxMove::within (rackFor (fromInsert), fromSlot, toSlot)
                            : FxMove::across (rackFor (fromInsert), fromSlot,
                                              rackFor (toInsert), toSlot);

        if (! engine.applyFxMove (plan, fromInsert, toInsert))
            return false;

        remapAddresses (plan, fromInsert, toInsert);
        refresh();
        edited();

        // AND THE ENGINE HAS TO BE TOLD. Everything else this component does
        // writes engine state directly, so `edited()` is enough: it marks the
        // project dirty and retitles the window. The addresses are not engine
        // state. Automation runs off `AudioEngine::Snapshot`, which holds
        // COPIES of every target, and the only thing that rebuilds it is
        // `MainComponent::pushArrangement` off `project.changed()`.
        //
        // Without this line the project is right and the engine is a move
        // behind, so a lane on the effect that just moved drives whatever has
        // arrived in the slot it left, every block, for as long as it plays.
        // An audit found it, and the worst part was how it heals: the next
        // unrelated edit anywhere pushes the arrangement, the lane snaps onto
        // the right plugin, and what the curve did to the other one in the
        // meantime stays.
        project.changed();
        return true;
    }

    /** One duplicate: a second instance of the effect in `fromSlot`, carrying
        its settings, its bypass and its blend, placed in `toSlot` of
        `toInsert`.

        The gesture and its rules are sourced in `FxMove.h`. What is here is the
        order, and the order is the only place this can go wrong quietly:

          1. take the description, the state, the bypass and the blend off the
             original NOW, because the original is addressed by slot and a copy
             into its own rack shifts it,
          2. ask for the instance, which is asynchronous,
          3. when it arrives, give it the state and plan the copy against the
             rack AS IT IS THEN,
          4. hand it to the engine, which does the atomic half,
          5. put the project's addresses through the same plan,
          6. push the arrangement, or the engine runs automation off a snapshot
             that predates the shifts.

        **Step 2 is asynchronous because JUCE says it has to be.** The blocking
        overload's own documentation, read out of
        `juce_AudioPluginFormatManager.h` at the 9.0.3 tag: "If you intend to
        instantiate a AudioUnit v3 plug-in then you must either use the
        non-blocking asynchronous version below or call this method from a
        thread other than the message thread and without blocking the message
        thread." `PluginManager` registers AudioUnit on macOS, so the blocking
        call is the one path JUCE documents as unsupported for a format this
        studio hosts, and even where it works it freezes the window for however
        long a large sampler takes to start. `MainComponent::loadFx` already
        loads an effect this way and this follows it.

        **Which is why step 3 plans late rather than early.** The message thread
        is alive while the plugin starts, so the rack can change underneath
        this: another duplicate, a move, a removal. Planning before the wait and
        applying after it is how the project and the engine come to disagree.
        The plan is therefore made against the rack as it is when the instance
        arrives, and `AudioEngine::applyFxCopy` checks it again against the rack
        it actually holds.

        **The state is copied rather than the instance**, because there is no
        such thing as copying an instance: `getStateInformation` and
        `setStateInformation` are the same pair `ProjectIO` saves and restores a
        plugin through, so a duplicate is the plugin's own idea of itself,
        written and read back. That is also why the duplicate shares nothing
        with the original, which is the one thing every studio assumes and only
        Ardour's source demonstrates.

        Nothing is reported back, because nothing useful could be: the answer
        arrives after the menu has closed. The three ways it can come to
        nothing say so in a box instead, and each of them is a way that could
        not be predicted when the menu was built.
    */
    void duplicateFx (int fromInsert, int fromSlot, int toInsert, int toSlot)
    {
        // An effect that is in the project and not on this computer reads as an
        // occupied slot everywhere else, correctly, and cannot be duplicated:
        // there is nothing to take a description or a state from.
        auto* original = engine.getFx (fromInsert, fromSlot);
        if (original == nullptr)
            return;

        // Read off the original before anything is asked for, because by the
        // time the instance arrives the original may have been moved, removed,
        // or shifted by somebody else's edit, and these are all addressed by
        // slot. What is duplicated is the effect as it was when the user asked.
        const auto description = original->getPluginDescription();
        const bool  bypassed = engine.insert (fromInsert).bypass[(size_t) fromSlot].load();
        const float dryBlend = engine.getFxDry (fromInsert, fromSlot);

        juce::MemoryBlock state;
        original->getStateInformation (state);

        juce::Component::SafePointer<MixerComponent> safe (this);
        const auto name = description.name;

        formats.createPluginInstanceAsync (description, engine.getSampleRate(), engine.getBlockSize(),
            [safe, name, state, bypassed, dryBlend, fromInsert, fromSlot, toInsert, toSlot]
            (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String& error)
        {
            if (safe == nullptr)
                return;
            auto& self = *safe;

            const auto refuse = [&name] (const juce::String& why)
            {
                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                  .withTitle ("Couldn't duplicate " + name)
                                                  .withMessage (why)
                                                  .withButton ("OK"),
                                              nullptr);
            };

            if (instance == nullptr)
            {
                refuse (error.isNotEmpty() ? error : juce::String ("The plugin didn't start."));
                return;
            }

            // THE STATE BEFORE THE LISTENER, and the order is the whole of what
            // it does. Plugins notify their listeners while they restore, which
            // is why every other state load in the studio runs inside
            // MainComponent::ignoreEditsForAWhile. There is no reaching that
            // from here, so the listener is attached after the restore instead.
            // Attached before it, a duplicate that is then refused leaves the
            // project marked dirty for an edit that did not happen, and the
            // user is asked to save a session nothing changed in. A plugin that
            // notifies later, off its own timer, is beyond either remedy.
            //
            // A plugin that writes nothing from getStateInformation duplicates
            // at its defaults. Nothing here can do better, and such a plugin
            // already loses its settings through ProjectIO for the same reason.
            if (state.getSize() > 0)
                instance->setStateInformation (state.getData(), (int) state.getSize());

            instance->addListener (&self.edits);

            // Planned here rather than before the wait: see the comment above.
            const auto plan = FxMove::copyTo (self.rackFor (fromInsert), fromSlot,
                                              self.rackFor (toInsert), toSlot,
                                              fromInsert == toInsert);
            if (! plan.allowed)
            {
                refuse ("There is no room for it. The rack filled up while the plugin was starting.");
                return;
            }

            if (! self.engine.applyFxCopy (plan, fromInsert, toInsert, std::move (instance),
                                           bypassed, dryBlend))
            {
                refuse (self.engine.isRecordingAudio() || self.engine.isRecordingMidi()
                          ? juce::String ("A take started while the plugin was loading, and an effect "
                                          "cannot be duplicated during recording.")
                          : juce::String ("The rack changed while the plugin was starting."));
                return;
            }

            // Everything the duplicate displaced takes its lanes with it. The
            // original's lanes stay on the original, which `FxMove::remap` knows
            // because the plan says it is a copy: see that header for what
            // answering the move's question here would do.
            self.remapAddresses (plan, fromInsert, toInsert);
            self.refresh();
            self.edited();

            // For the reason moveFx gives at length: the addresses are not
            // engine state, automation runs off a snapshot holding copies of
            // them, and only pushing the arrangement rebuilds it.
            self.project.changed();
        });
    }

    /** Where a move to another insert lands: after everything already in that
        rack, or in the lowest gap if there is no room after it, or -1 when the
        rack is full.

        A menu cannot show a drop position, so it has to choose one, and the
        end of the chain is the only choice that cannot change what the
        destination already sounds like: the newcomer processes what the rack
        has already done rather than being spliced in front of it.

        The lowest free slot was the first answer and it is wrong by exactly
        that measure. An audit found the case: move a limiter to the master
        while the master has slot 1 empty and an EQ in slot 2, which is what a
        downward reorder of the master's own rack leaves behind, and the
        limiter lands in front of the EQ. */
    int appendSlot (int insert) const
    {
        const auto rack = rackFor (insert);

        int lastOccupied = -1;
        for (int slot = 0; slot < rack.slots; ++slot)
            if (rack.occupied[slot])
                lastOccupied = slot;

        for (int slot = lastOccupied + 1; slot < rack.slots; ++slot)
            if (! rack.occupied[slot])
                return slot;

        // Nothing free after the last effect, so the rack ends at slot 8 with
        // something in it and the only room is a gap further up. Taking it is
        // better than refusing a rack that plainly has a slot free, and the
        // user can see where it landed and reorder from there.
        for (int slot = 0; slot < rack.slots; ++slot)
            if (! rack.occupied[slot])
                return slot;

        return -1;
    }

    // ---- plugin presets ----
    /** Says no, in the one shape this file already uses for it. */
    static void refusePreset (const juce::String& title, const juce::String& why)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::WarningIcon)
                                          .withTitle (title)
                                          .withMessage (why)
                                          .withButton ("OK"),
                                      nullptr);
    }

    /** Turns one of PluginPreset's locations into a real directory.

        The arithmetic over the locations is in the header with no JUCE around
        it and a test over it; this is the one line per location that knows what
        "Documents" means on this machine, which is the only part that cannot be
        tested here.

        NO PLATFORM GUARD IN HERE, and the comment used to claim one. Every base
        resolves on every platform, so `usrShare` on Windows would evaluate
        `juce::File ("/usr/share")` and come back as a drive relative path. What
        keeps that unreachable is upstream: `searchOrder`'s three tables are
        partitioned by platform and `thisPlatform` picks one, so no base is ever
        asked for off its own platform. Stated as the property it actually has,
        because an audit caught the stronger claim and somebody adding a location
        would have relied on it. */
    static juce::File directoryFor (PluginPreset::Base base)
    {
        using B = PluginPreset::Base;
        using SL = juce::File;

        switch (base)
        {
            case B::documents:      return SL::getSpecialLocation (SL::userDocumentsDirectory);
            case B::userHome:       return SL::getSpecialLocation (SL::userHomeDirectory);

            // On Windows this is AppData/Roaming and on macOS it is ~/Library,
            // which is exactly what the two tables ask for, so one JUCE
            // location serves both names. Named twice in the header rather than
            // once because they are different folders with different
            // conventions and collapsing them there would hide that.
            case B::roamingAppData:
            case B::userLibrary:    return SL::getSpecialLocation (SL::userApplicationDataDirectory);

            // ProgramData on Windows, /Library on macOS. Read only in both
            // tables, so this is a place to look and never a place to write.
            case B::commonAppData:
            case B::sharedLibrary:  return SL::getSpecialLocation (SL::commonApplicationDataDirectory);

            case B::usrShare:       return SL ("/usr/share");
            case B::usrLocalShare:  return SL ("/usr/local/share");
        }

        return {};
    }

    static PluginPreset::Platform thisPlatform() noexcept
    {
       #if JUCE_WINDOWS
        return PluginPreset::Platform::windows;
       #elif JUCE_MAC
        return PluginPreset::Platform::mac;
       #else
        return PluginPreset::Platform::linuxOs;
       #endif
    }

    /** Where this plugin's presets live: the first writable location for
        saving, or the first that exists for loading.

        Returns an invalid File where the plugin's own vendor or name legalises
        to nothing, which the header refuses to build a path from rather than
        putting every such plugin in one shared folder together. */
    static juce::File presetFolder (const juce::AudioPluginInstance& plugin, bool forWriting)
    {
        const auto description = plugin.getPluginDescription();
        const auto vendor = description.manufacturerName.toStdString();
        const auto name   = description.name.toStdString();

        PluginPreset::Location places[PluginPreset::kMaxLocations] {};
        const int n = PluginPreset::searchOrder (thisPlatform(), places, PluginPreset::kMaxLocations);

        juce::File firstWritable;

        for (int i = 0; i < n; ++i)
        {
            if (forWriting && ! places[i].writable)
                continue;

            const auto relative = PluginPreset::folderFor (places[i].relative, vendor, name);

            if (relative.empty())
                return {};          // an unusable name is unusable everywhere

            const auto root = directoryFor (places[i].base);

            if (root == juce::File())
                continue;

            const auto folder = root.getChildFile (relative);

            if (forWriting)
                return folder;      // the first writable one, which is the convention

            if (folder.isDirectory())
                return folder;

            if (firstWritable == juce::File() && places[i].writable)
                firstWritable = folder;
        }

        // Nothing on this machine has one yet, so a load dialog opens where a
        // save would have put one rather than wherever the last dialog was.
        return firstWritable;
    }

    void savePreset (int insertIndex, int slotIndex)
    {
        auto* plugin = engine.getFx (insertIndex, slotIndex);

        if (plugin == nullptr)
            return;

        auto* client = plugin->getVST3Client();

        if (client == nullptr)
            return;

        const auto name = plugin->getName();
        const auto title = "Couldn't save a preset for " + name;

        // The plugin writes its own preset. The bytes are the reference
        // implementation's, through JUCE, so the file this studio produces is
        // byte for byte the one Cubase would have produced from the same state.
        //
        // TAKEN NOW RATHER THAN WHEN THE DIALOG CLOSES, which is the same rule
        // `duplicateFx` states: what is saved is the effect as it was when the
        // user asked. A dialog can be open for a while and a knob can move
        // while it is, so the two differ; this way the refusals below happen
        // before somebody has typed a filename rather than after, and what
        // lands in the file is the sound they were listening to when they
        // reached for Save.
        const auto bytes = client->getPreset();

        if (bytes.getSize() == 0)
        {
            refusePreset (title, "This plug-in didn't hand over its settings.");
            return;
        }

        // REFUSING TO WRITE A FILE WE WOULD REFUSE TO READ. Nothing is expected
        // to fail here, which is the reason to check: a preset this studio
        // saves and then will not open is the worst outcome this feature has,
        // and it would be discovered weeks later by somebody reaching for a
        // tone. Checked at the moment it can still be reported.
        PluginPreset::Contents contents;
        const auto problem = PluginPreset::read ((const unsigned char*) bytes.getData(),
                                                 (long long) bytes.getSize(), contents);

        if (problem != PluginPreset::Problem::none)
        {
            // A VST3 with nothing to remember is its own case and gets its own
            // sentence. storeComponentState passes getState through a check that
            // accepts kNotImplemented, so an analyser or a utility plugin
            // produces a perfectly formed preset with an empty component chunk.
            // There is nothing to save, which is worth saying plainly rather
            // than through a sentence about an invalid file.
            const bool nothingToSave = problem == PluginPreset::Problem::emptyComponentState
                                    || problem == PluginPreset::Problem::noComponentState;

            refusePreset (title, nothingToSave
                                   ? juce::String ("This plug-in has no settings to save.")
                                   : juce::String ("The settings this plug-in produced are not a "
                                                   "valid preset, so they were not written. ")
                                         + PluginPreset::describe (problem));
            return;
        }

        auto folder = presetFolder (*plugin, true);

        if (folder == juce::File())
        {
            refusePreset (title, "This plug-in doesn't report a name that can be used as a folder.");
            return;
        }

        folder.createDirectory();

        // LEGALISED, because getChildFile reads its argument as a path. A plugin
        // reporting "A/B Comp" would otherwise open the dialog on a subdirectory
        // that does not exist, and one reporting "Pro:Q 3" would name a Windows
        // file that cannot be created, so somebody presses Save on the dialog's
        // own default and is told only that it could not be written. The folder
        // was already legalised one function up and the filename was not, which
        // an audit caught. Ardour legalises the preset name too, in
        // VST3PI::save_state.
        const auto safeName = juce::String (PluginPreset::legalise (name.toStdString()));
        const auto leaf = (safeName.isEmpty() ? juce::String ("Preset") : safeName)
                            + "." + PluginPreset::kExtension;
        const auto suggested = folder.getChildFile (leaf);

        presetChooser = std::make_unique<juce::FileChooser> ("Save a preset for " + name, suggested,
                                                            juce::String ("*.") + PluginPreset::kExtension);

        juce::Component::SafePointer<MixerComponent> safe (this);

        presetChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                        | juce::FileBrowserComponent::canSelectFiles
                                        | juce::FileBrowserComponent::warnAboutOverwriting,
                                    [safe, bytes, title] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            auto file = fc.getResult();

            if (file == juce::File())
                return;             // cancelled

            // The extension is put back rather than trusted from the dialog.
            // A preset saved as "Crunch" with no suffix is a file Ardour's own
            // filter, and this studio's, will not list, so the tone is on disk
            // and invisible.
            if (! file.hasFileExtension (PluginPreset::kExtension))
                file = file.withFileExtension (PluginPreset::kExtension);

            file.getParentDirectory().createDirectory();

            // Checked, because JUCE reports a short write by returning false
            // and leaves the file there: a half written preset is a file that
            // looks saved and will not load.
            if (! file.replaceWithData (bytes.getData(), bytes.getSize()))
                refusePreset (title, "Couldn't write " + file.getFullPathName());
        });
    }

    void loadPreset (int insertIndex, int slotIndex)
    {
        auto* plugin = engine.getFx (insertIndex, slotIndex);

        if (plugin == nullptr)
            return;

        if (plugin->getVST3Client() == nullptr)
            return;

        const auto name = plugin->getName();
        auto folder = presetFolder (*plugin, false);

        presetChooser = std::make_unique<juce::FileChooser> ("Load a preset for " + name,
                                                            folder == juce::File() ? juce::File() : folder,
                                                            juce::String ("*.") + PluginPreset::kExtension);

        juce::Component::SafePointer<MixerComponent> safe (this);

        presetChooser->launchAsync (juce::FileBrowserComponent::openMode
                                        | juce::FileBrowserComponent::canSelectFiles,
                                    [safe, insertIndex, slotIndex] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();

            if (safe != nullptr && file.existsAsFile())
                safe->applyPreset (insertIndex, slotIndex, file);
        });
    }

    /** Reads a preset, checks it belongs to this plugin, applies it, and puts
        everything that was caching the old parameter values back in step.

        The order matters and each step is here because leaving it out is
        silent. */
    void applyPreset (int insertIndex, int slotIndex, const juce::File& file)
    {
        auto* plugin = engine.getFx (insertIndex, slotIndex);

        if (plugin == nullptr)
            return;

        auto* client = plugin->getVST3Client();

        if (client == nullptr)
            return;

        const auto title = "Couldn't load " + file.getFileName();

        // Asked again here, not only when the menu was built. A file dialog can
        // be open for as long as somebody takes to find a preset, and a bounce
        // started meanwhile would otherwise have this change a plugin partway
        // through the render. See the menu for what that costs.
        if (engine.isRenderingOffline())
        {
            refusePreset (title, "A mixdown is being exported. Loading a preset now would change "
                                 "the plug-in partway through the file. Try again once it has "
                                 "finished.");
            return;
        }

        // A ceiling before the file is read into memory rather than after. A
        // preset is a plugin's parameters and nothing here has ever been more
        // than a few kilobytes; a quarter of a gigabyte is far above anything
        // plausible and far below a file that would take the studio down
        // trying to hold it. No standard sets a limit, so this is the studio's
        // own and is stated as one.
        if (file.getSize() > 256ll * 1024ll * 1024ll)
        {
            refusePreset (title, "That file is far too large to be a plug-in preset.");
            return;
        }

        juce::MemoryBlock bytes;

        if (! file.loadFileAsData (bytes))
        {
            refusePreset (title, "Couldn't read that file.");
            return;
        }

        PluginPreset::Contents contents;
        const auto problem = PluginPreset::read ((const unsigned char*) bytes.getData(),
                                                 (long long) bytes.getSize(), contents);

        if (problem != PluginPreset::Problem::none)
        {
            refusePreset (title, PluginPreset::describe (problem));
            return;
        }

        // WHOSE PRESET IS THIS. The chunk payloads are opaque bytes from the
        // plugin's own getState, so the class ID in the header is the only
        // thing between this and handing one plugin's serialised state to
        // another plugin's setState.
        //
        // The plugin's own identity is read by asking it to write a preset and
        // taking the class ID out of that, rather than by reaching for its
        // IComponent and the Steinberg headers behind it. It costs one state
        // serialisation on a deliberate user action and it keeps this file free
        // of the SDK, and what it compares is the identity the plugin itself
        // writes, which is the one a saved preset would have carried.
        //
        // THE HEADER ONLY, through readClassId rather than read. Running the
        // plugin's own preset through the whole file check asks the wrong
        // question of it: a VST3 with no persistent state writes a valid preset
        // with an empty component chunk, so read would report
        // emptyComponentState and this would refuse every preset load for such
        // a plugin while its class ID sat correctly in bytes 8 to 39. An audit
        // found that, and the answer is to ask only what is being asked.
        const auto own = client->getPreset();
        std::array<char, (std::size_t) PluginPreset::kClassIdSize> mine {};

        if (own.getSize() == 0
            || PluginPreset::readClassId ((const unsigned char*) own.getData(),
                                          (long long) own.getSize(), mine) != PluginPreset::Problem::none)
        {
            refusePreset (title, "This plug-in didn't say which plug-in it is, so the preset "
                                 "couldn't be checked against it.");
            return;
        }

        if (! PluginPreset::classIdMatches (contents.classId.data(), mine.data()))
        {
            refusePreset (title, PluginPreset::describe (PluginPreset::Problem::wrongPlugin));
            return;
        }

        // NO GRAPH LOCK AROUND THIS, deliberately. Steinberg annotate setState
        // as legal while the plugin is processing, and a plugin is responsible
        // for its own state there; every studio loads a preset into a running
        // plugin. Taking the lock would mean holding it for however long a
        // plugin takes to swallow a preset, and the audio thread only ever
        // tries that lock, so a slow plugin would become dropped blocks.
        if (! client->setPreset (bytes))
        {
            // The checks above have already established that this is a valid
            // preset for this plugin, so reaching here means the plugin itself
            // refused it.
            refusePreset (title, "This plug-in wouldn't take that preset.");
            return;
        }

        // THE RESCAN STEINBERG MAKE THE HOST RESPONSIBLE FOR, which JUCE's
        // setPreset does not do. "After loading a preset, the host is
        // responsible to rescan the parameters values (from the controller
        // part)": VST3PluginInstance::setPreset returns loadPreset directly,
        // while setStateInformation reaches the same rescan through
        // setComponentStateAndResetParameters. And a VST3 parameter's getValue
        // returns a host side cache, so without this every parameter the studio
        // can read still holds its pre preset value while the plugin sounds
        // like the preset.
        //
        // WHAT THAT CACHE ACTUALLY FEEDS, corrected after an audit, because the
        // first version of this comment named a mechanism that cannot run here.
        // It said a stale cache would let applyModulation drag a modulated
        // parameter back off the preset. applyModulation iterates channelSlots
        // only and matches only AutoTargetKind::channelParam, and FxSlot carries
        // no modulation members at all, so no modulator can reach an insert
        // effect's parameters, which is the only place these commands are
        // offered. Automation is not affected either: applyCurve compares
        // against the engine's own lastAuto and never against getValue.
        //
        // What the stale cache really costs is every readout: the generic
        // parameter editor that a plugin with no interface of its own is shown
        // through, the value an automation lane displays, modulation learn, and
        // MIDI remote takeover, which decides what a hardware fader has to pass
        // through by comparing against the parameter it is mapped to. All four
        // would be reading numbers the plugin no longer holds. Visible, and
        // worth two state calls.
        //
        // One limit on it, which is JUCE's rather than this studio's:
        // appendStateFrom appends the IComponent element only when getState
        // returns kResultTrue, and setStateInformation reaches the rescan only
        // when that element is present. So for a plugin whose getState does not
        // answer, the rescan is skipped in silence and those four readouts stay
        // stale. Nothing here can do better without the Steinberg headers.
        //
        // getStateInformation reads live from the component and the controller,
        // so the bytes going back in are the preset's own and the plugin's state
        // does not move. What it buys is the rescan. Building JUCE's internal
        // state container by hand to skip the second write was considered and
        // refused: those tag names are a library internal, and a rename there
        // would leave a preset that parses, applies nothing and reports success.
        juce::MemoryBlock restored;
        plugin->getStateInformation (restored);

        if (restored.getSize() > 0)
            plugin->setStateInformation (restored.getData(), (int) restored.getSize());

        // And the studio's own record of what automation last wrote, which the
        // rescan above knows nothing about. See AudioEngine::forgetAutomationFor
        // for what goes wrong without it.
        engine.forgetAutomationFor (insertIndex, slotIndex);

        refresh();

        if (onEdited)
            onEdited();
    }

    std::unique_ptr<juce::FileChooser> presetChooser;

    //=========================================================================
    // EFFECT CHAINS
    //
    // A preset for one plugin is a `.vstpreset` and is above. This is the tier
    // above that: the whole rack, which is what a person actually builds. A
    // vocal chain is four plugins in an order, two of them blended and one
    // bypassed, and before this it existed inside one `.ahp` file and nowhere
    // else, so carrying it to the next song meant opening the old project and
    // rebuilding the rack slot by slot.
    //
    // What a chain carries, what it deliberately leaves out, where the
    // behaviour comes from and why a missing plugin keeps its slot are all in
    // `FxChain.h`, with the manual sections they were taken from. What is here
    // is the three things only this class can do: see the whole of which slots
    // are spoken for, turn the rack into elements and back, and ask for the
    // plugins.
    //=========================================================================

    /** Where a chain lives.

        The studio's own folder, because the format is the studio's own: there
        is nowhere sanctioned to file one, the way `PluginPreset` has
        `$COMPANY/$PLUGIN-NAME` to file a `.vstpreset` in. Beside the autosave,
        under the same `ALLHAILPAN Studio` folder in Documents that
        `ProjectIO::autosaveFile` already uses, so everything this studio keeps
        for a person is in one place they can back up. Both references that
        name a location do the same thing: REAPER keeps chains in `FXChains`
        under its resource path, Cubase in `FX Chain Presets` under Documents
        or Library. */
    static juce::File chainFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("ALLHAILPAN Studio")
                   .getChildFile (FxChain::kFolderName);
    }

    static void refuseChain (const juce::String& title, const juce::String& why)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::WarningIcon)
                                          .withTitle (title)
                                          .withMessage (why)
                                          .withButton ("OK"),
                                      nullptr);
    }

    /** Whether anything about the rack may be changed from here at all.

        The same refusal the per plugin presets carry and for the same reason:
        `renderOffline` holds the graph lock for the whole of a render on its
        own thread while the mixer stays live, so a chain loaded into the
        middle of a bounce would put the old rack in the file up to that moment
        and the new one after it, with nothing to say so, and exporting again
        would give a different file. That is the playback against export
        divergence CLAUDE.md calls among the worst bugs a studio can have.

        Asked at the menu and again at the moment of applying, because a file
        dialog can be open for minutes and a bounce can start while it is. */
    bool chainChangesRefused (juce::String& why) const
    {
        if (engine.isRenderingOffline())
        {
            why = "Effect chains aren't available while a mixdown is exporting.";
            return true;
        }

        return false;
    }

    /** The rack, as elements. */
    void saveChain (int insertIndex)
    {
        if (! juce::isPositiveAndBelow (insertIndex, kNumInserts))
            return;

        const auto title = juce::String ("Couldn't save the effect chain");

        juce::String why;
        if (chainChangesRefused (why))
        {
            refuseChain (title, why);
            return;
        }

        auto& ctl = engine.insert (insertIndex);

        auto root = std::make_unique<juce::XmlElement> (FxChain::kRootTag);
        root->setAttribute ("version", FxChain::kFormatVersion);

        int written = 0;

        for (int k = 0; k < kNumFxSlots; ++k)
        {
            auto* plugin = engine.getFx (insertIndex, k);

            // A plugin this computer does not have is saved as well, verbatim.
            // That is Ardour's stated guarantee for the same situation, and
            // leaving such a slot out would be this feature's own worst fault
            // arriving at save time instead of load time: the chain would come
            // back one effect short and every effect after it one slot early.
            std::shared_ptr<juce::XmlElement> missing;
            if (auto it = project.missingFx.find (insertIndex * kNumFxSlots + k);
                it != project.missingFx.end())
                missing = it->second;

            if (plugin == nullptr && missing == nullptr)
                continue;

            auto* slot = root->createNewChildElement (FxChain::kSlotTag);
            slot->setAttribute ("slot", k);
            slot->setAttribute ("bypass", ctl.bypass[(size_t) k].load() ? 1 : 0);

            // Written only when there is any, exactly as `ProjectIO` writes the
            // same attribute, so that an ordinary slot carries no attribute and
            // an absent one reads as the whole of the processed signal. See
            // `FxChain::defaultDry` for the trap on the other side of this.
            if (ctl.fxDry[(size_t) k].load() > SlotMix::noDry)
                slot->setAttribute ("dry", (double) ctl.fxDry[(size_t) k].load());

            ProjectIO::writePlugin (*slot, plugin, missing);
            ++written;
        }

        if (written == 0)
        {
            refuseChain (title, "This insert has no effects in it yet.");
            return;
        }

        auto name = ctl.name;
        if (name.isEmpty())
            name = insertIndex == 0 ? "Master" : "Insert " + juce::String (insertIndex);

        // LEGALISED, for the reason the per plugin preset's own note gives:
        // getChildFile reads its argument as a path, so an insert somebody has
        // named "Gtr/Vox" would otherwise open the dialog on a subdirectory
        // that does not exist. Reused rather than written again, because two
        // legalisers would be two answers to the same question.
        const auto safeName = juce::String (PluginPreset::legalise (name.toStdString()));
        const auto leaf = (safeName.isEmpty() ? juce::String ("Chain") : safeName)
                            + "." + FxChain::kExtension;

        // NOT created here. `loadChain` states the principle and this used to
        // break it: a folder made as a side effect of opening a dialog is a
        // folder somebody did not ask for, and they may press Cancel. It is
        // created on the way to writing the file instead.
        auto startIn = chainFolder();
        if (! startIn.isDirectory())
            startIn = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);

        chainChooser = std::make_unique<juce::FileChooser> ("Save the effects on " + name + " as a chain",
                                                            startIn.getChildFile (leaf),
                                                            juce::String ("*.") + FxChain::kExtension);

        // Shared rather than copied into a string, so the bytes that reach the
        // file are written by the same `writeTo` a project is written by.
        const std::shared_ptr<juce::XmlElement> shared (std::move (root));

        chainChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                       | juce::FileBrowserComponent::canSelectFiles
                                       | juce::FileBrowserComponent::warnAboutOverwriting,
                                   [shared, title] (const juce::FileChooser& fc)
        {
            auto file = fc.getResult();

            if (file == juce::File())
                return;             // cancelled

            // Put back rather than trusted from the dialog, for the reason the
            // preset's own note gives: a chain saved with no suffix is a file
            // this studio's own filter will not list, so it is on disk and
            // invisible.
            if (! file.hasFileExtension (FxChain::kExtension))
                file = file.withFileExtension (FxChain::kExtension);

            file.getParentDirectory().createDirectory();

            // Through a temporary and then a swap, the way `ProjectIO::save`
            // writes a project, so a write that fails part way leaves the
            // chain that was there rather than a truncated one that looks
            // saved and will not load.
            juce::TemporaryFile temp (file);
            {
                juce::FileOutputStream out (temp.getFile());
                if (! out.openedOk())
                {
                    refuseChain (title, "Couldn't write " + file.getFullPathName());
                    return;
                }

                {
                    juce::GZIPCompressorOutputStream zipped (out, 6);
                    shared->writeTo (zipped);
                    zipped.flush();
                }

                out.flush();

                if (out.getStatus().failed())
                {
                    refuseChain (title, out.getStatus().getErrorMessage());
                    return;
                }
            }

            if (! temp.overwriteTargetFileWithTemporary())
                refuseChain (title, "Couldn't replace " + file.getFullPathName()
                                        + ". Is it open somewhere else?");
        });
    }

    /** One slot of a file, paired with the element the plugin comes out of.

        The arithmetic in `FxChain.h` knows nothing about plugins, so the
        element travels beside the entry rather than inside it. */
    struct ChainSlot
    {
        std::unique_ptr<juce::XmlElement> hosted;
        bool  bypassed = false;
        float dry      = FxChain::defaultDry();
    };

    void loadChain (int insertIndex, FxChain::Mode mode)
    {
        if (! juce::isPositiveAndBelow (insertIndex, kNumInserts))
            return;

        const auto title = juce::String ("Couldn't load the effect chain");

        juce::String why;
        if (chainChangesRefused (why))
        {
            refuseChain (title, why);
            return;
        }

        // Opened on the studio's own folder when there is one, and on Documents
        // when there is not. Nothing is created by browsing: a folder made as a
        // side effect of opening a dialog is a folder somebody did not ask for,
        // and a chain that came from somewhere else is a perfectly ordinary
        // thing to load.
        auto startIn = chainFolder();
        if (! startIn.isDirectory())
            startIn = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);

        chainChooser = std::make_unique<juce::FileChooser> ("Choose an effect chain", startIn,
                                                            juce::String ("*.") + FxChain::kExtension);

        juce::Component::SafePointer<MixerComponent> safe (this);

        chainChooser->launchAsync (juce::FileBrowserComponent::openMode
                                       | juce::FileBrowserComponent::canSelectFiles,
                                   [safe, insertIndex, mode, title] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            const auto file = fc.getResult();
            if (file == juce::File() || ! file.existsAsFile())
                return;             // cancelled

            safe->applyChainFile (file, insertIndex, mode, title);
        });
    }

    /** Reads a chain file and carries it out.

        Separate from the dialog so that everything after the file is chosen is
        one function a reader can follow: read, refuse or plan, empty, then ask
        for the plugins. */
    void applyChainFile (const juce::File& file, int insertIndex, FxChain::Mode mode,
                         const juce::String& title)
    {
        juce::String why;
        if (chainChangesRefused (why))      // asked again: see chainChangesRefused
        {
            refuseChain (title, why);
            return;
        }

        std::unique_ptr<juce::XmlElement> root;
        {
            juce::FileInputStream in (file);
            if (! in.openedOk())
            {
                refuseChain (title, "Couldn't open " + file.getFullPathName());
                return;
            }

            // BOUNDED, rather than read to the end. A small file of compressed
            // nothing expands without limit, and a chain arrives from wherever
            // somebody got it. One byte over the ceiling is asked for so that
            // reaching it can be told from ending exactly on it. See
            // FxChain::kMaxFileBytes, and applyPreset for the same trade.
            juce::GZIPDecompressorInputStream unzipped (&in, false);

            juce::MemoryOutputStream text;
            if (text.writeFromInputStream (unzipped, FxChain::kMaxFileBytes + 1)
                    > FxChain::kMaxFileBytes)
            {
                refuseChain (title, file.getFileName() + " is too large to be an effect chain.");
                return;
            }

            root = juce::parseXML (text.toString());
        }

        if (root == nullptr)
        {
            // Uncompressed, in case someone edited it by hand. Bounded for the
            // reason above: the file on disk is its own ceiling here.
            if (file.getSize() > FxChain::kMaxFileBytes)
            {
                refuseChain (title, file.getFileName() + " is too large to be an effect chain.");
                return;
            }

            root = juce::parseXML (file);
        }

        if (root == nullptr || ! root->hasTagName (FxChain::kRootTag))
        {
            refuseChain (title, file.getFileName() + ": "
                                    + FxChain::describe (FxChain::Problem::notAChain) + ".");
            return;
        }

        // BOTH WAYS. The header says a reader refuses a version it does not know
        // rather than reading it as the version it does know, and this used to
        // test one side of that: `version="0"`, `version="-3"` and a version
        // somebody typed a word into, which `getIntAttribute` reads as 0, were
        // all accepted and read as version 1. An audit caught the claim being
        // stronger than the code.
        const int version = root->getIntAttribute ("version", 0);

        if (version < 1 || version > FxChain::kFormatVersion)
        {
            refuseChain (title, file.getFileName() + ": "
                                    + FxChain::describe (FxChain::Problem::unknownVersion) + ".");
            return;
        }

        FxChain::Chain chain;
        std::vector<ChainSlot> slotsFromFile;

        for (auto* e : root->getChildWithTagNameIterator (FxChain::kSlotTag))
        {
            auto* hosted = e->getChildByName (ProjectIO::hostedTag);

            // A slot with no plugin element in it is not a slot. Skipped rather
            // than refused, because the count it would leave behind is caught
            // by the validation below: a file of nothing but such slots reports
            // that it holds no effects, which is the true thing to say about
            // it.
            if (hosted == nullptr)
                continue;

            // Counted before it is written, so a file claiming more slots than
            // a rack has cannot write past the end of the array on the way to
            // being refused for it.
            if (chain.count >= FxChain::kMaxEntries)
            {
                refuseChain (title, file.getFileName() + ": "
                                        + FxChain::describe (FxChain::Problem::tooManySlots) + ".");
                return;
            }

            ChainSlot slot;
            slot.hosted    = std::make_unique<juce::XmlElement> (*hosted);
            slot.bypassed  = e->getBoolAttribute ("bypass");
            slot.dry       = FxChain::sanitiseDry (e->getDoubleAttribute ("dry",
                                                                         (double) FxChain::defaultDry()));

            chain.entries[chain.count].slot     = e->getIntAttribute ("slot", -1);
            chain.entries[chain.count].bypassed = slot.bypassed;
            chain.entries[chain.count].dry      = slot.dry;
            ++chain.count;

            slotsFromFile.push_back (std::move (slot));
        }

        // THE WHOLE OF THE DECISION, MADE BEFORE ONE PLUGIN IS ASKED TO START.
        // That order is the feature: a landing worked out after a plugin failed
        // would be a landing that depends on what this computer happens to
        // have installed, which is how a chain comes back with its effects one
        // slot early. See FxChain.h.
        const auto plan = FxChain::plan (chain, rackFor (insertIndex), mode);

        if (! plan.ok())
        {
            refuseChain (title, file.getFileName() + ": " + FxChain::describe (plan.problem) + ".");
            return;
        }

        // Emptied first, through the same path the rack's own remove takes, so
        // an open editor window is closed rather than left pointing at a plugin
        // that has gone.
        for (int slot = 0; slot < kNumFxSlots; ++slot)
            if (plan.clear[slot])
                removeFx (insertIndex, slot);

        // EVERY LANE IS LEFT EXACTLY WHERE IT IS, and that is a decision rather
        // than an omission, so it is written down here.
        //
        // An automation curve names an effect parameter as
        // `(insert, fxSlot, paramIndex)`. A replace puts different plugins into
        // those slots, so a lane that drove a compressor's threshold now drives
        // parameter 4 of whatever arrived. Nothing is remapped and nothing is
        // dropped: there is no address to remap one to, since the chain's
        // plugins are not the rack's plugins under another name, and dropping a
        // lane is deleting somebody's work on the strength of a guess.
        //
        // An audit challenged the first version of this reasoning, which was
        // that loading one plugin into one occupied slot already does the same
        // thing. It does, and it is not the same to a user: that gesture
        // rewrites the slot they are pointing at, and this one rewrites up to
        // eight they cannot see. No reference documents a policy for it, which
        // is why none is invented here, and it is recorded in
        // `Research/BACKLOG.md` as an open question rather than left for
        // somebody to find. `Mode::add` does not have the problem at all: it
        // only writes slots that were free, which no lane can be aimed at.
        //
        // What is NOT left alone is the engine's own record of what automation
        // last wrote to a slot, and that needs no call from here:
        // `AudioEngine::setFx` re-seeds it for the incoming plugin under the
        // graph lock. An audit found a `forgetAutomationFor` here doing nothing
        // but taking that lock a second time per slot, with a comment claiming
        // a purpose it could not serve.

        // Superseded if anything else loads a chain into this insert while the
        // plugins are starting. See `chainGeneration`.
        const int generation = ++chainGeneration;

        auto outcome = std::make_shared<ChainOutcome>();
        outcome->outstanding = plan.count;

        for (int i = 0; i < plan.count; ++i)
        {
            const int landing = plan.landing[i];
            auto& slot = slotsFromFile[(std::size_t) i];

            juce::PluginDescription description;

            if (! ProjectIO::describedPlugin (*slot.hosted, description))
            {
                // Nothing to ask for, so the slot is held with what the file
                // said rather than left free. A damaged description is not a
                // reason to move the effects after it.
                outcome->notStarted.add (ProjectIO::pluginName (*slot.hosted));
                holdChainSlot (insertIndex, landing, std::move (slot));
                finishChainLoad (outcome);
                continue;
            }

            juce::MemoryBlock state;
            ProjectIO::hostedState (*slot.hosted, state);

            juce::Component::SafePointer<MixerComponent> safe (this);
            auto held = std::make_unique<juce::XmlElement> (*slot.hosted);
            const bool bypassed = slot.bypassed;
            const float dry     = slot.dry;
            const auto shownAs  = ProjectIO::pluginName (*slot.hosted);

            formats.createPluginInstanceAsync (description, engine.getSampleRate(), engine.getBlockSize(),
                [safe, state, bypassed, dry, insertIndex, landing, generation, outcome, shownAs,
                 kept = std::shared_ptr<juce::XmlElement> (std::move (held))]
                (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String&)
            {
                if (safe == nullptr)
                    return;

                auto& self = *safe;

                // SUPERSEDED, so this instance is dropped and nothing is said.
                // The plan was made against a rack that has since been planned
                // over by another chain, and that chain has emptied the slots
                // it wanted: writing here would put one chain's effect into
                // another chain's rack, and the result would be neither of
                // them. Nothing is reported because the user asked for the
                // second load and got it. No report fires at all for the
                // abandoned one, which is why this returns without finishing
                // it.
                if (generation != self.chainGeneration)
                    return;

                // A BOUNCE THAT STARTED WHILE THE PLUGINS WERE STARTING.
                // `renderOffline` holds the graph lock for the whole of a
                // render on its own thread, and every engine call below takes
                // that lock blocking, so going on here would freeze the
                // message thread on a spin lock for the length of the export
                // with nothing on screen to say why. The checks at the menu
                // and at the moment of applying cannot cover this: a callback
                // arrives later than both. An audit found the gap.
                if (self.engine.isRenderingOffline())
                {
                    outcome->bounced.add (shownAs);
                    self.finishChainLoad (outcome);
                    return;
                }

                // THE RACK MOVED UNDER THE WAIT. The landing was decided before
                // any plugin was asked to start, which is what keeps a slot
                // from moving, and the price of deciding early is that the rack
                // can change before the answer arrives: a move, a remove, or
                // somebody loading an effect into a slot this chain had just
                // emptied. `setFx` would destroy whatever is there, with its
                // editor window still open on it, which is the fault
                // `MainComponent::loadFx` closes by closing the window first
                // and `AudioEngine::applyFxCopy` closes by refusing with "The
                // rack changed while the plugin was starting". Refused here for
                // the same reason, per slot rather than for the whole chain,
                // because the other slots are nobody's mistake.
                if (self.engine.getFx (insertIndex, landing) != nullptr
                    || self.project.missingFx.count (insertIndex * kNumFxSlots + landing) > 0)
                {
                    outcome->rackChanged.add (shownAs);
                    self.finishChainLoad (outcome);
                    return;
                }

                if (instance == nullptr)
                {
                    // THE SLOT IS HELD, NOT DROPPED, and this is the line the
                    // whole feature is about. Every reference that documents
                    // the case keeps the slot: Avid makes the insert inactive
                    // and it retains its position, REAPER leaves it listed in
                    // the chain, and Ardour substitutes a stub whose stated
                    // purpose is that re-saving does not corrupt what it could
                    // not load. The state is kept verbatim so that installing
                    // the plugin and opening the project again brings the
                    // settings back rather than a plugin at its defaults.
                    ChainSlot back;
                    back.hosted   = std::make_unique<juce::XmlElement> (*kept);
                    back.bypassed = bypassed;
                    back.dry      = dry;
                    outcome->notStarted.add (shownAs);
                    self.holdChainSlot (insertIndex, landing, std::move (back));
                    self.finishChainLoad (outcome);
                    return;
                }

                // The state before the listener, for the reason
                // `duplicateFx` sets out: plugins notify their listeners while
                // they restore, and attaching first marks the project dirty
                // for an edit that has not happened yet.
                if (state.getSize() > 0)
                    instance->setStateInformation (state.getData(), (int) state.getSize());

                instance->addListener (&self.edits);

                self.engine.setFx (insertIndex, landing, std::move (instance));

                // AFTER setFx AND NOT BEFORE. setFx clears the bypass and the
                // blend on purpose, because both belong to the effect rather
                // than to the slot it is sitting in, so a chain that set them
                // first would come back with every bypass off and every blend
                // at none. `ProjectIO::load` writes them in this order for the
                // same reason.
                self.engine.setFxBypass (insertIndex, landing, bypassed);
                self.engine.setFxDry (insertIndex, landing, dry);

                self.refresh();

                if (self.onEdited)
                    self.onEdited();

                self.finishChainLoad (outcome);
            });
        }

        refresh();

        if (onEdited)
            onEdited();
    }

    /** What one chain load is still waiting for, and what it will have to say.

        Shared by every callback of one load, because each of them arrives on
        its own turn of the message loop and only the last one knows whether
        there is anything to tell anybody. Without it a chain that could not
        fill three of its slots says nothing at all, which an audit pointed out
        is how a user ends up looking at red rows with no explanation: a project
        load has `LoadReport::missingPlugins` for exactly this and a chain had
        nothing. */
    struct ChainOutcome
    {
        int outstanding = 0;
        juce::StringArray notStarted;    // held: the plugin would not start here
        juce::StringArray rackChanged;   // dropped: the slot was taken while it started
        juce::StringArray bounced;       // dropped: a mixdown began while it started
    };

    /** One entry of a load has settled. Reports once the last of them has.

        Said once per load rather than once per slot, because three boxes in a
        row for one gesture is a studio nobody would read. */
    void finishChainLoad (const std::shared_ptr<ChainOutcome>& outcome)
    {
        if (outcome == nullptr || --outcome->outstanding > 0)
            return;

        juce::StringArray lines;

        if (! outcome->notStarted.isEmpty())
            lines.add ("These effects didn't start on this computer, so their slots are being held with "
                       "their settings kept: " + outcome->notStarted.joinIntoString (", ")
                       + ". If they are installed here, rescan them in Preferences, or save and reopen "
                         "the project, which looks them up by name as well as by where they were.");

        if (! outcome->rackChanged.isEmpty())
            lines.add ("These weren't loaded because their slots were taken while they were starting: "
                       + outcome->rackChanged.joinIntoString (", ") + ".");

        if (! outcome->bounced.isEmpty())
            lines.add ("These weren't loaded because a mixdown started while they were starting: "
                       + outcome->bounced.joinIntoString (", ") + ".");

        if (lines.isEmpty())
            return;

        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle ("The effect chain loaded with something missing")
                                          .withMessage (lines.joinIntoString ("\n\n"))
                                          .withButton ("OK"),
                                      nullptr);
    }

    /** Which chain load is the current one.

        A plain counter rather than a flag, because the question a callback has
        to answer is not "is a load running" but "is the load I belong to still
        the one the user asked for". */
    int chainGeneration = 0;

    /** Keeps a slot whose plugin could not be started.

        The state goes into the same table a project load puts it in, against
        the same key, so everything that already understands such a slot
        understands this one: the rack draws it as "missing: <name>",
        `rackFor` counts it as occupied so no move lands on top of it, and
        `ProjectIO::save` writes it back out. That reuse is the reason a chain
        file carries the project's own `<HOSTED>` elements. */
    void holdChainSlot (int insertIndex, int slot, ChainSlot&& from)
    {
        // Unreachable today, because every rack in this studio is kNumFxSlots
        // deep and the plan refuses anything past it. Asserted rather than
        // returned quietly all the same: losing a slot is the one failure this
        // whole feature exists to prevent, so if it ever becomes reachable it
        // should stop a developer rather than a user.
        if (! juce::isPositiveAndBelow (slot, kNumFxSlots) || from.hosted == nullptr)
        {
            jassertfalse;
            return;
        }

        project.missingFx[insertIndex * kNumFxSlots + slot] = std::move (from.hosted);

        // The blend and the bypass are both put back, which is more than a
        // project load does for a missing plugin: it reads the blend and
        // leaves the bypass, and that asymmetry is a recorded open question
        // about the project path rather than something to inherit here. A
        // chain is new, so it gets the answer that loses nothing.
        engine.setFxBypass (insertIndex, slot, from.bypassed);
        engine.setFxDry (insertIndex, slot, from.dry);

        refresh();

        if (onEdited)
            onEdited();
    }

    void showChainMenu()
    {
        const auto rack = rackFor (selected);
        auto name = engine.insert (selected).name;
        if (name.isEmpty())
            name = selected == 0 ? "Master" : "Insert " + juce::String (selected);

        juce::PopupMenu menu;

        juce::String why;
        if (chainChangesRefused (why))
        {
            menu.addItem (1, "Effect chains are not available while a mixdown is exporting",
                          false, false);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (chainButton),
                                [] (int) {});
            return;
        }

        // Named for what each one does rather than for where it came from, and
        // there are two of them because the references disagree about which a
        // single "load" would mean: Cubase overwrites the rack, REAPER's item
        // is called "Add FX Chain" and adds to it. A user reads the verb here
        // instead of finding out afterwards.
        menu.addItem (1, "Save the effects on " + name + " as a chain...",
                      rack.freeCount() < rack.slots, false);
        menu.addSeparator();
        menu.addItem (2, "Load a chain, replacing these effects...");
        // ROOM AFTER THE RACK, NOT FREE SLOTS, and an audit caught the
        // difference. A rack holding one effect in slot 7 has seven free slots
        // and nowhere at all to add a chain, so asking `freeCount` offered the
        // item, let somebody browse for a file, and then told them there were
        // not enough free slots while they were looking at seven of them.
        menu.addItem (3, "Add a chain after these effects...",
                      FxChain::firstSlotAfterRack (rack) < rack.slots, false);

        juce::Component::SafePointer<MixerComponent> safe (this);
        const int insert = selected;    // the rack the menu was opened on, not
                                        // whichever one is selected when it closes

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (chainButton),
                            [safe, insert] (int result)
        {
            if (safe == nullptr || result == 0)
                return;

            if (result == 1)
                safe->saveChain (insert);
            else if (result == 2)
                safe->loadChain (insert, FxChain::Mode::replace);
            else if (result == 3)
                safe->loadChain (insert, FxChain::Mode::add);
        });
    }

    std::unique_ptr<juce::FileChooser> chainChooser;

    void showSlotMenu (int slot)
    {
        const auto rack = rackFor (selected);
        if (! rack.isOccupied (slot))
            return;

        juce::PopupMenu menu;

        // A move is refused outright while anything is recording, which is the
        // one restriction Avid documents on this gesture. Said here rather than
        // left to the engine's refusal, because a menu item that is offered,
        // chosen, and then silently does nothing is a studio that looks broken:
        // the reason is the point, and it is also a reason that goes away on
        // its own as soon as the take ends.
        if (engine.isRecordingAudio() || engine.isRecordingMidi())
        {
            menu.addItem (1, "Moving or duplicating an effect is not available while recording",
                          false, false);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (slots[slot]),
                                [] (int) {});
            return;
        }

        // Named the way the one studio that documents a menu for this names
        // them: Image-Line's "Move Up" moves the effect one slot up, and
        // "Move Down" one slot down. One slot, not one effect, so a move into
        // a gap is a move into the gap.
        menu.addItem (1, "Move up",   slot > 0,                 false);
        menu.addItem (2, "Move down", slot + 1 < rack.slots,     false);

        juce::PopupMenu toSlot;
        for (int k = 0; k < rack.slots; ++k)
            toSlot.addItem (100 + k, "Slot " + juce::String (k + 1), k != slot, false);
        menu.addSubMenu ("Move to slot", toSlot);

        juce::PopupMenu toInsert;
        for (int i = 0; i < kNumInserts; ++i)
        {
            if (i == selected)
                continue;

            // Insert 0 is the master, which is a destination like any other:
            // moving a limiter to the master is the ordinary reason somebody
            // would reach for this.
            auto name = engine.insert (i).name;
            if (name.isEmpty())
                name = i == 0 ? "Master" : "Insert " + juce::String (i);

            toInsert.addItem (200 + i, name, appendSlot (i) >= 0, false);
        }
        menu.addSubMenu ("Move to insert", toInsert);

        // A duplicate names its destination the same way a move does, and for
        // the same reason: no manual in any of the ten studios read describes a
        // duplicate that chooses its own slot, and every documented one lands
        // where it is dropped. "Duplicate to slot" is that. "Duplicate to
        // insert" cannot be, because a menu has no drop position in another
        // rack, so it lands after everything already in that one, which is this
        // project's own rule and is the same one "Move to insert" uses. See
        // `FxMove.h` and `appendSlot`.
        menu.addSeparator();

        // Two reasons a duplicate cannot be offered at all, and both are said
        // rather than left to the engine's refusal, for the reason the
        // recording case gives above: an item that is offered, chosen, and then
        // silently does nothing is a studio that looks broken.
        const bool missing = engine.getFx (selected, slot) == nullptr;
        const bool hasRoom = rack.freeCount() > 0;

        if (missing)
        {
            menu.addItem (3, "This effect is not installed on this computer, so it cannot be duplicated",
                          false, false);
        }
        else
        {
            juce::PopupMenu copyToSlot;
            for (int k = 0; k < rack.slots; ++k)
            {
                // Its own slot included, and that is not an oversight. A
                // duplicate dropped where the original sits takes its place and
                // the original is carried aside to make the room, which is
                // Steinberg's documented rule for a copy onto an occupied slot
                // and is the drop somebody is most likely to try.
                //
                // Carried aside, not pushed down: which side of the duplicate
                // the original ends up on depends on where the rack's free slot
                // is, and this comment said "one slot later" until an audit
                // measured the case with no room below. `FxMove.h` carries the
                // measurement. Either way the automation stays on the original,
                // which is the part a user would notice.
                copyToSlot.addItem (300 + k, "Slot " + juce::String (k + 1), hasRoom, false);
            }
            menu.addSubMenu ("Duplicate to slot", copyToSlot, hasRoom);

            juce::PopupMenu copyToInsert;
            for (int i = 0; i < kNumInserts; ++i)
            {
                auto name = engine.insert (i).name;
                if (name.isEmpty())
                    name = i == 0 ? "Master" : "Insert " + juce::String (i);

                // Its own insert included here too, where the move's submenu
                // leaves it out: a duplicate onto the rack it came from is a
                // real thing to want, and it lands after everything already in
                // that rack rather than on a slot the user picked, which is
                // what the submenu above is for.
                copyToInsert.addItem (400 + i, name, appendSlot (i) >= 0, false);
            }
            menu.addSubMenu ("Duplicate to insert", copyToInsert);
        }

        // ---- presets ----
        // A plugin's own settings, saved where every other studio looks for
        // them. Offered from the slot rather than from the plugin's window
        // because the window is opened with nothing but the processor, and the
        // rack is where the studio knows which insert and slot this is: a
        // preset load has to tell automation to forget what it last wrote, and
        // that is addressed by insert and slot.
        menu.addSeparator();

        // Why this can be unavailable, said rather than left to fail, and said
        // accurately. The commands go through JUCE's VST3 extension, so they
        // cover hosted VST3s and nothing else. An earlier version of this said
        // PAN One was the only plugin that reached the message and that such a
        // plugin "keeps its presets in its own panel", which an audit showed is
        // wrong on two of the three platforms: CMakeLists turns on AU hosting
        // on macOS and LV2 hosting on Linux, and getVST3Client is null for both,
        // so every Audio Unit and every LV2 would have been told something
        // untrue about where its presets are. Scope rather than impossibility:
        // JUCE exposes getAudioUnitClient and VSTClient::saveToFXBFile, and
        // reaching them is a job of its own.
        auto* presetPlugin = engine.getFx (selected, slot);
        const bool isVst3 = presetPlugin != nullptr && presetPlugin->getVST3Client() != nullptr;

        // AND NOT DURING A BOUNCE. renderOffline holds the graph lock for the
        // whole of a render, on its own thread, while the mixer stays live, so
        // this is the one path in the studio that could change what a plugin
        // does in the middle of one: the file would carry the old settings up to
        // the moment of the load and the new ones after it, with nothing to say
        // so, and exporting again would give a different file. That is the
        // playback against export divergence CLAUDE.md calls among the worst
        // bugs a studio can have, and every other path that changes a plugin
        // takes the graph lock and so waits for the render instead. Refused
        // here, and again at the moment of applying, because a file dialog can
        // be open for minutes and a bounce can start while it is.
        const bool bouncing = engine.isRenderingOffline();

        if (! isVst3 || bouncing)
        {
            menu.addItem (499, missing    ? "This effect is not installed, so it has no presets"
                                 : bouncing ? "Presets are not available while a mixdown is exporting"
                                            : "Presets are only available for VST3 plug-ins",
                          false, false);
        }
        else
        {
            menu.addItem (500, "Save preset...");
            menu.addItem (501, "Load preset...");
        }

        juce::Component::SafePointer<MixerComponent> safe (this);
        const int from   = slot;
        const int insert = selected;   // the rack the menu was opened on, not
                                       // whichever one is selected when it closes
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (slots[slot]),
                            [safe, from, insert] (int result)
        {
            if (safe == nullptr || result == 0)
                return;

            if (result == 500)
                safe->savePreset (insert, from);
            else if (result == 501)
                safe->loadPreset (insert, from);
            else if (result == 1)
                safe->moveFx (insert, from, insert, from - 1);
            else if (result == 2)
                safe->moveFx (insert, from, insert, from + 1);
            else if (result >= 100 && result < 200)
                safe->moveFx (insert, from, insert, result - 100);
            else if (result >= 200 && result < 200 + kNumInserts)
            {
                const int destination = result - 200;

                // Asked again rather than remembered from when the menu was
                // built: the rack it lands in is the rack as it is now.
                const int landing = safe->appendSlot (destination);
                if (landing >= 0)
                    safe->moveFx (insert, from, destination, landing);
            }
            else if (result >= 300 && result < 300 + FxMove::maxSlots)
            {
                safe->duplicateFx (insert, from, insert, result - 300);
            }
            else if (result >= 400 && result < 400 + kNumInserts)
            {
                const int destination = result - 400;
                const int landing     = safe->appendSlot (destination);
                if (landing >= 0)
                    safe->duplicateFx (insert, from, destination, landing);
            }
        });
    }

    /** The VCA masters: four faders, each scaling whichever strips are
        assigned to it. See VcaGroup.h for what a VCA is and why it is a VCA
        rather than a route group.

        It sits beside the master rather than in the scrolling grid, because it
        is not an insert: it has no effects, no sends, no input and no meter,
        and putting it in the grid would make it look like one of the sixteen
        strips while behaving like none of them.

        **The fader is the strip's own `LevelSlider`**, which is the same law,
        the same printer and the same parser. A mixer with one gain law is the
        point, and it means a figure typed into a VCA means exactly what the
        same figure means on the fader of the strip it is scaling.

        Each column says how many strips are under it. Without that there is no
        way to tell a master that is doing something from one that is doing
        nothing, and a fader that silently affects nothing is a control that
        invites somebody to wonder why the mix did not change. */
    struct VcaPanel  : public juce::Component
    {
        VcaPanel (MixerComponent& o) : owner (o)
        {
            title.setText ("VCA masters", juce::dontSendNotification);
            title.setColour (juce::Label::textColourId, Ahp::muted);
            title.setFont (juce::FontOptions (11.5f));
            title.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (title);

            for (int v = 0; v < Vca::numVcas; ++v)
            {
                auto* name = names.add (new juce::Label());
                name->setText ("VCA " + juce::String (v + 1), juce::dontSendNotification);
                name->setColour (juce::Label::textColourId, Ahp::bone);
                name->setFont (juce::FontOptions (11.5f, juce::Font::bold));
                name->setJustificationType (juce::Justification::centred);
                addAndMakeVisible (name);

                auto* count = counts.add (new juce::Label());
                count->setColour (juce::Label::textColourId, Ahp::muted);
                count->setFont (juce::FontOptions (10.0f));
                count->setJustificationType (juce::Justification::centred);
                addAndMakeVisible (count);

                auto* fader = faders.add (new LevelSlider());
                fader->setSliderStyle (juce::Slider::LinearVertical);
                fader->setTextBoxStyle (juce::Slider::TextBoxBelow, false, readoutW, readoutH);
                styleReadout (*fader);

                // No step, for the reason the strip's fader gives at length:
                // JUCE quantises a typed value after the parser returns it, and
                // with a step on a law that is piecewise linear in decibels a
                // third of the figures the readout can print come back as a
                // different figure.
                fader->setRange (FaderLaw::minPosition, FaderLaw::maxPosition, ControlText::levelStep);
                fader->setValue (owner.engine.getVcaPosition (v), juce::dontSendNotification);

                // Back to exactly unity, where a VCA multiplies by exactly
                // one, which is the same gesture the strip's fader offers and
                // the same one Logic's option click and Ardour's
                // set_default_value both perform.
                fader->setDoubleClickReturnValue (true, Vca::unityPosition);
                fader->setColour (juce::Slider::trackColourId, Ahp::panel3);
                fader->setColour (juce::Slider::thumbColourId, Ahp::bone);
                fader->onValueChange = [this, v]
                {
                    owner.engine.setVcaPosition (v, faders[v]->getValue());
                    owner.edited();
                };

                addAndMakeVisible (fader);
            }

            refresh();
        }

        void refresh()
        {
            for (int v = 0; v < Vca::numVcas; ++v)
            {
                faders[v]->setValue (owner.engine.getVcaPosition (v), juce::dontSendNotification);

                // Counted off the strips rather than held anywhere. A list on
                // the master would be a second representation of the same
                // fact, free to disagree with the assignment on the strip,
                // which is the shape of fault this project keeps meeting.
                int members = 0;
                for (int i = 1; i < kNumInserts; ++i)
                    if (owner.engine.getInsertVca (i) == v)
                        ++members;

                juce::String label ("no strips");

                if (members > 0)
                {
                    label = juce::String (members);
                    label += members == 1 ? " strip" : " strips";
                }

                counts[v]->setText (label, juce::dontSendNotification);

                // Greyed when nothing is under it, so a master that cannot do
                // anything looks like one. Still movable, because its position
                // is saved and somebody may be setting it up before assigning.
                faders[v]->setColour (juce::Slider::thumbColourId,
                                      members == 0 ? Ahp::muted : Ahp::bone);

                // Built as a String from the start because the text is long
                // enough to want appending to, not because the operator is in
                // doubt. An earlier version of this comment said the file
                // cannot be compiled here to find out which overload applies,
                // which an audit disproved twice over: 9.0.3 declares
                // `operator+ (const char*, const String&)` at juce_String.h
                // line 1407, and this same panel relies on it twenty lines
                // above. A stated reason the code beside it disregards is how
                // the next person deletes the wrong one of the two.
                juce::String tip ("A VCA master. It scales every strip assigned to it without "
                                  "moving their own faders, so the balance you set inside the "
                                  "group is untouched. Assign a strip to it from that strip's "
                                  "right click menu. Unity is exactly no change, and double "
                                  "clicking returns it there.");

                if (members == 0)
                    tip += " Nothing is assigned to this one yet, so it is doing nothing.";

                faders[v]->setTooltip (tip);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 10);

            title.setBounds (r.removeFromTop (16));
            r.removeFromTop (4);

            const int columnW = r.getWidth() / Vca::numVcas;

            for (int v = 0; v < Vca::numVcas; ++v)
            {
                auto column = r.removeFromLeft (v == Vca::numVcas - 1 ? r.getWidth() : columnW);
                column = column.reduced (2, 0);

                names[v]->setBounds (column.removeFromTop (14));
                counts[v]->setBounds (column.removeFromTop (12));
                column.removeFromTop (4);
                faders[v]->setBounds (column);
            }
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (Ahp::panel2);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            g.setColour (Ahp::line);
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
        }

        MixerComponent& owner;
        juce::Label title;
        juce::OwnedArray<juce::Label>  names, counts;
        juce::OwnedArray<LevelSlider>  faders;
    };

    // Set by the main window so the strip menu can clear a rack
    friend class MainComponent;
    std::function<void (int insert, int slot)> removeFxCallback;
    void removeFx (int insert, int slot) { if (removeFxCallback) removeFxCallback (insert, slot); }

    // Taller than it was by the input menu and the arm button together.
    bool offeredADefaultInput = false;

    // Taller than it was by the input menu and the arm button together.
    // Taller than it was by the height of the solo button and its gap, so
    // that adding solo did not come out of the fader's travel.
    // 315 rather than 297 because the monitoring override under the arm takes
    // 18 pixels of the strip: a 2 pixel gap, the 16 pixel button, and then the
    // 3 pixel gap that used to sit under the arm, which moved below it.
    //
    // Checked by adding it up rather than by looking, because the comment two
    // paragraphs down says what happens when nobody does: the controls above
    // the pan knob now take 20 + 12 + 19 + 2 + 16 + 2 + 16 + 3 + 26 + 2 + 15
    // + 4 = 137 pixels out of an inner height of 315 - 12 = 303, leaving 166
    // for the pan, the buttons, the readout, the meter and the fader. Before
    // this they took 119 out of 285, which leaves the same 166. So the fader
    // and the meter are untouched, which is the property that matters and the
    // one an audit had to measure last time.
    // 297 rather than 250 because the input stage above the pan knob takes 47
    // pixels of the strip: 26 for the trim, 2, 15 for the polarity row and 4.
    // Strip::resized takes from the top in sequence and gives the fader
    // whatever is left, so adding controls without adding height is a quiet
    // regression in the fader and the meter rather than a layout that breaks:
    // an audit measured the fader at 33 pixels and the meter at 29, against 80
    // and 76 before, which puts the whole +10 dB above unity into 8 pixels of a
    // control whose interval is 0.001. The grid below scrolls, so the height
    // costs nothing but the scroll.
    // 315 before the readouts, and taller by three of them: the pan and the
    // trim each grew by one under the knob, and the fader's own readout row
    // went from the 14 pixels `paint` drew a figure into to the 18 a JUCE text
    // box needs for its font. The grid these sit in scrolls, so the cost is
    // scrolling sooner rather than a control going missing.
    // Taller again by 34 + readoutH, which is the width knob's own 30, the
    // readout under it and the 4 pixel gap below that, because `Strip::resized`
    // takes from the top in sequence and gives the fader whatever is left. The
    // comment above says what happens when a control is added without the
    // height: not a layout that breaks, but a quiet regression in the fader and
    // the meter, measured once at 33 pixels of fader for a control whose
    // interval is 0.001.
    //
    // Added up rather than looked at, the way the paragraph above insists. The
    // controls above the pan knob now take 20 + 12 + 19 + 2 + 16 + 2 + 16 + 3
    // + 26 + readoutH + 2 + 15 + 4 + 30 + readoutH + 4 = 171 + 2 * readoutH, out
    // of an inner height of stripH - 12 = 341 + 3 * readoutH, which leaves
    // 170 + readoutH. Before this control it was 137 + readoutH out of
    // 307 + 2 * readoutH, which leaves the same 170 + readoutH. So the pan, the
    // buttons, the readouts, the meter and the fader are untouched to the
    // pixel, which is the property that matters and the one an audit had to
    // measure last time.
    static constexpr int stripW = 66, stripH = 315 + 2 * readoutH + 4 + 34 + readoutH, gap = 6;

    // The master column, which is wider than an insert's because the control
    // room sits under it and its buttons go in pairs.
    static constexpr int masterW = 112, controlRoomH = 104;

    // The VCA column. Four faders, each needing the `readoutW` its typed
    // readout needs, plus the gaps between them and the panel's own inset:
    // 4 * (42 + 4) + 12 comes to 196. It is not in the scrolling grid, so this
    // width comes off the grid's and the grid scrolls sooner, which is the same
    // trade the strip height already makes.
    static constexpr int vcaW = 196;

    AudioEngine& engine;
    Project&     project;
    juce::AudioPluginFormatManager& formats;
    juce::AudioProcessorListener&   edits;     // must outlive every plugin made here
    int selected = 0;

    std::unique_ptr<Strip>  master;
    std::unique_ptr<ControlRoomPanel> controlRoom;
    std::unique_ptr<VcaPanel> vcaPanel;
    juce::Viewport          viewport;
    juce::Component         grid;
    juce::OwnedArray<Strip> strips;
    juce::Rectangle<int>    rackArea, masterArea;

    juce::Label rackTitle, routing, sendsTitle, timingTitle;
    juce::TextButton chainButton { "Chain" };
    OffsetSlider offset;

    // Whether the offset slider is inside a drag. See where it is set for why
    // this control, alone in this rack, waits for the gesture to finish.
    bool offsetDragging = false;
    /** A rack slot's row.

        It exists for one reason: `juce::Button::onClick` is handed no
        modifiers, and asking the global ones which button was pressed does not
        work from in there. `Button::mouseUp` passes its own `e.mods` down to
        `sendClickMessage`, which passes them to this `clicked` and then calls
        `onClick` with nothing, and the platform peers have already cleared the
        mouse button bits out of `ModifierKeys::getCurrentModifiers()` before
        the mouse up is dispatched: `withoutFlags (rightButtonModifier)` in
        juce_XWindowSystem_linux.cpp, `updateModifiersWithMouseWParam` before
        `doMouseEvent` in juce_Windowing_windows.cpp, and
        `withoutFlags (getModifierForButtonNumber (...))` in
        juce_NSViewComponentPeer_mac.mm. The event's modifiers survive because
        `Component::internalMouseUp` builds it from the ones saved before the
        release.

        So a right click test inside `onClick` is false on Windows and Linux,
        and on macOS it passes only for ctrl+click, which is how the first
        version of the move menu came to be unreachable on two platforms out of
        three. An audit found it, and it found four older uses of the same
        idiom in this file which are no-ops for the same reason: see the entry
        for 2026-12-12 in Research/BACKLOG.md.

        Read out of the 9.0.3 sources rather than remembered. None of this
        compiles in the sandbox and a click is not something a test here can
        make happen. */
    struct SlotButton  : public juce::TextButton
    {
        std::function<void (const juce::ModifierKeys&)> onClickWithMods;

        void clicked (const juce::ModifierKeys& mods) override
        {
            if (onClickWithMods != nullptr)
                onClickWithMods (mods);
        }
    };

    juce::OwnedArray<SlotButton> slots;
    juce::OwnedArray<juce::TextButton> powers;
    juce::OwnedArray<juce::Slider> mixes;
    juce::OwnedArray<juce::ComboBox>   sendDest;
    juce::OwnedArray<SendLevelSlider>  sendAmount;
    juce::OwnedArray<juce::TextButton> sendTap;
    juce::OwnedArray<PanSlider>        sendPan;
    juce::OwnedArray<juce::TextButton> sendPanLink;
    juce::OwnedArray<juce::TextButton> sendOn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerComponent)
};

// The mixer lives in its own window, so it can sit over the playlist.
class MixerWindow : public juce::DocumentWindow
{
public:
    MixerWindow (MixerComponent& mixer, std::function<void()> onClosed)
        : DocumentWindow ("Mixer  -  ALLHAILPAN Studio", Ahp::black, DocumentWindow::closeButton | DocumentWindow::maximiseButton),
          closed (std::move (onClosed))
    {
        setUsingNativeTitleBar (true);
        setContentNonOwned (&mixer, false);
        setResizable (true, false);
        // Wide enough that the strip grid still holds the two columns its own
        // layout floors at, which is what stops a strip being drawn where
        // nothing can reach it.
        //
        // An audit measured the failure the VCA column introduced. At 700, the
        // old minimum, `resized` takes 20 of inset, since `reduced (10)` takes
        // 10 from each side, then 240 for the effect rack and 10 for its gap,
        // 128 for the master, which is `masterW + 16`, and 6 for its gap, and
        // 196 for the VCA column and 6 for its gap. That is 606, which leaves
        // a 94 pixel viewport and 82 pixels of usable grid.
        //
        // Itemised that carefully because a second audit found this list
        // summing to 574 while the paragraph below used 606, each term wrong
        // in a direction that cancelled: the inset counted once rather than
        // twice, and each "and its gap" naming a figure that excludes it. The
        // conclusions were right and the working was not, which is the
        // arithmetic a reader rechecking 606 would have been handed. `columns` floors at 2, so the second column is laid
        // out at x = 72 with a width of 66 and the grid is 82 wide: JUCE clips
        // it, and the viewport shows no horizontal scrollbar, so eight of the
        // sixteen inserts were a ten pixel sliver that could not be clicked.
        // The strip height's own argument, that the grid simply scrolls
        // sooner, holds everywhere except at that floor, which is exactly
        // where the window's minimum sat.
        //
        // 756 is where two columns fit again: 138 pixels of grid, plus the 8
        // the scrollbar takes and the 4 the layout holds back, plus the 606
        // the rack, the master, the VCA column, the three gaps between them
        // and the two insets take off the top. Checked by adding it up rather than by looking, which is the
        // discipline the strip's own height comment asks for.
        setResizeLimits (756, 420, 4000, 2400);
        centreWithSize (1080, 560);
        setVisible (true);
    }

    void closeButtonPressed() override { if (closed) closed(); }

private:
    std::function<void()> closed;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerWindow)
};
