The sound you build on a mixer strip can leave the song it was built in. Until now a plugin's settings, and the rack you arranged them in, lived inside one project file and nowhere else: half an hour spent getting an amp sim right for a guitar, or four effects in the order that finally makes a vocal sit, could only be used again by opening the old song and copying the whole thing. Right click an effect slot and there is Save preset and Load preset now, writing a real `.vstpreset`, which is Steinberg's own format, into the folder Cubase, Ardour and Studio One look in, so a tone dialled in here turns up in those and a preset you downloaded or saved somewhere else turns up here. And there is a Chain button at the top of the effect rack, which saves or loads the whole strip: all eight slots, each with its plugin, its settings, its bypass and its blend, either in place of what is on the strip or added after it, kept in Documents under ALLHAILPAN Studio so you can back them up or copy them to another machine. The thing worth knowing is what happens when a chain asks for an effect that is not installed: the slot is kept and says it is missing, rather than being skipped, because skipping it would slide every effect after it up one and hand you a chain that loads and plays with the de-esser where the compressor was and nothing about it looking wrong. One limit to go with that, and it is the one that would annoy you first: a chain carried to a different computer holds all of its slots even where you do have the plugins installed, because the file records where each one lived on the machine that saved it and this loader cannot yet look them up by name the way opening a project does. Nothing is lost when that happens, since saving the project and opening it again brings them all back, and fixing it properly is the next thing on this. Below that, from v0.18.0, a knob on your keyboard can move a fader, a pan, a mute or a solo. Until now nothing you turned or pressed on a MIDI controller reached the mixer at all: hardware MIDI came in and went straight to whatever instrument was selected, so a keyboard with knobs or sliders on it had nothing to offer this studio beyond notes, and mixing meant the mouse for every move. Right click a strip, pick the control you want under MIDI control, move the knob you want to drive it with, and that is the mapping made; the control says which controller is on it, the same menu takes it off again, and your mappings are saved with the song. Mute and solo work from a button or a footswitch and toggle once per press, and a solo arriving that way behaves exactly like one you clicked, reverb and all. The one thing to know before you use it is what happens when the knob and the fader disagree, which they do every time you open a song, because the knob is wherever your hand left it and the fader is wherever you mixed it: by default the studio waits until you turn the knob slowly past where the fader is sitting and picks it up there, so nothing jumps, and the same menu offers the other two answers if your surface has motorised faders or you would rather it waited for an exact match. Two limits worth knowing, because neither looks like a limit: a control with an automation curve under the play head is being driven by that curve, so a knob will not hold it while the transport is inside the curve, and an endless encoder that sends steps rather than positions is not read yet, nor are the high resolution pairs some surfaces offer. A song saved after this will not open in v0.17.0 or earlier, which is deliberate: an older build would open it, know nothing about the mappings, and save it back without them, so your wiring would be gone with nothing to say it had been there. And one microphone now records one channel instead of the same performance written down twice. Every take this studio has ever made has been a two channel file: a guitar in input 1, or a vocal microphone, was heard in the middle, which is right, and then written into both channels of the file, which is not, so both sides held exactly the same thing and every take you have recorded here is twice the size it needs to be. A mono input gives you a mono file now, and a stereo pair still gives you two channels. Nothing about what you hear changes, which is worth saying plainly because a change to what is in a file usually means a change to the sound: a one channel clip is read into both speakers at exactly the level it was, so an old take and a new take of the same performance play identically and bounce identically. What you get is half the disk and a file that says what it is. A take already recorded is left exactly as it is, and the studio decides at the moment you press record, from the input the strip is set to, so changing a strip's input part way through a take does not change the file under the performance. Below that, from v0.17.0, your mix no longer goes quiet in patches when you press a button. If anything in the session looks ahead, which a mastering limiter, a linear phase equaliser and most spectral plugins do, then every track the studio was lining up behind it was dropped to silence and refilled from nothing every time you touched a bypass, armed a track, pointed a send somewhere else or loaded a plugin anywhere in the mixer: up to 85 ms of nothing, on a track you never touched, because of a button you pressed on another one. On an effect blended with its Mix control it was worse, because the untouched side of a blend is a delayed copy, so a blend could lose its dry half for the length of a gesture and dragging a send fader set it off once a pixel. There is nothing to switch on: a delay line is now left exactly as it is when nothing about it has changed, and carries what is in flight across when it really does have to grow. An audit of that change found a second one, fixed with it: splitting a multi-output drum machine across strips, folding it back to stereo and splitting it again could hand you up to 85 ms of the drums as they were before the fold, at full level, on top of whatever is playing now. The timing slider on a mixer strip moves a software instrument now, not just recorded audio. The slider arrived in v0.16.0 and did nothing at all on a strip carrying PAN One or a plugin instrument, with nothing on screen to say so, which is worse than the control not being there. It works by playing the part early or late rather than by delaying the sound afterwards, which is the only way a part can go earlier as well as later, so a programmed bassline can sit a few milliseconds behind the kick where it sounds heavier and a soft synth with a slow attack can be pulled forward until it lands with everything else. Moving it while the transport rolls can retrigger a note that was already sounding, so set the figure with the transport stopped. Below that, from v0.16.0, you can duplicate an effect into another slot or onto another strip, at exactly the settings the original had, so putting the same equaliser on two guitars no longer means loading it twice and matching it by ear; it does not bring the automation with it, because a curve here lives on a clip in your arrangement. Every strip got the timing offset itself in that release, in milliseconds, which is what lines a cabinet microphone up against a direct signal instead of dragging a clip on a grid that snaps, and what stops the two of them comb filtering a guitar thin. And every send got an on and off button, so a reverb can come out for a chorus and go back at exactly the amount you had it rather than being wound down to nothing and guessed at afterwards, and it fades rather than cutting so you can use it while something is playing. Below that, from v0.15.0, each send has its own pan, so a reverb no longer arrives wherever the part is sitting. Pan a guitar hard left and send it to a reverb and until now the reverb came back hard left too, because a send has always been a copy of the strip taken after the pan knob, and there was nothing in here that could put the part on one side and the wet return across the middle. There is a pan slider under each send's amount now, with a small button beside it that says link or own. Link is what every send in every project you have saved is already doing, so nothing you have mixed moves and the slider just shows you where the strip is sitting; press it to own and the send stays where you put it whatever the strip's pan does afterwards, and the position you set is kept, so switching back and forth brings it back rather than starting from the middle. One thing worth knowing: a pre fader send has never carried the strip's pan, which is part of what pre fader is for, so with link on there the slider is showing you the strip and the send is carrying none of it, and own is what lets you place it. Every effect slot has a Mix control as well, which is what parallel compression has always needed and what this studio had no way of doing at all. Squashing a vocal flat and blending the squashed version back under the untouched one is how a vocal gets loud without sounding small, and it is the same trick on a drum bus and on anything you want the weight of without the sound of; until now it meant going out to another insert on a send, which costs you a strip, a return and a routing, and which does not work at all on something that has to sit in series with the rest of the chain. 100 % is the effect on its own, which is what every slot in every project you have saved does and will keep doing until you touch it, and 0 % sounds like the plugin is switched off, so a compressor set far harder than you would ever use it and blended at 30 % is a vocal that sits up instead of one that is squashed. Two things about it that are not visible: the level does not move as you turn it, which is the whole point of a mix knob, and the cost of that is at the other end, where a reverb or a pitch shifter blended half and half comes out about 3 dB quieter than either on its own, so turn it up; and the untouched side is delayed to match whatever lookahead the plugin says it needs, so a blend on a mastering limiter or a linear phase equaliser does not come back hollow. Every mixer strip has a stereo width control too, which is the one fault this studio could already show you and could do nothing about. The mono button under the master finds two microphones fighting each other, and there is no imager in here, no utility and nothing in a strip that could narrow what it found, so you were left with a diagnosis and no cure. The knob sits above the pan and reads in per cent: 100 % is the recording exactly as it is and is where every project you have already saved opens, below that pulls the two sides together until 0 % is the same fold the mono button does, and above it, up to 200 %, pushes them apart. Two things it is worth knowing before you reach for it, because neither announces itself: narrowing a spaced pair is summing two nearly identical signals a fraction of a millisecond apart, which is a comb filter rather than a cure, so it fixes a pan potted or coincident image and trades one problem for another on a doubled guitar; and above 100 % a strip can go over full scale even though nothing going into it did. There are also four VCA masters, in a column beside the mixer. Right click a strip, pick one under Scaled by, and that one fader moves the whole group: pull it down 3 dB and every strip under it goes down exactly 3 dB, so the balance you spent twenty minutes setting inside a kit is exactly where you left it, where four drags by hand never are. It is a second gain stage rather than a remote control for your faders, so nothing of yours is rewritten, a group can go above the +10 dB a fader stops at, and taking a master off a strip keeps the level you were hearing instead of throwing it back up, unless that strip's own fader is automated, in which case the curve wins and the strip moves. A post fader send follows a master and a pre fader send does not, which is what each is for, and both the width and the masters reach a bounce from the same line that plays them. A project saved with any of those four will not open in v0.14.0 or earlier, which is deliberate rather than an oversight: an older build would drop the setting and play you a send nailed back to wherever the part is panned, a serial compressor where you had set up a parallel one, or a mix you were holding narrow, or holding 6 dB down, wide and loud again. Below that, from v0.14.0, every control on a mixer strip can be read and typed into now. The pan knob had no figure anywhere at all, not even in a tooltip, so the only way to tell where a strip sat was the angle of a knob thirty pixels across: it reads C in the middle, and L or R and the per cent off centre either side, and you can type L50, R50, a sign or a bare figure into it. The fader printed a figure and would not take one, and the trim hid its figure in a tooltip, so the same mixer had three sets of rules for printing a number and no way to type one. All three print under the control now and all three take what you type, which is what lets you set a trim to exactly -3.5 to match two takes instead of easing a knob round and hoping. The strips are a little taller for it and the grid scrolls, so nothing has gone missing. A MIDI file that counts in film or video frames imports at the right speed at last: every one this studio has ever opened was read at the wrong frame rate, so a part cut at 24 frames a second came in a fifth short with nothing about it looking wrong, and a file whose header gives a rate the MIDI standard does not define is now declined rather than guessed at. Your sends have a real level control, reading in decibels on the same scale as your faders and going up to +10 dB, where before there was a bare slider with no number anywhere near it and no way to put a reverb back after pulling its track down ten decibels. If a plugin changes how much it delays your audio, which is what an oversampling or lookahead switch does, the studio notices and lines that track back up within a quarter of a second, instead of leaving it a few milliseconds behind every other track with nothing on screen to say so. And you can move an effect to another slot, or to another strip, and it takes its settings, its open window and anything automating it along with it: until now the only way to reorder a chain was to remove a plugin and load it again at its defaults, so putting a compressor in front of a reverb cost you the reverb. The one thing to know is that undo has never covered moving or loading a plugin while it does cover your automation curves, so a Ctrl+Z straight after a move can leave a curve aimed at the wrong effect. Below that, from v0.13.0, your meters hold the loudest level they saw on a line across the bar, and a red mark lights at the top when a strip goes over full scale and stays lit until you clear it with a click, so a transient that went over on the way into a take no longer leaves nothing behind. They also fall at one speed now, 13.3 decibels a second, instead of a speed set by whatever your buffer size happens to be: at a small buffer a meter used to drop sixteen times faster than at a large one, and the fast one was the one you had while setting a record level. Nothing has clipped when that mark lights, because the mixer works in floating point; it means the signal will clip if it reaches your interface or a 16 or 24 bit export at that level. Your strip meters can also show what you are actually recording, and while you are tracking they do it by themselves. Arm a strip and its meter follows the input, with the transport stopped and all the way through the take, so the level you set your preamp by is the one going to the file rather than the one coming off the fader: with that strip's fader at minus ten the meter used to read ten decibels quieter than the take, with nothing on screen to say so. That happens whatever the studio's monitoring is set to, including off, which is what you have if you listen through your interface's own direct monitor. You can also set the position by hand, per strip: right click a strip and pick input, pre fader, or output, which is where every meter has always read and is still what every project you have already saved opens on. A meter is only a reading, so none of this changes what you hear, what you record, or what comes out of a bounce. Below that, from v0.12.0, every mixer strip can say what it does about monitoring, on a small button under its arm button: live to hear that input whatever else is set, which is how you listen to a microphone without arming it to record, none to keep a strip out of the room altogether, or auto to follow the project the way every strip always has. Live beats the monitoring control on the toolbar, so use headphones with it. It also fixes the alignment either way round, since a strip you never monitor was being left out of the delay compensation for nothing. And each strip can now say whether its own clips keep playing underneath a monitored input, so punching in on a guitar part no longer means hearing the previous take and your guitar at the same time. Below that, from v0.11.0, every mixer strip has a polarity flip and an input trim, at the top of the strip: the flip is what fixes a mic and a DI, or two mics on one cabinet, cancelling each other into a thin hollow blend that no EQ can rescue, which the mono fold could already tell you about and nothing could fix, and the trim matches two takes in level without touching either fader. Neither touches what you have already recorded, both reach the bounce, and both are saved with the project. And if you measure your interface's round trip and your driver turns out to be honest, the Use this measurement button no longer lights up over a message saying there is nothing to apply. Below that, from v0.10.0, every audio clip in the playlist is read properly, and the old way was quietly taking the top off your takes: trimmed anywhere other than exactly on a sample, which is almost every clip, a take was losing 2 dB at 10 kHz, 5 dB at 15 kHz and 12 dB at 20 kHz, with nothing on screen to tell you. There is nothing to switch on and nothing to set, and the same read goes into every bounce as into playback, so what you export is what you heard. It does cost more processor than the old way, which you will only meet on a very large session at a very small buffer. You can see where your mix sits across the spectrum now too: the Mix report tab draws a bar for every third of an octave from 20 Hz to 20 kHz, which is the check that finds the rumble these speakers cannot play and the resonance this room is flattering. And a 16 bit export can be noise shaped, in Preferences > Export, which is worth about 9 dB less noise you can actually hear on a finished master and a good deal more than that at a higher sample rate, with the filter designed for the rate you are running at rather than borrowed from somewhere else. Below that, from v0.9.0, you can hear the mix in mono now, and find out what it costs you: under the master in the mixer there is a control room panel with mono, dim, a cut per speaker and a polarity flip per speaker, which is the check that finds two mics fighting each other before a phone or a club PA finds it for you. None of it reaches your bounce, your meters or your takes, and none of the buttons is saved, so you never open a session that is quietly folded to mono. If you play with a sustain pedal, the note that used to hang when you switched channels with your foot down is gone, and pressing Stop now releases what the pedal was holding instead of hoping the plugin understands a catch all message. Notes you play in on a keyboard now land where you played them instead of a few milliseconds behind, and a guitar and a keyboard recorded in one pass line up with each other. A send can sit still while you ride the fader: each send has a post or pre button next to its amount, so a reverb you want a fixed amount of stops following the part it is on. You can leave a track armed without hearing yourself over the song: right click a mixer strip, pick Input monitoring, and choose to hear your input only while recording, or the way a tape machine did, which is stopped and recording but not during playback. Moving a fader, a pan knob or a send while something is playing no longer puts a faint crackle on it, and neither does a volume or pan automation curve: the level travels to where you put it now instead of jumping there once a buffer. You can measure what your audio interface really costs you: patch a cable from an output back into an input, press Measure the round trip in Preferences > Audio, and the studio works out the true figure and corrects your recordings by it, instead of taking the driver's word for something plenty of drivers get wrong or will not answer at all. You can lift the feel off a part you played and put it on a part you programmed: play a bar of hats the way it should sit, press Feel from a part in the channel rack, and what you step in from then on sits that way too, with the accents as well if you want them. The studio has a time signature at last: type 3/4 or 6/8 into the Sig field next to the tempo and every bar line, click, snap and readout follows it, without moving a note you have already played. You can punch in now too: loop the line you want to redo, press Punch, and the new performance replaces that line and nothing else, with your original kept underneath to go back to. There is a tuner too, on Ctrl+T, so tuning a guitar no longer means reaching for something that is not this studio. You can pick up more than one note in the piano roll at last: drag a rectangle round a chord or a riff and move, transpose, stretch or duplicate the lot in one gesture, and a group always keeps its shape. You can tidy a part you played in too: there is a Quantise button on the piano roll, with a strength so it does not have to be an all or nothing snap. Your faders have a real scale, with 0 dB three quarters of the way up and silence at the bottom, and every mix you have saved comes back at the level you left it. Exports can be 16 bit now, dithered properly, so a file you send somewhere is not a conversion done in another program. PAN One is a much bigger instrument than it was: two wavetable oscillators, a wavefolder, a low pass gate, four LFOs and a modulation matrix that wires any of it to anything, sixty seven presets, and a Grow button that breeds a new sound out of the one you are playing. The mixer has a solo, and soloing a vocal keeps the reverb it is sending to. Every audio clip has a fade in and a fade out you can drag, and a short fade at every edge so trimming a take does not click. A short sound in the playlist plays once a bar rather than over and over. Below that, from v0.7.1: panning a mono track no longer makes it quieter, takes land where you played them, which they did not quite before, and the app icon is visible again. Below that again, every mixer strip taking its own input and all of them recording at once, a mono input heard in the middle, and ASIO, which is what makes an audio interface playable on Windows at all. Then the instrument as it first shipped, two fixes found by playing v0.3.0, and everything that went into v0.3.0.

## Downloads

| Platform | File | Notes |
|---|---|---|
| Windows | `ALLHAILPAN-Studio-Windows.zip` | 64-bit, no installer needed |
| macOS | `ALLHAILPAN-Studio-macOS.zip` | Universal, Apple Silicon and Intel |
| Linux | `ALLHAILPAN-Studio-Linux.zip` | Needs ALSA or JACK |

All three are built by GitHub Actions directly from the source in this repository. The build log is under the Actions tab.

## Before you run it

Not code-signed, so every operating system will complain. Nothing is wrong with the file.

**Windows:** SmartScreen warns about an unknown publisher. More info, then Run anyway. Defender may also report `Trojan:Script/Wacatac.B!ml`, which is a false positive: the `!ml` suffix means a machine-learning guess rather than a signature match, and Wacatac is the bucket Defender uses for any unfamiliar unsigned executable. If it gets quarantined, Windows Security, Protection history, find the entry, Actions, Allow.

**macOS:** Gatekeeper refuses on a double-click. Right-click the app, Open, then Open again. If that fails, System Settings, Privacy and Security, scroll down, Open Anyway.

## Known limitations

- **Low latency on Windows needs an interface with an ASIO driver,** or a sound card whose driver supports Windows' small shared buffers. Plenty of built-in sound chips support neither, and on those the studio will offer exclusive mode and little else.
- **One time signature and one tempo for the whole song.** You can set any signature you like, and it applies from the first bar to the last: neither it nor the tempo can change part way through a piece yet. A MIDI file that changes either is read at its opening value, and the status bar says so.
- **Loading a plugin and dragging a mixer fader are not undo steps.** Everything else that edits the arrangement is.
- **An instrument with 32 or more output channels** (sixteen stereo buses, which is the most this studio will route) makes the engine allocate once per block on the audio thread. Instruments with eight buses or fewer, which is all of the ones tested, are unaffected.
- **macOS and Linux builds are lightly tested.** Please report anything broken.
- **Nothing here has been through a long session on real hardware yet.** The arithmetic is tested; the feel is not. If something sounds wrong, that is worth a bug report even if you cannot say exactly what.

Licensed under AGPL-3.0. The name and logo are excluded, see TRADEMARKS.md.

## Since v0.18.0

**And now the whole chain can leave with it.**

Saving one plugin is below and is the smaller half. What you actually build is
not one plugin: a vocal chain is four of them in an order, two blended and one
bypassed, and that arrangement still only existed inside one project file.
There is a Chain button at the top of the effect rack now, and it offers three
things: save the effects on this strip as a chain, load a chain in place of
them, or add a chain after them. Two items rather than one because studios
disagree about which a plain "load" means, and finding out afterwards is not a
way to learn it. They go in Documents, under ALLHAILPAN Studio, in a folder
called Effect Chains, so they are somewhere you can back up or copy to another
machine.

The thing worth knowing is what happens when a chain asks for an effect that is
not here. The slot is kept, not skipped. It sits in the rack saying it is
missing, with everything after it still in its own slot and the settings of the
missing one held in full, so installing the plugin and opening the project
again brings it back exactly as it was. Skipping it would slide every effect
after it up one, which is a chain that loads and plays and has the de-esser
where the compressor was, and nothing about it would look wrong. The studio
also tells you which ones they were instead of leaving you to work it out from
red rows.

One limit, and it is the one that would have annoyed you first. A chain carried
to a different computer holds all of its slots even where you do have the
plugins installed, because the file records where each plugin lived on the
machine that saved it and this loader cannot yet look them up by name the way
opening a project does. Nothing is lost when that happens: save the project and
open it again and all of them come back. Fixing it properly is the next thing
on this.

**A tone you dial in can leave the song it was made in.**

Until now a plugin's settings lived inside one project file and nowhere else.
You could spend half an hour getting an amp sim right for a guitar, and the
only way to use it on the next song was to open the old project and copy the
whole thing. Every other studio has let you save a plugin's settings to a file
for twenty years, and this one had no way to do it at all.

Right click an effect slot in the mixer and there are two new items: Save
preset and Load preset. The file is a real `.vstpreset`, which is Steinberg's
own format and is the one Cubase, Ardour and Studio One read, and it goes in
the folder those studios look in, under the plugin maker's name and then the
plugin's. So a vocal chain saved here turns up in Cubase, and a preset you
downloaded or saved somewhere else turns up here.

Three things about it are worth knowing, and none of them announces itself.

**A preset can only go back into the plugin it came from.** The settings inside
one of these files are a block of bytes that only the plugin that wrote them
can make sense of, so there is nothing in there to say what they mean: the only
thing standing between you and one plugin being handed another plugin's
settings is the plugin's identity, which is written into the file's first few
bytes. That is checked before any of it reaches the plugin, and a preset saved
from something else is refused with a message saying so rather than tried. The
same check is why a damaged or half downloaded file is turned away with a
reason instead of being fed to a plugin that might not survive it.

**Loading a preset puts an automation curve back in charge.** If a parameter has
a curve drawn on it in the arrangement, the curve wins: the preset's value for
that one control is overwritten the moment the play head reaches the curve,
which is what every other studio does and is almost certainly what you want,
since the curve is a decision you made about that song. Everything the curve is
not driving takes the preset's value and keeps it.

**Presets are offered for VST3 plug-ins only, and not while a mixdown is
exporting.** PAN One keeps its own presets in its own panel, and on macOS an
Audio Unit and on Linux an LV2 have no preset command here yet. The export one
matters more than it sounds: a bounce is rendered while the mixer stays live,
so changing a plugin halfway through one would put the old settings in the
first half of the file and the new ones in the second, with nothing to tell you
which was which. The commands are greyed out with that reason on them until the
export finishes.

One limit, for completeness: a plug-in's own factory presets, the list built
into it by its maker, are still reached through the plug-in's own window rather
than from the studio. That is a different thing from a preset file and it is
the next piece of this.

## Since v0.17.0

**A knob on your keyboard can move a fader, a pan, a mute or a solo.**

Until now nothing you turned or pressed on a MIDI controller reached the mixer
at all. Hardware MIDI came in and went straight to whatever instrument was
selected, so a keyboard with knobs or sliders on it had nothing to offer this
studio beyond notes, and mixing meant the mouse for every move.

Right click a mixer strip, and under **MIDI control** pick the control you want
to drive. The studio waits, you move the knob you want to drive it with, and
that is the mapping made. It says on the control itself which controller is on
it, so hover a fader to see what it is wired to, and the same menu takes it off
again. Mappings are saved with the song, so they come back when you open it, and
a new song starts with none.

Mute and solo work from a button or a footswitch rather than a knob, and they
toggle once per press whichever kind you have. A solo arriving from a switch
behaves exactly like one you clicked, including Only one strip soloed at a time
if you have that set and including keeping a reverb audible under the part
feeding it.

The thing worth knowing before you use it is what happens when the knob and the
fader disagree, which they do every time you open a song: the knob is wherever
your hand left it and the fader is wherever you mixed it. By default the studio
waits until you turn the knob slowly past where the fader is sitting and picks it
up there, so nothing jumps. The same menu offers two other answers, at the
bottom: wait until the knob reaches the control exactly, which never moves
anything until it does, or move the control to the knob at once, which is right
if your surface has motorised faders and is a throw across the strip if it has
not. The default is the safe one and you can leave it alone.

Two limits to know about. A control with an automation curve under the play head
is being driven by that curve, so a knob will not hold it while the transport is
inside the curve. And this reads ordinary controller messages, which is what a
knob, a slider, a wheel and most footswitches send; an endless encoder that
sends steps rather than positions is not read yet, and neither are the
high resolution pairs some surfaces offer.

A song saved after this will not open in v0.17.0 or earlier, which is deliberate:
an older build would open it, know nothing about the mappings, and save it back
without them, so your wiring would be gone with nothing to say it had been there.

**One microphone now records one channel, instead of the same performance
written down twice.**

Every take this studio has ever made has been a two channel file. Plug a guitar
into input 1, or a vocal microphone, and the studio listened to that one socket
and put it in the middle, which is right, and then wrote it into both channels
of the file, which is not. Both sides held exactly the same thing. So every take
you have ever recorded here is twice the size it needs to be, reads twice as
much off the disk on every playback and every bounce, and tells anything you
hand it to that it is a stereo recording of something that was never stereo.

A mono input gives you a mono file now, which is what Live, Cubase, Pro Tools,
Reaper, Logic and Ardour all do: the recording follows the input you chose. Pick
a stereo pair and you still get a two channel file with the pair in it.

**Nothing about what you hear changes, and that is worth saying plainly**,
because a change to what is in a file usually means a change to the sound. It
does not here: a one channel clip is read into both speakers at exactly the
level it was, so an old take and a new take of the same performance play
identically and bounce identically. What you get is half the disk, and a file
that says what it is.

Two things to know. A take already recorded is left exactly as it is, so nothing
in a project you have open moves or needs re-saving. And the studio decides at
the moment you press record, from the input the strip is set to, so if you clear
or change a strip's input in the middle of a take the file keeps the shape it
started with rather than changing under the performance.

## Since v0.16.0

**The timing slider on a mixer strip moves a software instrument now, not just
audio clips.**

The slider arrived in v0.16.0 and only ever moved recorded audio. If the strip
was carrying PAN One or a plugin instrument, you could type a figure into it,
the figure stayed there, it saved with the project, and not one note moved. That
is worse than the control not being there, because there was nothing on screen
to tell you it was doing nothing, and a slider that looks like it works is a
slider you will sit and argue with.

It works on an instrument now, and it works by playing the part early or late
rather than by delaying the sound afterwards, which is how Logic does it and is
the only way a part can go earlier as well as later. So a programmed bassline
can sit a few milliseconds behind the kick where it sounds heavier, a part
played stiff can be pushed back until it leans, and a soft synth whose attack is
slow can be pulled forward until it lands with everything else instead of just
after it. Same slider, same numbers, same tooltip: positive is later, negative
is earlier, up to half a second either way, and double click sets it back to
nothing.

Four things worth knowing, because none of them announces itself.

Moving the slider while the track is playing can retrigger a note that was
already sounding. That is deliberate and it is the better of the two options: if
you move the read position while a long note is held, the note off that would
have ended it is in a stretch of the part nothing is going to visit again, so
the note would ring until you pressed stop. It lets go of it instead. Set the
figure with the transport stopped and you will never see it.

Bends and sweeps drawn inside a part move with the part, so a bend does not
drift against its own note. Automation drawn on the playlist, against the song,
stays where you drew it, which is the same line Logic draws and the same thing
every mixer curve in here has always done.

Where one instrument's outputs are split across several strips, the whole
instrument follows the strip its first output comes out of. One instrument plays
one part, so there is no arrangement of delays that could move the snare of a
drum machine without moving its kick. A figure on one of its other strips still
moves that strip's audio clips and none of the instrument.

A bounce carries it, from the same line that plays it, so what you export is what
you heard. And anything you print from a strip that has an offset on it gets
written down where the transport is, not where you heard it, so if you print an
instrument and drop the print back on a track routed to that same strip it will
move twice. Print to a strip with no offset on it.

**A bypass click no longer punches a hole in the rest of your mix.**

If anything in the session looks ahead, which a mastering limiter, a linear
phase equaliser and most spectral plugins do, then every track the studio was
lining up behind it was being dropped to silence and refilled from nothing every
time you touched a bypass button, armed a track, pointed a send somewhere else,
switched a monitoring override or loaded a plugin anywhere in the mixer. On a
track sitting behind 4096 samples of lookahead that is 85 ms of nothing, on a
track you did not touch, because of a button you pressed on another one. On an
effect blended with its Mix control it was worse: the untouched side of the
blend is a delayed copy, so the blend could lose its dry half for the length of
a gesture, and dragging a send fader used to set this off once a pixel.

It was one line. The studio was emptying every delay line in the mixer whenever
it worked out the delays again, even though it works out the same answer almost
every time. It now leaves a line exactly as it is when nothing about it has
changed, and when a line really does have to grow, which is what happens when a
plugin asks for more lookahead than it did, it carries what is in flight across
instead of throwing it away. There is nothing to switch on and nothing to set,
and the places that really do have to start from silence, opening an audio
device and either end of a bounce, still do.

An audit of the change found a second one worth telling you about, because it is
the same fault wearing different clothes. If you split a multi-output drum
machine across several strips, fold it back to stereo, and split it again, the
studio could hand you up to 85 ms of the drums as they were before the fold, at
full level, on top of whatever is playing now, with any amount of time in
between. It did the same the other way round, and it did it when you swapped one
instrument for another or pointed a channel at a different strip. None of that
was audible before this change only because the thing being fixed here was
papering over it. It is fixed properly now: a path the mixer has stopped using
is emptied as it stops being used, so there is nothing left in it to come back.

## Since v0.15.0

**You can duplicate an effect now, with its settings, into another slot or onto
another strip.**

Until now a plugin could be moved and not copied, so putting the same equaliser
on two guitars meant loading it twice and matching it by ear, knob by knob, and
trying a harder version of a compressor meant losing the settings of the one you
had. Right click a slot in the effect rack and there are two new entries under
the move ones: Duplicate to slot, which names a slot in the same rack, and
Duplicate to insert, which puts it on another strip after whatever is already
there.

What arrives is a second, separate copy of the plugin at exactly the settings
the original had, including its on or off button and its Mix amount, because
both of those belong to the effect rather than to the slot it is sitting in.
Turning a knob on one does nothing to the other: they share nothing at all.

Three things worth knowing.

A duplicate dropped on a slot that already has something in it pushes what was
there along rather than replacing it, which is what Cubase does and is the same
rule a move already followed here. A duplicate dropped on the slot the original
is in does the same thing to the original, so you get both, one after the other.
Which of the two ends up first depends on where the free slot in that rack
happens to be.

It does not bring the automation with it. Pro Tools copies a plugin's
automation and Reaper leaves it behind unless you ask for it, and this follows
Reaper, for a reason that is about this studio rather than a preference: an
automation curve here lives on a clip in the playlist, so copying one would mean
dropping new clips into your arrangement that you never asked for. Whatever was
automating the original keeps automating the original, including when the
duplicate pushes it into a different slot, and anything else that got pushed
along keeps its own curves too.

There has to be a free slot in the destination rack. A rack with all eight slots
full refuses the duplicate and says so, rather than pushing a plugin off the end
and destroying it. Same if a take starts between opening the menu and choosing
the item, which is the one thing Pro Tools also refuses, and same for an effect
that is in the project but not installed on this computer, since there is
nothing to make a copy from.

**Every strip has a timing offset now, in milliseconds, so you can line a
cabinet microphone up against a direct signal instead of dragging a clip and
hoping.**

If you record an amp with a microphone and take a DI off the same guitar, the
two do not arrive together, and the gap is just distance: about nine tenths of
a millisecond per foot. Sum them and they fight each other. A foot of
microphone position puts a notch near 560 Hz and another every kilohertz above
it, which is the hole somebody means when they say a guitar sounds thin and
cannot find where it went. Same story with a double: if you want the second
take sitting a few milliseconds off the first, you had to nudge a clip on a
grid that snaps.

The control is in the panel on the right of the mixer, above the sends, under
"timing". Type a figure or drag it, and double click for none. Positive puts
that strip later, negative puts it earlier, and the travel is half a second
either way. It reads to a hundredth of a millisecond because a tenth is not
fine enough: a tenth of a millisecond out still leaves a notch at 5 kHz.

Four things worth knowing about what it touches.

It never delays what a player is hearing. If you are monitoring through that
strip while you record, your input goes through untouched, whatever the figure
says. That falls out of where the shift happens rather than being a rule bolted
on, and it is also what Pro Tools does with its own version.

It moves the strip and nothing else. Setting an offset does not shuffle the
rest of the mix to compensate, and it does not disturb the delay compensation
the studio does for plugins that look ahead. Those two figures are kept
separate and added, which is how your alignment and the studio's can both be
right at once.

A bounce carries it, and the whole bounce is mixed with whatever the figure was
when the export started, so moving the slider halfway through an export cannot
put a join in the middle of the file.

And it only moves recorded audio. A strip playing a software instrument shows
the control and the control does nothing to it, which is the half of this that
is not built yet rather than something you are doing wrong. It is written down
in the code as missing so it does not get forgotten.

Dragging it writes the figure when you let go rather than on every pixel. That
is not fussiness: a timing offset is the one control here that cannot be faded
into place, because moving a playback position smoothly is varispeeding the
track. Every intermediate value is a splice, so dragging it live used to make a
buzz until this was changed. Typing a figure still applies straight away.

A project saved with an offset will not open in v0.15.0 or earlier. That is
deliberate: an older build drops the figure, so the microphone and the direct
signal come back out of alignment and comb filter against each other again,
which is exactly the hole you set the offset to fix.

**Every send has an on and off button now, so you can take a reverb out for a
chorus and put it back at exactly the amount you had it.**

Until now the only way to stop a send was to pull its amount down to nothing,
which does the same thing to the bus and loses the setting on the way. If you
have spent ten minutes getting the amount of plate on a vocal right, winding it
back to zero to hear the part dry means guessing your way back afterwards. The
on button is under each send's amount, next to the link button, and switching it
off leaves the amount, the tap and the position exactly where they are. Switch
it back on and the send comes back at that amount.

It fades rather than cutting, in both directions, so you can use it while
something is playing without putting a click on the recording. How long the fade
takes depends on how loud the send was: a send at unity takes five
milliseconds, one at the top of its travel about sixteen, and an ordinary reverb
send sitting twelve decibels down about one. You will not hear any of those as
anything other than the send stopping.

Two things worth knowing, because neither announces itself. The amount slider
stays live while a send is switched off, which is deliberate: that amount is
still this send's own, so you can set a send up before you switch it in, which is
how most sends get used. And soloing works the way you would expect, which took
some getting right: solo a reverb bus while the send feeding it is switched off
and you hear the reverb bus, not the dry part that normally feeds it. The first
version of this got that wrong and would have played you the full level dry vocal
under a soloed plate, which is the opposite of what soloing the plate is for.

A project saved with a send switched off will not open in v0.15.0 or earlier.
That is deliberate rather than an oversight: an older build drops the setting, so
a send you had switched off for a chorus would come back on, at its saved amount,
across the whole song.

## Since v0.14.0

**Each send has its own pan now, so a reverb no longer arrives wherever the
part is sitting.**

Pan a guitar hard left and send it to a reverb, and until now the reverb came
back hard left too, because a send has always been a copy of the strip taken
after the pan knob. That is right for a lot of things and wrong for the most
ordinary reverb move there is: you want the part on one side and the wet return
spread across the middle. There was nothing in here that could do it.

There is a pan slider under each send's amount now, with a small button beside
it that says link or own. Link is what every send in every project you have
saved is already doing: it follows the strip, so nothing you have mixed moves
and the slider just shows you where the strip is sitting. Press it to own and
the slider becomes the send's own position, and the send stays where you put it
whatever the strip's pan does afterwards. Press it back and it follows again;
the position you set is kept, so switching back to own brings it back rather
than starting from the middle. Whether the control is a balance or a panner, and
which law it follows, is the strip's own setting, because a send is a copy of
the same source and what that source is cannot differ between them.

Two things worth knowing. A pre fader send has never carried the strip's pan,
which is part of what pre fader is for, so with link on there its slider is
showing you the strip and the send is carrying none of it; switch to own and you
can place it. And moving a send's pan while something is playing travels like
every other control in here rather than jumping, including switching the link,
which is a thing you will do while listening to the reverb that is in the wrong
place.

A project saved with a send moved off the strip will not open in v0.14.0 or
earlier, which is deliberate: an older build would drop the position and play
you a send nailed back to wherever the part is panned, which on a hard panned
guitar is the whole width of the image. That is now the fourth setting in a row
in that position, with the slot mix, the width and the VCA masters.

**Every effect slot has a Mix control, which is what parallel compression has
always needed and what this studio had no way of doing at all.**

Squashing a vocal flat and then blending the squashed version back under the
untouched one is how a vocal gets loud without sounding small, and it is the
same trick on a drum bus, on a room mic, and on anything you want the weight of
without the sound of. Until now there was no way to do it in here. A plugin
with its own mix knob could do it for itself, and plenty have none: everything
else had to go out to another insert on a send, which costs you a strip, a
return and a routing to set up, and which does not work at all on something
that has to sit in series with the rest of the chain.

There is now a knob and a figure on every slot in the effect rack. 100 % is the
effect on its own, which is what every slot in every project you have saved
does and will keep doing until you touch it. Pull it down and the signal that
went into the plugin comes back up underneath what came out of it: 50 % is half
and half, 0 % sounds like the plugin is switched off. So a compressor set far
harder than you would ever use it, blended at 30 %, is a vocal that sits up
instead of one that is squashed, and a saturator at 20 % is weight rather than
distortion.

Two things about it are worth knowing, because neither of them is visible.

The level does not move as you turn it. A blend of a signal with a processed
copy of itself holds its level all the way across the travel, which is the
whole point of a mix knob: if it got louder as you turned it down, every
comparison you made with it would be a comparison with a volume change, and
louder always sounds better. The cost of that choice is at the other end: a
reverb or a pitch shifter sounds nothing like what went in, and blending one of
those half and half comes out about 3 dB quieter than either on its own, so turn
it up. That is the right way round, because a reverb that got quieter is
obvious and a compressor that got louder is not.

And it does not thin the sound out. Some plugins, mastering limiters and linear
phase equalisers especially, hold your audio back by a few thousand samples
while they look ahead at it. Blending the processed sound against the untouched
one without accounting for that is adding a signal to a delayed copy of itself,
which is a comb filter: a plugin holding back 64 samples would put a complete
cancellation at 375 Hz and another every 750 Hz above it, and one holding back
4096 would smear the whole thing. The symptom would be that the mix knob sounds
hollow on some plugins and fine on others, which is the worst kind of problem to
have because nothing about it points at the knob. The untouched side is delayed
to match whatever the plugin says it needs, so the two sides are the same moment
of your performance however much lookahead is in front of them, and the slot
costs the same delay at every position of the control.

It reaches a bounce from the same line that plays it, it moves with the plugin
when you drag an effect to another slot or another strip, and it is saved with
the project. A project with a blend set on any slot will not open in v0.14.0 or
earlier, for the same reason as the width: an older build would drop the setting
and play you a serial compressor where you had set up a parallel one.

**A stereo width on every mixer strip, which is the control this studio could
tell you that you needed and could not give you.**

The control room under the master has had a mono button since v0.9.0, and it is
the check that finds two microphones fighting each other before a phone speaker
or a club PA finds it for you. What it could not do was anything about what it
found. There is no utility plugin in here, no imager and no mid/side anything,
so a pair of overheads that half vanished when you pressed mono left you with a
diagnosis and no cure.

Every strip has a width knob now, above the pan, reading in per cent. 100 % is
the recording exactly as it is and the knob is doing nothing at all at that
setting, which is where every project you have already saved opens. Below that
it pulls the two sides together, 0 % being the same fold the mono button does.
Above it, up to 200 %, it pushes them apart. Double click puts it back to 100 %.
It is on the master too, so you can narrow a whole mix, and it reaches a bounce
from the same line that plays it, so an export cannot come out wider or narrower
than what you heard.

Two things worth knowing before you reach for it.

**It fixes the kind of stereo made with pan pots or a coincident pair, and on a
spaced pair it trades one problem for another.** If the two microphones disagree
in level, narrowing genuinely puts the image back together and loses nothing.
If they disagree in time, which is what a spaced pair or a delayed double gives
you, then pulling them together is summing two nearly identical signals a
fraction of a millisecond apart, and that is a comb filter: a row of notches
through the part, which sounds hollow rather than cancelled. Your ear sorts that
out in a room, where the two sounds come from different places, and cannot sort
it out once it has happened inside a mix. So narrow a pair of overheads by all
means, and be careful with a guitar you doubled by delaying it.

**Above 100 % a strip can go over full scale even though nothing going into it
did.** A wide pad, a Haas doubled guitar or anything with one side's polarity
flipped is the worst case, and at 200 % such a part comes out twice as loud as
it went in. The strip's own over indicator will light, as long as that strip is
metering its output, which is what every strip does unless you have changed it.

The width is saved with your project, it goes back to 100 % when you reset a
strip, and a project saved with it will not open in v0.14.0 or earlier. That is
deliberate rather than an oversight: an older build would drop the setting and
open a mix you were holding in mono with that strip wide again, which is not
something you would want it to do quietly.

**VCA masters: one fader over several strips, and it cannot lose the balance
underneath it.**

Getting a rough mix meant moving faders one at a time. Four strips of drums are
four drags to pull the kit down 2 dB, and the moment you do it by hand the
balance you spent twenty minutes setting inside the kit has moved, because no
two drags are the same size. There was nothing in the mixer that moved a group
of strips together at all.

There are four VCA masters now, in a column beside the mixer. Right click any
strip and pick one under **Scaled by**, and that master scales it. Pull the
master down 3 dB and every strip under it goes down 3 dB: not three and a bit,
exactly 3, so the balance you set inside the group is exactly where you left it.
Each master says how many strips are under it, so a fader that is doing nothing
looks like one, and unity is marked by double clicking, which puts it back to no
change at all.

The reason it holds the balance is that a master does not touch your faders. It
is a second gain stage sitting after them, so your own fader positions are never
rewritten and there is nothing to drift. That also means a master can take a
group above the +10 dB a fader stops at: a strip at +6 dB under a master at
+6 dB really is at +12 dB, because the master is a separate gain and not a
remote control for your fader.

Taking a master away keeps the level you were hearing rather than jumping. The
master's contribution is folded into that strip's own fader, so choosing **No
VCA master** on a strip held 6 dB down leaves it where it was instead of
throwing it 6 dB louder mid mix. The one case it cannot keep is a strip that was
above +10 dB with its master, since no fader reaches there, and when that
happens the studio says so and says by how much rather than quietly dropping it.

**There is a second case it does not keep, and it is worth knowing if you
automate your faders.** The hand back works by writing the master's
contribution into the strip's own fader, and a fader with a volume curve drawn
on it is written by that curve instead, every block the transport is rolling.
So unassigning a master from a strip whose own fader is automated leaves the
curve in charge: the level goes to whatever the curve says, at once if you are
playing and the moment you press play if you are not, and a bounce reads the
curve too. What unassigning ought to mean to a curve somebody drew is a
decision about what automation means rather than something to patch in
passing, so it is written down rather than guessed at. Until it is settled,
the thing to know is that an automated fader is the level and a master coming
off it will move the strip.

A post fader send follows the master, so a reverb stays in proportion when you
ride a group. A pre fader send does not, which is what you want from a send
whose level is meant to stay put. The master reaches a bounce exactly as it
reaches the speakers: it is applied in the one place the fader, the pan and solo
already meet, so a mix cannot come out of an export different from the one you
heard.

A project saved before this opens exactly as it was, with nothing grouped and
every master at no change. A project saved with this will not open in v0.14.0 or
earlier, and that is deliberate: an older build would drop the masters and bring
a mix that was being held 6 dB down back 6 dB up on every strip in the group,
which is not something you would want it to do quietly.

## Since v0.13.0

**You can read what a pan knob is set to, and type a figure into a fader.**

Three of the four controls on a mixer strip had no number on them. The pan knob
had none anywhere, not even in a tooltip, so the only way to tell where a strip
sat was to look at the angle of a knob thirty pixels across: no way to match two
tracks, no way to tell a nudge from a shove, no way to write a position down and
come back to it. The fader printed a figure and would not take one. The trim
printed its figure in a tooltip, with a third set of rules for how a number gets
printed in the same mixer.

All three now have a readout under them that you can read and click into. The
pan reads **C** in the middle and **L** or **R** and the per cent off centre
either side, so a vocal sitting a little right of centre is R12 rather than a
guess. Type **L50**, **50L** or **-50** for half left, **R50**, **50R** or
**+50** for half right, and **C** or **0** for the middle. A figure with no side
on it, a bare 50, is read as half right, which is what Steinberg's studios mean
by it; the one thing worth knowing is that Ardour means the middle by the same
number, so if you have come from there, put a letter or a sign on it. The fader
and the trim read in decibels, and you can type into both, which is what lets
you set a trim to exactly -3.5 to match two takes instead of easing a knob round
and hoping.

The strips are a little taller to make room, and the grid scrolls, so nothing
has gone missing. The master strip paid for its readout out of fader travel,
about twenty pixels, which is the one place in this change something got smaller
rather than larger.

Two faults turned up while this was built and both are worth knowing about,
because they are the kind that do not announce themselves.

The fader quietly rewrote figures you typed. The control had a step on it from
when it was drag only, and the studio snapped a typed figure to that step before
printing it back, so three hundred and fifty one of the thousand figures the
readout can show came back as a different figure: type -72.0 and it showed
-71.8, type -89.9 and it showed -inf. The send beside it had already had exactly
this fixed the day before, in the same file, with a comment explaining why. The
fader had been left out. The step is gone, and there is now a test that no
control in the mixer may have a step finer than the figure it prints.

And a figure on this very page was wrong twice before it was right. The pan
convention was justified by a reading of how Ardour's own pan dialogs behave,
and the reading was wrong; the correction says plainly what they do, which
matters because it makes the remaining risk a track that was meant to stay put
moving, rather than a track moving to the wrong side. The decision was kept and
the reasoning was fixed, which is the way round that keeps a studio honest.

**A MIDI file that carries film or video timing now imports at the right
speed.**

Most MIDI files count in beats and were always read correctly. A few count in
frames instead, which is what you get from a video tool or something that came
off tape, and every one of those this studio has ever opened was read at the
wrong frame rate. A file cut at 24 frames a second came in twenty per cent
short, so a four bar phrase finished three bars and a beat in; 25 frames came
in 4.2 per cent late. Nothing about it looked wrong on screen, which is why it
sat there for as long as it did.

It was one pair of brackets in the part that reads the frame rate out of the
file's header, and it is fixed. If a file's header gives a frame rate that is
not one of the four the MIDI standard defines, the studio now says so and
declines the file rather than guessing at thirty frames, which is what turned
the film rate from a small error into a large one.

One limit moved with it. The furthest out a note can sit in an exported file is
now about 279,000 beats, which is 38 hours of music at 120 bpm, down from four
times that. The old figure was past what a MIDI file can actually describe, so
a note out beyond the new one would have been written in a form other programs
read as a completely different position. Nothing you could reach by dragging
goes anywhere near either number.

**Your sends have a proper level control at last: it reads in decibels, you can
type a figure into it, and it goes above unity.**

A send's amount used to be a bare slider with no number anywhere near it, and
the scale underneath it was wrong in a way you could feel without being able to
name. Half the travel covered the top 6 dB, and everything below -40 dB was
squeezed into the last one per cent of it, so a quiet wash of plate on a drum
bus sat a pixel off the bottom and a small nudge changed it by a lot. Worse, it
stopped at 0 dB. If you had pulled a guitar fader down ten decibels, its reverb
came down with it and there was no way to put it back.

Now it travels on the same scale as your faders, 0 dB three quarters of the way
along and up to +10 at the top, with the figure printed beside it. **Click the
number and type what you want**, so you can put a vocal reverb at exactly -18
and match the other vocal to it, and **double click the slider for exactly 0
dB**, which is what every other studio does with that gesture. The reading is
the send's own level, not what arrives at the reverb: on a post fader send your
strip's fader is still in front of it.

Nothing in your projects moves. Every send you have already set opens at exactly
the level you left it, drawn in a different place along the slider, and a send
you have not pointed anywhere still starts silent so choosing a destination
never dumps a full level copy into it.

One honest note about how this was found and fixed, because it is the kind of
thing worth knowing about the studio you are using. The first version of this
change let you push a send to +10 and then silenced it: something further down
the mixer still believed a send could never be louder than the track it came
from, so the top quarter of the new control was a mute, with the number on
screen still reading 6.0. It was caught by a review before it went anywhere
near you, and the reason it could happen at all is that two of the studio's own
tests disagreed with each other about that question and both passed. They do not
any more.


**If a plugin changes how much it delays your audio, the studio notices now and
puts the track back in line.**

Plenty of plugins change their own delay while they are loaded. Switch on
oversampling in an EQ, turn the lookahead up on a limiter, put a filter into
linear phase, or load a preset that does any of those, and that plugin starts
holding your audio back by a few more milliseconds than it was.

The studio only ever checked that figure when you loaded, removed or bypassed
something. So if you changed an oversampling switch while mixing, that track
went out of line with every other track and stayed there, and nothing told you.
No error, no crackle, nothing on screen: your guitar just sat a few
milliseconds behind your vocal, by an amount that depended on which plugin
setting you had touched. The only way it ever came right was by accident, the
next time you happened to bypass something.

**You should not have to know that, so now you do not.** The plugin says its
delay has changed, the studio re-reads it and lines everything up again within
a quarter of a second. There is nothing to switch on and nothing to set.

Two things worth knowing about how it behaves. **It does not do it while you
are recording**, because the position a take gets written down at is worked out
once when you press record, and moving it halfway through would put a join in
the middle of your performance: anything a plugin reports during a take is
picked up as soon as you stop. **And it does not do it in the middle of a
bounce** either, for the same reason, so an export is never half lined up one
way and half the other.

You may hear a very short break at the moment you flip such a switch, on the
tracks that are being lined up. That is the realignment happening, it is what
the plugin standard itself says to expect, and it is a better deal than the
silence you used to get, which was the mix quietly going out of time instead.

**You can move an effect to another slot now, and it takes its settings, its
window and anything automating it with it.**

Until now there was no way to change the order of your effects at all. The only
thing you could do was remove one and load it again somewhere else, and loading
it again gave you back a plugin at its defaults: every dial you had set was
gone. So putting a compressor in front of a reverb you had already dialled in
cost you the reverb. Order is most of what a chain is, and the studio was the
only part of this job that could not do it.

Right click an effect in a mixer rack and you get **Move up**, **Move down**,
**Move to slot**, and **Move to insert**. The effect itself changes hands
rather than being rebuilt, so everything about it comes along: the settings, the
window if you have it open, and the bypass button's state.

**If you drop it on a slot that already has something in it, that one steps out
of the way by one slot and nothing else in the rack moves.** This is what
Steinberg, Apple and five other studios do: nothing swaps the two over, and
nothing overwrites what was there. A drop into an empty slot is just a move, and
the gap you leave behind stays a gap rather than the rack closing up, so the
positions you have arranged stay where you put them.

**Automation follows the effect.** If you have a curve on a filter's cutoff and
you move that filter down the rack, the curve goes with it rather than staying
pointed at the slot and driving whatever lands there. Avid is the only studio
whose manual says outright what should happen here, and this is what it says.
An effect that is not installed on this computer moves too, with the settings
the project is keeping for it, so you can arrange a rack now and install the
plugin later.

**Move to insert puts the effect after everything already in that rack**, which
is the only choice a menu can make that cannot change what the other strip
already sounds like. Moving is not offered while you are recording, and the menu
says so rather than quietly doing nothing: the alignment of a take is worked out
once when it starts, and moving a plugin mid take would move it underneath you.

**One thing to know about undo, because it can bite and it is not obvious.**
Undo has never covered loading or removing a plugin, and it does not cover
moving one either, but your automation curves are in the undo history. So if you
move an effect and then press Ctrl+Z, the undo takes a curve's aim back to the
slot it was pointing at before the move while the effects themselves stay where
you put them, and a curve can end up on the wrong effect. If that happens, move
the effect back or re-aim the curve. Fixing it for good means changing how a
project remembers which effect a curve is aimed at, which is the next piece of
work in this corner, and it is worth saying plainly rather than letting you find
it in the middle of a mix.

## Since v0.12.0

**Your meters now hold the loudest level they saw and tell you when something
went over, and they fall at a speed that stays the same whatever your buffer
size is.**

Three things, and the first one you will notice without being told. There is a
line across each meter sitting at the loudest level that strip reached, held
for three seconds from the last time it was beaten. You no longer have to catch
a peak going past out of the corner of your eye while you are playing: finish
the take, look at the meter, and the line is still there.

**A red mark at the top of a meter means that strip went over full scale, and
it stays lit until you clear it.** That is the one a take gets ruined by, and
it was the thing the studio could not tell you before: a single transient over
the top on the way into a take left nothing behind, and the only way to find
out was to look at the waveform afterwards and wonder. Click a meter to clear
that strip, alt click to clear every strip at once, which is the same pair of
gestures Pro Tools, Ardour, Reaper, Logic and Bitwig all use.

**Nothing has clipped when that mark lights, and the wording is careful on
purpose.** This mixer works in floating point and has the headroom, so a signal
over full scale inside it is intact. What the mark means is that it will clip if
it reaches your interface or a 16 or 24 bit export at that level. Pro Tools say
the same of their own mixer in as many words and use two colours for the two
cases. If you want to know what a finished file actually measures, that is the
Mix report tab, which reads true peak to the broadcast standard and sees the
peaks between samples that a meter like this one cannot.

**And the meters fall properly now.** This is the fix you will feel rather than
see. The fall was a fixed step per processing block, which meant the speed
depended entirely on your buffer size: at 64 samples a meter dropped at about
686 decibels a second, and at 1024 at about 43. Sixteen times the speed for the
same meter, set by a control in Preferences > Audio that has nothing to do with
metering. Tracking is done at a small buffer and mixing at a large one, so you
were getting both, and the fast one was the one you had while setting a record
level: it snapped down before you could read it. Meters now fall at 13.3
decibels a second whatever the buffer, which is Ardour's own default and sits
just above the fastest of the old broadcast peak meter standards. The "In" meter
in the transport bar had the same fault with a worse constant, over 1000
decibels a second at a small buffer, and it is fixed too.

A few things worth knowing:

- **It changes nothing you can hear and nothing in a bounce.** A meter is only a
  reading. An export no longer leaves a strip lit red either, which it would
  have: a bounce is fully compensated and is not monitored, so it can legitimately
  go over where the playback you actually heard never did, and a mark left behind
  by that would have been telling you about a signal nobody listened to.
- **An over on a strip is not the same as an over in your take.** It depends
  where that meter is reading. On an armed strip the meter follows the input, so
  the mark is about the take. On a strip metering its output the fader and the
  pan are in front of the mark and the recorder is behind it, so a mark there is
  about the mix, not the file.
- **PAN One and other plugins have no over indication**, because no metering
  position reads the point an instrument take is recorded from. That is the same
  gap the metering positions have and it is honest to say so rather than let you
  trust a mark that cannot see it.
- **The three figures are not settings yet.** The fall speed, the three second
  hold and the full scale threshold are fixed. A page for them is the next thing
  in this corner.

**Your strip meters can show what you are actually recording, and from now on
they do it by themselves while you are tracking.**

Until now every mixer meter read one place: the very end of the strip, after
the trim, after the effects, after the fader and after the pan. Nothing could
move it. That is the right place when you are mixing and the wrong place when
you are tracking, because what goes to the file is taken before any of it. So
with a guitar coming in on insert 1 and that strip's fader sitting at minus ten,
the meter read ten decibels quieter than the take you were recording, with
nothing on screen to say so. If you set your preamp by that meter you set it by
a number that was wrong, and the only way to find out was to look at the
waveform afterwards.

**Arm a strip and its meter now follows the input on its own.** Armed with the
transport stopped, which is when you set a level, and all the way through a
take: the meter shows what is being written, not what is leaving the fader.
Disarm the strip and it goes back to wherever you had it: it is the arm that
moves the meter, not the record button, so a strip left armed after a take goes
on showing you its input, which is what you want while you are deciding whether
to keep the take. This happens whatever
the studio's monitoring is set to, including off, so it works if you listen
through your interface's own direct monitor, which is what most people with a
UMC1820 do.

That is how the other studios do it. Ardour and Mixbus move the meter to the
input while a track is armed and move it back afterwards, and Pro Tools say an
audio track's meters show "the signal being recorded or played back from the
hard drive". One exception, which is Ardour's too: if a strip is armed and you
are just playing the song back rather than recording, the meter goes back to
your chosen position, because what you are hearing is the arrangement rather
than your input.

**And you can set it yourself, per strip.** Right click a strip and go to The
meter on this strip reads:

- **input**, before the trim and the polarity, which is the take exactly as it
  goes to disk.
- **pre fader**, after your effects and before the fader and pan, which is what
  your plugins are actually putting out and the number to watch when you are
  worried about hitting something too hard.
- **output**, after the fader, the pan and the mute, which is where the meter
  has always read and is still the default.

Every project you have already saved opens reading exactly what it read before,
and the setting is saved per strip from now on.

A few things worth knowing:

- **The names say what is in the reading rather than just naming a spot**, and
  that is on purpose. "Post fader" means two different things depending on
  whose manual you read: in Ardour and Cubase it is before the pan, and the
  reading this studio has always had is after it. So the position is called
  output and the menu spells out what it carries, rather than borrowing a word
  that would have meant the wrong thing to half the people reading it.
- **The input position reads the socket that strip is wired to**, so it is
  offered only on a strip that has an input. On a strip fed by PAN One or
  another plugin there is nothing at the socket to read, and metering a plugin
  before the strip is a separate job that is not done yet.
- **It changes nothing you can hear and nothing in a bounce.** A meter is just
  a reading. Exports are unaffected, no strip's meter follows an input through
  an export, and moving the setting moves no signal and adds no latency.
- **Hover the fader** and it tells you which position that meter is reading and
  which one you picked, which is how you tell that a strip is metering its
  input because it is armed rather than because you set it that way.

## Since v0.11.0

**You can stop hearing the old take while you punch in.** Right click a mixer
strip, go to The arrangement on this strip, while monitoring, and pick Silence
the arrangement while monitoring this input.

Until now, monitoring a live input added it to the strip and the strip's own
clips carried on playing underneath. So dropping in on a guitar part meant
hearing the previous take and your guitar at the same time, for the whole
record pass, because the recorder here starts before the transport rolls and
ends after it stops. Set that strip to silence the arrangement and the old take
steps out of the way while you are being monitored, and comes back on its own
when the pass ends.

**It is a choice rather than a fix, and that is deliberate.** The studios
disagree about this, and not at an edge: Pro Tools and Ardour switch the track's
own playback off, Cubase and Logic mix it in with your input and say so in
their manuals, and Reaper offers it per track. What this studio did until now is
exactly what Cubase and Logic document, so it was never wrong, only one of two
answers with no way to ask for the other. The default is still the one every
project you have saved already had, so nothing you open moves.

A few things worth knowing before you use it:

- **It is the whole pass, not the punch window.** If you are using Punch, the
  arrangement goes quiet from the top of the record pass rather than at the
  punch point. Pro Tools switches at the punch itself; this does not, yet.
- **It crossfades, over about five milliseconds.** Your input fades up as the
  arrangement fades down, so a punch in and a punch out do not click, and for
  that moment you hear both.
- **Pressing play gives you the arrangement from the first sample.** That took
  three goes to get right and is the kind of thing you would never have found
  in a menu: with this set on an armed strip, the arrangement was fading in
  over the first five milliseconds of playback, so a downbeat sitting exactly
  on bar one lost its attack every single time you hit play.
- **It never touches a bounce.** Whatever any strip is monitoring, an export
  is the full arrangement, fully compensated.
- **It is per strip**, and it only silences playlist audio on that strip, not
  an instrument channel folded into the same one. Reset this strip clears it,
  along with everything else on that strip.

**Every mixer strip can now say what it does about monitoring, and the whole
point of it is hearing yourself on a strip you have not armed.** Under each
strip's arm button there is a small button reading auto, live or none. Click it
to cycle, or right click the strip and pick from Input monitoring, for this
strip, which spells all three out.

Until now monitoring was one answer for the whole studio: off, armed, or
everything with an input, plus the rule from v0.9.0 for what armed means while
the transport is rolling. All of that is still there and still does what it
did. What was missing was any way to say something about one strip.

**What live is for.** You want to hear a microphone without arming it. Checking
that a mic is live before you commit to anything, setting the preamp on your
interface, playing a part along with the arrangement to work out what you are
going to play. Before this the only way to hear yourself was to arm the strip,
which also arms it to record, so the two were the same action. Now they are
not. Set the strip to live and you hear it, whatever the transport is doing,
whether or not it is armed, and whatever the monitoring control up on the
toolbar says.

**What none is for, and you probably need it more than you think.** You have
eight inputs on the UMC1820. If something is plugged into one of them and
wired to a strip, that strip is live every time you arm it, and under the
everything setting it is live whether you arm it or not. A reamp return, a
second room mic you left set up, a talkback mic. Set that strip to none and it
is silent under everything, including while it is being recorded. It still
records perfectly well; you just do not hear it in the room.

**One thing to know before you use live, because it will surprise you
otherwise.** Live really does mean live. If you set a strip to live and then
reach for the monitoring control on the toolbar and switch monitoring off, that
strip keeps going. That is deliberate and it is what every other studio that
has both of these controls does: the strip's own answer beats the project's,
which is the whole reason the control is worth having. But it means that if you
are monitoring on speakers with a mic open and the room starts to ring, the
toolbar is not where you stop it. Set that strip back to auto, or use
headphones. The strip's own tooltip says so, and the toolbar does not say it
yet, which is noted below.

**It gets your alignment right as well, which you will not hear and would have
noticed eventually.** This studio takes the delay compensation off any strip
carrying a live input, because compensation on something you are playing
through is latency you feel. That was decided purely on whether a strip had an
input wired to it. So a strip you never monitor was being left out of the
alignment for no benefit, and a strip you had forced on while monitoring was
switched off would have been compensated and put your own playing a few
milliseconds behind your ear. Both are right now, and both follow the button:
none puts a strip back into the alignment, live takes it out. A bounce is fully
compensated whatever any of these are set to, as it always has been.

**It is saved with the project, per strip, and it starts on auto.** Every
project you have already made opens with every strip on auto, which is the
project rule, which is exactly what they did before this existed. Reset this
strip clears it along with the fader, the pan and the polarity, which matters
here more than anywhere: a strip left on none is silent, and resetting it is
what you would do when a strip has gone quiet and you cannot see why.

A project saved with any of this set needs this version to open properly. An
older build would ignore the setting, monitor everything off the project rule,
and then save the file back without it.

**What is not done yet.** The monitoring control on the toolbar still reads
Monitor: off, armed, on, and nothing up there tells you a strip can override
it. That is one file away and that file is busy, so it is owed rather than
forgotten.


## Since v0.10.0

**Every mixer strip has a polarity flip and an input trim now, which is what
fixes a blend that sounds thin.** At the top of each strip there is a small knob
and two buttons marked with a slashed O. The knob is a trim, plus or minus
20 dB. The buttons flip the polarity of the strip's left and right channel.

This is the one that was most obviously missing, because the studio could
already tell you that you had the problem and gave you nothing to fix it with.
The control room panel under the master folds the mix to mono, and its own
tooltip says that two mics fighting each other show up as the fold going thin.
The Mix report says the same thing in a number. Both of them diagnose it. Until
now the only cure was to go back and move a microphone.

**What it is for, in the two situations you actually meet.** A mic on the
cabinet and a direct box on the same guitar. Or two mics on one cabinet. If the
two paths disagree about which way is up, and whether they do depends on the
cable, the box and where the mics are, then where they agree they add and where
they disagree they cancel, and the blend comes out thin and hollow with the
body gone. It sounds like it needs EQ and no EQ fixes it, because nothing is
missing from either recording: they are deleting each other. One press of the
button on one of the two strips is the whole cure.

**Use it with your ears, while you play.** Put the two takes up, flip one
strip's buttons, and listen for the low end arriving. The wrong way round
sounds thinner and smaller; the right way round sounds like the amp in the
room. Check it against the mono fold under the master, which is where the
problem is loudest. You can flip it while the transport is rolling and while
you are playing through it, which is the only way the control is any use, and
it will not click when you do: it crosses over rather than jumping. How quick
the crossover is follows the trim, because the two share one gain. With the
trim parked it is about a hundredth of a second. If you have trimmed a quiet
direct injection a long way up, it is longer, up to about a tenth of a second
at the top of the trim's range, which you will hear as the strip dipping out
and back rather than as a click.

**It does not touch what you have already recorded.** The take on disk is the
take, untouched, however these controls are set. That is deliberate and it is
what every other studio does: it means you can change your mind about it
tomorrow, or next year, and nothing is baked in. What it does reach is the mix,
the monitoring and the bounce, so what you export is what you heard.

**The trim is the other half of the same job.** It is a gain in front of
everything else on that strip, before the effects and before the fader, so it
is what matches two recordings of one source in level without touching either
fader, and what feeds a plugin a sensible level when a take came in quiet.
Double click it for exactly 0 dB, where it does nothing at all. It is saved
with your project, as is the polarity, so a session you set up comes back set
up.

**Not on the master.** A trim there is what the master fader already is, and
flipping the polarity of a whole finished mix does nothing you can hear while
being exactly the kind of switch you would leave on and never find.

**What is still missing, so you know.** If two mics on one cabinet are at
different distances, polarity is only half the job: the other half is delaying
the nearer one by the difference, and there is no per strip delay yet. Polarity
fixes a wiring disagreement, which is the common case and the one you cannot
hear your way out of. Distance needs the delay, and that is a separate night's
work because it changes how the studio lines every track up.

**And the round trip measurement no longer offers you a button that does
nothing.** If you measure your interface's round trip in Preferences > Audio and
your driver turns out to be telling you the truth, the panel says there is
nothing to correct, which is the good news. It was lighting the **Use this
measurement** button underneath that message anyway, and pressing it did nothing
at all: no change, no complaint, no sign it had heard you. The button now goes
dark when there is nothing to apply, so an honest driver reads as an honest
driver rather than as something that will not work. If your driver is out by an
amount worth correcting, which is most of them, nothing here changes what you
do.

## Since v0.9.0

**Audio clips are read properly now, and the old way was quietly dulling your
takes.** This one has no button and nothing to set. Every audio clip in the
playlist, every bounce, and the preview when you click a file in the browser,
all sound different and all sound right.

Here is what was happening, because it explains a thing you may have noticed
and had no way to name.

When the studio plays an audio clip it has to work out where in the file to
read, and that lands between two stored samples almost every time. It used to
split the difference between the two, which is the cheapest thing you can do
and the worst. Splitting the difference is a tone control: it takes the top off.
**Trimmed in the middle, a take lost 2 dB at 10 kHz, 5 dB at 15 kHz and 12 dB
at 20 kHz.** Not a setting, not a plugin, just gone, and how much depended on
exactly where you happened to drag the edge of the clip. Drag it one sample
further and the same guitar sounded different. Nothing told you, nothing
flickered, no meter moved.

Three ordinary things put you in that position and you could not avoid any of
them:

- **Trimming or nudging a clip.** This is the big one, and it is the one that
  was hardest to see because it is not distortion, it is just dull. Every clip
  you drag the end of, and every clip that does not start exactly on a whole
  sample, which is most of them.
- **A file recorded at a different rate from the one you are working at.** A
  44.1 kHz file in a 48 kHz session was every single sample interpolated, and
  on top of the dulling it was adding grit about 30 dB under the sound, which
  is audible on a cymbal.
- **Stretching or warping a clip**, where the read position moves continuously
  and never lands anywhere near a sample.

It now reads the way a mastering sample rate converter does, built from the
published method rather than from a guess, and measured against the exact
answer: the error is more than a hundred decibels below the sound, where before
it was twelve. A 96 kHz or 192 kHz file dropped into a 44.1 kHz session is now
filtered on the way down instead of folding its top end back into the audible
range. The same read is used for the bounce as for playback, deliberately, so
what you export is what you heard.

**Two things you should know, because they are changes rather than fixes.**

A clip can now read a little louder than the loudest sample in its file. That
sounds wrong and it is correct: the actual waveform between two samples goes
higher than either of them, which is the same reason the true peak meter exists
and reads higher than a normal peak meter. A square-ish full scale sound reads
about 2 dB above full scale. In practice this only matters at one point: if you
import a master that was limited right up to 0 dBFS and bounce it to 16 or 24
bit, it can clip now where it did not before. Pull the clip gain down a
decibel or two if you hit it.

And a hard trim now carries about a millisecond of whatever you trimmed off,
very quietly, because that is honestly what the file sounds like at that point.
If you cut a count-in click tight against the downbeat and hear a trace of it,
drag a short fade in on the clip and it is gone. Every clip already gets a tiny
fade at its edges, so most of the time this is already handled.

**It costs CPU.** Reading a clip this way is about sixty times the arithmetic of
the old way, which is roughly one per cent of a processor core per stereo clip
playing. On a handful of tracks you will not notice. On twenty four tracks of
audio playing at once it is a real slice of the budget, so if you are running a
very large session at a very small buffer size and you start getting dropouts
that you did not get before, that is this. Tell me and I will put a cheaper mode
behind a setting.

**You can see where your mix sits across the spectrum now.** Open the Mix
report tab and there is a bar for every third of an octave from 20 Hz to
20 kHz, under the loudness and true peak numbers that were already there.

It is the check that finds the two things your speakers cannot tell you. One is
energy below what they reproduce at all: a kick with a 40 Hz thump, or a rumble
off a mic stand, that is doing nothing for you on these speakers and plenty on
somebody else's. The other is a resonance sitting exactly where your room
already flatters it, so you keep turning it down and it keeps sounding right.

Five things to know about it.

**It reads the mix, not the speakers.** It taps the master in the same place
the loudness meter does, which is before the control room, so pressing Mono or
Dim does not move the bars. The thing you are checking stays the thing you are
looking at.

**The window length decides how far down it reaches, and the shortest one does
not reach far.** "Window" is how much audio each reading looks at. On the
longest setting, which is where it starts, it separates every band down to
20 Hz. On the shortest it cannot separate anything below 125 Hz, so the whole
bass range comes up as faint stripes instead of bars. That is deliberate: a
band the analysis cannot separate would show a confident number that is simply
wrong, and 20 Hz is exactly the frequency nobody can check by ear. Stripes mean
"lengthen the window or do not trust the bottom here", and the panel says so in
words under the bars. Shorter windows follow the music more closely, so they
are worth having when you want to see a drum hit rather than a balance.

**There is a tilt, and it starts at none, which is not what most analysers
do.** Plugin analysers usually lean the display by about 4.5 dB per octave so
that pink noise draws a flat line, because they measure in even slices of
frequency and pink noise falls across those. This one measures in octaves, so
pink noise already draws a flat line with no lean at all. Leaning it again
would tilt the picture by 45 dB from end to end and would still have looked
believable on music, which is the kind of wrong that is worth avoiding. The
tilted setting is there if you prefer the look, and it is the 1.5 dB per octave
that is actually left over, not the 4.5.

**Speed is the two settings a sound level meter has, by their real names.**
Fast follows a kick drum. Slow shows you the balance over a phrase. If you are
judging a mix rather than watching a transient, slow is the one.

**Peak hold marks the highest each band has reached** and keeps it until you
press Clear peaks, so you can play a section through and then look at what it
actually did.

The bands themselves are the ones every measurement microphone and acoustics
tool uses, taken from the standard that defines them rather than from memory,
and the frequencies on the axis are the standard's own preferred ones: 31.5,
63, 125 and so on. So a reading here means the same thing as a reading from
anything else that measures in third octaves, which is the point of using them.

**There is a noise shaped option for 16 bit exports now, which is the one thing
every mastering tool has and this one did not.** Preferences > Export, third
entry in the dither box. The default has not changed.

What it is for. When you export at 16 bit, the studio has to throw eight bits
off every sample, and dither is what stops that becoming distortion that follows
the music. That part has been here since October. What was missing is a say in
**where the noise it costs ends up.** Flat dither spreads it evenly across the
spectrum, including straight across the few kilohertz your ears are best at.
Noise shaping moves most of it up near the top of the band where you can barely
hear it, and takes it out of the middle where you can.

Worth about **9 dB less noise you can actually hear** on a 44.1 or 48 kHz
export, and a great deal more than that if you work at a higher rate: 24 dB at
88.2, 26 at 96, 33 at 192. The deepest part of the cut sits between 4 and 8 kHz,
which is exactly where your hearing is sharpest, and nothing anywhere in the
audible band comes out worse than it did.

**One thing will look wrong and is not.** A shaped file measures noisier than an
unshaped one, by about 13 dB at 44.1 kHz. That is not a fault and it is not
avoidable: moving noise out of one part of the spectrum has to put it in
another, and the arithmetic only lets you trade what you hear against what a
meter reads. So if you measure the noise floor of a shaped master and find it
higher, that is the feature working.

**When not to use it.** Anything that is going somewhere else to be mastered, or
that you will edit, equalise or export again. Six manufacturers say the same
thing in their own manuals: do not process after dithering and do not dither
twice, and a doubly shaped file is worse than a doubly dithered one. For those,
leave it on triangular or turn it off. Shaped is for the file that is finished.

Two smaller things about it. It only applies at 16 bit, because 24 bit and 32
bit float are not dithered here at all and do not need to be. And the filter has
to be designed for the sample rate you are running at, so if you are on an
unusual one, 64 kHz say, the export quietly uses triangular instead and the
status bar tells you which it wrote. The six ordinary rates, 44.1, 48, 88.2, 96,
176.4 and 192, all have their own.

Why that last bit matters more than it sounds. The filters in circulation for
this are a handful of numbers that get copied from one program to the next, and
nobody can say which sample rate they were made for; the two best known sources
for them disagree about it. A filter designed for 96 kHz, used at 44.1, measured
**worse than no shaping at all** here: it pushes noise into the midrange instead
of out of it. So this studio designs its own for each rate from a published
hearing curve, and the test rebuilds them from scratch every time it runs and
checks they are what shipped.

## Since v0.8.0

**You can hear the mix in mono now, and find out what it costs you.** There
was no way to do that at all, and it is the check that finds two mics
fighting each other. Put a mic in front of a cabinet and another a foot
behind it, or double a vocal, and the two can partly cancel: it sounds big on
your speakers and goes thin and hollow the moment anything sums it to mono,
which is a phone speaker, a laptop, a club PA, a shop, a car on one channel.
You cannot hear that until you fold it.

Under the master in the mixer there is a **control room** panel with six
buttons:

- **mono** folds the speakers to mono. Anything in the middle stays at
  exactly the same level, so what you hear change is only what actually
  changed. If the guitar drops away or the vocal goes thin, those two mics
  are fighting.
- **dim** drops the speakers so you can talk over them or rest your ears.
  Right click any of these buttons for how far it dims, from 3 dB to 30.
- **cut L** and **cut R** silence one speaker, for checking one side on its
  own.
- **Ø L** and **Ø R** flip the polarity of one speaker. On its own that is
  for a listening test. With **mono** on as well it is the useful one: it
  gives you the difference, so everything in the middle cancels and what is
  left is exactly what a mono fold destroys. That is much easier to hear than
  the thing going slightly quieter in the fold. If a fold goes thin and the
  difference goes loud, you have a polarity problem, and flipping one of the
  two mic channels usually fixes it.

**None of this touches your mix.** It is on the way out to the speakers and
nowhere else, which is the whole point of a control room section: your bounce
is unaffected, the loudness and true peak figures in the mix report are
measured before it, and a take records what came in regardless. Leave mono on
and export, and the file is still stereo. The one thing that does go through
it is the click, deliberately, because a dim that leaves the metronome at
full level is not a dim.

Two things worth knowing. The buttons are **not saved**: open the studio and
the speakers are always carrying the mix, because coming back to a session
that is quietly folded to mono and mixing in it for an hour is not something
you can undo. While any of them is engaged, the panel's border and title go
red and it tells you which check you are in, so you cannot leave one on
without the panel saying so.

Two gaps in that, said plainly because the second one is a way to get caught
by the same thing the panel is there to prevent. The amount the dim dims is
not kept between launches, so it goes back to 20 dB every time you start the
studio. And the mixer is a separate window that is closed when the studio
opens, so if you press mono and then close the mixer, nothing on the main
window tells you the speakers are not carrying the mix. The main window
already lights up when anything is soloed and the control room needs the same
light; it is the first thing owed in this corner, and both of these are
waiting on a file that another change is in the middle of.

The fold is 6 dB a side, which is what Ardour does and what Avid's C|24
console documents as its default. The other number in circulation, 3 dB a
side, turns out to come from a surround to mono downmix table in ITU-R
BS.775 rather than from stereo, and using it would push a centred full scale
mix into clipping on the way to your speakers, so the button would distort
the thing it is there to let you judge.

**You can stop hearing yourself over the song.** Monitoring here had one
switch and it never looked at the transport: if a strip was armed, you heard
its input live, all the time. So leaving a track armed meant that playing the
song back to see how the take went had you singing over it, and practising a
part along to the arrangement and then listening to what was already there
were the same thing to this studio. The only way out was to disarm the strip
or turn monitoring off between every take, and then turn it back on, which is
two moves you should not have to make and one you will forget.

Right click any mixer strip and there is a new submenu, **Input monitoring**,
with three answers for the whole project:

- **Monitor whenever a strip is armed.** What it has always done, and what it
  still does unless you change it, so nothing about your setup moves.
- **Monitor only while recording.** An armed strip is silent until you
  actually press record.
- **Monitor like a tape machine.** You hear your input when the transport is
  stopped and while you are recording, and the arrangement on its own during
  playback.

The third one is the one worth trying. It is what a tape machine did, it is
what Cubase calls Tapemachine Style and Reaper calls Tape Auto Style, and it
means you can leave a strip armed all session: play along while stopped, hit
play and hear only the song, hit record and hear yourself again. If you would
rather play along to the arrangement before recording, which is a real way to
work, the first answer is still there and is still the default.

Two honest notes. This does not change anything about a punch: because the
studio records the whole pass and trims it afterwards, which is what gives a
punch its run in, "recording" means the whole pass, so punching in still has
you hearing yourself from the moment you press record rather than only across
the punched line. Fixing that needs the engine to know where the punch is and
it does not yet. And the monitoring box on the toolbar still describes the old
behaviour in its tooltip, because that file is being worked on elsewhere; the
menu you choose the rule in says what each one does.

The setting is saved with the project. Everything made before this opens
monitoring exactly as it did.

**A send can sit still now while you ride the fader.** Every send in the mixer
was taken after the fader, so turning a vocal up turned its reverb up with it
and turning it down took the reverb away too. That is the right behaviour most
of the time, which is why it is the default everywhere, but it is the wrong one
whenever you want a fixed amount of something: ride a vocal through a chorus
with a reverb on a send and the reverb rides with it, so the effect blurs
exactly where you were trying to control the part.

Each send now has a small button next to its amount saying **post** or **pre**.
Post is what it has always done and what every project you have already mixed
still does, so nothing moves. Pre takes the copy after that insert's own
effects but before the fader and the pan, so the amount going to the bus is the
amount you set and stays there however you move the fader afterwards. It is
what you want for a reverb or a delay you are treating as part of the sound
rather than as an effect on the part.

A mute, or soloing something else, still silences both kinds, so solo still
works the way you expect. If you would rather a pre fader send kept feeding its
bus through a mute, which is what Ardour does by default because it treats a
pre fader send as a headphone mix for whoever is playing, there is a setting
for it on any strip's right click menu. It is off, because this studio has one
pair of outputs and no separate headphone mix, so leaving it on would just mean
soloing a vocal still let a guitar through its reverb.

The names on the button come from Reaper, which is the clearest about what the
two taps actually are: "post fader (post pan)" and "pre fader (post FX)". The
pre fader copy does not carry the strip's pan, which is what every studio does
and what the second half of that name is telling you.

Two things worth knowing. Switching a send between the two crossfades over the
same few milliseconds every other level in the mixer moves in, so you can click
it while something is playing without putting a click on it. And a bounce
carries the choice, so what you export is what you heard.

**Your sustain pedal works properly now, and the note that used to hang is
gone.** If you play with a sustain pedal, there were two places this studio
let you down, and both of them looked like the plugin's fault rather than
ours.

The one you would actually have run into: hold the pedal down, play
something, then click a different channel in the rack to play a different
sound. The note you were holding kept ringing, and nothing you did with your
foot would stop it. Lifting the pedal did nothing, because by then the studio
was sending your pedal to the new channel and the old one never heard it. The
note stayed until you next pressed Stop or clicked in the ruler, which if you
were working over a stopped transport could be the whole of a take.

The other one you would not have noticed until it bit you: when you pressed
Stop while the pedal was down, the studio was not actually telling the
instrument to release the notes it was holding. It leaned on one catch all
message at the end instead, and a plugin is not required to understand that
message at all. On the ones that do not, the notes hung.

Both come from the same thing. A synth is required to ignore a note release
while your sustain pedal is down and act on it when you lift your foot, which
is the whole point of a sustain pedal. The studio never knew where your pedal
was, so the moment it told a plugin to release a note it crossed that note off
its own list, at exactly the moment the plugin is required to be still holding
it. Everything downstream was then working from a list that was wrong whenever
your foot was down. It knows where the pedal is now, and it keeps an honest
list of what is still ringing.

Worth saying what has deliberately not changed: a loop still does not take
your foot off the pedal when it comes round. Some studios do lift it there and
it is a real disagreement rather than a right answer, but a loop is meant to
be a continuation, and having your pedal go dead for the rest of every pass is
worse than the thing it fixes. What is different is that the studio now
remembers what the loop left ringing, so the next time you lift your foot, or
press Stop, it gets released properly.

Not done yet, and you will notice it: a pedal press is still not recorded
into a take. Play a part with the pedal and you will hear it as you play, but
the pedal is not kept in the clip the way your notes are, so playing the part
back will not sustain. That is the other half of this and it needs a change to
the project file, which something else is in the middle of.


**Notes you play in now land where you played them.** If you played a keyboard
part into this studio it came back late, every time, and not by a fixed amount
you could learn to play against: it moved with your buffer size, with your
driver, and with whatever plugins happened to be loaded on the master that day.

The reason is worth a sentence because it is the same reason recorded audio
used to land late. You are playing along to what you hear out of the speakers,
and what you hear left the studio a little while ago: it has been through the
delay compensation, through anything on the master, and out of the converters.
So you play in time with something that is already a few milliseconds old, and
your notes get written down where the transport is now rather than where the
music you were following is. That was fixed for audio takes a few weeks ago.
Now it is fixed for notes, and for the knob moves recorded beside them.

There is a part of it that only applies to MIDI, which is why this took its own
go: the way the app collects notes from your keyboard, a note is handed over in
the block after the one you played it in, so there is an extra buffer's worth
of lateness in a MIDI part that is not in an audio take. That is now taken off
as well.

**If you record a guitar and a keyboard in one pass, the two now line up.**
That one had got worse rather than better: when audio takes were corrected and
notes were not, the gap between the two halves of such a take grew by the whole
of the studio's own compensation. They agree now.

Two things deliberately left alone, so nothing moves that you did not ask to
move. Bouncing an instrument channel to audio along with its notes is
untouched: that mode cannot tell whether you are playing live or printing a
pattern that is already on the grid, and dragging a printed pattern off the
grid would be worse than what it does now. And notes that a plugin generates
itself, an arpeggiator say, stay exactly where the plugin put them, because
they were already on the beat.

What is not done yet: the correction assumes the only delay in front of your
keyboard is the one the audio driver reports. USB and DIN MIDI add a little of
their own that nothing measures, so if your parts still feel a hair late there
is a known figure missing, and measuring it wants a MIDI cable looped back the
way the audio round trip measurement works. That is the next piece.

## Since v0.7.1

**Moving a fader while something is playing no longer makes a noise.** Nor does
moving a pan knob, or a send, and nor does a volume or pan automation curve
playing back. They all used to, and here is what was happening: the mixer
looked at where your fader was once every buffer and then held that level for
the whole buffer, so dragging a fader did not move the level smoothly, it moved
it in steps, sixty or so a second. Each step is a tiny instantaneous jump in
the signal, and an instantaneous jump is a click. Quiet, but broadband, and
right across whatever you were listening to. Riding a fader into a chorus put a
faint crackle on the chorus.

The gain now travels to where you have put it instead of jumping there, over
about five milliseconds, which is quick enough that the fader still feels
immediate. Measured, the worst single jump during a drag is about thirteen times
smaller, and the part of the mess that lands up where a click is heard is down
by about 12 dB. Solo and mute already worked this way; the fader sitting two
lines away in the code did not.

Three other things came out of the same work:

- **A send fading to nothing fades all the way.** Pulling a send down used to
  stop feeding the bus the instant the control hit zero, which on a track with
  a lookahead plugin anywhere in the project chopped the last few milliseconds
  off the fade, somewhere you could not see it.
- **Pointing a live send at a different bus no longer dumps a few milliseconds
  of the old bus's sound onto the new one.**
- **Switching a strip between balance and panning, or changing the project's
  pan law, no longer jumps the level** by up to 3 dB in the middle of whatever
  is playing.

**What this does not fix, so you know what to expect.** An automation curve
still reaches the mixer once per buffer, so an automated fade comes out smooth
but still slightly stepped underneath, and that part is unchanged. Removing it
means reading the curve for every single sample rather than once a buffer, which
is the next job in this area and is written down. There is also a better way to
do the smoothing itself, which I measured at about 30 dB better than what is
here; I did not take it tonight because it would make mute and solo noticeably
slower to go quiet, and that trade is worth making deliberately rather than in
passing. The measurement is kept in the repository so it can be.

A bounce is unaffected by any of this, by design: every one of these gains is
put exactly where it belongs before the first sample of a render, so an export
is never the mixer catching up. That was wrong in the first version of this
change and an audit caught it, which is worth saying because the symptom would
have been a quiet first beat on some exports and nothing anywhere to explain
it.

**You can measure what your interface actually costs you, instead of trusting
it.** Patch a cable from one of your outputs back into one of your inputs, open
Preferences > Audio, pick those two channels next to **Loopback cable, from**,
and press **Measure the round trip**. The studio plays a signal down the cable,
listens for it coming back, and tells you to a fraction of a sample how long
the whole trip took. If that disagrees with what your driver claims, press
**Use this measurement** and the record offset correction is set for you.

This is the last loose end in takes landing where you played them. The studio
already pulls a recording back by what the driver says the round trip is, but
that is the driver's own word for it, and plenty of them understate it or, on
ASIO, do not answer at all. When that happens everything you overdub sits a few
milliseconds late, which does not look like anything on screen and sounds like
you cannot keep time. The correction to it has been in the preferences for a
while and until now the only way to find the number was to record a click
through a cable and eyeball it against the grid.

**What it tells you when it will not give you a number is the useful part.**
Nothing coming back means check the cable. If that input is hearing something
loud but none of it is the signal, it says so instead, and tells you to look at
which socket the cable is in rather than at the gain: it would be no help at
all to be told to turn up an input that is already nearly clipping. A reading
that will not settle means something else is in the loop. Too loud means turn
the input gain down, and that one now recovers by itself once you do, which it
did not in the first version of this.

**Two things worth knowing.** Turn off anything you are monitoring before you
measure, because an input you are listening to sends the signal back out again
and that is a loop rather than a round trip. And measure again if you change
your buffer size or your driver: the studio drops the measurement when it sees
you do, rather than quietly applying a figure that was about something else.

I should be straight about one thing: none of this has been tried on your
UMC1820, or on any real hardware at all. The measurement itself is built from
the published algorithm that the JACK and Ardour calibration tools both use,
and it is tested against thousands of simulated loopbacks, but whether your
interface and its driver behave is the part only you can find out. If the
number it gives you looks wrong, it probably is, and I would rather hear that
than have you dial it in by hand.

**You can take the feel off something you played and put it on something you
programmed.** Play a bar of hi-hats or a bassline in by hand, the way it
actually sits. Then open the channel rack, press **Feel from a part**, and pick
that clip out of the list. Whatever you step in from then on sits the way you
played, rather than the way the grid says.

The swing control has been there a while and it does a different job. Swing is
one number: every offbeat moves by the same amount, which is what a shuffle is
and is not what a person does. A person is late on some notes and early on
others, leans on the backbeat, and barely touches the hat before a fill. There
is no percentage that describes that. The only thing that describes it is the
performance, which is why every studio that takes this seriously lets you lift
it off a part and apply it somewhere else.

**What it takes is the timing and the accents, and the accents are on the Feel
control.** With Feel on Tight you get the timing alone. On Played or Loose you
get how hard you hit each step as well, measured against your own average, so a
part you played at one steady level does not change anything and the one where
you leaned on the two and the four does. Turning it off is **No feel**, which
puts you back on the swing you had.

**It adds your feel to what is already there rather than straightening the
part onto it.** Ableton works this way and Pro Tools, Cubase, Logic and
Cakewalk work the other way, where the part gets dragged onto the donor's
positions. Theirs is a quantiser with a crooked grid: it throws away whatever
timing the part already had. If you do want that, quantise first and then
apply the feel, which comes to the same thing and is your decision rather than
one made for you.

I will be honest about how much of that you can hear today, because it reads
as though a lot turns on it. For a note sitting exactly on the grid the two
come to the same answer, so the difference only shows on a note that is off
the grid, and the next paragraph but one explains that those are left alone
anyway. So what actually keeps a part you played from being straightened is
that rule, not this one. This is the arithmetic being right so that it stays
right when that rule becomes a control.

**It is read at the step resolution the rack is showing**, so a feel taken at
sixteenths moves sixteenths. It is saved in the project, it is one undo, and it
is in a bounce exactly as you heard it, because the groove is worked out at the
same point for playback and for export.

**Two things I would rather tell you than have you find.** It only moves notes
that are sitting on the grid, within about two per cent of a step, which is
what keeps a feel from being applied to the very part you read it from. On
something you played in by hand that means most notes are left alone, so this
is for parts you stepped in rather than a way to re-feel a live take. And the
feel is one per song rather than one per clip, which is where the swing already
lived. Both of those are the next piece of work on this rather than oversights.

**The studio has a time signature.** There is a Sig field next to the tempo in
the transport bar: type 3/4, or 6/8, or 7/8, or 12/8, and the whole studio
follows it. Bar lines move to where the bars actually are, in the playlist and
in the piano roll. The click counts the bar properly and accents the first beat
of it. Snapping to a bar snaps to a bar. The position readout counts beats the
way the signature does, so 6/8 reads 1:1 through 1:6. The song loops at the end
of a real bar. A count-in of two bars counts two bars. A MIDI file you export
says what the piece is in, and one you drop in brings its own signature with it.

Before this, a song in anything but 4/4 would play, because playing never asks
what a bar is, and could not be written: every bar line was four beats apart,
the click accented every fourth beat, and the ruler numbered bars that were not
there. If you write in 3/4 or 6/8, the studio was no use to you.

**The tempo still means quarter notes per minute, and that is the whole thing
this turns on.** In 6/8 at 120, a bar is a second and a half, not three
seconds. That is what Logic says in as many words, it is what Steinberg's own
plugin interface assumes, and it is what Ardour's tempo defaults to. The useful
consequence for you: **changing the signature does not move a single note.** It
moves the lines you see and the clicks you hear, and nothing else. So you can
try 6/8 on something you wrote in 4/4 and change your mind, and nothing has
happened to the music.

**One signature for the whole project for now.** Every other studio lets it
change part way through a song, and this one will, but that wants a night of its
own. What is here is the part that was missing entirely.

**Two things that are not finished, and I would rather say so.** The channel
rack still works in bars of four beats, so in 6/8 its grid will not line up with
the playlist's. I built it to follow the signature, found three separate ways
that lost a pattern you had already drawn, and took it back out rather than
ship any of them. And if you drop two MIDI files in together that are in
different signatures, the clips from the first one get sized to the wrong bar.

**One thing changed in 4/4 as well, so it is worth knowing about.** The piano
roll used to draw its step grid however far out you zoomed, which meant that
past a certain point the lines were two pixels apart and read as a grey wash
rather than as a grid. It now stops drawing them when they get that close and
leaves the beat lines, so zoomed well out you see beats instead of a smear.
Snapping is untouched: if you have snap set to a sixteenth you still get
sixteenth lines wherever you got them before.

**It also fixed something that had quietly been wrong in every MIDI file this
studio has ever written.** Two bytes of the time signature message, the ones
that say how often the metronome clicks and how a quarter note is notated, were
coming out as nonsense because that is what JUCE's own helper puts there. Nothing
reads them in practice, which is why nobody noticed, and that is not a reason to
keep writing them.

**You can punch in now.** Drag a loop range over the line you want to redo,
press Punch next to the Click button, arm the track the part is on, and record.
The new performance replaces what is inside that range and nothing else. The
rest of the take is exactly as you left it.

This is the thing the studio most obviously could not do. Before tonight,
recording over a part you had already played put the new take on top of the old
one and you heard both at once, at full level, which is no use to anybody and is
not what any other studio does. So if one line of a verse was wrong, the only
way out was to sing or play the whole verse again and hope the rest of it came
out as well as it did the first time.

**It rolls in a bar before the punch**, so you get to play into it rather than
stab at the first note cold. You hear what is already on the track up to the
point the studio takes over, and because the recorder is running for that whole
bar, the join at the punch has real audio either side of it rather than a hard
cut.

**Nothing is destroyed.** The clip turns into a take folder with your original
performance as take 1 and the punch as take 2, and the join is a short
crossfade. So you can drag across a lane afterwards to move the join a bit
earlier or later, or drag back across the whole clip to put the original
performance back as if you had never punched. The audio files on disk are not
touched either way. And because this is the same comping the studio already had,
a bounce gets the punch exactly as you heard it.

**Where the crossfades go took reading the manuals rather than guessing**, and
it is the detail that decides whether this is any good. Pro Tools puts the fade
in the old material, finishing right at the punch point rather than straddling
it, so the take you just punched in is at full level from its first sample. The
obvious way to write it, with the fade centred on the join, takes a few
milliseconds off the front of the new part, and the front of the new part is
usually the exact thing you punched in to fix. Avid's own advice is to crossfade
without removing essential audio, and that is why.

A few things worth knowing, because I would rather say them than have you find
them:

- **A punch does not loop.** With Punch on, recording is one pass. Going round
  a loop would mean every pass after the first started exactly on the punch
  point with nothing to lead in from, and the join would suffer for it. Pro
  Tools takes the same view. Doing it properly needs a lead in for every pass
  and is on the list.
- **It will not punch into a clip that is warped, stretched or already comped**,
  and it says so rather than doing something odd. In both cases punching would
  change how the part you did not punch sounds, which is the opposite of the
  promise. Your take still lands on the track, above the old one, so nothing you
  played is lost.
- **Stop early and you keep what you did not punch.** If you drop out halfway
  through the range, the rest of the range stays as it was rather than going
  silent.
- **Punch is saved with the song**, along with the loop range it is taken from,
  so a song you were part way through fixing opens ready to carry on. That also
  means this version writes a project file the previous version will not open.
- Tracking a band with several inputs at once, only the first track punches; the
  others land as ordinary takes.

**And one thing I got wrong and caught before it shipped**, because it is the
kind of thing worth being honest about. The first working version placed the
punched take by measuring from where the transport started rolling instead of
from the start of the clip it was punching into. The two are the same number for
an ordinary recording, so everything looked right. For a punch they are a bar or
more apart, and the result was that the bars you punched went silent, in the
mix and in the bounce, while the studio told you the rest of the take was
untouched. Nothing errored. An audit found it, the arithmetic has moved
somewhere it can be tested, and there is now a check that a note played at a
beat ends up at that beat.

**There is a tuner.** Ctrl+T, or File > Tuner. Play one note and it tells you
which note it is and how many cents sharp or flat, with a needle that fills its
centre when you are in tune.

It listens to whatever your lowest mixer strip has an input wired to, so if your
guitar is already on a strip there is nothing to set up. If you want it on a
different socket, pick one from the menu at the top. If you have not got as far
as the mixer yet it listens to input 1, so it works on a brand new project,
which is when you are most likely to want it. There is an A4 reference too, from
410 to 480 Hz in tenths of a hertz, for anybody working away from 440; it stays
where you put it and belongs to the studio rather than to one song, because a
tuning reference is about the instruments in the room.

**It waits about one and three quarter seconds before it shows you a number,
and that is the whole point of it.** A plucked steel string is sharp when you hit it. Not
slightly: it falls 12.5 cents while it rings, with most of that gone in the
first half second, and it was measured on an acoustic guitar's open low E at a
conference paper rather than guessed at here. Twelve and a half cents is twelve
times the accuracy every tuner on the market claims. So a tuner that answers you
straight away answers you with the attack, reads sharp on every string, and
disagrees with the pedal on your floor.

What this does instead is watch the pitch stop moving. It shows you nothing
until the note has settled, and then it is inside a cent of where the string is
actually going to sit. That wait is not the software being slow: it is how long
your string takes. It is also, for what it is worth, about how long a tuning
pedal appears to take before it makes up its mind.

A couple of consequences of that worth knowing. Pluck gently, with a thumb
rather than a pick, and it settles sooner. And it will say nothing at all rather
than show you a wrong number: if it is reading dashes it has not heard a note it
can trust yet, and the line underneath says whether that is silence, no input,
or a note still settling.

**Two things it is worth me being straight about, both found by auditing it
after it had already gone in.**

It can be fooled by a deliberate vibrato. If you wobble a note at roughly the
rate it takes readings, several readings in a row can land on the same point of
the wobble, agree with each other, and give you a confident number up to about
five cents out. That is now measured and written down rather than waiting to be
discovered, and it is a good deal better than it was: before this it could be
nineteen cents out, which is a fifth of a semitone, and it would have looked
exactly as settled. Hold the note steady and it is accurate to a fraction of a
cent. Wobble it and do not trust the last digit.

And it is noticeably slower at 96 and 192 kHz, because the analysis costs four
times as much work every time the sample rate doubles. At 44.1 and 48 kHz it
takes about eight readings a second and settles in under two. At 192 kHz it
takes about one a second, wants five or six before it will commit, and the
vibrato problem above is worse there. If you are tuning, 44.1 or 48 is the
setting to be in, which is where most of us record anyway. Making that
difference go away is the next piece of work on it.

**What it covers.** Everything from a five string bass tuned down to drop A, up
past the top of a guitar's range. The low end is the same figure Korg design
their own tuners around rather than a round number picked for headroom, and the
range deliberately goes below the lowest note it names, because a tuner that
cannot tell you your low B is flat is no use for the one thing you are looking
at it for. Above the range it says nothing, which took finding: it used to read
a pinch harmonic or a whistle as an exact octave down, confidently.

It reads the note you are playing rather than the loudest thing in the sound,
which matters more than it sounds. On the bottom four strings of a guitar and
everywhere on a bass, the strongest partial is often not the fundamental, and
the fundamental can be missing altogether. Pick the loudest peak out of the
sound and you get an octave up. This finds the repeat in the waveform instead,
which is where the pitch is whether or not there is any energy at that
frequency.

**You can pick up more than one note at a time.** Until now the piano roll
edited exactly one note per gesture. There was no way to grab a chord, move a
riff a sixteenth later, or transpose eight notes together: you did it one note
at a time, eight times, and hoped you had not nudged one of them sideways on
the way.

There is a Select tool next to Draw and Delete. Drag a rectangle round the
notes you want, or hold Ctrl (Command on a Mac) and drag to do the same thing
without leaving the Draw tool. The rectangle catches anything it touches
rather than only what it surrounds, which is what every studio that says
anything about it does, so you do not have to lasso a long note from end to
end. Shift and a click adds a note to the selection or takes it out again,
Shift over a rectangle flips whatever it catches, and clicking a note that is
already selected picks up the whole group rather than throwing the rest away.

Drag the group and it moves as a group. That is the part that took the most
care, and it is worth knowing what it protects you from. If a chord is near
the top of the keyboard and you drag it up too far, every note stops together
and the chord stays a chord. The obvious way to write it lets the top note
stop while the others carry on, which turns a chord into a unison, makes no
sound you would notice at the time, and leaves you finding it later by ear
with no idea which gesture did it. The same rule runs through transposing, the
velocity and the lengths: nothing in a group ever moves without the rest of
it.

A Selection button holds everything that is not a gesture: select all, none or
invert, transpose by a semitone or an octave, nudge the velocity up or down,
duplicate, and delete. Duplicate puts the copy immediately after what you
selected and then selects the copy, so pressing it three times lays three
copies end to end instead of piling them in one place.

Drag a velocity marker belonging to a selected note and the whole selection
moves together, keeping the differences between them, so a ramp you played
stays a ramp instead of flattening the moment the loudest note hits the top.
Painting a row of velocities flat still works exactly as it did, because that
is still the quickest way to do that. Drag the right edge of a selected note
and they all resize together keeping their relative lengths; hold Shift while
you drag and they all end at the same point instead; hold Ctrl or Command and
they all get the same length.

Dragging a group snaps the note you grabbed to the grid, which is what
dragging one note has always done here, so nothing you already do changes.
There is a second mode on the Selection menu, under "Moving a group snaps to",
that moves the group by whole steps and leaves every note exactly as far off
the grid as you played it. Neither mode quantises anything: the group always
keeps its own internal timing, and the two differ only in where the note you
grabbed lands. Alt still ignores the grid entirely.

One thing it now does that it did not before: if you move a note on top of
another note at the same pitch, the one you moved wins, and the one underneath
is shortened to meet it or removed if it was covered completely. That is
Ableton's rule and it is there because two notes at one pitch overlapping is a
thing that will or will not sound depending on the synth receiving it, which
is the worst kind of problem to have in a file. It only happens when you
actually move something: clicking a note to hear it leaves everything alone.

What is missing, and is the next thing to do here: none of this is on the
keyboard yet. No Ctrl+A, no arrow keys to nudge or transpose, no Delete key.
That needs the main window to hand key presses to whichever view you are in,
and that part of the code is being changed for something else at the moment.
Everything is reachable with the mouse in the meantime.

**You can tidy a part you played in.** There is a Quantise button on the piano
roll's toolbar now, and until this there was no way at all to move a played
note onto the grid. The groove setting swings notes that are already on the
grid, at playback, and deliberately leaves anything played off it where you put
it, which is the opposite job. So a part played in live had to be redrawn by
hand or left as it was.

It is not an all or nothing snap, which is the part worth knowing. The strength
is how far each note travels toward the grid, so 100% puts everything exactly
on it and 80% takes most of the slop out and leaves the feel. That is in the
menu as the setting that keeps the feel, because it is the one you will want on
a guitar or a vocal line. Press it again at 80% and it moves everything closer
again, which is deliberate and is how every other studio behaves.

The swing is on the same scale as the groove setting, so 50% is straight and
66.67% is a triplet shuffle, and the two cannot disagree about what a number
means. You can also quantise against a swung grid, which is how you tidy a part
that was played with a shuffle without flattening the shuffle.

Two things you can do that are worth finding. You can tell it to move only the
notes that are already close, which tidies the nearly-right ones and leaves a
note you pushed late on purpose alone. Or the exact opposite: leave the close
ones and only pull in the ones that are badly out. And you can choose whether
it moves note starts, note ends, or both. Starts, with the length carried
along, is the default and is what you want nearly always.

Three things it will not do to your part. It will not push a note past the end
of the clip, where it would still be drawn in the roll and make no sound. If
quantising lands two notes of the same pitch on top of each other, which
happens when two notes a sixteenth apart both go to the same beat, it keeps the
one that was actually audible and tells you it dropped the other, rather than
keeping whichever came first: a stray blip a fraction of a tick before a long
note is common on a noisy input, and keeping the blip would have thrown away
the note. And an overlap you drew yourself is left exactly as you drew it,
because a held note restruck before you let go is ordinary playing and not
something to clean up.

It tells you what it did after each press: how many notes moved, how many were
shortened, how many were dropped, and how many it left alone because moving
them would have pushed them out of the clip.

Nothing here is invented. The strength, the swing scale, the close-notes gate
and the choice of which end moves are all taken from what Avid, Apple,
Steinberg and Ableton publish about their own, and where none of them says
anything, which is what happens when two notes collide, this follows the rule
the MIDI export here already used, so a quantised pattern bounces as itself.

**Your faders have a proper scale now, and 0 dB is three quarters of the way
up.** The number under each fader means something it can be checked against,
and the fader itself sits where a fader sits on a desk.

What was there before was not chosen so much as arrived at. Unity, the point
where a track is neither turned up nor down, sat about two thirds of the way up
the travel, so a third of every fader was spent on boost. The top of the travel
was +7.75 dB, which is not a number anybody picked: it falls out of the
arithmetic that was in there. And the bottom had no defined value at all, so
the figure printed under the fader could not be held against anything.

The scale is the one on a Behringer desk: +10 at the top, 0 at three quarters,
-5 and -10 as you come down through the middle, then -20, -30, -40, -50, -60,
and silence at the very bottom. Pulling a fader all the way down now gives you
nothing, exactly, rather than something very quiet. Double click a fader and it
goes back to precisely 0 dB. There is no detent or snap at unity, deliberately,
because a snap there would make -0.3 dB impossible to set.

Behringer was the reference rather than Ardour or Cubase for two reasons: it is
the desk convention most likely to already be in your hands given what you
record through, and its scale lands on numbers that can actually be drawn on a
fader. Ardour puts unity at 0.782 of the travel, which is a figure you cannot
mark, and it moves if you change the ceiling. Worth saying that nothing in the
audio world standardises this. There is no specification for a fader law, every
studio picks one, and the ceilings genuinely disagree: Cubase uses +12, Ardour
+6, this desk +10.

**Every mix you have already saved comes back at exactly the level you left
it.** That was the part worth being careful about. The faders will be in
different places on screen, because the scale under them changed, but what each
track is actually doing is identical to the hundredth of a decibel. The
translation goes through the gain rather than through where the handle sat,
which sounds like a technicality and is the whole thing: done the other way,
every track in every old project would have come back about 4.4 dB quieter, by a
different amount each, and it would have sounded like the mix had drifted with
nothing to point at.

Two things to know about old projects. Volume automation is translated the same
way, so every point you drew plays back at the level you drew it at, but the
line between two points is a slightly different shape than it was, because a
fade is now drawn in decibels, which is what a fade should be. On a short fade
that is nothing you would hear. On a long fade out it is real: the fade drops
away a bit quicker than it used to. If you have a long fade at the end of
something and it sounds faster than you remember, that is this, and the new
shape is the more conventional one.

And this version changes the project file, so **a project saved by this build
cannot be opened by an earlier one.** It will say so clearly rather than
opening it wrong, but if you keep an older copy of the studio around, do not
save over your only copy of something you still need to open there.

**You can choose what an export is written as, and 16 bit is dithered.**
Preferences has an Export tab with two settings: the bit depth, and whether
the reduction to it is dithered.

Every export used to be 24 bit whether that was what you wanted or not. 24
bit is right for a working master, and it is still the default, but a CD is 16
bit and so is most of what anybody asks you to send them, so getting one meant
opening the file in something else and converting it there. Now you pick 16
bit and that is what comes out. There is also 32 bit float, which is the mix
exactly as the studio calculated it, for handing to somebody who is going to
work on it further.

The dither is the part that is not obvious, and it is why this took a night
rather than an afternoon. Squeezing a mix down to 16 bit has to round every
sample, and the rounding error is not hiss: it is a direct consequence of the
waveform, so it comes out as distortion rather than noise, and it follows the
music. On a sine a step and a half above silence the rounding alone throws
harmonics only 15 dB below the note itself, and how bad it is swings wildly
with level for no reason you could predict: 25 dB down at three and a half
steps, 39 at four, 29 at four and a half. Worse, the noise rises and falls
with the signal, so it is loudest in the quiet bits, which is where you would
hear it: fade outs and reverb tails go grainy as they disappear. Dither is a very
quiet, very specific noise added before the rounding, and what it buys is a
noise floor that stays still. Measured here, the floor moves by 0.03 dB as a
note fades where it used to move by 3.5 dB, and a tone a quarter of a step
high, which is below what 16 bit can hold at all, comes through intact instead
of vanishing.

It is only applied at 16 bit. At 24 bit the rounding is already around -149
dBFS, far below the noise of any microphone or preamp, so there is nothing
there to fix and dither would only add noise; a 32 bit float file is not
rounded at all. That is the same line Ardour draws in its own code, and what
Cubase and Logic both recommend. Turn it off if the mix is going to be
mastered somewhere else, since dithering twice is worse than once. The status
bar says which depth and whether it dithered, both while it writes and after,
so a setting you forgot you changed is not something you find out from
whoever you sent the file to.

One thing fixed on the way. Every export this studio has ever written had half
a least significant bit of constant offset in it, because of how the samples
were handed to the file writer: it rounded them down rather than to the
nearest. At 24 bit that sits at -144 dBFS and nobody could ever have heard it,
which is why nothing said so, but it is gone, and at 16 bit it would have
mattered. Your existing exports were fine. New ones are slightly more correct.

Nothing changes unless you go looking. The default is still 24 bit, and at 24
bit the dither is off, so an export you do not reconfigure writes the same
file it always did.

**PAN One is a much bigger instrument than it was.** It had two oscillators
with a short list of fixed shapes, one filter, two envelopes and eighteen
knobs, which is enough for a bass and a pad and not much past that. What is on
its panel now is two wavetable oscillators with a sub and noise under them, a
wavefolder, drive, the resonant filter, a low pass gate, four envelopes, two
slopes, four LFOs, glide, four macros, and a modulation matrix with thirty two
rows in it.

The oscillators are what you will notice first. Each one picks a wavetable,
which is a row of sixteen waveforms rather than a single shape, and the Pos
knob beside it moves along that row: sweep it by hand, or point an envelope or
an LFO at it, and the waveform changes while the note is still sounding. There
are ten tables, from analogue saws and pulses through harmonic series to
digital shapes and a dense cluster. Every one of them is calculated here from
its own definition rather than sampled off anything, and band limited, so
playing high up the keyboard does not lay the shimmer of aliasing over the top
of what you are playing.

**The folder and the gate are the two that are not ordinary, and they are
worth finding.** The wavefolder makes a sound brighter by generating harmonics
rather than by letting them through: it folds the wave back on itself, over and
over as you turn it up, so a plain sine going in comes out richer instead of
louder. The low pass gate is one control taking brightness and level together,
through a model of the lamp and the light sensitive resistor a real one is
built out of, which strikes fast and lets go slowly whatever you ask of it.
That is why it sounds like something struck rather than something switched on,
and it is not something you can draw with an envelope on a filter and an
envelope on a volume, which is why almost nobody does.

**Nothing in it is wired up for you except the one thing that has to be.** The
envelopes, the slopes and the LFOs do nothing at all until the matrix says
where they go. A row of the matrix is a source, a destination, how much, and
optionally a second source scaling the first, which is what lets the mod wheel
control how deep a vibrato is rather than the vibrato itself. The one fixed
wire is envelope 1 on the output level, because something has to be able to
tell the instrument a note has finished. The slopes are worth a mention of
their own: a slope is a rise and a fall with its own two times, and it will
either happen once or go round for ever, so the same control is a long swell,
a vibrato, or a growl depending only on how fast you set it.

Two things I would rather say than have you find. **It costs more than the old
one did**, which it has to, and measured here on one machine it is about six
tenths of a processor core with sixteen notes of a simple patch down and about
a whole core on the busiest presets in the bank. If you are stacking those on
an older laptop, that is the thing to watch. And **the wavetables are all built
when the studio starts**, about forty megabytes of them, which adds a moment to
launch and is deliberate: the alternative is the instrument stopping to think
in the middle of something you are playing.

**There are sixty seven presets now, where the old instrument had five.**
Twenty two of them came with the new engine and forty five were written after
it, and between them the holes in the bank are filled: kicks, snares, rims,
hats, a shaker and a zap; an acid line, a reese, a tempo wobble and a sub
boom; an electric piano, a drawbar organ, a clavinet style funk key, brass and
a string machine; bells, a music box and a
gong; tempo locked gates that turn a held chord into a part; and pads, plucks,
leads, drones and effects that use the LFOs, which the first bank never
touched. The preset menu on the panel is now grouped under headings by
category.

**The four macros mean the same thing on every one of the forty five**: 1 is
Tone, 2 is Movement, 3 is Grit and 4 is Shape. Each rests in the middle, so the
preset sounds as designed until you move one, and either direction is a
musical move. The mod wheel is vibrato on all of them.

**A project you saved with the old instrument opens on the sound you saved.**
Every knob is stored under its own name rather than as a position in a list,
so the ones that still exist come straight back, and the four that have no
equivalent any more are translated rather than dropped: the old oscillator
shapes and the pulse width become a wavetable and a position along it, and the
old filter envelope depth becomes a matrix row that moves the cutoff by the
same number of octaves it used to. Dropped instead, your project would open
with the right envelope times and entirely the wrong sound, which is the
failure that was worth the work.

The exception, and it is a narrow one: a project saved back when PAN One had no
controls at all, which is v0.3.1 and nothing since, stored only which preset it
was on and no knob values. The bank has been rebuilt since, so one of those
opens on a different sound, and the preset menu is the place to go looking for
what you wanted.

**PAN One can grow a new sound out of the one you are playing.** Press
**Grow** on its panel and it breeds a variation of the current patch. The
**Amount** slider is how far it may wander, from a nudge to something you
would not recognise, and **Atonal** is how far from musical pitch: at nothing,
the second oscillator only ever lands on a fourth, a fifth, an octave or the
twelfth, keeping whatever fine detune it already had. **Tween** then stands
anywhere between the sound you started from and the one you grew, and
**Back** returns to where you were. Grow again from wherever you are standing
and you are breeding over generations, keeping what you like.

It only breeds the sound: oscillators, fold, drive, filter, envelopes, slopes
and LFOs. Your pan, glide, macros, gate mode and the modulation matrix's
wiring are left exactly as they were, so a branch is a new sound on the same
instrument setup rather than a different instrument. A wavetable is swapped
for one of its own family on small amounts, and a low pass filter only ever
becomes a band pass or a high pass, never a notch or an all pass.

**Every branch is played before you hear it.** Each candidate is rendered on
a voice of its own and thrown away if it is silent, would clip a chord, or is
more than twelve decibels louder or quieter than what you started from, which
are the same rules the factory presets are tested against. So Grow cannot land
on a dud, and a click costs a couple of tenths of a second while it listens,
because it has to hear what you started from as well as what it grew.

**A short sound in the playlist plays once a bar, not over and over.** Drop
a one shot into an empty playlist and press play, and it used to repeat back
to back, because playback looped at the exact end of the last clip. It now
plays to the end of the bar the last clip finishes in, with silence for the
rest of that bar, so what you hear is a bar of music rather than a stutter.
A loop you have cut to exactly one bar, or four, stays exactly that long. A
loop range you set yourself works as it always did, and an export still ends
where your last sound does.

**There is a solo on every mixer strip.** There was no solo anywhere in the
studio before this. Hearing one thing on its own meant muting the other
fifteen strips by hand and then remembering which of them you had already
muted before you started, which is one click everywhere else and fifteen
here, and a state nobody puts back correctly.

**A soloed vocal keeps its reverb.** That is the half of this that is not the
button, and it is the half that decides whether a solo is any use. Muting
everything that is not soloed also mutes the reverb your vocal is sending to,
so soloing the vocal would give you a dry vocal and soloing the reverb would
give you a reverb with nothing going into it. So anything a soloed strip sends
to stays audible, and anything feeding a soloed strip stays audible too. Of the
studios whose behaviour is written down anywhere, Ardour is the only one that
publishes the rule for this, and it is the rule followed here.

A few things worth knowing about how it behaves:

- **Alt click solos only that strip** and clears the others, and Alt clicking a
  strip that is already lit clears every solo in the mixer. If you would rather
  one at a time was the ordinary click, there is a setting for it in
  Preferences, and Alt then does the opposite of whichever way you have it.
- **Something is always lit when anything is soloed**, both on the master strip
  and up in the transport bar, and clicking either clears the lot. A solo left
  up in a session you came back to the next day is the most ordinary way to
  lose half of a mix and wonder what you broke.
- **Right click a strip for Solo isolate**, which keeps that strip audible
  whatever else is soloed. It is what you want on a shared effects return, and
  it is self defeating if you set it on everything.
- Preferences also has how far a strip that is not soloed is turned down. It is
  silent by default, and you can make it a dip of so many decibels instead,
  which is useful for picking one part out of a mix without losing the mix.
- It is saved with the song, and the press is ramped over a few milliseconds so
  that silencing fifteen strips at once does not click.

**And the thing to be careful about: a bounce gets whatever is soloed.** The
export goes through the same mixer, so if you render with a solo up you get
the solo and not the mix. Nothing stops you, because there are honest reasons
to want exactly that, which is why the lit button in the transport bar is
there. Clear it before you export.

**Every audio clip has a fade in and a fade out.** Click a clip and two small
handles appear along its top edge: drag one inward and that end fades, as far
in as you like. Before this a clip had no fade of any kind, so fading the end
of a song out meant drawing an automation curve on a mixer insert, which is
four or five actions for something that should be one drag.

**And every audio clip edge now has a short fade on it whether you ask or
not.** Trim a take back to its first note and it used to start on whatever
sample the trim happened to land on, which is a step in the waveform, and a
step is a click you can hear right across the band. Four milliseconds of fade
at each edge removes it and takes nothing off the performance. If you want an
edge left exactly alone you can turn that off, and the length is on the same
menu, from one millisecond to ten.

Right click a fade handle and you can pick its shape: equal power, which is the
default and holds the level across a join between two different performances;
linear, which is the transparent one for splicing one continuous recording back
together; or an S-curve. Those are the laws Avid and Ardour both describe for
those two jobs rather than three shapes picked for looking different.

One thing it deliberately declines to do. Where one clip ends exactly where the
next begins, as it does after a split, neither edge gets an automatic fade.
Clips here do not overlap unless you overlap them, so the two automatic fades
would be one after the other rather than at the same time: the first would ramp
down to nothing and the second up from nothing, which is a hole in the audio
rather than a crossfade, and worse than the cut it replaced. A fade you draw
yourself is still yours to put wherever you want it.

Fades are in the bounce exactly as you heard them, because playback and export
apply them in the same place.

## Since v0.7.0

**Panning a guitar or a vocal no longer makes it quieter.** Move a mono track
off centre and it lost 3 dB. Not because anything was broken: the pan knob was
a balance control, which is the right thing for a stereo recording, where it
sets how much of the left you hear against the right. Put a mono source through
it and the maths is different. A guitar in one socket of your interface is the
same signal in both halves of the strip, so panning it hard over multiplies one
of those halves by nothing and you are left with half the sound. Then you ride
the fader back up and wonder why you had to.

So the knob is now one control or the other, and you pick which per strip:
right click a mixer strip and there is **Pan control** with **Balance (stereo
source)** and **Pan (mono source)** in it. A strip in pan mode has a brighter
ring round its knob so you can see at a glance which is which, and the tooltip
says so too.

**Balance stays the default, so nothing you have already mixed has moved.** If
you open an old project it sounds exactly as you left it. It turns out the old
behaviour is precisely what Logic calls a 0 dB pan law, so keeping it as the
default is the same thing as keeping that law.

Set your guitar and vocal strips to pan mode and they will hold their level
right across the sweep. There is also a **Pan law** menu on the same right
click, which applies to the whole project and offers the same seven choices
Logic does, from 0 dB through -3, -4.5 and -6 dB with and without
compensation. The default is -3 dB compensated, which is the one that both
holds the level all the way across and leaves a centred track exactly where it
was, so switching a strip over while it sits in the middle changes nothing you
can hear. If you prefer things a little more forward in the middle, -4.5 dB is
the usual compromise and is worth a try.

The master strip does not get this, deliberately. It is where everything is
added together, so there is no single thing sitting on it to place, and a pan
law there would just move the level of your whole mix.

Two things worth knowing. A compensated law is louder than unity everywhere
except dead centre, by up to 6 dB at the ends of the -6 dB law, so a strip
panned hard over can clip where it did not before. Watch the strip meter if you
go to the extremes. And a bounce gets whatever law you were listening to: the
studio locks the law for the length of the export, so you cannot end up with
half a mixdown done one way and half the other.


**A take now lands where you played it.** What you play arrives back at the
studio later than your hands did. It has to go out through your interface, be
heard, played along with, and come back in through the other converter, and
if anything in the mix is holding the sound back for a lookahead plugin it is
behind that too. The studio was putting some of that back and not all of it,
so an overdub sat a few milliseconds behind the part it was played against.

That is a horrible thing to be wrong, because nothing tells you. No error, no
crackle, no meter moving. The guitar is just late, and the only person
standing there to take the blame for that is you.

Three things were wrong with the old correction. It used only what your
interface reports, so the moment a lookahead plugin went on the master every
take went back to landing late by its whole lookahead. It was limited to half
the length of a take, so a short one was half corrected. And recording round a
loop, it cut each pass in the right place but read past the head of the next
one, which threw away the last few milliseconds of every pass: your last note
before the loop came round, every time.

What that correction never had any answer for at all is a driver that does
not report its latency. Plenty do not, and the studio then had nothing to go
on and no way for you to tell it. **So Preferences > Audio now prints what is
actually being taken off a take, in milliseconds and in samples, and has a
correction you can set if it is wrong.** If you want to check it rather than
trust it: patch a cable from one of your outputs straight back into an input,
record the metronome through it, and look at where the recorded clicks sit
against the grid. They should be on it.

Nothing is lost at the front of a take, either. The audio you played before
the record point is still in the file, it is just not in the clip, so you can
always drag a take's left edge back over it.

Two things this does not cover yet, said plainly. A **MIDI** recording is
still not corrected, so recording a socket and a keyboard into one take
leaves the two halves slightly apart. And the very **end** of a take now
stops a few milliseconds earlier than it used to, because the studio stops
listening the moment the transport does and the last of what you played is
still on its way back.

**The app icon shows up now.** The mark is white line art, and it was sitting
on a transparent background with nothing behind it, so on the Windows light
theme, which is the default, there was nothing to see: a blank space in the
taskbar, in Explorer, in Alt-Tab and in the title bar. It now has its own
black background, so it reads on a light theme and a dark one alike.

It was also mush at small sizes. Windows asks for the icon at 16, 32 and 48
pixels as well as 256, and the mark's lines are a tenth of a pixel wide once
it is that small. There is now a second drawing of it made for those sizes,
using the mark's silhouette rather than its outline, so the shape survives
down to about 32. At 16 pixels it is a bright mark rather than a readable
one, which is as far as line art of this kind goes without drawing a simpler
version of the logo.

## Since v0.6.1

**Every mixer strip can take its own input, and they all record at once.**
This is what the studio needed in order to record more than one person at a
time. Open the mixer and each strip now has an input menu and an arm button:
pick a socket on your interface and that strip is armed. Press record and
every armed strip is captured, each to its own playlist track, each named
after the strip it came from.

Right click a strip for **Map inputs from here**, which gives every input on
your interface a strip of its own in one action rather than eight. There is a
version for stereo pairs, and one to clear the lot.

The menu lists stereo pairs above mono inputs and uses your interface's own
names for its sockets, so what is on screen matches what is written on the box
in front of you. Choosing an input also arms the strip, because wiring a
socket to a strip and then not recording it is almost never what anybody
meant.

The input selector that was on the toolbar is gone. One input for the whole
studio was the thing standing in the way of recording a band, and it was in
the wrong place: the choice belongs next to the strip it feeds.

A few things that follow from it. The **Monitor** box now means the armed
strips, or every strip that has an input, rather than one chosen insert. Your
routing is saved with the project, since which microphone is on which strip is
part of a session rather than a preference. And a bounce is now fully delay
compensated whatever monitoring is doing: skipping compensation is the right
trade while somebody is playing and the wrong one in a finished file.

## Since v0.6.0

**One instrument in one socket is now heard in the middle, not out of one
speaker.** The studio took input 1 as the left of a stereo pair and input 2 as
the right, always. That is right for a keyboard using two sockets and wrong for
everything else: a guitar in input 1, with nothing plugged into input 2, came
out of the left speaker with silence in the right. Takes were recorded the same
way, as a stereo file with the performance down one side.

It looks like an output fault, which is the worst part of it. One speaker sends
you to the output settings, and nothing there can help, because the problem was
on the way in.

There is now an input selector on the toolbar, next to the record mode. Mono
inputs are listed first and are centred; pick a pair only for something
genuinely stereo. **If you were monitoring a real stereo pair on inputs 1 and
2, you will need to select "In 1+2" after upgrading,** because the default is
now a single instrument on the first input, which is what almost everybody
plugs in first.

The input meter follows the selection too, so a meter that moves is a meter for
the channel you are actually recording. Changing input while monitoring fades
across rather than cutting, because a full scale step into an amp simulator is
loud.

## Since v0.5.1

**The Windows builds now include ASIO.** If you have an audio interface, this
is the change that matters, and it is the reason monitoring was still not
playable after two previous attempts at it. Without ASIO the studio cannot see
an interface's own driver at all, and the makers of interfaces mostly did not
implement Windows' own low latency mode, because they ship an ASIO driver and
expect it to be used. So on that hardware there was nothing fast for the studio
to find, and it correctly reported finding nothing, which looked exactly like a
machine that simply could not go faster.

It could not be included before. The ASIO SDK's licence was proprietary only
and imposed terms the GPL family forbids adding, which is why these downloads
shipped without it. Steinberg dual licensed the SDK under GPL-3.0 on 15 October
2025, and this project's AGPL-3.0 may combine with GPL-3.0 under section 13 of
each, so the obstacle is gone. The build fetches the SDK, checks it against a
known SHA-256, and fails rather than quietly producing a Windows binary without
it.

**Exclusive mode is tried last rather than refused.** The previous release made
a point of never choosing it for you, on the grounds that it holds your sound
card and nothing else on the machine plays through it. That is right on a
laptop with one sound card and wrong on a machine with an interface, where your
system sound is not going through the interface anyway: refusing protected
nobody and left people unable to play. Drivers that share the device are still
tried first, and the studio says plainly when it has taken the card.

**The studio now shows its working.** Preferences > Audio lists every driver it
tried and what each one gave, or why it was skipped, and says outright whether
the build you are running includes ASIO. That last line matters more than it
looks: a build compiled without ASIO behaves exactly like a machine with no
ASIO driver installed, and from the outside there was no way to tell those
apart. That is why this took three attempts.

## Since v0.5.0

**Monitoring, properly this time.** v0.5.0 moved the studio onto a faster
driver, and that was necessary but not sufficient: it was still not playable,
and the report that it was not came with the detail that settled it, which was
that the same machine is fine in another studio. That rules out the hardware.
Four things were wrong, and two of them were ours.

*The buffer was four times larger than it needed to be.* Microsoft document
the standard Windows audio driver as supporting buffer sizes from 128 samples
up to 480, with 480 being what every application gets by default. The studio
was aiming at five milliseconds, which asks for 240 samples and therefore
takes 256, stepping straight over 128 and 192. Most of the gain from the
faster driver was being thrown away immediately. It now lands on 128.

*The buffer size control really does nothing on plain Windows Audio.* This was
reported and assumed to be a misunderstanding. It is not: in that mode JUCE
publishes a single buffer size and ignores any request to change it, because
the wakeup period belongs to the driver. If you were changing that setting and
hearing no difference, you were right.

*You could hear yourself twice.* A send is a copy of a channel taken after its
fader, so on the channel you are monitoring through it carries your own
playing. The direct path was exempted from delay compensation and the send
copy was not, so your input arrived once immediately and again at send level,
separated by the longest plugin lookahead in the project and moving every time
a plugin was loaded anywhere. Anybody who has put a reverb on a vocal while
tracking it was hearing that.

*Anything routed straight to the master played early.* The opposite problem. A
synth or a playlist clip sent directly to the master waited for far less than
the rest of the mix, so it sat ahead of everything by whatever lookahead
happened to be loaded on any insert. Nothing in the original report pointed at
this; writing the test found it.

Both of those last two survived because they were somewhere no test could
reach, and this is the arithmetic in the studio least able to announce that it
is wrong. Nothing errors, nothing crackles: tracks simply sit a few
milliseconds apart and the record sounds slightly smeared. Both had a comment
above them claiming the opposite of what the code did.

So the whole compensation graph is now plain arithmetic in a file of its own,
and the test does not check the formulas. It walks every route through a
generated mixer, totals everything on the path, and asserts that all of them
reach the master on the same sample: twenty thousand mixers, with sends chained
forward, output buses split across destinations and lookahead plugins anywhere.
Monitoring is asserted as the deliberate exception, early by exactly the amount
skipped and with its send copy not put back. Then the file was broken on
purpose twenty seven ways, including both original bugs reintroduced verbatim,
and all twenty seven were caught.

**A "Find the fastest device" button,** in Preferences > Audio. The automatic
search runs only on a first run, because a settings file that already names a
device is a choice the studio has to assume you made. That left everybody
upgrading without the fix, which is most of the people who need it. The button
asks for the same search on purpose and prints what it found underneath.

**Exclusive mode is tried last rather than refused.** It is the fastest thing
Windows has and it holds your sound card, so nothing else on the computer plays
through it while the studio is open. That is a cost, not a veto, and the first
version of this got the balance wrong: refusing outright sounds careful, but on
a machine with an audio interface it protects you from nothing, since the
system's sound is not going through the interface anyway. It just leaves you
unable to play. So drivers that share the device are tried first, exclusive
mode is reached for only when none of them was fast enough, and the studio says
plainly when it has taken the card.

## Since v0.4.0

**Monitoring is low enough to play through without you setting anything.** This is the second half of a fix. The first half, in v0.4.0, was a real defect: the monitored signal was being held back by plugin delay compensation. What was left was not a defect in the studio's code at all, which is why it survived that fix: the studio was accepting whatever driver Windows offered, and what Windows offers by default is tuned for playing a video back without glitching rather than for hearing yourself in time. That is tens of milliseconds, and no buffer size setting recovers it.

Windows has been offering a faster route to the same device the whole time. Alongside the shared mode everything gets by default, it exposes the same device through IAudioClient3, which JUCE calls Windows Audio (Low Latency Mode): single digit milliseconds, and still shared, so a video in a browser keeps playing. The studio was not asking for it.

So on first run, and only on first run, the engine measures what monitoring costs and, if it is too slow to play through, works down a list until something is fast enough. The choice is then saved as if you had made it, so this happens once, and a machine that was already fast enough is not touched at all.

Exclusive Mode is deliberately not on that list, although it would win. It holds the sound card, so nothing else on the machine plays while the studio is open, and somebody who asked to hear their guitar and found their browser had gone silent would have no way to connect the two: they would report a second fault rather than the price of the first one being fixed. The studio names it where the latency is shown, and leaves it to you.

**If you are upgrading, press the button.** The search only runs when there is no saved audio device, because a settings file that already names one is a choice the studio has to assume you made. **Preferences > Audio** has a *Find the fastest device* button that asks for the same search on purpose, with what it found printed underneath.

Buffer size is chosen the same way, against a five millisecond target rather than the smallest the driver will admit to. A buffer at the floor is where dropouts live, and a studio that crackles until you raise a setting is a worse first impression than one four milliseconds slower than it could be. If you want the floor, it is still yours to take.

Turning monitoring on now also prints the round trip in milliseconds, and says plainly when it is too slow to play through rather than leaving you to work that out with an instrument in your hands.

The ordering and the arithmetic are in a header with no JUCE in it, so they are tested rather than asserted: the buffer choice is checked against an independently written second implementation over twenty thousand generated driver lists, with sizes drawn at the boundaries because that is where it can be wrong. Nineteen deliberate breakages of that header, including putting the buffered shared mode back at the top of the preference list, are all caught by the tests.

**A preferences window,** on Ctrl+, or from the File menu. The audio device was behind one button and the plugin list behind another, with no relationship between the two windows, and three more settings were constants nobody could reach. All of it is in one window now, in three tabs:

- **General:** how often the autosave runs, including off; how loud the metronome is; and the tempo a new project starts at. Each applies as you change it, so you can set the click level while the metronome is running rather than guessing and reopening the window. There is a button to open the folder your settings, plugin list and autosave live in, and one to put those three back to their defaults.
- **Audio:** the device chooser, with the monitoring round trip still printed in milliseconds underneath it.
- **Plugins:** scanning, exactly as before.

The **Audio** and **Plugins** buttons in the toolbar now open that window on those tabs, because picking a device and scanning for plugins are what a fresh install needs and neither should be behind a tab. Monitoring, the record mode and the count-in stay on the toolbar: they are decisions you make between takes, not settings you go looking for.

The metronome level was a fixed number in the engine before this, and the default is that same number to within a tenth of a decibel, so your click does not change level on upgrade. It is read once per click rather than per sample, so turning it down while the metronome is running cannot step on a click that is already decaying. The autosave default is the same two minutes it has always been.

**PAN One has a front panel.** The instrument shipped in v0.3.1 with no controls at all, so its window opened black: there were no parameters, and the generic editor every host falls back on had nothing to draw. There are eighteen controls now, grouped into oscillators, filter, amplitude envelope and filter envelope, with the presets in a box at the top. A marker appears when the knobs no longer match the preset they came from, so a preset that has stopped sounding like itself explains itself.

They are ordinary plugin parameters, which means **the modulators reach into PAN One** exactly as they reach into anything else you host: wire a shape to its cutoff and it sweeps. The note in v0.3.1 saying that needed real work first was simply wrong, and reading the framework's own source rather than trusting that note is what settled it.

Projects now save the knobs rather than only the preset number, written by name so that a later version adding a control in the middle cannot shift your saved values along by one. A project saved before the knobs existed carries a preset number and nothing else, and loads as that preset.

The knobs and the presets are a table in a header with no JUCE in it, rather than four hand written lists in four places, which is what lets a test check the things that would otherwise be silent: that no two controls write the same part of the patch, that every value in every preset is inside the range of the control that will hold it, and that the panel draws every control exactly once. Twenty one deliberate breakages of that table are all caught.

**A monitoring fault that a settings file could cause.** The monitoring mode, the record mode and the count-in were restored from the settings file without checking that the stored value was one the control offers. An unknown value leaves a combo box with nothing selected, which reads back as zero, and for monitoring that zero became a mode the engine does not have: the callback took its low latency path, which deliberately skips delay compensation, while the mixer matched neither "armed" nor "on" and passed no input through. The result would have been monitoring that is silent and costs the compensation anyway, which is a hard thing to diagnose from the symptom. No released version wrote a value that could trigger it, so nobody will have seen this, but a hand edited or future written settings file would have been enough.

Related, and the reason the above was found: a setting that is not a number parses as zero, and zero is a real value for several of these. It is off for the autosave and full level for the metronome, so a single garbled line in the settings file would have read back as a deliberate choice, and for the click as the loudest one in the range. Settings are now checked before they are acted on, and anything unreadable falls back to its default.

## Since v0.3.1

**It comes with an instrument.** Until now the studio was silent on a new machine until you supplied your own VST3s, which is where most people who try a studio stop trying it. PAN One is built in: two oscillators with selectable shapes and detune, a sub an octave down, a resonant filter with its own envelope, an amplitude envelope, sixteen voices, and five presets (Sub Bass, Soft Keys, Slow Pad, Short Pluck, Reed Lead).

It is in the instrument list the first time you open the studio. There is nothing to scan for and nothing to download, and it behaves as an ordinary plugin everywhere else: it loads the same way a VST3 does, saves into a project the same way, and records, modulates and mixes through the same code rather than through a special case.

The oscillators are band limited. A naive saw or square is a discontinuity sampled directly, and everything above Nyquist folds back as partials that are not harmonically related to the note, so they move the wrong way as you play up the keyboard. That shimmer in the top two octaves is what gives a soft synth away, and no filter afterwards removes it. Measured against the naive version at 2 kHz, the saw puts 17 dB less energy into those partials and the square 18 dB less.

The filter is a state variable design with the integrators kept as integrators, which matters because a filter envelope changes the cutoff every single sample. The usual alternative clicks on fast sweeps and can be driven unstable by the modulation alone. Its resonant peak lands on the cutoff to four decimal places from a Q of 0.5 to 10.

## Since v0.3.0

**Monitoring is no longer delayed by plugin delay compensation.** Playing a guitar through the studio was pushed back by an amount that had nothing to do with the audio interface, and that changed whenever a plugin was loaded or bypassed. Monitored input is mixed into an insert, and that insert was then held back along with everything else to keep the tracks lined up with each other. A lookahead limiter or a linear phase EQ anywhere in the project was enough on its own to make the instrument unplayable.

The insert being monitored through is no longer held back. Anything else landing on that insert plays early by the same amount while monitoring is on, which is the right trade while tracking: the player has to be able to play, and lining the take up with the arrangement afterwards is the recorder's job and already happens.

**The audio settings window now says what your latency actually is.** A buffer size in samples does not tell you what you have chosen until it is divided by the sample rate and added to the driver's own buffering either side. The round trip is now printed in milliseconds, split into input, output and buffer, taken from what the driver reports rather than inferred.

If the number is high on Windows, the buffer size is often not the lever. Shared mode Windows Audio and DirectSound buffer heavily whatever is asked of them. Changing **Audio device type** to Windows Audio (Exclusive Mode) is usually a large improvement. ASIO is better still, but note that these downloads are built without it: `JUCE_ASIO` only compiles in when the Steinberg SDK is present, which the build machine does not have. Building locally with `AHP_ASIO_SDK_DIR` set enables it.

**Plugin editors and the mixer stay in front.** Opening the mixer over the playlist and clicking an insert appeared to do nothing: the editor opened behind the main window with no sign it had opened at all. Editors now come to the front when opened, and both they and the mixer float above the main window while the studio is the application in front. They drop back when you switch to something else, so they will not sit over your browser, and while a dialog is open so nothing covers it.

## Since v0.2.0

**Loop recording, take folders and comping.** Set a loop range by dragging in the ruler and record over it, and each time round is kept as its own take rather than recorded over the pass before. The passes arrive as one take folder on the track: one clip holding several alternatives, each still written to its own WAV in `Recordings`. Recording the same loop again adds to the folder already there.

A take folder draws one lane per pass, with the part that is being heard lit and the parts you have not chosen dimmed but still present. Drag across a lane to give that stretch of the song to that pass, so the first line can come from pass three and the next from pass seven. Double-click a lane to give it the whole folder, Alt-click to throw a pass away. The strip along the bottom shows the comp itself.

Every join is crossfaded, ten milliseconds by default, with an equal-power curve. Cutting at a zero crossing is not enough between two different performances: the waveform is continuous at the join but its slope is not, and a voice clicks on that. Equal power is the right shape because two takes of one singer are not the same waveform, so their powers add rather than their amplitudes, and a linear fade dips audibly at every join. The comp is held in seconds into the folder rather than in beats, so changing the tempo moves the folder on the grid without moving the joins through the performance.

The takes are never touched, so a choice can be remade at any time, including after the project has been closed and reopened, and the export reads the comp the same way playback does rather than through a second code path. A comp swipe is one undo step.

**Automation on the playlist, and on the mixer.** Automation could only live inside a MIDI clip, which left two things impossible to move at all: anything on a mixer insert, and anything that needs to run across a section rather than within one pattern. Both work now. Right-click a playlist track header, choose Automate, and pick an insert's volume or pan, a parameter of any effect on it, or a parameter of any instrument you have loaded. What appears is a clip: drag it, copy it, trim it, mute it and delete it like audio or MIDI, drawn as the curve rather than as a block. It starts at the value the control is already sitting at, so drawing one on a mix you have balanced does not throw the balance away, and the mixer's own fader follows the curve as it plays.

Every segment has a bend, dragged from the circle between two points, because a straight line is the wrong shape for most of what automation is asked to do: a filter that should sit closed for four bars and then open over one is two points with a bend, not a dozen points that are then impossible to move as a gesture. The bend warps the position along the segment rather than the value, which is what guarantees it can never take the value outside the two points it joins, so what you hear is the line on the screen rather than a spline bulging past it. Two points on one beat is an instant jump.

**MIDI file import and export.** A part written here can now be taken somewhere else, and a part written anywhere else can be brought in. Drop a `.mid` file on the playlist and you get one clip per track in the file, placed where you dropped it and routed to free instrument channels, with the playlist tracks named after the tracks in the file; a single track carrying several MIDI channels is split by channel rather than flattened into one unplayable pile. The file's own tempo is adopted while the project is still at the tempo nobody chose, and left alone once you have set one. Export writes the arrangement, or just the selected clips, as a standard multi-track file with the tempo and the track names. The round trip is exact for notes: a file exported and imported again gives back the same starts, lengths, pitches and velocities. Automation is not exported, because a MIDI file has no way to say which plugin parameter a lane belongs to, and the export says so rather than pretending.

**Warp markers.** Tempo matching fixes audio played at one steady tempo. A warp marker fixes audio that drifts inside the take, which is the normal case for a live performance or a vocal. Pin a point in the audio to a position on the grid and everything between two markers is stretched to fit: put a marker on the snare that landed late, drag it onto the beat, and the bar either side comes with it. Select an audio clip and double-click it to add one. A warped clip always follows the project tempo, and the waveform is drawn through the warp, so a transient appears under the grid line you pinned it to. Trimming and splitting understand markers; cutting a warped clip in two is inaudible.

**True peak, measured the way the standard defines it.** The peak meter now oversamples four times through the interpolator ITU-R BS.1770-4 Annex 2 tabulates, because the peak of the waveform your converter reconstructs is not the largest sample in the file. The meter here used to report the largest sample, which reads around three decibels low on exactly the material where it matters: a limited master that measures clean and then distorts after encoding. If a mix you measured before this release looked safe at -0.3 dB, measure it again.

**Loudness range now follows EBU Tech 3342.** It was the plain spread between the 95th and the 10th percentile of the short term readings, with no gating, so a quiet intro or a fade out became the bottom of the distribution and a track that never changes level could report tens of LU of dynamic range. It is now gated at -70 LUFS and then at 20 LU below the mean of what survives that, which is what the standard specifies and what other meters report.

**Groove.** Swing in the channel rack sets where the offbeat sits inside its pair: 50 is straight, 66 lands it on the third triplet, which is a full shuffle. That is the definition hardware samplers established, so the number means the same thing here as it does to a drummer or another studio. Feel goes further, because swing on its own still sounds programmed: a played pattern has offbeats that are slightly quieter and slightly early or late, and played and loose soften and drift them by increasing amounts. The drift comes from each note's own position rather than from a live random source, so a pattern plays the same way twice and an export matches what you heard.

Groove never changes the stored notes. It is applied as the arrangement is handed to the engine, so it can be dialled while playing and turned off without having lost the original timing, and notes played off the grid are left where you played them.

**Per-step velocity.** How full a step is drawn in the channel rack shows its velocity, and Shift+drag up or down on a lit step sets it directly, which is how hardware step sequencers do accents.

**Input monitoring.** Hear the interface input through the studio's own effects while you play. Off, armed only, or always, with a level control and a choice of insert. Deliberately not delay compensated: that compensation lines internal paths up with each other, and on a monitor path it would only be latency you feel directly. Lining the take up with the arrangement is still the recorder's job.

**A test suite, run on every push.** JUCE takes minutes to compile, but most of what would be silently wrong in a studio is arithmetic that does not need it: where a warped clip reads from, how a comp crossfades, what a swing percentage means, what a loudness figure is. That arithmetic now lives in headers with no JUCE in them, with checks over it that run in about a minute with address and undefined behaviour sanitizers on, as their own CI job that reports before the platform builds have finished fetching their dependencies. A red test does not stop the build; it does stop a release from publishing. `./Tests/run.sh` runs the same thing locally.

## Fixed in this release

All of these were found by reviewing the work above rather than by anything going visibly wrong, which is the point: every one of them is the kind of fault that leaves the program running.

- **Picking a shuffle did nothing until you made another edit.** Groove is applied where the arrangement is handed to the engine, and the control set the value without telling anything, so the swing was stored, saved to the file and shown in the box while the pattern kept playing straight.
- **And it was not an undo step.** A groove change recorded no step, so the next Ctrl+Z undid the edit before it instead.
- **The loudness meter was allocating on the audio thread.** Reading the loudness range copied and sorted the entire short term history on every audio block, and the history grew for as long as the session stayed open: after an hour of playback that was a six-figure allocation and sort inside every five millisecond buffer, which is a dropout. The history is now kept as fixed histograms and reading a figure costs nothing.
- **Modulation allocated on the audio thread too**, on the first block after any plugin was loaded, and carried the previous plugin's resting values onto the new one when the two exposed the same number of parameters.
- **Monitoring then switching to an interface with no inputs** read past the end of the input array.
- **A plugin reporting a knob move from its own process call** could leave the audio thread spinning on a lock the message thread was holding across an allocation.
- **Changing the audio device during an export** could reallocate a buffer the export was writing through.
- **Every system exclusive message from a control surface** allocated on the audio thread.
- **File > New kept the old tempo**, so a MIDI file dropped into a fresh project decided the tempo had been chosen deliberately and arrived at the wrong speed without saying so.
- **A project file carrying both a comp and warp markers** loaded as a take folder with live markers on it, which nothing downstream expects.

## Before this release

**Plugin delay compensation.** Plugins that look ahead (mastering processors, look-ahead limiters, spectral effects) hold audio back. Nothing accounted for that, so a track carrying one played late against the others, by an amount that changed every time a plugin was loaded. Every path is now levelled, including sends and playlist audio, so everything reaches the master on the same sample. The status bar reports the compensation when it is not zero.

**Modulators.** A tempo-locked shape wired to any parameter of any plugin you host. Add one, click Learn, then grab the knob you want inside the plugin's own window. Seven shapes, rates from 1/16 to 8 bars, bipolar or unipolar, any number of targets each with its own depth. Modulation rides on top of whatever the knob is set to, so turning it by hand still works and the modulator moves around the new value.

**Mix report.** Measures your master after every effect on it, to ITU-R BS.1770-4, the standard streaming services normalise to. Integrated loudness, true peak, loudness range and mono compatibility, each with what it actually means. Verified against EBU Tech 3341 compliance test cases at 44.1, 48 and 96 kHz, within 0.011 LU against a tolerance of 0.1.

**Channel rack.** One row per channel, one column per step, on F6. Steps are ordinary notes in ordinary MIDI clips, so a pattern drawn here opens in the piano roll and can be edited there.

**Mixer sends.** Two per insert, post-fader, so a reverb can be shared instead of loaded on every track.

**Per-output routing.** Multi-output instruments like Microtonic Multi can send each output bus to its own mixer insert, every drum with its own fader and effects. Route outs... in the channel bar.

**Tempo matching.** Tell an audio clip the tempo it was recorded at and it stays on the grid at any project tempo, and follows if you change the tempo later. Pitch is unaffected, so a vocal stays in key.

**Also:** plugins are scanned in a separate process, so one that crashes on load can no longer take the studio down with it; denormal protection, which is the CPU spiking seconds after sound stops; and JUCE pinned to a release tag rather than tracking master, so this builds the same way in a year.
