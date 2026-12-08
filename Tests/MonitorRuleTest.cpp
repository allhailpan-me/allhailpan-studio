// ---------------------------------------------------------------------------
// MonitorRule.h: whether a player hears their own input, and what the
// transport has to do with it.
//
// The input space here is finite and small: three choices, three rules, two
// transport states, two input states and three capture states, which is 108
// states, and three per insert overrides on top of that, which is 324. So
// this enumerates all of them rather than sampling, which is the one case
// where exhaustion beats the randomised testing this project usually prefers.
// Nothing can be missed by a generator that never happened to produce it, and
// a randomised pass over an already exhausted finite space would add nothing
// but running time, so there deliberately is not one.
//
// Both enumerations are kept rather than the smaller being replaced. The 108
// state one runs with `Override::automatic`, which is what proves the
// override changed nothing for a project saved before it existed: every
// property below is asserted of the old table, under the new code, through
// the default every such project loads as.
//
// What is deliberately not here is a transcription of the table into an
// expected array. A table checked against a second copy of itself proves the
// two copies agree, which is the trap CLAUDE.md names for the wavetable
// spectra. Every check below is instead a property taken from a sentence in a
// manufacturer's manual, and the sentence is quoted beside it, so the test
// fails when the behaviour stops matching what was published rather than when
// it stops matching whatever the header happens to say today.
//
// The checks that have found the most, in rough order:
//
//  - the three rules must DIFFER, at the cell that separates each pair. Two
//    of the three published rules differ in exactly one cell of the table, so
//    a table that collapses that cell has silently built two identical rules
//    and every per rule check still passes.
//  - the stored numbers and the choice values are pinned by name, because
//    both are written into files: the rule into an .ahp, the choice into the
//    settings file as a combo box id. Moving either silently changes what
//    every existing file means.
//  - `inputAudible` implies `mayBeAudible`, over the whole space. This is the
//    most important check in the file and the reason the second predicate
//    exists at all. The first is what the audio callback asks per block; the
//    second is what `AudioEngine::updateLatency` asks to decide whether an
//    insert is exempt from delay compensation, and it may not read the arm,
//    the recorder or the transport because those change without a graph
//    update. If the engine can open a live input on an insert the graph did
//    not exempt, the player hears themselves through the full compensation
//    delay of whatever plugins are loaded elsewhere. Nothing errors, nothing
//    crackles, no meter moves. This implication is the only thing in front of
//    that.
//  - and `mayBeAudible` has to be TIGHT as well as sound, because a
//    `mayBeAudible` that just returned `hasInput` would satisfy the
//    implication and be useless: it would exempt strips that can never be
//    heard, which is the thing `Override::never` exists to stop.
//  - the three overrides must DIFFER, for the same reason the three rules
//    must. `automatic` and `always` agree on every state the gate and the
//    rule already say yes to, and `automatic` and `never` agree on every
//    state they say no to, so a collapsed override passes a great many
//    per value checks.
// ---------------------------------------------------------------------------

#include "MonitorRule.h"

#include <climits>
#include <cstdio>
#include <string>
#include <vector>

namespace
{

int failures = 0;

void fail (const std::string& what)
{
    std::printf ("  FAIL: %s\n", what.c_str());
    ++failures;
}

void check (bool condition, const std::string& what)
{
    if (! condition)
        fail (what);
}

using MonitorRule::Capture;
using MonitorRule::Choice;
using MonitorRule::Insert;
using MonitorRule::Media;
using MonitorRule::Override;
using MonitorRule::Rule;
using MonitorRule::Transport;

const Choice   allChoices[]   { Choice::off, Choice::armed, Choice::always };
const Rule     allRules[]     { Rule::whileArmed, Rule::whileRecording, Rule::tapeMachine };
const Capture  allCaptures[]  { Capture::idle, Capture::armed, Capture::recording };
const Override allOverrides[] { Override::automatic, Override::always, Override::never };
const Media    allMedia[]     { Media::heard, Media::silenced };

const char* mediaText (Media m)
{
    switch (m)
    {
        case Media::heard:    return "heard";
        case Media::silenced: return "silenced";
    }

    return "?";
}

const char* choiceText (Choice c)
{
    switch (c)
    {
        case Choice::off:    return "off";
        case Choice::armed:  return "armed";
        case Choice::always: return "always";
    }

    return "?";
}

const char* ruleText (Rule r)
{
    switch (r)
    {
        case Rule::whileArmed:     return "whileArmed";
        case Rule::whileRecording: return "whileRecording";
        case Rule::tapeMachine:    return "tapeMachine";
    }

    return "?";
}

const char* captureText (Capture c)
{
    switch (c)
    {
        case Capture::idle:      return "idle";
        case Capture::armed:     return "armed";
        case Capture::recording: return "recording";
    }

    return "?";
}

const char* overrideText (Override o)
{
    switch (o)
    {
        case Override::automatic: return "automatic";
        case Override::always:    return "forcedOn";
        case Override::never:     return "forcedOff";
    }

    // Only a bad cast reaches here, and the bad cast enumeration below relies
    // on being able to name what it is testing.
    return "?";
}

/** One cell of the table, so a failure can say which one it was.

    `overrideChoice` defaults to `automatic`, which is what lets the 108 state
    enumeration below stay exactly what it was: it is the whole old table,
    asserted of the new code, through the value every project saved before the
    override existed loads as. */
struct State
{
    Choice   choice;
    Rule     rule;
    Capture  capture;
    bool     rolling, hasInput;
    Override overrideChoice = Override::automatic;

    Insert insert() const
    {
        return Insert { .hasInput       = hasInput,
                        .capture        = capture,
                        .overrideChoice = overrideChoice };
    }

    bool audible() const
    {
        return MonitorRule::inputAudible (choice, rule,
                                          Transport { .rolling = rolling }, insert());
    }

    /** The graph's question, asked of the same state. Deliberately given only
        the three things `updateLatency` can honestly fill, which is what the
        header's signature already enforces: the capture state and the
        transport are not among them. */
    bool mayBe() const
    {
        return MonitorRule::mayBeAudible (choice, overrideChoice, hasInput);
    }

    /** Whether this insert's own arrangement should be heard, under a given
        media setting. The other half of the same decision, asked of the same
        state, which is what makes the complementarity below checkable at all:
        one state, two questions, no second table to drift from the first. */
    bool playback (Media media) const
    {
        return MonitorRule::playbackAudible (choice, rule,
                                             Transport { .rolling = rolling },
                                             insert(), media);
    }

    bool armedOrRecording() const { return capture != Capture::idle; }
    bool beingRecorded()    const { return capture == Capture::recording; }

    std::string text() const
    {
        return std::string (choiceText (choice)) + "/" + ruleText (rule)
             + (rolling  ? " rolling" : " stopped")
             + (hasInput ? " input"   : " noInput")
             + " " + captureText (capture)
             + " override=" + overrideText (overrideChoice);
    }
};

std::vector<State> everyState()
{
    std::vector<State> states;

    for (auto choice : allChoices)
        for (auto rule : allRules)
            for (auto capture : allCaptures)
                for (int rolling = 0; rolling < 2; ++rolling)
                    for (int hasInput = 0; hasInput < 2; ++hasInput)
                        states.push_back ({ choice, rule, capture, rolling != 0, hasInput != 0 });

    return states;
}

/** The same space again with the override dimension added, which is what every
    check about the override sweeps. Kept separate from `everyState` rather
    than replacing it, so that the old table's properties keep being asserted
    under `automatic` on their own. */
std::vector<State> everyStateWithOverride()
{
    std::vector<State> states;

    for (auto o : allOverrides)
        for (const auto& s : everyState())
        {
            State withOverride = s;
            withOverride.overrideChoice = o;
            states.push_back (withOverride);
        }

    return states;
}

/** Whether this insert is one the `armed` choice passes at all, which is the
    gate every rule sits behind. */
bool participates (const State& s)
{
    return s.hasInput && s.armedOrRecording();
}

//==============================================================================
void theWholeTable()
{
    const auto states = everyState();

    std::printf ("Every state, enumerated: %zu states\n", states.size());

    // 3 choices * 3 rules * 3 capture states * 2 * 2. Pinned so that adding a
    // rule or a capture state without extending this enumeration fails here
    // rather than quietly testing part of the table.
    check (states.size() == 108, "the enumeration is not the whole space: "
                                 + std::to_string (states.size()) + " states");

    check ((int) MonitorRule::numRules == (int) (sizeof (allRules) / sizeof (allRules[0])),
           "numRules disagrees with the rules this test knows about");

    for (const auto& s : states)
    {
        const bool audible = s.audible();

        // An input that does not resolve to channels the device has cannot be
        // heard, under any choice and any rule. First because it is the one
        // answer that no setting may override: there is nothing to hear.
        if (! s.hasInput)
            check (! audible, "an insert with no input was audible: " + s.text());

        // Somebody has turned monitoring off.
        if (s.choice == Choice::off)
            check (! audible, "monitoring was off and an input was audible: " + s.text());

        // Steinberg's "Manual" mode: "Turns input monitoring on or off when
        // you click Monitor." Somebody stating an answer, so no rule and no
        // transport may take it away.
        if (s.choice == Choice::always && s.hasInput)
            check (audible, "monitoring was on and an input was silent: " + s.text());

        // Steinberg's "While Record-Enabled": "Connects the audio source to
        // the channel input when you click Record Enable." Nothing that was
        // not armed, or already being recorded, is passed.
        if (s.choice == Choice::armed && ! s.armedOrRecording())
            check (! audible, "an unarmed, idle insert was audible: " + s.text());

        // All three published rules open the input while a take is running:
        // "during recording only", "and during recording", and the one that
        // never closes it at all.
        if (s.choice == Choice::armed && s.hasInput && s.beingRecorded())
            check (audible, "a strip being recorded could not hear itself: " + s.text());

        if (s.choice != Choice::armed || ! participates (s))
            continue;

        switch (s.rule)
        {
            // What the studio did before this rule existed, and the shipped
            // default: armed is monitored, whatever the transport is doing.
            case Rule::whileArmed:
                check (audible, "whileArmed closed an armed input: " + s.text());
                break;

            // "Switches to input monitoring during recording only."
            case Rule::whileRecording:
                check (audible == s.beingRecorded(),
                       "whileRecording did not follow the recorder: " + s.text());
                break;

            // "Activates input monitoring in stop mode and during recording,
            // but not during playback." Reaper, independently: "monitors
            // input only when the transport has stopped or when you are
            // recording", and "During playback you will hear only the
            // timeline audio, not the input."
            case Rule::tapeMachine:
                check (audible == (s.beingRecorded() || ! s.rolling),
                       "tapeMachine is not stopped-or-recording: " + s.text());
                break;
        }
    }
}

//==============================================================================
/** The check that catches two rules having quietly become one.

    Every check above tests a rule against its own expected behaviour, and all
    of them pass a header in which two rules return the same thing. Two of the
    three published rules differ in exactly one cell, so that is not a remote
    possibility: it is one deleted line.
*/
void theRulesDiffer()
{
    std::printf ("The three rules are distinguishable, at the cells that separate them\n");

    const auto audibleUnder = [] (Rule rule, bool rolling, bool recording)
    {
        return MonitorRule::inputAudible (Choice::armed, rule, Transport { .rolling = rolling },
                                          Insert { .hasInput = true,
                                                   .capture  = recording ? Capture::recording
                                                                         : Capture::armed });
    };

    // Stopped, armed, nothing being recorded. This is the ONLY cell in which
    // whileRecording and tapeMachine differ, which is what Steinberg's two
    // sentences say: one adds "in stop mode" and neither says anything else
    // the other does not.
    check (! audibleUnder (Rule::whileRecording, false, false),
           "whileRecording was audible stopped and idle, so it is not \"during recording only\"");
    check (audibleUnder (Rule::tapeMachine, false, false),
           "tapeMachine was silent stopped and idle, so it is not \"in stop mode\"");
    check (audibleUnder (Rule::whileRecording, false, false)
               != audibleUnder (Rule::tapeMachine, false, false),
           "whileRecording and tapeMachine agree when stopped, so they are one rule");

    // And they must agree everywhere else, or the cell above is not the only
    // difference and one of them is not the published rule.
    for (int capturing = 0; capturing < 2; ++capturing)
        check (audibleUnder (Rule::whileRecording, true, capturing != 0)
                   == audibleUnder (Rule::tapeMachine, true, capturing != 0),
               "whileRecording and tapeMachine disagree while rolling, "
               "which neither manual says they do");

    // Rolling, armed, not recording: the cell the whole night is about, and
    // the one that separates the old behaviour from both new rules.
    check (audibleUnder (Rule::whileArmed, true, false),
           "whileArmed closed an armed input during playback, which changes what the "
           "studio has always done");
    check (! audibleUnder (Rule::whileRecording, true, false),
           "whileRecording was audible during playback of a take it was not recording");
    check (! audibleUnder (Rule::tapeMachine, true, false),
           "tapeMachine was audible during playback, which is the one thing both "
           "manuals say it is not");

    // Stopped and idle separates whileArmed from whileRecording as well.
    check (audibleUnder (Rule::whileArmed, false, false)
               != audibleUnder (Rule::whileRecording, false, false),
           "whileArmed and whileRecording agree when stopped and idle, so they are one rule");
}

//==============================================================================
/** The property the feature exists to produce, stated once on its own.

    Everything above is about cells. This is the sentence somebody would use
    to say what changed: an armed strip can now be silent while you listen
    back and open again the moment you record.
*/
void whatThisIsFor()
{
    std::printf ("The behaviour the rule exists to make possible\n");

    const Insert armedWithInput { .hasInput = true, .capture = Capture::armed };
    const Insert recording      { .hasInput = true, .capture = Capture::recording };

    int rulesThatCloseDuringPlayback = 0;

    for (auto rule : allRules)
    {
        const bool duringPlayback = MonitorRule::inputAudible (Choice::armed, rule,
                                                               Transport { .rolling = true }, armedWithInput);
        const bool whileRecording = MonitorRule::inputAudible (Choice::armed, rule,
                                                               Transport { .rolling = true }, recording);

        if (! duringPlayback)
        {
            ++rulesThatCloseDuringPlayback;

            // A rule that closed the input while recording as well would be
            // no monitoring at all rather than a monitoring rule.
            check (whileRecording,
                   std::string (ruleText (rule)) + " closes the input during playback and "
                   "does not open it to record, which is not a monitoring rule");
        }
    }

    check (rulesThatCloseDuringPlayback == 2,
           "expected two rules to close an armed input during playback, got "
               + std::to_string (rulesThatCloseDuringPlayback));

    // And the old behaviour is still reachable, which is what makes the
    // shipped default a non event for anybody who had been using it.
    check (MonitorRule::inputAudible (Choice::armed, MonitorRule::defaultRule,
                                      Transport { .rolling = true }, armedWithInput),
           "the default rule no longer monitors an armed strip during playback, so "
           "this change is not silent after all");

    // With monitoring simply on, the transport still decides nothing. Checked
    // here as well as in the table because it is the promise that makes the
    // rule safe to ship: somebody who wants to hear everything always can.
    for (auto rule : allRules)
        for (int rolling = 0; rolling < 2; ++rolling)
            check (MonitorRule::inputAudible (Choice::always, rule,
                                              Transport { .rolling = rolling != 0 },
                                              Insert { .hasInput = true,
                                                       .capture  = Capture::idle }),
                   "Choice::always was overridden by a rule or by the transport");
}

//==============================================================================
/** What is written into a file, which is the part that cannot be changed
    later without changing what every existing file means. */
void whatIsStored()
{
    std::printf ("The stored numbers and the choice values\n");

    // Pinned by name, not read back from the header. These three numbers are
    // in every .ahp ever saved by a build that has this, so they are fixed:
    // moving them would make a saved tape machine project open monitoring
    // some other way.
    check (MonitorRule::ruleToStored (Rule::whileArmed)     == 0, "whileArmed is not 0");
    check (MonitorRule::ruleToStored (Rule::whileRecording) == 1, "whileRecording is not 1");
    check (MonitorRule::ruleToStored (Rule::tapeMachine)    == 2, "tapeMachine is not 2");

    // The toolbar casts a combo box id minus one straight to Choice, and the
    // id is in the settings file, so these three are fixed for the same
    // reason. This is the check that would catch the enum being reordered
    // after it moved out of AudioEngine and into this header.
    check ((int) Choice::off    == 0, "Choice::off is not 0");
    check ((int) Choice::armed  == 1, "Choice::armed is not 1");
    check ((int) Choice::always == 2, "Choice::always is not 2");

    for (auto rule : allRules)
        check (MonitorRule::ruleFromStored (MonitorRule::ruleToStored (rule)) == rule,
               std::string (ruleText (rule)) + " did not survive a round trip");

    // Menu order: every rule exactly once, no gaps and no repeats, so a rule
    // cannot be unreachable from the menu or offered twice.
    std::vector<int> seen (MonitorRule::numRules, 0);

    for (int i = 0; i < MonitorRule::numRules; ++i)
    {
        const int stored = MonitorRule::ruleToStored (MonitorRule::ruleAt (i));
        check (stored >= 0 && stored < MonitorRule::numRules,
               "ruleAt gave something outside the list at index " + std::to_string (i));

        // Menu order is stored order, exactly, which is what keeps the first
        // item the one that is safe to fall back to and what makes a fourth
        // rule append rather than insert. Checked position by position
        // rather than as a set: a rotation of the three is a set of three
        // and passes every other check here, and it would quietly put the
        // default in last place.
        check (stored == i, "menu position " + std::to_string (i) + " holds the rule stored as "
                                + std::to_string (stored));

        if (stored >= 0 && stored < MonitorRule::numRules)
            ++seen[(size_t) stored];
    }

    check (MonitorRule::ruleAt (0) == MonitorRule::defaultRule,
           "the first rule in the menu is not the one an unreadable setting falls back to");

    for (int i = 0; i < MonitorRule::numRules; ++i)
        check (seen[(size_t) i] == 1,
               "rule " + std::to_string (i) + " appears " + std::to_string (seen[(size_t) i])
                   + " times in menu order");

    // Anything that is not one of the three lands on the default, which is
    // the discipline the modulation matrix uses for an id nobody knows: a
    // setting that is less than it was beats a setting that is wrong.
    const int nonsense[] { -1, 3, 4, 99, -1000, 1000, INT_MIN, INT_MAX };

    for (int stored : nonsense)
        check (MonitorRule::ruleFromStored (stored) == MonitorRule::defaultRule,
               "a stored value of " + std::to_string (stored) + " did not fall back to the default");

    // And the default is the behaviour that was there before this header, so
    // that nobody's monitoring changed when it arrived. Pinned deliberately:
    // changing the shipped default should mean editing this line and saying
    // why, not noticing afterwards.
    check (MonitorRule::defaultRule == Rule::whileArmed,
           "the default rule is no longer the behaviour the studio shipped before it");

    // The fallback has to be a rule the list really has, or an unreadable
    // setting would be worse than the thing it was protecting against.
    check (MonitorRule::ruleFromStored (MonitorRule::ruleToStored (MonitorRule::defaultRule))
               == MonitorRule::defaultRule,
           "the default rule does not round trip");
}

//==============================================================================
/** The default member initialisers, which are the only part of the structs a
    call site can leave out.

    Both exist as insurance against a partial initialiser arriving later, and
    insurance nothing checks is decoration: a mutation of either one survived
    a mutation pass until these two checks were written. */
void theDefaults()
{
    std::printf ("What an unfilled state means\n");

    // Nothing plugged in and nothing asked of it, under every choice and
    // every rule, including the choice that overrides the transport.
    for (auto choice : allChoices)
        for (auto rule : allRules)
            for (int rolling = 0; rolling < 2; ++rolling)
                check (! MonitorRule::inputAudible (choice, rule,
                                                    Transport { .rolling = rolling != 0 },
                                                    Insert {}),
                       std::string ("a default constructed insert was audible under ")
                           + choiceText (choice) + "/" + ruleText (rule));

    // And an unfilled transport is a stopped one, which is the half of the
    // tape machine rule that opens the input.
    check (MonitorRule::inputAudible (Choice::armed, Rule::tapeMachine, Transport {},
                                      Insert { .hasInput = true, .capture = Capture::armed }),
           "a default constructed transport is not a stopped one");
}

//==============================================================================
void theNames()
{
    std::printf ("The names the menu shows\n");

    std::vector<std::string> names;

    for (auto rule : allRules)
    {
        const char* name = MonitorRule::name (rule);
        check (name != nullptr && *name != '\0',
               std::string ("no name for ") + ruleText (rule));

        if (name != nullptr)
            names.push_back (name);
    }

    // Three rules that read as the same thing in the menu would be three
    // rules nobody can choose between, which is the same failure as two
    // rules that behave the same way.
    for (size_t a = 0; a < names.size(); ++a)
        for (size_t b = a + 1; b < names.size(); ++b)
            check (names[a] != names[b], "two rules share the name \"" + names[a] + "\"");

    // And each name has to belong to the rule it is returned for, which is a
    // separate claim from the three being different. Swapping the sentences
    // for `whileArmed` and `tapeMachine` passed every check above, and passed
    // the whole of this file: `Research/monitor-override-mutations.py`, "the
    // rule names for whileArmed and tapeMachine swapped". What that ships is a
    // menu where choosing the tape machine rule sets the one this studio
    // always had and the other way about, with the behaviour correct, the
    // table correct, and nothing to look at but the word.
    //
    // Bound by the one word a reader tells them apart by rather than by the
    // whole sentence, because these are long sentences and rewording one is a
    // legitimate thing to do. "Tape machine" is the word Steinberg and Reaper
    // both reached for independently and is the whole of what names that rule,
    // so it has to be in that one and in neither of the others.
    const auto mentions = [] (const char* text, const char* word)
    {
        std::string lowered;

        for (const char* p = text; *p != '\0'; ++p)
            lowered += (char) ((*p >= 'A' && *p <= 'Z') ? *p - 'A' + 'a' : *p);

        return lowered.find (word) != std::string::npos;
    };

    check (mentions (MonitorRule::name (Rule::tapeMachine), "tape"),
           "the tape machine rule's name does not say tape, which is the word both Steinberg "
           "and Reaper name it with and the only thing that identifies it");
    check (! mentions (MonitorRule::name (Rule::whileArmed), "tape"),
           "the rule this studio has always had is named after the tape machine, so the menu "
           "sets one rule and reads as another");
    check (! mentions (MonitorRule::name (Rule::whileRecording), "tape"),
           "the record running rule is named after the tape machine, and the one cell that "
           "separates those two is the only thing that makes them different rules");

    // The remaining pair, by the arm, which is what Cubase's own two sentences
    // differ in: "Connects the audio source to the channel input when you
    // click Record Enable" against "Switches to input monitoring during
    // recording only".
    check (mentions (MonitorRule::name (Rule::whileArmed), "armed"),
           "the rule that follows the arm is not named after the arm");
    check (! mentions (MonitorRule::name (Rule::whileRecording), "armed"),
           "the rule that follows the recorder is named after the arm, which is the other "
           "rule and the commonest thing for somebody to want instead");
}

//==============================================================================
/** The whole space with the override in it, and the one property the second
    predicate exists to guarantee.

    `inputAudible` is what the audio callback asks once a block, with the
    transport and the recorder in hand. `mayBeAudible` is what
    `AudioEngine::updateLatency` asks under the graph lock to decide whether an
    insert is exempt from delay compensation, and it may not read the arm, the
    recorder or the transport, because all three change without a graph update.
    So the second has to be an over-approximation of the first, everywhere.

    Nothing else in this file can see a break in it. An insert the engine opens
    an input on, and the graph did not exempt, is the fault with no symptom: no
    error, no crackle, no meter moving, just a player hearing themselves
    through the full compensation delay of whatever plugins happen to be loaded
    on other strips, and the only clue being that the studio feels further
    away than it did yesterday.
*/
void thePredicatesAgree()
{
    const auto states = everyStateWithOverride();

    std::printf ("Every state with the override, and the implication the graph rests on: %zu states\n",
                 states.size());

    // 3 choices * 3 rules * 3 capture states * 2 transport * 2 input * 3
    // overrides. Pinned for the reason the 108 is: adding a dimension without
    // extending the enumeration should fail here rather than quietly test
    // part of the space.
    check (states.size() == 324, "the enumeration is not the whole space: "
                                 + std::to_string (states.size()) + " states");

    check ((int) MonitorRule::numOverrides
               == (int) (sizeof (allOverrides) / sizeof (allOverrides[0])),
           "numOverrides disagrees with the overrides this test knows about, so part of "
           "the space is going untested");

    for (const auto& s : states)
        if (s.audible())
            check (s.mayBe(),
                   "the audio path would open a live input the compensation graph did not "
                   "exempt, so the player hears themselves through the whole plugin delay "
                   "with nothing to say so: " + s.text());

    // Sound is not enough. A `mayBeAudible` that returned `hasInput` and
    // nothing else satisfies the implication above and is useless: it exempts
    // strips no player can ever be heard through, which is the saving
    // `Override::never` exists to make. So every state the graph says yes to
    // has to be a state the audio path can really reach, over some transport
    // and some capture state, since those are the two the graph is not allowed
    // to look at.
    for (auto choice : allChoices)
        for (auto o : allOverrides)
            for (int hasInput = 0; hasInput < 2; ++hasInput)
            {
                if (! MonitorRule::mayBeAudible (choice, o, hasInput != 0))
                    continue;

                bool reachable = false;

                for (auto rule : allRules)
                    for (auto capture : allCaptures)
                        for (int rolling = 0; rolling < 2; ++rolling)
                            reachable = reachable
                                     || MonitorRule::inputAudible (choice, rule,
                                                                   Transport { .rolling = rolling != 0 },
                                                                   Insert { .hasInput       = hasInput != 0,
                                                                            .capture        = capture,
                                                                            .overrideChoice = o });

                check (reachable,
                       std::string ("the graph exempts an insert from compensation that no "
                                    "transport or capture state can make audible, so the "
                                    "exemption is being paid for nothing: ")
                           + choiceText (choice) + " override=" + overrideText (o)
                           + (hasInput != 0 ? " input" : " noInput"));
            }
}

//==============================================================================
/** The override's precedence, cell by cell against the sentence each cell
    comes from. */
void theOverridePrecedence()
{
    std::printf ("What the override outranks, and the one thing it does not\n");

    const auto states = everyStateWithOverride();

    for (const auto& s : states)
    {
        const bool audible = s.audible();

        // The cell the header says this was most likely to get wrong. Ardour
        // reaches it with one click on a recording track: an explicit
        // MonitorDisk returns from Route::monitoring_state() before the
        // session's record state, the transport or the arm is read at all.
        // So `never` means never, including while a take is running and
        // including under Choice::always.
        if (s.overrideChoice == Override::never)
            check (! audible,
                   "an insert set to never monitor was audible, so the reamp return or the "
                   "talkback microphone is in the room after all: " + s.text());

        // Logic's wording for the equivalent control: "the Record Enable
        // button and the auto input monitoring feature do not affect software
        // monitoring", and "This works when Logic Pro is stopped or playing."
        // So the arm, the rule and the transport are all beneath it, and so is
        // the gate: Choice::off may not take it away.
        if (s.overrideChoice == Override::always && s.hasInput)
            check (audible,
                   "an insert set to always monitor was silent, which is the whole purpose "
                   "Apple state for their own control: " + s.text());

        // The one thing no override outranks. Nothing in the header may make a
        // socket audible that the device does not have, which is why that test
        // sits in front of the override in both predicates rather than behind
        // it: an override that defeats a gate also defeats whatever sanity
        // check lives behind that gate.
        if (! s.hasInput)
        {
            check (! audible,
                   "an override made an insert with no input audible: " + s.text());
            check (! s.mayBe(),
                   "an override made the graph exempt an insert with no input: " + s.text());
        }
    }

    // `automatic` changing nothing is asserted by theWholeTable above, which
    // is the entire old table of 108 states run through the new code. It runs
    // under `automatic` because that is the default member initialiser, so
    // this is the line that makes that true rather than incidental: a project
    // saved before the override existed has no attribute to read, loads as
    // the default, and must monitor exactly as it always has.
    check (Insert {}.overrideChoice == MonitorRule::defaultOverride,
           "an insert with no override set does not start on the default, so the 108 state "
           "table above is no longer being checked under automatic");
    check (MonitorRule::defaultOverride == Override::automatic,
           "the default override is no longer the one that changes nothing, so every project "
           "saved before this existed now monitors differently");

    // And `automatic` really does defer rather than decide: under it the
    // answer has to be the gate's and the rule's, which is what every check in
    // theWholeTable asserts. Stated here as the two ends of it, because a
    // mutation that made `automatic` return a constant would be caught there
    // and the reader of this function should not have to go and find out.
    check (! MonitorRule::inputAudible (Choice::off, Rule::whileArmed, Transport {},
                                        Insert { .hasInput = true, .capture = Capture::recording,
                                                 .overrideChoice = Override::automatic }),
           "automatic did not defer to a gate that is off");
    check (MonitorRule::inputAudible (Choice::always, Rule::whileRecording, Transport { .rolling = true },
                                      Insert { .hasInput = true, .capture = Capture::idle,
                                               .overrideChoice = Override::automatic }),
           "automatic did not defer to a gate that is on");
}

//==============================================================================
/** The check that catches two overrides having quietly become one.

    The same shape as theRulesDiffer above and for the same reason, which is
    sharper here than it is there. `automatic` and `always` return the same
    thing on every state the gate and the rule already say yes to, and
    `automatic` and `never` return the same thing on every state they say no
    to, so a collapsed override passes a very large majority of the checks in
    this file. Only the cells below separate them.
*/
void theOverridesDiffer()
{
    std::printf ("The three overrides are distinguishable, at the cells that separate them\n");

    const auto audibleUnder = [] (Choice choice, Override o, Capture capture, bool rolling)
    {
        return MonitorRule::inputAudible (choice, MonitorRule::defaultRule,
                                          Transport { .rolling = rolling },
                                          Insert { .hasInput = true, .capture = capture,
                                                   .overrideChoice = o });
    };

    // automatic against always: the gate is off, so only something that
    // outranks the gate can be heard. This is the cell the latency section is
    // about, because forcing a strip on while Choice::off is set has to make
    // the graph exempt it too.
    check (! audibleUnder (Choice::off, Override::automatic, Capture::armed, false),
           "automatic was audible with the gate off, so it is not deferring to the gate");
    check (audibleUnder (Choice::off, Override::always, Capture::armed, false),
           "always was silent with the gate off, so it does not outrank the gate and Logic's "
           "sentence about its own control is not implemented");
    check (audibleUnder (Choice::off, Override::automatic, Capture::armed, false)
               != audibleUnder (Choice::off, Override::always, Capture::armed, false),
           "automatic and always agree with the gate off, so they are one override");

    // And always has to outrank the arm as well as the gate, which is the
    // ordinary use Apple name: "You can turn on input monitoring to monitor
    // audio tracks that are not enabled for recording."
    check (audibleUnder (Choice::armed, Override::always, Capture::idle, true),
           "always was silent on an unarmed strip, which is the use Apple state for it");

    // automatic against never: the gate is on and a take is running, which is
    // every reason to be audible at once. Only something that outranks all of
    // them is silent here.
    check (audibleUnder (Choice::always, Override::automatic, Capture::recording, true),
           "automatic was silent with the gate on, so it is not deferring to the gate");
    check (! audibleUnder (Choice::always, Override::never, Capture::recording, true),
           "never was audible with the gate on under a running take, which is the cell the "
           "header says this was most likely to get wrong");
    check (audibleUnder (Choice::always, Override::automatic, Capture::recording, true)
               != audibleUnder (Choice::always, Override::never, Capture::recording, true),
           "automatic and never agree with the gate on, so they are one override");

    // always against never, which differ everywhere there is an input at all.
    // Taken under the gate being off so that the only thing deciding is the
    // override itself.
    check (audibleUnder (Choice::off, Override::always, Capture::idle, false)
               != audibleUnder (Choice::off, Override::never, Capture::idle, false),
           "always and never agree, so they are one override");

    // The graph's predicate has to tell them apart too, or the compensation
    // saving `never` is for does not happen and the exemption `always` needs
    // is not granted. Three distinct answers from one argument.
    check (! MonitorRule::mayBeAudible (Choice::off, Override::automatic, true),
           "the graph exempts an insert whose gate is off and whose override defers");
    check (MonitorRule::mayBeAudible (Choice::off, Override::always, true),
           "the graph does not exempt an insert forced on with the gate off, which is the "
           "latency bug the second predicate exists to prevent");
    check (! MonitorRule::mayBeAudible (Choice::always, Override::never, true),
           "the graph still exempts an insert nobody can be heard through, so the saving "
           "never is for is not being made");
    check (MonitorRule::mayBeAudible (Choice::always, Override::automatic, true),
           "the graph does not exempt an insert on the gate and the default override, so an "
           "insert on automatic has lost the compensation behaviour it always had");

    // Pairwise, over the whole space, so that a collapse anywhere else is
    // caught even if the cells above happen to survive it.
    for (size_t a = 0; a < 3; ++a)
        for (size_t b = a + 1; b < 3; ++b)
        {
            bool differsSomewhere = false;

            for (const auto& s : everyState())
            {
                State first = s, second = s;
                first.overrideChoice  = allOverrides[a];
                second.overrideChoice = allOverrides[b];

                differsSomewhere = differsSomewhere
                                || first.audible() != second.audible();
            }

            check (differsSomewhere,
                   std::string ("overrides ") + overrideText (allOverrides[a]) + " and "
                       + overrideText (allOverrides[b])
                       + " behave identically in all 108 states, so the menu offers two "
                         "names for one thing");
        }
}

//==============================================================================
/** The override's stored numbers, which go into an .ahp once per insert and
    are therefore fixed for ever. */
void whatTheOverrideStores()
{
    std::printf ("The override's stored numbers\n");

    // Pinned by name rather than read back from the header, the way the rule's
    // are: these are in every project file saved by a build that has this.
    check (MonitorRule::overrideToStored (Override::automatic) == 0, "automatic is not 0");
    check (MonitorRule::overrideToStored (Override::always)    == 1, "always is not 1");
    check (MonitorRule::overrideToStored (Override::never)     == 2, "never is not 2");

    // And the enumerators' own numbers, for the reason the three `Choice`
    // values are pinned above rather than because anything reads them today.
    // Nothing casts an `Override` to or from an `int` yet, so these three are
    // currently unobservable through this header's own interface. They will
    // not stay that way: the toolbar already casts a combo box id minus one
    // straight to `Choice`, and the strip's menu already addresses its items
    // as `50 + i`, so the first call site that writes `(Override) (result -
    // 60)` instead of `overrideAt (result - 60)` makes them load bearing with
    // nothing to announce it. Pinned here so that reordering the enum fails
    // beside the sentence saying why rather than in whichever view got there
    // first.
    check ((int) Override::automatic == 0, "Override::automatic is not 0");
    check ((int) Override::always    == 1, "Override::always is not 1");
    check ((int) Override::never     == 2, "Override::never is not 2");

    // A value nothing defines, arriving from a bad cast, has to store as the
    // default's number too. This is the one path by which an unrecognised
    // override gets written into a project file, and storing it as anything
    // else would turn a bad cast in memory into a bad setting on disk that
    // then loads as something somebody has to hear to discover.
    for (int bad : { -1, 3, 17 })
        check (MonitorRule::overrideToStored ((Override) bad) == 0,
               "an override cast from " + std::to_string (bad) + " stored as "
                   + std::to_string (MonitorRule::overrideToStored ((Override) bad))
                   + " rather than as the default");

    for (auto o : allOverrides)
        check (MonitorRule::overrideFromStored (MonitorRule::overrideToStored (o)) == o,
               std::string (overrideText (o)) + " did not survive a round trip");

    // Menu order is stored order, position by position. A rotation of the
    // three is a set of three and would pass a check written as a set, while
    // putting the deferring value somewhere other than first.
    std::vector<int> seen ((size_t) MonitorRule::numOverrides, 0);

    for (int i = 0; i < MonitorRule::numOverrides; ++i)
    {
        const int stored = MonitorRule::overrideToStored (MonitorRule::overrideAt (i));
        check (stored >= 0 && stored < MonitorRule::numOverrides,
               "overrideAt gave something outside the list at index " + std::to_string (i));
        check (stored == i, "menu position " + std::to_string (i) + " holds the override stored as "
                                + std::to_string (stored));

        if (stored >= 0 && stored < MonitorRule::numOverrides)
            ++seen[(size_t) stored];
    }

    for (int i = 0; i < MonitorRule::numOverrides; ++i)
        check (seen[(size_t) i] == 1,
               "override " + std::to_string (i) + " appears " + std::to_string (seen[(size_t) i])
                   + " times in menu order");

    check (MonitorRule::overrideAt (0) == MonitorRule::defaultOverride,
           "the first override in the menu is not the one an unreadable setting falls back to");

    // Anything that is not one of the three has to land on `automatic`
    // specifically, and the reason is worth stating in the failure: this is
    // per insert and a project has sixteen of them, so an unreadable value
    // becoming `never` is a strip silently gone dead, and becoming `always` is
    // a live microphone in somebody's headphones they did not ask for.
    // numOverrides is in the sweep because it is the first number a fourth
    // value would take, and until there is one it has to fall back like any
    // other.
    const int nonsense[] { -1, 3, 4, 7, 99, -1000, 1000, INT_MIN, INT_MAX,
                           MonitorRule::numOverrides };

    for (int stored : nonsense)
        check (MonitorRule::overrideFromStored (stored) == Override::automatic,
               "a stored override of " + std::to_string (stored) + " did not fall back to "
               "automatic, so an unreadable per insert value either kills a strip or puts a "
               "live microphone in somebody's headphones");

    check (MonitorRule::overrideFromStored (MonitorRule::overrideToStored (MonitorRule::defaultOverride))
               == MonitorRule::defaultOverride,
           "the default override does not round trip");
}

//==============================================================================
/** The words on the strip and in the menu.

    Two of these are vocabulary rather than behaviour, and both are the kind of
    thing that regresses silently because nothing about the code looks wrong.
*/
void theOverrideNames()
{
    std::printf ("The override's names\n");

    const auto lowered = [] (const char* s)
    {
        std::string out;

        for (const char* p = s; *p != '\0'; ++p)
            out += (char) ((*p >= 'A' && *p <= 'Z') ? *p - 'A' + 'a' : *p);

        return out;
    };

    std::vector<std::string> longNames, shortNames;

    for (auto o : allOverrides)
    {
        const char* longName  = MonitorRule::overrideName (o);
        const char* shortName = MonitorRule::overrideShortName (o);

        check (longName != nullptr && *longName != '\0',
               std::string ("no menu name for ") + overrideText (o));
        check (shortName != nullptr && *shortName != '\0',
               std::string ("no strip name for ") + overrideText (o));

        if (longName == nullptr || shortName == nullptr)
            continue;

        longNames.push_back (longName);
        shortNames.push_back (shortName);

        // `Choice::off` is the gate, so an "off" anywhere in this control is
        // two offs in one feature, one global and one per insert, with nothing
        // on screen to say which is which.
        check (lowered (longName).find ("off") == std::string::npos,
               std::string ("the menu name for ") + overrideText (o) + " says \"off\", which "
               "collides with Choice::off, the gate");
        check (lowered (shortName).find ("off") == std::string::npos,
               std::string ("the strip name for ") + overrideText (o) + " says \"off\", which "
               "collides with Choice::off, the gate");

        // And the strip already has a mute button eight rows down, so a second
        // control reading "mute" would be read as the first one.
        check (lowered (shortName) != "mute",
               std::string ("the strip name for ") + overrideText (o) + " is \"mute\", which "
               "the strip's own mute button already is");
    }

    for (size_t a = 0; a < longNames.size(); ++a)
        for (size_t b = a + 1; b < longNames.size(); ++b)
        {
            check (longNames[a] != longNames[b],
                   "two overrides share the menu name \"" + longNames[a] + "\"");
            check (shortNames[a] != shortNames[b],
                   "two overrides share the strip name \"" + shortNames[a] + "\"");
        }

    // Every check above is about the words themselves: that there are three of
    // them, that they are different, that none of them collides with a control
    // the strip already has. None of them says which word belongs to which
    // state, and that is a separate claim with its own way of going wrong.
    // Swapping the menu sentences for `automatic` and `never`, and separately
    // swapping the strip words for `automatic` and `always`, both passed the
    // whole of this file: `Research/monitor-override-mutations.py`, "the menu
    // names for automatic and never swapped" and "the strip words for
    // automatic and always swapped".
    //
    // What that ships is the shape this project has met before and recorded as
    // the control room's: a control whose only report of itself is its own
    // word. A strip reading "auto" while its input is forced open is a live
    // microphone that says it is following the project rule, and a menu item
    // reading "Never monitor this input" that actually defers is the opposite.
    // Neither errors, neither crackles, and the argument the header makes for
    // clearing a `never` in "Reset this strip" is that somebody cannot
    // otherwise see why a strip is silent. The word is the thing they would be
    // reading.
    //
    // The menu names are bound by the word that identifies each state rather
    // than by the whole sentence, because a sentence is a reasonable thing to
    // reword. `automatic` is held to naming what it defers to, which is the
    // one decision the header says it made in these three strings: "the
    // support question this control will generate is 'I set the strip to
    // always and it still does not work', and the answer to it is the project
    // rule, so the label points at it."
    check (lowered (MonitorRule::overrideName (Override::always)).find ("always")
               != std::string::npos,
           "the menu name for always does not say always");
    check (lowered (MonitorRule::overrideName (Override::never)).find ("never")
               != std::string::npos,
           "the menu name for never does not say never");
    check (lowered (MonitorRule::overrideName (Override::automatic)).find ("project rule")
               != std::string::npos,
           "the menu name for automatic does not name the project rule it defers to, which is "
           "the one thing the header says it chose these three words for");

    for (auto o : { Override::automatic, Override::never })
        check (lowered (MonitorRule::overrideName (o)).find ("always") == std::string::npos,
               std::string ("the menu name for ") + overrideText (o) + " says always, so the "
               "menu offers to force an input open and does something else");

    for (auto o : { Override::automatic, Override::always })
        check (lowered (MonitorRule::overrideName (o)).find ("never") == std::string::npos,
               std::string ("the menu name for ") + overrideText (o) + " says never, so a strip "
               "that is live reads as one that can never be heard");

    // The three strip words are pinned by name instead, which is the same
    // discipline this file already applies to the stored numbers a few
    // functions up: `automatic is not 0` is a transcription on purpose,
    // because what is being protected there is a mapping rather than a value.
    // These are four character words on a 16 pixel row and every check above
    // already stops them being reworded freely, so the mapping is the whole of
    // what is left to protect, and the cheapest honest way to hold a mapping
    // is to write it down.
    check (std::string (MonitorRule::overrideShortName (Override::automatic)) == "auto",
           "the strip word for automatic is not \"auto\"");
    check (std::string (MonitorRule::overrideShortName (Override::always)) == "live",
           "the strip word for always is not \"live\", so the one state that puts a live "
           "microphone in somebody's headphones does not say so on the strip");
    check (std::string (MonitorRule::overrideShortName (Override::never)) == "none",
           "the strip word for never is not \"none\", so a strip that is silent under "
           "everything does not say so on the strip");

    // Both fallbacks are held to the same two rules as the three real names.
    // A bad cast is the only way to reach them, and what reaches the strip is
    // whatever they return: an empty fallback is a blank control, and one that
    // said "off" or "mute" would be read as the gate or as the mute button
    // exactly as a real name would. The short fallback has to be the same
    // width as the rest for the same reason the rest are.
    for (int bad : { -1, 3, 17 })
    {
        const char* longFallback  = MonitorRule::overrideName ((Override) bad);
        const char* shortFallback = MonitorRule::overrideShortName ((Override) bad);

        check (longFallback != nullptr && *longFallback != '\0',
               "the menu name for an override cast from " + std::to_string (bad) + " is empty");
        check (shortFallback != nullptr && *shortFallback != '\0',
               "the strip name for an override cast from " + std::to_string (bad) + " is empty, "
               "so the control would draw blank");

        if (longFallback == nullptr || shortFallback == nullptr)
            continue;

        check (lowered (longFallback).find ("off") == std::string::npos,
               "the menu name fallback says \"off\", which collides with Choice::off");
        check (lowered (shortFallback).find ("off") == std::string::npos,
               "the strip name fallback says \"off\", which collides with Choice::off");
        check (lowered (shortFallback) != "mute",
               "the strip name fallback is \"mute\", which the strip's own mute button already is");

        if (! shortNames.empty())
            check (std::string (shortFallback).size() == shortNames[0].size(),
                   "the strip name fallback \"" + std::string (shortFallback) + "\" is not the "
                   "width the other three are");
    }

    // All one width, because the three share one 16 pixel row on a 66 pixel
    // strip and the longest state is what decides whether the text fits. An
    // audit on this strip has already measured a 12 pixel font smeared into 13
    // pixels of text.
    for (size_t i = 1; i < shortNames.size(); ++i)
        check (shortNames[i].size() == shortNames[0].size(),
               "the strip names are not all one width: \"" + shortNames[0] + "\" is "
                   + std::to_string (shortNames[0].size()) + " characters and \""
                   + shortNames[i] + "\" is " + std::to_string (shortNames[i].size())
                   + ", so the widest one decides the fit and nobody chose it");
}

//==============================================================================
/** An override value this header does not define, which only a bad cast can
    produce.

    Enumerating valid enum values alone cannot see this, and what it hides is
    the two predicates disagreeing about what an unrecognised override means.
    The header says both must fall through to the `automatic` path, in so many
    words, and for a reason: if they disagreed, the implication the graph rests
    on would fail for exactly the values nobody tests by hand. So the bad casts
    are enumerated too.

    Safe to write. `Override` is a scoped enumeration with no explicit base, so
    its underlying type is `int` and its range is the whole of `int`: holding a
    value outside the three is well defined and the sanitizers agree.
*/
void aBadCastFallsThroughToAutomatic()
{
    const int badValues[] { -1, 3, 4, 17, -99 };

    std::printf ("An override value nothing defines behaves as automatic, in both predicates: "
                 "%zu states\n",
                 (sizeof (badValues) / sizeof (badValues[0])) * everyState().size());

    for (int bad : badValues)
    {
        const auto cast = (Override) bad;

        for (const auto& s : everyState())
        {
            State viaCast = s, viaAutomatic = s;
            viaCast.overrideChoice      = cast;
            viaAutomatic.overrideChoice = Override::automatic;

            // Silence rather than automatic would be the guard defeating the
            // feature it guards: taking a player's input away over an integer
            // nobody recognises.
            check (viaCast.audible() == viaAutomatic.audible(),
                   "an override cast from " + std::to_string (bad) + " did not behave as "
                   "automatic in inputAudible: " + viaCast.text());

            // And the implication has to survive it, which is the whole reason
            // the two have to fall through the same way.
            if (viaCast.audible())
                check (viaCast.mayBe(),
                       "an override cast from " + std::to_string (bad) + " opens an input the "
                       "graph does not exempt, so the two predicates disagree about a value "
                       "neither of them defines: " + viaCast.text());

            check (viaCast.mayBe() == viaAutomatic.mayBe(),
                   "an override cast from " + std::to_string (bad) + " did not behave as "
                   "automatic in mayBeAudible: " + viaCast.text());
        }
    }
}

//==============================================================================
/** A rule value this header does not define, which is silence and not the
    first rule's answer.

    The header states the asymmetry between the two fallbacks in so many words:
    an unrecognised override behaves as `automatic`, because that is the answer
    that changes nothing and taking a player's input away over an integer
    nobody recognises would be the guard defeating the feature it guards, while
    an unrecognised rule "cannot be resolved into anything, so silence is the
    safe answer".

    Half of that was checked and half was not. `aBadCastFallsThroughToAutomatic`
    below enumerates the override half. Changing the rule half's `return false`
    to `return true` passed this whole file, which a mutation pass found:
    `Research/monitor-override-mutations.py`, "an unrecognised rule opens the
    input". Both halves are deliberate decisions written down beside each
    other, so a test that pins one of them and not the other lets the contrast
    the header draws stop being true without saying so.

    Where the rule is reached at all is the part worth being exact about, and
    it is why this is not simply "a bad rule is always silent". The rule is the
    last thing asked: an insert forced on, or one under `Choice::always`, is
    audible before any rule is read, which is the precedence the whole header
    is about. So the states this asserts over are the ones where the rule is
    genuinely the thing deciding.
*/
void anUnrecognisedRuleIsSilence()
{
    const int badValues[] { -1, 3, 4, 17, -99, MonitorRule::numRules };

    std::printf ("A rule value nothing defines is silence where the rule is what decides\n");

    for (int bad : badValues)
    {
        const auto cast = (Rule) bad;

        for (auto choice : allChoices)
            for (auto capture : allCaptures)
                for (int rolling = 0; rolling < 2; ++rolling)
                    for (int hasInput = 0; hasInput < 2; ++hasInput)
                    {
                        State s { choice, cast, capture, rolling != 0, hasInput != 0 };

                        // Under `armed` with something plugged in and something
                        // asked of it, nothing above the rule has answered, so
                        // the rule's own fallback is the answer and it has to
                        // be silence.
                        if (choice == Choice::armed && participates (s))
                            check (! s.audible(),
                                   "a rule cast from " + std::to_string (bad) + " opened an "
                                   "input the studio cannot name the rule for, which is the "
                                   "opposite of the fallback the header argues for: " + s.text());

                        // And whatever it answers, the graph must already have
                        // exempted the insert. The implication is the one
                        // property in this header that has no symptom when it
                        // breaks, so the bad casts are swept for it too, in
                        // both dimensions rather than only in the override's.
                        if (s.audible())
                            check (s.mayBe(),
                                   "a rule cast from " + std::to_string (bad) + " opens an input "
                                   "the compensation graph did not exempt: " + s.text());
                    }
    }

    // The other half of the asymmetry, stated here rather than only in the
    // override's own function, so that the two fallbacks cannot quietly become
    // the same answer. An unrecognised override is the one that changes
    // nothing; an unrecognised rule is silence. A reader of either one should
    // not have to go and find the other.
    const State viaBadRule { Choice::armed, (Rule) 99, Capture::armed, false, true };
    State viaBadOverride   { Choice::armed, Rule::whileArmed, Capture::armed, false, true };
    viaBadOverride.overrideChoice = (Override) 99;

    check (! viaBadRule.audible(),
           "an unrecognised rule is not silence, so the two fallbacks the header contrasts "
           "have become one answer");
    check (viaBadOverride.audible(),
           "an unrecognised override is not the answer that changes nothing, so the two "
           "fallbacks the header contrasts have become one answer");
}

//==============================================================================
/** The decision has to be a function of its arguments and nothing else.
    Cheap, and it is what makes the whole table testable away from a device:
    no history, no order dependence, no state behind it. */
//==============================================================================
/** The property the whole gate rests on: under `silenced` the input and the
    arrangement are exactly complementary, so nothing these two controls can be
    set to produces a strip that is silent on both counts.

    Swept over the whole space with the override dimension in it, which is 648
    states with the two media values, so this is exhaustion again rather than
    sampling. The reason it is worth asserting rather than reading off the one
    line of the implementation is that the one line is the implementation: what
    this pins is the *claim*, so that an implementation which stops being one
    line, or which grows a cell of its own, is caught. A gate rewritten as its
    own copy of the table is exactly how the two would drift apart, and the
    symptom would be a take that stopped playing while nothing was audible.
*/
void theGateIsAStrictSwitch()
{
    const auto states = everyStateWithOverride();

    std::printf ("The gate is a switch, over %zu states x %d media\n",
                 states.size(), MonitorRule::numMedia);

    for (const auto& s : states)
    {
        // Ardour spells this by construction rather than by a rule: the disk
        // gain goes to zero unless the MonitoringDisk bit is set
        // (disk_reader.cc:330) and the disk is read into a scratch buffer
        // instead of the output when MonitoringInput is set (:435), so the two
        // cannot both reach the output except in the state that names both.
        check (s.playback (Media::silenced) != s.audible(),
               "under silenced the input and the arrangement must be "
               "complementary: " + s.text());

        // Nothing goes wholly quiet, under either value. This is the half a
        // user would notice, and it is the reason the complementarity above is
        // the right shape rather than merely a tidy one.
        for (auto media : allMedia)
            check (s.audible() || s.playback (media),
                   std::string ("a strip must never be silent on both counts: ")
                       + s.text() + " media=" + mediaText (media));
    }
}

/** `heard` is the value that changes nothing, which is the whole argument for
    it being the default: every project saved before this existed, and every
    insert nobody has touched, must play its arrangement in every state.

    Asserted over the whole space rather than at a few points, because "changes
    nothing" is a claim about all of it. If this ever fails, a project that
    nobody has opted into anything has gone quiet somewhere.
*/
void theDefaultChangesNothing()
{
    std::printf ("The default changes nothing\n");

    check (MonitorRule::defaultMedia == Media::heard,
           "the default must be heard, which is what every saved project did");

    for (const auto& s : everyStateWithOverride())
    {
        check (s.playback (Media::heard),
               "heard must play the arrangement in every state: " + s.text());
        check (s.playback (MonitorRule::defaultMedia),
               "the default must play the arrangement in every state: " + s.text());
    }
}

/** The four phases Avid publish, as far as this engine can see them.

    Pro Tools Menus Guide 10.1, p. 29, on Auto Input Monitoring: "when session
    playback is stopped, Pro Tools monitors audio input", "When playback is
    started for a punch-in, Pro Tools monitors existing track material up until
    the punch point", "While punched in, the input signal is monitored", "On
    punch-out, monitoring switches back to the existing track material."

    Three of those four are reachable here and the fourth is not, and the
    difference is the punch rather than this gate: `Capture::recording` is the
    whole record pass rather than the punch window, which MonitorRule.h
    documents at length. So the switch happens at the top of the take instead
    of at the punch point, and what this asserts is the switching itself, which
    is the part that was missing entirely.

    Checked under `Rule::tapeMachine`, which is the rule Steinberg, Reaper and
    Avid all name after the same machine.
*/
void theTapeMachinePhases()
{
    std::printf ("The tape machine's phases, with the arrangement gated\n");

    const auto at = [] (Capture capture, bool rolling)
    {
        return State { .choice   = Choice::armed,
                       .rule     = Rule::tapeMachine,
                       .capture  = capture,
                       .rolling  = rolling,
                       .hasInput = true };
    };

    // "when session playback is stopped, Pro Tools monitors audio input"
    const auto stopped = at (Capture::armed, false);
    check (stopped.audible(), "stopped and armed: the input is heard");
    check (! stopped.playback (Media::silenced),
           "stopped and armed: the arrangement is gated");

    // "Pro Tools monitors existing track material up until the punch point"
    const auto rollingNotRecording = at (Capture::armed, true);
    check (! rollingNotRecording.audible(),
           "rolling and not recording: the input is not heard");
    check (rollingNotRecording.playback (Media::silenced),
           "rolling and not recording: the arrangement is heard, which is the "
           "phase this gate exists to make reachable");

    // "While punched in, the input signal is monitored"
    const auto recording = at (Capture::recording, true);
    check (recording.audible(), "recording: the input is heard");
    check (! recording.playback (Media::silenced),
           "recording: the arrangement is gated, which is the fault this "
           "whole change is about");

    // And the phase that separates this rule from whileRecording, which is one
    // cell of the table: stopped, where the input is heard either way, so the
    // arrangement is gated either way.
    const auto idleStopped = at (Capture::idle, false);
    check (! idleStopped.audible(), "stopped and idle: no input is heard");
    check (idleStopped.playback (Media::silenced),
           "stopped and idle: an unarmed strip plays its arrangement");
}

/** The override reaches the gate, and it reaches it the right way round.

    This is the cell Ardour reaches by one click and the one most likely to be
    got wrong: a strip told never to monitor must play its arrangement, under a
    running take and everything else, because the thing that would have gated
    it is not happening.

    And the mirror of it: a strip told always to monitor has its arrangement
    gated even where the project rule would have said nothing was audible,
    including with the toolbar's own gate off, which is the precedence
    `inputAudible` already implements and this proves is inherited rather than
    reimplemented.
*/
void theOverrideReachesTheGate()
{
    std::printf ("The override reaches the gate\n");

    for (auto choice : allChoices)
        for (auto rule : allRules)
            for (int rolling = 0; rolling < 2; ++rolling)
                for (auto capture : allCaptures)
                {
                    const State never { .choice = choice, .rule = rule, .capture = capture,
                                        .rolling = rolling != 0, .hasInput = true,
                                        .overrideChoice = Override::never };

                    check (never.playback (Media::silenced),
                           "a strip overridden to never must play its "
                           "arrangement: " + never.text());

                    const State always { .choice = choice, .rule = rule, .capture = capture,
                                         .rolling = rolling != 0, .hasInput = true,
                                         .overrideChoice = Override::always };

                    check (! always.playback (Media::silenced),
                           "a strip overridden to always must have its "
                           "arrangement gated: " + always.text());
                }

    // Nothing plugged in cannot be monitored, so nothing plugged in plays
    // back, whatever the override says. The check that must survive an
    // override sits in front of it, which is the rule MonitorRule.h states at
    // `hasInput` and this is the gate inheriting it.
    for (auto o : allOverrides)
        for (auto choice : allChoices)
        {
            const State noInput { .choice = choice, .rule = Rule::whileArmed,
                                  .capture = Capture::recording, .rolling = true,
                                  .hasInput = false, .overrideChoice = o };

            check (noInput.playback (Media::silenced),
                   "a strip with no input must play its arrangement: "
                       + noInput.text());
        }
}

/** The media setting's file numbers, which are written into every `.ahp`.

    Pinned by name rather than derived, for the reason the rule's and the
    override's numbers are: moving one would leave every saved project meaning
    something else, and it would still load and still play.
*/
void whatTheMediaStores()
{
    std::printf ("What the media setting stores\n");

    check (MonitorRule::mediaToStored (Media::heard)    == 0, "heard stores 0");
    check (MonitorRule::mediaToStored (Media::silenced) == 1, "silenced stores 1");

    check (MonitorRule::mediaFromStored (0) == Media::heard,    "0 reads back as heard");
    check (MonitorRule::mediaFromStored (1) == Media::silenced, "1 reads back as silenced");

    for (auto m : allMedia)
        check (MonitorRule::mediaFromStored (MonitorRule::mediaToStored (m)) == m,
               std::string ("round trip: ") + mediaText (m));

    // Every value reachable from the menu, exactly once, which is what stops a
    // menu offering the same item twice or missing one.
    int seenHeard = 0, seenSilenced = 0;

    for (int i = 0; i < MonitorRule::numMedia; ++i)
    {
        if (MonitorRule::mediaAt (i) == Media::heard)    ++seenHeard;
        if (MonitorRule::mediaAt (i) == Media::silenced) ++seenSilenced;
    }

    check (seenHeard == 1 && seenSilenced == 1,
           "mediaAt must offer each value exactly once over numMedia");

    // Anything that is not one of them falls back to the value that changes
    // nothing, which is the mildest of the three fallbacks in this header: an
    // unreadable number leaves the arrangement playing rather than silencing a
    // strip with nothing on screen to say why.
    const int nonsense[] { -1, 2, 3, 99, INT_MIN, INT_MAX };

    for (int v : nonsense)
        check (MonitorRule::mediaFromStored (v) == MonitorRule::defaultMedia,
               "an unreadable stored media value falls back to the default: "
                   + std::to_string (v));
}

/** A value this header does not define, which only a bad cast can produce,
    must read as `heard`.

    The opposite direction from an unrecognised `Rule`, which is silence, and
    the same direction as an unrecognised `Override`. The rule behind all three
    is in the header: silence is the safe answer only where there is no
    obviously safe answer, and here there is one.

    Worth a check of its own because the obvious way to write the function,
    switching on the value that gates, puts the fallback on the wrong side and
    nothing else in this file would notice.
*/
void aBadMediaCastIsHeard()
{
    std::printf ("A bad media cast is heard\n");

    for (int raw : { -1, 2, 7, 1000 })
    {
        const auto bogus = static_cast<Media> (raw);

        for (const auto& s : everyStateWithOverride())
            check (s.playback (bogus),
                   "an undefined media value must play the arrangement: "
                       + s.text() + " raw=" + std::to_string (raw));

        check (std::string (MonitorRule::mediaName (bogus))
                   == std::string (MonitorRule::mediaName (Media::heard)),
               "an undefined media value must be named as heard: "
                   + std::to_string (raw));
        check (MonitorRule::mediaToStored (bogus) == MonitorRule::mediaToStored (Media::heard),
               "an undefined media value must store as heard: " + std::to_string (raw));
    }
}

/** The two names must be different, non empty, and must not read as the
    monitoring controls next to them in the same menu.

    The last of those is the one with history: this menu already has three
    monitoring items about the input, and a fourth item using the word
    "monitor" about something else would be read as a fourth override. The
    header says so at `mediaName` and this is the check that keeps it true.
*/
void theMediaNames()
{
    std::printf ("The media names\n");

    const std::string heard    = MonitorRule::mediaName (Media::heard);
    const std::string silenced = MonitorRule::mediaName (Media::silenced);

    check (! heard.empty() && ! silenced.empty(), "both names must say something");
    check (heard != silenced, "the two names must differ");

    // The real rule, which the first version of this check did not encode.
    // What keeps these apart from the override items in the same menu is not
    // that they avoid the word "monitor", which both of them use, but that in
    // both the ARRANGEMENT is the subject and the input is what it happens
    // under. So every one of these names must say "arrangement", and none may
    // open with the word "monitor", because a name that opened with it would
    // be about monitoring rather than about the arrangement.
    //
    // The first version asserted only that a name saying "monitor" must also
    // say "arrangement", which both strings satisfy and so would a string
    // reading "Monitor this input, arrangement off". That is a check written
    // to the code rather than to the claim, and an audit found it disagreeing
    // with the comment above `mediaName`, which at the time said the word was
    // avoided altogether.
    //
    // Two audits have now corrected the sentence defending this check rather
    // than the check, and both corrections are kept because the pattern is the
    // point. The first version said the word is "how the override items open".
    // None of them opens with it: they are "Follow the project rule", "Always
    // monitor this input" and "Never monitor this input", and in the two that
    // use the word it is already a modifier of the input. The second version
    // said these names are read directly beneath those items. They are not:
    // `MixerComponent` puts the override items in one submenu and these in
    // another, so the two sets are never in one list and what sits above a
    // media name is its own submenu title.
    //
    // The rule being enforced never needed either claim. A name that opens
    // with "monitor" is about monitoring rather than about the arrangement,
    // wherever it is read, and that is the whole of it.
    for (auto m : allMedia)
    {
        const std::string name = MonitorRule::mediaName (m);

        check (name.find ("arrangement") != std::string::npos,
               "every media name must say what it is about, which is the "
               "arrangement: " + name);

        check (name.rfind ("Monitor", 0) != 0,
               "a media name opening with Monitor is about monitoring rather "
               "than about the arrangement: " + name);
    }

    // Neither may collide with an override's name, which is what somebody
    // reading the two submenus side by side would be confused by.
    for (auto o : allOverrides)
    {
        const std::string on = MonitorRule::overrideName (o);
        check (on != heard && on != silenced,
               "a media name must not be an override's name: " + on);
    }
}

/** Which cells of the table the start of playback moves the gate in, which is
    what the engine's start of playback latch exists for.

    The gate holds its state across blocks, because it is a slew rate rather
    than a ramp across the buffer, and `GainRamp.h`'s argument for `latch` is
    that a discontinuity has to be put where it is going or the discontinuity
    becomes a fade. Pressing play is such a moment in these cells and in no
    others, so this enumerates the whole space and asserts which ones they are.

    It pins the specification rather than the engine. Nothing here can see
    whether the engine latches: that is one line at one call site with its
    reason beside it. What it can see is whether the latch is still needed and
    still needed in the same place, so that a later change which made a second
    rule read the transport cannot quietly leave the engine answering for a
    case nobody thought about.

    The symptom is small and exact. Under `Rule::tapeMachine` an armed,
    monitored strip hears its input while the transport is stopped, so its
    arrangement is gated shut; press play, the input goes away and the
    arrangement comes back. Slewed over five milliseconds instead of latched,
    the first 128 samples of it average a fifth of their level and a downbeat
    sitting at sample zero loses its attack. `GainRampTest` measures that.
*/
void theTransportEdgeMovesTheGate()
{
    std::printf ("Which cells the start of playback moves the gate in\n");

    int flipping = 0, examined = 0;

    for (const auto& s : everyStateWithOverride())
    {
        // Each cell is counted once, from its stopped side, so `flipping` is a
        // count of cells rather than of the two directions through each.
        if (s.rolling)
            continue;

        State rolling = s;
        rolling.rolling = true;

        for (auto media : allMedia)
        {
            ++examined;

            const bool stopped = s.playback (media);
            const bool moving  = rolling.playback (media);

            if (stopped == moving)
                continue;

            ++flipping;

            // The cell, named rather than only counted. Anything else arriving
            // here is a new case for that one engine line to answer for.
            check (media == Media::silenced,
                   "the default media setting must not depend on the "
                   "transport: " + s.text());
            check (s.rule == Rule::tapeMachine,
                   "only the tape machine rule may read the transport: " + s.text());
            check (s.choice == Choice::armed && s.hasInput
                       && s.capture == Capture::armed
                       && s.overrideChoice == Override::automatic,
                   "an unexpected cell moves when the transport starts: " + s.text());

            // And the direction, which is the whole of why this needs a latch
            // rather than a shorter slew: the gate is shut while stopped and
            // open once rolling, so what a slew produces is a fade in on the
            // front of the arrangement rather than a fade out after it.
            check (! stopped && moving,
                   "the gate must open when the transport starts, not close: "
                       + s.text());
        }
    }

    check (flipping == 1,
           "exactly one cell moves when the transport starts, and this found "
               + std::to_string (flipping));

    std::printf ("  %d of %d cells move: armed, tape machine, silenced, with a "
                 "take not yet running\n", flipping, examined);
}

void itIsAFunction()
{
    std::printf ("The decision depends on its arguments and nothing else\n");

    const auto states = everyStateWithOverride();
    std::vector<bool> firstAudible, firstMayBe;
    firstAudible.reserve (states.size());
    firstMayBe.reserve (states.size());

    for (const auto& s : states)
    {
        firstAudible.push_back (s.audible());
        firstMayBe.push_back (s.mayBe());
    }

    // Backwards, so an answer that depended on the order it was asked in, or
    // on anything left behind by the call before, disagrees with itself.
    for (size_t i = states.size(); i-- > 0;)
    {
        check (states[i].audible() == firstAudible[i],
               "inputAudible changed on a second call: " + states[i].text());
        check (states[i].mayBe() == firstMayBe[i],
               "mayBeAudible changed on a second call: " + states[i].text());
    }
}

} // namespace

int main()
{
    std::printf ("MonitorRule.h\n\n");

    theWholeTable();
    theRulesDiffer();
    whatThisIsFor();
    whatIsStored();
    theDefaults();
    theNames();
    thePredicatesAgree();
    theOverridePrecedence();
    theOverridesDiffer();
    whatTheOverrideStores();
    theOverrideNames();
    aBadCastFallsThroughToAutomatic();
    theGateIsAStrictSwitch();
    theDefaultChangesNothing();
    theTapeMachinePhases();
    theTransportEdgeMovesTheGate();
    theOverrideReachesTheGate();
    whatTheMediaStores();
    aBadMediaCastIsHeard();
    theMediaNames();
    anUnrecognisedRuleIsSilence();
    itIsAFunction();

    std::printf ("\n");

    if (failures != 0)
    {
        std::printf ("%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("All checks passed.\n");
    return 0;
}
