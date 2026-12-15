#pragma once
#include <vector>
#include <cstddef>

//==============================================================================
/** What the compensation currently assumes about each plugin's latency, and
    what to do when a plugin says that its own has changed.

    A plugin may change its reported latency while it is loaded and running:
    switching on oversampling, raising a lookahead, entering a linear phase
    mode, or loading a preset that does any of those. VST3 defines the
    notification for it, `kLatencyChanged = 1 << 3`, and
    `IAudioProcessor::getLatencySamples` carries the consequence in its own
    comment: if the latency changes during use the plugin "has to inform the
    host by using IComponentHandler::restartComponent (kLatencyChanged), this
    could lead to audio playback interruption because the host has to recompute
    its internal mixer delay compensation". So the interruption is in the
    standard, and a host that recomputes is doing the specified thing.

    Without this the studio never finds out. `AudioEngine::updateLatency` reads
    every plugin's latency, but it only runs when the studio itself changed
    something, so a plugin changing its own latency leaves that insert holding
    its audio back by an amount the graph does not know about. The track then
    plays late against every other track until some unrelated action recomputes
    the graph by accident. Nothing errors and nothing crackles, which is the
    fault class `CLAUDE.md` names as the one least able to announce that it is
    wrong.

    Why this is a header of its own rather than three lines in the engine: the
    three decisions in here are the whole feature, and none of them needs JUCE.
    Whether a report means anything, whether now is a safe moment to act, and
    whether an outstanding report can be forgotten are exactly the questions
    that would otherwise be answered by a flag in a callback that nothing tests.

    What this does NOT do, deliberately:

    - **It does not reactivate the plugin.** `kLatencyChanged`'s own comment
      says "The host has to deactivate and reactivate the plug-in, then
      afterwards the host could ask for the current latency". Ardour
      implemented that and reverted it in `b358f40`, 18 November 2026: many
      plugins, including everything built on `nih_plug`, crash by recursing,
      because they call `restartComponent` from a thread that is not the UI
      thread, and because every `setActive()` call triggers another
      `restartComponent`. JUCE does not reactivate either: its VST3 client
      calls `setLatencySamples (processor->getLatencySamples())` on a live
      plugin. This is a deliberate departure from the written standard and is
      recorded here so a later reader does not take it for an oversight and
      "fix" it.

    - **It does not poll.** Ardour does not trust the notification alone: it
      re-reads on `activate()` because plugins exist that change latency
      without notifying, and it compares the latency at the end of every
      process block. That is strictly more robust and it is a read of a
      plugin's state from the audio thread, which this studio does not do. A
      plugin that changes its latency and tells nobody is outside what this
      covers.
*/
namespace PluginLatency
{

/** Why acting on a report has to wait.

    Both of these are conditions the studio is in for a stretch of time, and in
    both of them recomputing is worse than being briefly late.
*/
struct State
{
    /** A take is being captured. Ardour skips its latency recompute while
        recording for the same reason, and names it: the recompute moves the
        capture offset. This studio reached that independently, in
        `RecordAlign.h`, which latches its figure once when recording starts
        the way Ardour refuses an alignment change while a `DiskWriter` runs. A
        figure that moved partway through a capture would put a join in the
        middle of a performance. */
    bool takeInProgress = false;

    /** A bounce is running. `AudioEngine::renderOffline` holds the graph lock
        for the whole render, so a handler that tried to recompute would not
        race it, it would block the message thread for the length of the
        export. It would also clear every delay line partway through the
        render, which is a hole in the exported file. The render recomputes the
        graph itself at both ends, so anything reported during one is picked up
        when it finishes. */
    bool rendering = false;

    bool mustWait() const noexcept { return takeInProgress || rendering; }
};

/** What the caller should do about an outstanding report. */
enum class Action
{
    /** Nothing to do. Either no report is outstanding, or one was and every
        figure it could have moved is still what the graph was built from. */
    nothing,

    /** The compensation is stale: rebuild the graph. */
    recompute,

    /** A report is outstanding and this is not a safe moment. It stays
        outstanding, so the caller must ask again when the moment passes. */
    wait
};

//==============================================================================
class Watch
{
public:
    /** Sizes the record. One entry per place a plugin can sit. */
    void prepare (std::size_t numSources)
    {
        // Assigned rather than resized so that a re-prepare starts from a
        // known figure rather than keeping entries for sources that may now
        // hold something else.
        latencies.assign (numSources, 0);
    }

    std::size_t size() const noexcept { return latencies.size(); }

    /** Records the latency the graph has just been built from, for one source.

        Called from inside the engine's recompute as it reads each plugin,
        rather than from a snapshot taken beside it. That is the whole reason
        this cannot drift: what is recorded here is by construction the figure
        the graph was computed from, not a second read of the same plugin that
        might disagree with it. */
    void record (std::size_t index, int latency) noexcept
    {
        if (index < latencies.size())
            latencies[index] = latency;
    }

    /** What the graph was last built from for one source. */
    int recorded (std::size_t index) const noexcept
    {
        return index < latencies.size() ? latencies[index] : 0;
    }

    /** A plugin says something about it has changed.

        Cheap on purpose: this is reached from `audioProcessorChanged`, which
        JUCE's own header says "will be called synchronously, and many audio
        processors will call it during their audio callback", so it has to be
        thread safe, fast, and must not block. Ardour had to fix a real
        deadlock from a plugin calling `restartComponent` from inside its own
        `process`. So a report records that there is something to look at and
        decides nothing. */
    void report() noexcept { outstanding = true; }

    bool isOutstanding() const noexcept { return outstanding; }

    /** Decides what to do, given the latencies the plugins report right now.

        `reported` is read only and is not kept. */
    Action decide (const int* reported, std::size_t count, State state) noexcept
    {
        if (! outstanding)
            return Action::nothing;

        // Left outstanding rather than cleared, so that the caller asking
        // again after a take or a bounce finishes still finds it. Dropping it
        // here is the failure this guard would otherwise cause: a latency
        // change that happened to arrive during a take would be discarded, and
        // the studio would be stale for the rest of the session with nothing
        // to say so. Deferring a recompute is a few seconds late; forgetting
        // one is wrong until the next time somebody bypasses something.
        if (state.mustWait())
            return Action::wait;

        // A reading that could not be taken is a reason to come back, not a
        // reason to stop. Everything else in here is careful that a report is
        // only ever consumed after it has been compared against something, and
        // falling through to the comparison below on a null pointer would
        // consume one on the strength of a comparison that did not happen,
        // which is the forgetting fault in miniature.
        //
        // Guarded on the count as well, because a studio with no places for a
        // plugin to sit legitimately has nothing to compare: an empty vector's
        // data() may be null, and that is genuinely nothing rather than
        // something unreadable.
        if (reported == nullptr && count != 0)
            return Action::wait;

        // Cleared BEFORE the caller recomputes, not after.
        //
        // A plugin can report again while the recompute is running, and that
        // second report is the one that matters: it describes a latency the
        // recompute about to finish did not see. Clearing afterwards would
        // overwrite it and lose it. Clearing first costs at worst one extra
        // recompute that finds nothing to do, which the comparison below makes
        // free.
        outstanding = false;

        return differs (reported, count) ? Action::recompute : Action::nothing;
    }

private:
    /** Whether anything a plugin reports now differs from what the graph was
        built from.

        **This comparison is a correctness requirement, not an optimisation**,
        and the reason is in `LatencyDelay::prepare`: it calls `reset()`
        unconditionally, whether or not it resized anything, and the engine's
        recompute calls `prepare` on every channel align, every bus align,
        every insert align and every send align each time it runs. So a
        recompute clears every compensated path in the mixer, punching a hole
        of up to the delay's own length in each.

        That is tolerable behind a user action which interrupts the audio
        anyway, and it is not tolerable behind a notification a plugin can
        raise whenever it likes. The flag lies routinely in this direction:
        `AudioProcessor::updateHostDisplay()` defaults to
        `ChangeDetails::getDefaultFlags()`, which sets `latencyChanged = true`
        unconditionally, so any plugin that calls it after a preset load or a
        parameter rescan claims a change that did not happen. Without this
        comparison, every such plugin would drop a block out of the whole mix
        each time a preset was chosen.

        A mismatched count is treated as a difference rather than ignored: the
        record and the mixer disagreeing about how many places a plugin can sit
        is not something to resolve by comparing a prefix. */
    bool differs (const int* reported, std::size_t count) const noexcept
    {
        if (reported == nullptr)
            return false;

        if (count != latencies.size())
            return true;

        for (std::size_t i = 0; i < count; ++i)
            if (reported[i] != latencies[i])
                return true;

        return false;
    }

    std::vector<int> latencies;

    // Not atomic, and not a lock either. The engine owns the thread discipline
    // around this: a report arriving on any thread sets an atomic of its own
    // and wakes the message thread, and only the message thread ever touches
    // this object. Putting the atomic in here would imply this type is safe to
    // share, which it is not, and would hide the hop that makes it safe.
    bool outstanding = false;
};

} // namespace PluginLatency
