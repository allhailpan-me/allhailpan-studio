// ---------------------------------------------------------------------------
// Checks PluginLatency::Watch: what the compensation assumes each plugin's
// latency is, and what to do when a plugin says its own has changed.
//
// The fault this header exists to prevent announces itself in no way at all.
// A plugin raises kLatencyChanged, nothing recomputes, and that insert holds
// its audio back by an amount the graph does not know about: no error, no
// crackle, one track a few milliseconds late against every other until some
// unrelated action rebuilds the graph by accident. So the headline check here
// is not on any single answer but on a property over long randomised event
// sequences: the watch can never be quiet while the record is stale.
//
// The other three decisions in the header are each a trade with a named cost,
// and each is checked by what it is for rather than by its arithmetic:
//
//   - A report that moved nothing must not recompute, because a recompute
//     calls LatencyDelay::prepare on every compensated path and prepare resets
//     unconditionally, so it punches a hole in the whole mix. The flag lies in
//     this direction routinely: updateHostDisplay's default flags set
//     latencyChanged whether or not it did.
//   - A report arriving during a take or a bounce must be deferred and must
//     NOT be forgotten. Forgetting is the worse of the two by a long way: a
//     deferral is a few seconds late, a forgotten report is wrong for the rest
//     of the session.
//   - A take must never see the figure move, because RecordAlign.h latches its
//     alignment once when recording starts and a figure that moved partway
//     through a capture would put a join in the middle of a performance.
//
// Two things in here are about the test rather than the code. The randomised
// sweep is run against a deliberately forgetful copy of the watch first, and
// has to flag it, because a sweep that cannot fail proves nothing. And the
// action and the outstanding flag are checked together on every single decide:
// the header says a wait leaves the report outstanding and anything else has
// consumed it, and without that half, a watch that never clears the flag
// returns exactly the right sequence of actions forever.
// ---------------------------------------------------------------------------

#include "PluginLatencyWatch.h"

#include <cstddef>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using PluginLatency::Action;
using PluginLatency::State;
using PluginLatency::Watch;

//==============================================================================
static int  failures = 0;
static int* sink     = &failures;   // where check() counts, so the sweep below
static bool quiet    = false;       // can be pointed at a known bad watch

static void check (bool ok, const std::string& what)
{
    if (ok)
        return;

    if (! quiet && *sink < 30)
        std::printf ("  FAIL  %s\n", what.c_str());

    ++*sink;
}

static const char* actionName (Action a)
{
    switch (a)
    {
        case Action::nothing:   return "nothing";
        case Action::recompute: return "recompute";
        case Action::wait:      return "wait";
    }
    return "unknown";
}

//==============================================================================
/** The engine's side of the contract, as a model.

    `record` is called from inside the recompute as it reads each plugin, which
    is the whole reason the record cannot drift: `rebuild` here writes the same
    figures `decide` was just handed. `truth` is what the plugins would report
    if asked right now. */
template <typename WatchType>
struct Model
{
    explicit Model (std::size_t numSources) : truth (numSources, 0)
    {
        watch.prepare (numSources);
        rebuild();
    }

    /** What AudioEngine::updateLatency does to the watch as it runs. */
    void rebuild()
    {
        for (std::size_t i = 0; i < truth.size(); ++i)
            watch.record (i, truth[i]);
    }

    /** One poll on the message thread, and the recompute it may order. */
    Action step (State state)
    {
        const Action a = watch.decide (truth.data(), truth.size(), state);

        if (a == Action::recompute)
            rebuild();

        return a;
    }

    /** Whether the graph was built from what the plugins would say now. */
    bool fresh() const
    {
        for (std::size_t i = 0; i < truth.size(); ++i)
            if (watch.recorded (i) != truth[i])
                return false;

        return true;
    }

    std::vector<int> truth;
    WatchType watch;
};

/** The one relation between the action and the flag, asserted on every decide.

    Both directions are in the header. A wait is "left outstanding rather than
    cleared, so that the caller asking again after a take or a bounce finishes
    still finds it", and everything else is "cleared BEFORE the caller
    recomputes". Without this half of the check, a watch that simply never
    clears the flag answers every action correctly, because the comparison
    against the record decides the answer on its own. */
template <typename WatchType>
static void checkFlag (const WatchType& watch, Action a, const std::string& where)
{
    if (a == Action::wait)
        check (watch.isOutstanding(),
               where + ": a wait must leave the report outstanding");
    else
        check (! watch.isOutstanding(),
               where + ": " + actionName (a) + " must have consumed the report");
}

//==============================================================================
/** A copy of the watch with the one fault the sweep below exists to find: an
    outstanding report dropped when it cannot be acted on. Everything else
    about it is right, which is the point. If the sweep does not flag this,
    nothing the sweep says about the real watch means anything. */
struct ForgetfulWatch
{
    void prepare (std::size_t n) { latencies.assign (n, 0); }
    std::size_t size() const noexcept { return latencies.size(); }

    void record (std::size_t index, int latency) noexcept
    {
        if (index < latencies.size())
            latencies[index] = latency;
    }

    int recorded (std::size_t index) const noexcept
    {
        return index < latencies.size() ? latencies[index] : 0;
    }

    void report() noexcept { outstanding = true; }
    bool isOutstanding() const noexcept { return outstanding; }

    Action decide (const int* reported, std::size_t count, State state) noexcept
    {
        if (! outstanding)
            return Action::nothing;

        if (state.mustWait())
        {
            outstanding = false;        // the fault
            return Action::wait;
        }

        outstanding = false;
        return differs (reported, count) ? Action::recompute : Action::nothing;
    }

private:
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
    bool outstanding = false;
};

//==============================================================================
/** The headline property, over long randomised event sequences.

    Returns the number of decides made, so the caller can see the sweep
    actually reached the states it claims to cover. */
template <typename WatchType>
static long long sweep (unsigned seed, int sequences,
                        long long* nothings, long long* recomputes, long long* waits)
{
    std::mt19937 rng (seed);
    long long decides = 0;

    for (int seq = 0; seq < sequences && *sink < 30; ++seq)
    {
        const std::size_t sources = 1 + (std::size_t) (rng() % 8);
        Model<WatchType> m (sources);

        // A studio that has been running a while: the graph was built from
        // whatever each plugin said at the time, which is not all zeros.
        for (auto& v : m.truth)
            v = (int) (rng() % 4096);

        m.rebuild();

        const std::string where = "sequence " + std::to_string (seq);
        State state;

        const int events = 20 + (int) (rng() % 60);

        for (int e = 0; e < events; ++e)
        {
            switch (rng() % 10)
            {
                case 0: case 1: case 2:
                {
                    // A plugin changes its latency and notifies. The new
                    // figure is drawn without excluding the old one, so some
                    // of these are real changes and some are reports that
                    // moved nothing, which is what the flag does in the field.
                    const std::size_t i = (std::size_t) (rng() % sources);
                    m.truth[i] = (int) (rng() % 4096);
                    m.watch.report();
                    break;
                }

                case 3:
                    // updateHostDisplay after a preset load: the flag is set
                    // and nothing about the latency has moved.
                    m.watch.report();
                    break;

                case 4:
                    state.takeInProgress = ! state.takeInProgress;
                    break;

                case 5:
                    state.rendering = ! state.rendering;
                    break;

                default:
                {
                    const Action a = m.step (state);
                    ++decides;

                    checkFlag (m.watch, a, where);

                    if (a == Action::recompute)
                    {
                        ++*recomputes;

                        // A take never sees the figure move: RecordAlign.h
                        // latched its alignment when the take started.
                        check (! state.takeInProgress,
                               where + ": a recompute while a take is being captured");
                        check (! state.rendering,
                               where + ": a recompute in the middle of a bounce");
                    }
                    else if (a == Action::wait)
                    {
                        ++*waits;
                        check (state.mustWait(),
                               where + ": a wait with nothing to wait for");
                    }
                    else
                    {
                        ++*nothings;

                        // The one that matters. Quiet, with nothing
                        // outstanding, has to mean the graph was built from
                        // what the plugins would say now.
                        if (! m.watch.isOutstanding())
                            check (m.fresh(), where + ": quiet while the record is stale");
                    }

                    break;
                }
            }
        }

        // The moment passes. Whatever is left outstanding has to resolve, and
        // the record has to end up equal to what the plugins report.
        state = State();

        bool settled = false;

        for (int round = 0; round < 16 && ! settled; ++round)
        {
            const Action a = m.step (state);
            ++decides;
            checkFlag (m.watch, a, where);

            if (a == Action::nothing)
                settled = true;
            else
                check (a == Action::recompute,
                       where + ": " + actionName (a) + " with nothing to wait for");
        }

        check (settled, where + ": decide never reached a fixed point");
        check (m.fresh(), where + ": stale after the take and the bounce finished");
    }

    return decides;
}

//==============================================================================
/** A real change reported while the studio is busy: deferred, not forgotten.

    Asked repeatedly, because the shape of the forgetting fault is that the
    first ask consumes the report and every later one finds nothing. */
static void deferral (bool take, bool render, const char* what)
{
    Model<Watch> m (5);

    for (std::size_t i = 0; i < 5; ++i)
        m.truth[i] = 100 * (int) i;

    m.rebuild();

    // A plugin switches on its linear phase mode: 4096 samples of lookahead.
    m.truth[3] = 4096;
    m.watch.report();

    State state;
    state.takeInProgress = take;
    state.rendering      = render;

    const std::string where = what;

    for (int ask = 0; ask < 50; ++ask)
    {
        const Action a = m.step (state);
        check (a == Action::wait, where + ": ask " + std::to_string (ask)
                                      + " answered " + actionName (a) + ", not wait");
        check (m.watch.isOutstanding(),
               where + ": the report was forgotten after ask " + std::to_string (ask));
        check (! m.fresh(), where + ": the record moved while waiting");
    }

    state.takeInProgress = false;
    state.rendering      = false;

    int recomputes = 0;

    for (int ask = 0; ask < 8; ++ask)
        if (m.step (state) == Action::recompute)
            ++recomputes;

    check (recomputes == 1, where + ": " + std::to_string (recomputes)
                                 + " recomputes once the moment passed, wanted exactly 1");
    check (m.fresh(), where + ": still stale after the moment passed");
}

//==============================================================================
int main()
{
    // ---- the small surface, honestly ---------------------------------------
    {
        Watch w;
        check (w.size() == 0, "a watch nobody prepared has no sources");
        check (w.recorded (0) == 0, "an unprepared watch reads zero");
        w.record (0, 512);
        check (w.recorded (0) == 0, "recording into an unprepared watch touches nothing");
        w.report();
        check (w.decide (nullptr, 0, State()) == Action::nothing,
               "an empty studio has nothing to recompute");

        w.prepare (4);
        check (w.size() == 4, "prepare sizes the record");
        w.record (2, 777);
        check (w.recorded (2) == 777, "a recorded figure reads back");

        // Assigned rather than resized, so a re-prepare starts from a known
        // figure: slot 2 may now hold a different plugin.
        w.prepare (4);
        check (w.recorded (2) == 0,
               "a re-prepare of the same size starts from a known figure");

        w.prepare (2);
        check (w.size() == 2, "prepare shrinks");
        w.prepare (9);
        check (w.size() == 9, "prepare grows");
        check (w.recorded (8) == 0, "a grown record starts at zero");
        w.prepare (0);
        check (w.size() == 0, "prepare down to nothing");
    }

    {
        // Out of range is harmless in both directions. Both of these are reads
        // and writes past the end of a vector if the guard goes, which is why
        // this suite runs under the sanitizers and _GLIBCXX_ASSERTIONS.
        Watch w;
        w.prepare (3);
        w.record (3, 999);
        w.record (100, 999);
        w.record ((std::size_t) -1, 999);
        check (w.recorded (0) == 0 && w.recorded (1) == 0 && w.recorded (2) == 0,
               "an out of range record touches no slot that exists");
        check (w.recorded (3) == 0, "an out of range read answers zero");
        check (w.recorded (100) == 0, "a far out of range read answers zero");
        check (w.recorded ((std::size_t) -1) == 0, "a wrapped index answers zero");
        check (! w.isOutstanding(), "nothing is outstanding until something reports");
    }

    // ---- a report that moved nothing must not recompute ---------------------
    {
        std::mt19937 rng (20261215u);
        long long spurious = 0;
        long long asked    = 0;

        for (int trial = 0; trial < 3000; ++trial)
        {
            const std::size_t sources = 1 + (std::size_t) (rng() % 16);
            Model<Watch> m (sources);

            for (auto& v : m.truth)
                v = (int) (rng() % 100000);

            m.rebuild();

            const int reports = 1 + (int) (rng() % 8);

            for (int r = 0; r < reports; ++r)
            {
                m.watch.report();
                const Action a = m.step (State());
                ++asked;

                if (a == Action::recompute)
                    ++spurious;

                checkFlag (m.watch, a, "spurious report");
            }
        }

        check (spurious == 0,
               std::to_string (spurious) + " of " + std::to_string (asked)
               + " reports that moved nothing ordered a recompute");
        std::printf ("  reports that moved nothing: %lld asked, %lld recomputes\n",
                     asked, spurious);

        // The same during a take: deferred, and then found to be nothing.
        Model<Watch> m (6);
        m.rebuild();
        m.watch.report();
        State busy;
        busy.takeInProgress = true;
        check (m.step (busy) == Action::wait, "a report during a take defers before it is read");
        busy.takeInProgress = false;
        check (m.step (busy) == Action::nothing,
               "a deferred report that moved nothing is still nothing");
    }

    // ---- every slot, including the last one ---------------------------------
    {
        for (std::size_t sources = 1; sources <= 12; ++sources)
        {
            for (std::size_t i = 0; i < sources; ++i)
            {
                Model<Watch> m (sources);
                m.truth[i] = 1234;
                m.watch.report();

                const std::string where = "slot " + std::to_string (i) + " of "
                                        + std::to_string (sources);

                const Action a = m.step (State());
                check (a == Action::recompute, where + " moving answered " + actionName (a));
                check (m.fresh(), where + ": stale after the recompute");
            }
        }
    }

    // ---- a count that does not match is a difference, not a prefix ----------
    {
        Model<Watch> m (4);
        m.rebuild();

        // Both of these agree with the record on every entry they cover, so
        // only the count itself can tell them apart from nothing at all.
        const int shorter[3] = { 0, 0, 0 };
        m.watch.report();
        check (m.watch.decide (shorter, 3, State()) == Action::recompute,
               "a count below size() is a difference, not a prefix to compare");

        const int longer[5] = { 0, 0, 0, 0, 0 };
        m.watch.report();
        check (m.watch.decide (longer, 5, State()) == Action::recompute,
               "a count above size() is a difference, not a prefix to compare");

        // A null reading over a studio that does have places for a plugin to
        // sit cannot be compared with anything, so the report survives it. A
        // report consumed on the strength of a comparison that did not happen
        // is the forgetting fault in miniature, and it is the one thing every
        // other path in the header is careful about.
        m.watch.report();
        const Action a = m.watch.decide (nullptr, m.truth.size(), State());
        check (a == Action::wait, "a reading that could not be taken orders a wait");
        check (m.watch.isOutstanding(), "a null reading does not consume the report");

        // Then a real reading settles it, which is what proves the wait above
        // was a deferral and not a leak.
        check (m.watch.decide (m.truth.data(), m.truth.size(), State()) == Action::nothing,
               "the report survives an unreadable reading and is then resolved");
    }

    // ---- deferred and not forgotten -----------------------------------------
    deferral (true,  false, "during a take");
    deferral (false, true,  "during a bounce");
    deferral (true,  true,  "during a take inside a bounce");

    {
        // One condition clears and the other does not: still a wait.
        Model<Watch> m (4);
        m.rebuild();
        m.truth[1] = 2048;
        m.watch.report();

        State state;
        state.takeInProgress = true;
        state.rendering      = true;

        check (m.step (state) == Action::wait, "both busy: wait");

        state.takeInProgress = false;
        check (m.step (state) == Action::wait, "the take ended but the bounce is still running");
        check (m.watch.isOutstanding(), "the report survives the take ending");

        state.rendering = false;
        check (m.step (state) == Action::recompute, "both clear: recompute");
        check (m.fresh(), "the record caught up");

        // And the other order.
        Model<Watch> n (4);
        n.rebuild();
        n.truth[2] = 64;
        n.watch.report();

        State other;
        other.takeInProgress = true;
        other.rendering      = true;

        check (n.step (other) == Action::wait, "both busy: wait");
        other.rendering = false;
        check (n.step (other) == Action::wait, "the bounce ended but the take is still running");
        other.takeInProgress = false;
        check (n.step (other) == Action::recompute, "both clear: recompute");
    }

    // ---- coalescing ----------------------------------------------------------
    {
        // Several reports before one poll are one recompute, and that
        // recompute sees the last figure rather than the first.
        Model<Watch> m (5);
        m.rebuild();

        m.truth[2] = 128;
        m.watch.report();
        m.truth[2] = 512;
        m.watch.report();
        m.truth[4] = 32;
        m.watch.report();
        m.truth[2] = 1024;
        m.watch.report();

        int recomputes = 0;

        for (int ask = 0; ask < 8; ++ask)
            if (m.step (State()) == Action::recompute)
                ++recomputes;

        check (recomputes == 1,
               std::to_string (recomputes) + " recomputes for four reports, wanted exactly 1");
        check (m.watch.recorded (2) == 1024,
               "the recompute saw the last figure, not an earlier one ("
               + std::to_string (m.watch.recorded (2)) + ")");
        check (m.watch.recorded (4) == 32, "the recompute saw every source that moved");

        // A change and its own undo coalesce to nothing at all.
        Model<Watch> n (3);
        n.rebuild();
        const int was = n.truth[1];
        n.truth[1] = was + 4096;
        n.watch.report();
        n.truth[1] = was;
        n.watch.report();
        check (n.step (State()) == Action::nothing,
               "a change and its undo between two polls is nothing to do");

        // The count, over randomised runs of reports.
        std::mt19937 rng (987654321u);
        long long runs = 0;
        long long wrong = 0;

        for (int trial = 0; trial < 3000; ++trial)
        {
            const std::size_t sources = 1 + (std::size_t) (rng() % 8);
            Model<Watch> t (sources);

            for (auto& v : t.truth)
                v = (int) (rng() % 4096);

            t.rebuild();

            const int reports = 1 + (int) (rng() % 12);

            for (int r = 0; r < reports; ++r)
            {
                t.truth[(std::size_t) (rng() % sources)] = (int) (rng() % 4096);
                t.watch.report();
            }

            // Only count the runs that really ended somewhere else, so that
            // "exactly one" is a claim about coalescing and not about luck.
            if (t.fresh())
                continue;

            ++runs;
            int count = 0;

            for (int ask = 0; ask < 8; ++ask)
                if (t.step (State()) == Action::recompute)
                    ++count;

            if (count != 1)
                ++wrong;

            check (t.fresh(), "coalesced run left the record stale");
        }

        check (wrong == 0, std::to_string (wrong) + " of " + std::to_string (runs)
                           + " runs of reports did not coalesce to exactly one recompute");
        std::printf ("  coalescing: %lld runs of reports, %lld not exactly one recompute\n",
                     runs, wrong);
    }

    // ---- a report during the recompute is not lost ---------------------------
    {
        // The header clears the flag before the caller recomputes, on purpose:
        // a plugin can report again while the recompute is running and that
        // second report describes a latency the recompute about to finish did
        // not see. Clearing afterwards would overwrite it.
        Model<Watch> m (6);
        m.rebuild();

        m.truth[2] = 512;
        m.watch.report();

        // The engine reads the latencies and asks.
        const std::vector<int> seen = m.truth;
        const Action first = m.watch.decide (seen.data(), seen.size(), State());
        check (first == Action::recompute, "a real change orders a recompute");
        checkFlag (m.watch, first, "mid recompute");

        // Mid recompute, the plugin changes again and notifies again.
        m.truth[2] = 1024;
        m.watch.report();

        // The recompute finishes and records the figures it actually used.
        for (std::size_t i = 0; i < seen.size(); ++i)
            m.watch.record (i, seen[i]);

        check (! m.fresh(), "the recompute recorded what it saw, which is now out of date");

        const Action second = m.step (State());
        check (second == Action::recompute,
               std::string ("a report arriving during the recompute answered ")
               + actionName (second) + ", so it was lost");
        check (m.fresh(), "the second recompute caught up");
    }

    // ---- can the sweep fail? ------------------------------------------------
    {
        // Point it at a watch that is right in every way except that it drops
        // an outstanding report it cannot act on. If this does not bite,
        // nothing the sweep says below is worth reading.
        int caught = 0;
        int* previous = sink;
        sink  = &caught;
        quiet = true;

        long long n = 0, r = 0, w = 0;
        sweep<ForgetfulWatch> (20261215u, 300, &n, &r, &w);

        sink  = previous;
        quiet = false;

        check (caught > 0, "the sweep did not notice a watch that forgets deferred reports");
        std::printf ("  the sweep against a deliberately forgetful watch: %d failure(s)\n", caught);
    }

    // ---- the sweep ------------------------------------------------------------
    {
        long long nothings = 0, recomputes = 0, waits = 0;
        const long long decides = sweep<Watch> (20261215u, 4000, &nothings, &recomputes, &waits);

        std::printf ("  %lld sequences, %lld decides: %lld nothing, %lld recompute, %lld wait\n",
                     4000LL, decides, nothings, recomputes, waits);

        // A sweep that never reached a state is not covering it, whatever it
        // reports about the states it did reach.
        check (nothings   > 0, "the sweep never saw a quiet poll");
        check (recomputes > 0, "the sweep never ordered a recompute");
        check (waits      > 0, "the sweep never deferred anything");
    }

    // ---- the layout, which is where two plugins could come to share a figure -
    //
    // An index into a list is the easiest way to invite the fault
    // Synth/ModMatrix.h exists to prevent, and this one is read for every
    // plugin in the studio. A collision would not look like anything: two
    // plugins would share one recorded figure, so one of them could change its
    // latency and be compared against the other's, and the comparison would
    // say nothing had moved. The property is checked rather than the formula.
    {
        using PluginLatency::Layout;

        // The dimensions the studio actually runs: 17 inserts of 8 slots, then
        // 16 instrument channels.
        constexpr Layout real { 17, 8, 16 };
        static_assert (real.size() == 152, "the record has to cover every plugin exactly");
        static_assert (real.fx (0, 0) == 0, "the first slot of the master is the first entry");
        static_assert (real.fx (16, 7) == 135, "the last slot of the last insert is the last fx entry");
        static_assert (real.channel (0) == 136, "the channels start where the slots end");
        static_assert (real.channel (15) == 151, "the last channel is the last entry");

        for (int inserts = 1; inserts <= 20; ++inserts)
            for (int slots = 1; slots <= 10; ++slots)
                for (int channels = 0; channels <= 18; ++channels)
                {
                    const Layout l { inserts, slots, channels };
                    std::vector<int> hits (l.size(), 0);

                    bool outOfRange = false;

                    for (int i = 0; i < inserts; ++i)
                        for (int k = 0; k < slots; ++k)
                        {
                            const auto at = l.fx (i, k);
                            if (at >= l.size()) { outOfRange = true; continue; }
                            ++hits[at];
                        }

                    for (int c = 0; c < channels; ++c)
                    {
                        const auto at = l.channel (c);
                        if (at >= l.size()) { outOfRange = true; continue; }
                        ++hits[at];
                    }

                    check (! outOfRange, "a plugin landed outside the record");

                    // Every entry hit exactly once is both halves at once: no
                    // two plugins share a figure, and no entry is wasted, so
                    // the record is exactly the size of what it has to hold.
                    bool everyEntryOnce = true;
                    for (int h : hits)
                        if (h != 1)
                            everyEntryOnce = false;

                    check (everyEntryOnce, "the layout does not cover the record exactly once");
                }
    }

    if (failures > 0)
    {
        std::printf ("PluginLatencyWatchTest: %d failure(s)\n", failures);
        return 1;
    }

    std::printf ("PluginLatencyWatchTest: all checks passed\n");
    return 0;
}
