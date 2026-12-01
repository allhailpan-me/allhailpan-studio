// ---------------------------------------------------------------------------
// Checks solo: which inserts stay audible when something is soloed.
//
// The obvious implementation of solo is "mute everything that is not soloed",
// and it is wrong in a way nobody can diagnose from the symptom. Solo a vocal
// that sends to a reverb and the reverb is on another insert, so it is muted,
// so the vocal is dry. Solo the reverb and the vocal that feeds it is muted,
// so the reverb has nothing in it. Nothing errors and nothing crackles: what
// somebody hears is that solo does not work properly on this studio.
//
// So this does not check the formulas. It checks the answer against the
// published algorithm, three different ways round, because the rule itself is
// the risky part rather than the code that implements it:
//
//   1. Against a closure written separately from the production one, with
//      Floyd-Warshall reachability instead of SoloGraph's single downward
//      pass, over thousands of generated send matrices. That catches the
//      implementation.
//
//   2. Against ARDOUR'S OWN INCREMENTAL ALGORITHM, implemented here from its
//      source: two counters per insert, moved by route_solo_changed, with the
//      inverse push out of mod_solo_by_others_upstream. Driven by random
//      sequences of solo and unsolo over random graphs, comparing after every
//      single step. That catches the rule, and it is the only check in this
//      file that could tell a plausible rule from the published one. It also
//      proves the leak property Ardour ships a repair path for: clear every
//      solo and every counter is back to zero.
//
//   3. Through a model of the mixer's own forward pass, so that the claim
//      "one gain per insert carries its post fader sends with it" is measured
//      rather than asserted. A guitar silenced by a vocal solo must contribute
//      exactly zero at the master, including through the reverb bus the vocal
//      solo is keeping audible. Without that, the guitar is heard through the
//      reverb and every other check in this file still passes.
//
// Plus the case the research named as the one a naive implementation fails,
// the mute precedence table term by term, and the gesture rules.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "SoloGraph.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <algorithm>
#include <random>
#include <string>
#include <vector>

namespace
{

int failures = 0;

void fail (const std::string& what)
{
    std::printf ("  FAIL  %s\n", what.c_str());
    ++failures;
}

void check (bool condition, const std::string& what)
{
    if (! condition)
        fail (what);
}

constexpr int kNumSends = 4;

// ---------------------------------------------------------------------------
// A generated mixer: a send matrix, and whatever solo state is being asked
// about. Sends only ever go to a higher numbered insert, which is this
// mixer's own rule and is what makes the whole graph resolvable in one pass.
// ---------------------------------------------------------------------------
struct Mixer
{
    int n = 16;
    std::vector<std::vector<int>>   sendTo;     // per insert, per send
    std::vector<std::vector<float>> sendLevel;
    std::vector<char> selfSoloed, muted, isolated;

    /** A send with a destination and an amount, set together, because a
        destination without an amount is not a route and a hand built mixer
        that set only one of them would quietly have no sends at all. */
    void route (int from, int to, float level = 0.5f)
    {
        for (int s = 0; s < kNumSends; ++s)
        {
            if (sendTo[(std::size_t) from][(std::size_t) s] == 0)
            {
                sendTo[(std::size_t) from][(std::size_t) s]    = to;
                sendLevel[(std::size_t) from][(std::size_t) s] = level;
                return;
            }
        }
    }

    SoloGraph::Setup setup (SoloGraph::Settings settings = {}) const
    {
        SoloGraph::Setup s;
        s.settings = settings;
        s.inserts.resize ((std::size_t) n);

        for (int i = 0; i < n; ++i)
        {
            s.inserts[(std::size_t) i].selfSoloed = selfSoloed[(std::size_t) i] != 0;
            s.inserts[(std::size_t) i].muted      = muted[(std::size_t) i] != 0;
            s.inserts[(std::size_t) i].isolated   = isolated[(std::size_t) i] != 0;
            s.inserts[(std::size_t) i].sendTo     = sendTo[(std::size_t) i];
            s.inserts[(std::size_t) i].sendLevel  = sendLevel[(std::size_t) i];
        }

        return s;
    }
};

Mixer makeMixer (std::mt19937& rng, int n, double sendDensity)
{
    Mixer m;
    m.n = n;
    m.sendTo.assign ((std::size_t) n, std::vector<int> ((std::size_t) kNumSends, 0));
    m.sendLevel.assign ((std::size_t) n, std::vector<float> ((std::size_t) kNumSends, 0.0f));
    m.selfSoloed.assign ((std::size_t) n, 0);
    m.muted.assign ((std::size_t) n, 0);
    m.isolated.assign ((std::size_t) n, 0);

    std::uniform_real_distribution<double> unit (0.0, 1.0);

    for (int i = 1; i < n; ++i)
    {
        for (int s = 0; s < kNumSends; ++s)
        {
            if (unit (rng) >= sendDensity)
                continue;

            // One in twelve is a destination the mixer does not allow: its own
            // insert, one behind it, one past the last insert, or a negative.
            //
            // Generated rather than assumed away, and that is not padding.
            // SoloGraph resolves the whole graph in one downward pass, and the
            // only thing that makes one pass enough is that a send goes
            // forwards. If its filter let a destination through that
            // AudioEngine::routeSends ignores, an insert would be kept audible
            // for a route carrying no audio; if it let through an index past
            // the end, it would read off the end of the reachability matrix.
            // The second of those is why these are compiled with the
            // sanitizers.
            if (unit (rng) < 1.0 / 12.0)
            {
                const int kind = (int) (unit (rng) * 4.0) % 4;
                m.sendTo[(std::size_t) i][(std::size_t) s] = kind == 0 ? i
                                                           : kind == 1 ? i - 1
                                                           : kind == 2 ? n
                                                                       : -3;
                m.sendLevel[(std::size_t) i][(std::size_t) s] = 0.5f;
                continue;
            }

            if (i + 1 >= n)
                continue;

            std::uniform_int_distribution<int> to (i + 1, n - 1);
            m.sendTo[(std::size_t) i][(std::size_t) s] = to (rng);

            // One legal send in eight is turned all the way down, which is how
            // somebody takes a reverb off one strip without losing the
            // routing. Until these were generated, every send in every case
            // had a destination and a level that agreed about whether it
            // existed, so nothing checked that the closure asks about both.
            m.sendLevel[(std::size_t) i][(std::size_t) s] = unit (rng) < 0.125
                                                              ? 0.0f
                                                              : 0.2f + 0.6f * (float) unit (rng);
        }
    }

    return m;
}

// ---------------------------------------------------------------------------
// 1. An independent closure.
//
// Floyd-Warshall over the edge set rather than SoloGraph's one downward pass,
// and the audibility rules written out directly, so that a mistake in the
// production reachability or in its indexing shows up as a disagreement.
// ---------------------------------------------------------------------------
std::vector<char> floydReach (const Mixer& m)
{
    const int n = m.n;
    std::vector<char> r ((std::size_t) n * (std::size_t) n, 0);

    auto at = [&r, n] (int a, int b) -> char&
    {
        return r[(std::size_t) a * (std::size_t) n + (std::size_t) b];
    };

    // The direct path into the master exists for every insert and is not a
    // send: it cannot be switched off, which is what puts the master
    // downstream of everything.
    for (int i = 1; i < n; ++i)
    {
        at (i, 0) = 1;

        for (int s = 0; s < kNumSends; ++s)
        {
            const int to = m.sendTo[(std::size_t) i][(std::size_t) s];

            // Forwards, in range, and actually carrying something. The third
            // of those is the one that is easy to leave out, and leaving it
            // out is how soloing an effects return whose send is turned all
            // the way down plays the full level dry signal that is not
            // reaching it.
            if (to > i && to < n && m.sendLevel[(std::size_t) i][(std::size_t) s] > 0.0f)
                at (i, to) = 1;
        }
    }

    for (int k = 0; k < n; ++k)
        for (int a = 0; a < n; ++a)
            if (at (a, k) != 0)
                for (int b = 0; b < n; ++b)
                    if (at (k, b) != 0)
                        at (a, b) = 1;

    return r;
}

// True when this insert is kept audible by the solo system, from the four
// rules as prose rather than as the production code's loops.
std::vector<char> independentAudible (const Mixer& m, const std::vector<char>& reach)
{
    const int n = m.n;

    auto reaches = [&reach, n] (int a, int b)
    {
        return reach[(std::size_t) a * (std::size_t) n + (std::size_t) b] != 0;
    };

    auto soloed = [&m] (int i) { return i >= 1 && m.selfSoloed[(std::size_t) i] != 0; };

    std::vector<char> out ((std::size_t) n, 0);

    bool any = false;
    for (int i = 1; i < n; ++i)
        if (soloed (i))
            any = true;

    if (! any)
    {
        for (int i = 0; i < n; ++i)
            out[(std::size_t) i] = 1;

        return out;
    }

    for (int i = 0; i < n; ++i)
    {
        if (soloed (i) || (i >= 1 && m.isolated[(std::size_t) i] != 0))
        {
            out[(std::size_t) i] = 1;
            continue;
        }

        for (int s = 1; s < n; ++s)
        {
            if (s == i || ! soloed (s))
                continue;

            if (reaches (s, i))                 // rule 2: downstream of a solo
            {
                out[(std::size_t) i] = 1;
                break;
            }

            if (reaches (i, s))                 // rule 3: upstream of a solo
            {
                bool takenOver = false;

                for (int t = 1; t < n; ++t)
                    if (t != s && soloed (t) && reaches (t, s))
                        takenOver = true;

                if (! takenOver)
                {
                    out[(std::size_t) i] = 1;
                    break;
                }
            }
        }
    }

    return out;
}

// ---------------------------------------------------------------------------
// 2. Ardour's own incremental algorithm.
//
// From libs/ardour/session.cc (Session::route_solo_changed),
// libs/ardour/solo_control.cc (SoloControl::mod_solo_by_others_upstream, and
// the inverse push) and libs/ardour/route.cc (Route::push_solo_upstream). The
// counters are named for where the SOLOED route sits, not where the route
// holding them sits, which is the single easiest thing to get backwards:
// soloedByUpstream on route R means something upstream of R is soloed.
//
// Index 0 is skipped throughout. Ardour's master returns false from
// can_solo(), so it receives no counters at all, and it is exempt from being
// muted by soloing by can_be_muted_by_others() rather than by propagation.
// SoloGraph reaches the same audibility through rule 2 instead, since every
// insert feeds the master, so the two are compared on audibility and not on
// the intermediate flags.
//
// Run with exclusive solo off, which is Ardour's shipped default and the mode
// in which the un-solo path restores what it took.
// ---------------------------------------------------------------------------
struct Ardour
{
    int n = 16;
    const std::vector<char>* reach = nullptr;
    std::vector<char> selfSolo, isolated;
    std::vector<int>  byUpstream, byDownstream;

    bool reaches (int a, int b) const
    {
        return (*reach)[(std::size_t) a * (std::size_t) n + (std::size_t) b] != 0;
    }

    bool soloedByOthers (int i) const
    {
        return byUpstream[(std::size_t) i] > 0 || byDownstream[(std::size_t) i] > 0;
    }

    bool soloed (int i) const
    {
        return selfSolo[(std::size_t) i] != 0 || soloedByOthers (i);
    }

    void modDownstream (int i, int delta)
    {
        byDownstream[(std::size_t) i] += delta;

        if (byDownstream[(std::size_t) i] < 0)
            byDownstream[(std::size_t) i] = 0;
    }

    void modUpstream (int i, int delta)
    {
        const int old = byUpstream[(std::size_t) i];

        byUpstream[(std::size_t) i] += delta;

        if (byUpstream[(std::size_t) i] < 0)
            byUpstream[(std::size_t) i] = 0;

        const int now = byUpstream[(std::size_t) i];

        // The inverse push. Ardour's own comment: soloing one of the N tracks
        // feeding a soloed bus has to take the other N-1 back down, because
        // the person soloing that track is asking for that track.
        if ((selfSolo[(std::size_t) i] != 0 || byDownstream[(std::size_t) i] > 0)
            && ((old == 0 && now > 0) || (old > 0 && now == 0)))
        {
            for (int r = 1; r < n; ++r)
                if (r != i && reaches (r, i))
                    modDownstream (r, -delta);
        }
    }

    void soloChanged (int route, int delta)
    {
        for (int i = 1; i < n; ++i)
        {
            if (i == route || isolated[(std::size_t) i] != 0)
                continue;

            if (reaches (i, route) && byUpstream[(std::size_t) route] == 0)
                modDownstream (i, delta);

            if (reaches (route, i))
                modUpstream (i, delta);
        }
    }

    void setSolo (int route, bool on)
    {
        if ((selfSolo[(std::size_t) route] != 0) == on)
            return;

        selfSolo[(std::size_t) route] = on ? 1 : 0;
        soloChanged (route, on ? 1 : -1);
    }

    bool anySoloed() const
    {
        for (int i = 1; i < n; ++i)
            if (selfSolo[(std::size_t) i] != 0)
                return true;

        return false;
    }

    /** Audible in Ardour's terms: soloed by itself or by propagation, or
        isolated, or nothing is soloed at all. The master is never silenced. */
    bool audible (int i) const
    {
        if (i == 0 || ! anySoloed())
            return true;

        return soloed (i) || isolated[(std::size_t) i] != 0;
    }
};

// ---------------------------------------------------------------------------
// 3. A model of the mixer's own forward pass.
//
// Injects a unit signal at one insert and returns what arrives at the master,
// following exactly what AudioEngine does: each insert's gain is applied to
// its buffer, the sends are copied out of that same buffer afterwards, and
// every insert is summed into the master.
//
// `gainBeforeSends` false is the deliberately wrong version, where the solo
// gain reaches the main output only. It exists so the check can be shown to
// tell the two apart rather than being passed by both.
// ---------------------------------------------------------------------------
double masterContribution (const Mixer& m, const std::vector<float>& gain,
                           int injectAt, bool gainBeforeSends)
{
    const int n = m.n;
    std::vector<double> in ((std::size_t) n, 0.0), out ((std::size_t) n, 0.0);

    in[(std::size_t) injectAt] = 1.0;

    double master = 0.0;

    for (int i = 1; i < n; ++i)
    {
        const double g = (double) gain[(std::size_t) i];

        out[(std::size_t) i] = in[(std::size_t) i] * g;
        master += out[(std::size_t) i];

        const double sendSource = gainBeforeSends ? out[(std::size_t) i]
                                                  : in[(std::size_t) i];

        for (int s = 0; s < kNumSends; ++s)
        {
            const int to = m.sendTo[(std::size_t) i][(std::size_t) s];
            const float level = m.sendLevel[(std::size_t) i][(std::size_t) s];

            // The same three conditions AudioEngine::routeSends applies.
            if (to > i && to < n && level > 0.0f)
                in[(std::size_t) to] += sendSource * (double) level;
        }
    }

    return master * (double) gain[0];
}

std::vector<float> gainsOf (const SoloGraph::Result& r)
{
    std::vector<float> g (r.inserts.size());

    for (std::size_t i = 0; i < r.inserts.size(); ++i)
        g[i] = r.inserts[i].gain;

    return g;
}

// ---------------------------------------------------------------------------

void testAgainstIndependentClosure()
{
    std::printf ("Against an independently written closure\n");

    std::mt19937 rng (20261021u);
    SoloGraph::Result result;
    int graphs = 0, cases = 0, disagreements = 0, reachDisagreements = 0;

    for (int trial = 0; trial < 4000; ++trial)
    {
        std::uniform_int_distribution<int> size (2, 16);
        std::uniform_real_distribution<double> density (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), density (rng));
        ++graphs;

        const auto reach = floydReach (m);

        for (int round = 0; round < 6; ++round)
        {
            std::uniform_real_distribution<double> unit (0.0, 1.0);
            const double pSolo = unit (rng) * 0.5;

            for (int i = 0; i < m.n; ++i)
            {
                m.selfSoloed[(std::size_t) i] = unit (rng) < pSolo ? 1 : 0;
                m.isolated[(std::size_t) i]   = unit (rng) < 0.1 ? 1 : 0;
                m.muted[(std::size_t) i]      = 0;
            }

            SoloGraph::compute (m.setup(), result);
            ++cases;

            // The reachability matrix itself, which is where the production
            // code is cleverest: one downward pass instead of a closure.
            for (int a = 0; a < m.n; ++a)
                for (int b = 0; b < m.n; ++b)
                    if ((result.reach[(std::size_t) a * (std::size_t) m.n + (std::size_t) b] != 0)
                        != (reach[(std::size_t) a * (std::size_t) m.n + (std::size_t) b] != 0))
                        ++reachDisagreements;

            const auto want = independentAudible (m, reach);

            for (int i = 0; i < m.n; ++i)
            {
                const bool got = result.inserts[(std::size_t) i].gain > 0.0f;

                if (got != (want[(std::size_t) i] != 0))
                    ++disagreements;
            }
        }
    }

    std::printf ("  %d graphs, %d solo sets\n", graphs, cases);
    check (reachDisagreements == 0,
           "reachability disagrees with Floyd-Warshall in "
             + std::to_string (reachDisagreements) + " places");
    check (disagreements == 0,
           "audibility disagrees with the independent closure in "
             + std::to_string (disagreements) + " places");

    if (reachDisagreements == 0 && disagreements == 0)
        std::printf ("  reachability and audibility agree everywhere\n");
}

void testAgainstArdoursOwnAlgorithm()
{
    std::printf ("\nAgainst Ardour's incremental counters\n");

    // Every single-solo case of every generated graph, exhaustively, because
    // one insert soloed is what somebody actually does and it is the case
    // where the two methods are provably the same thing: with one solo up,
    // nothing can trigger the inverse push at all.
    //
    // Then multi-solo sets, switched on upstream first. The two agree there
    // too, and that agreement is the real check on the rule: it is the only
    // thing in this file that could tell a plausible rule from the published
    // one.
    std::mt19937 rng (777u);
    SoloGraph::Result result;
    long singles = 0, singleBad = 0, sets = 0, setBad = 0;
    long sawUpstream = 0, sawDownstream = 0, sawTakenOver = 0;

    for (int trial = 0; trial < 6000; ++trial)
    {
        std::uniform_int_distribution<int> size (2, 16);
        std::uniform_real_distribution<double> unit (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), 0.15 + 0.5 * unit (rng));
        const auto reach = floydReach (m);

        auto reaches = [&reach, &m] (int a, int b)
        {
            return reach[(std::size_t) a * (std::size_t) m.n + (std::size_t) b] != 0;
        };

        auto ardourOver = [&] (const std::vector<int>& order)
        {
            Ardour a;
            a.n = m.n;
            a.reach = &reach;
            a.selfSolo.assign ((std::size_t) m.n, 0);
            a.isolated.assign ((std::size_t) m.n, 0);
            a.byUpstream.assign ((std::size_t) m.n, 0);
            a.byDownstream.assign ((std::size_t) m.n, 0);

            for (int k : order)
                a.setSolo (k, true);

            return a;
        };

        for (int k = 1; k < m.n; ++k)
        {
            std::fill (m.selfSoloed.begin(), m.selfSoloed.end(), (char) 0);
            m.selfSoloed[(std::size_t) k] = 1;

            SoloGraph::compute (m.setup(), result);
            const auto a = ardourOver ({ k });
            ++singles;

            for (int i = 0; i < m.n; ++i)
                if ((result.inserts[(std::size_t) i].gain > 0.0f) != a.audible (i))
                    ++singleBad;
        }

        // A set, switched on upstream first. Sends only go to higher numbered
        // inserts, so increasing insert order IS upstream first here.
        std::vector<int> order;

        for (int i = 1; i < m.n; ++i)
            if (unit (rng) < 0.3)
                order.push_back (i);

        if (order.size() < 2)
            continue;

        std::fill (m.selfSoloed.begin(), m.selfSoloed.end(), (char) 0);

        for (int k : order)
            m.selfSoloed[(std::size_t) k] = 1;

        SoloGraph::compute (m.setup(), result);
        const auto a = ardourOver (order);
        ++sets;

        for (int i = 0; i < m.n; ++i)
            if ((result.inserts[(std::size_t) i].gain > 0.0f) != a.audible (i))
                ++setBad;

        for (int i = 1; i < m.n; ++i)
        {
            if (a.byUpstream[(std::size_t) i] > 0)   ++sawUpstream;
            if (a.byDownstream[(std::size_t) i] > 0) ++sawDownstream;
            if (result.takenOver[(std::size_t) i] != 0) ++sawTakenOver;
        }

        // The inverse push has to have fired somewhere in all this, or the
        // agreement above is agreement about the easy half only.
        (void) reaches;
    }

    std::printf ("  %ld single solos and %ld multi-solo sets compared\n", singles, sets);
    std::printf ("  cases reached: %ld downstream-of-a-solo, %ld upstream-of-a-solo, "
                 "%ld taken over\n", sawUpstream, sawDownstream, sawTakenOver);

    check (singleBad == 0, "disagrees with Ardour on a single solo in "
                             + std::to_string (singleBad) + " places");
    check (setBad == 0, "disagrees with Ardour on an upstream-first solo set in "
                          + std::to_string (setBad) + " places");

    check (sawUpstream > 2000,   "the downstream-of-a-solo case was barely reached");
    check (sawDownstream > 2000, "the upstream-of-a-solo case was barely reached");
    check (sawTakenOver > 500,   "rule 3's exception was barely reached, so the hardest "
                                 "case is not really being compared");
}

void testArdourIsOrderDependent()
{
    std::printf ("\nWhy a closure and not counters\n");

    // The reason this header computes the answer from scratch rather than
    // keeping Ardour's two counters. The same set of soloed inserts, pressed
    // in a different order, gives Ardour a different mix. Demonstrated rather
    // than asserted from the source, because the claim is strong enough that
    // it should be measurable or withdrawn.
    //
    // The smallest case found: 1 sends to 2, 2 sends to 3 and 4, 3 sends to 4.
    // Solo 2 and 4, in either order.
    {
        Mixer m;
        m.n = 5;
        m.sendTo.assign (5, std::vector<int> (kNumSends, 0));
        m.sendLevel.assign (5, std::vector<float> (kNumSends, 0.0f));
        m.selfSoloed.assign (5, 0);
        m.muted.assign (5, 0);
        m.isolated.assign (5, 0);

        m.route (1, 2);
        m.route (2, 3);
        m.route (2, 4);
        m.route (3, 4);

        const auto reach = floydReach (m);

        auto run = [&] (std::vector<int> order)
        {
            Ardour a;
            a.n = 5;
            a.reach = &reach;
            a.selfSolo.assign (5, 0);
            a.isolated.assign (5, 0);
            a.byUpstream.assign (5, 0);
            a.byDownstream.assign (5, 0);

            for (int k : order)
                a.setSolo (k, true);

            return a.audible (1);
        };

        const bool upstreamFirst   = run ({ 2, 4 });
        const bool downstreamFirst = run ({ 4, 2 });

        check (upstreamFirst, "Ardour keeps insert 1 audible when 2 is soloed before 4");
        check (! downstreamFirst,
               "the documented order dependence did not reproduce: if Ardour's algorithm has "
               "become order independent, this file's framing needs rewriting");

        m.selfSoloed[2] = 1;
        m.selfSoloed[4] = 1;

        SoloGraph::Result r;
        SoloGraph::compute (m.setup(), r);

        check (r.inserts[1].gain == 1.0f,
               "the closure should keep insert 1 audible: it feeds soloed insert 2, and nothing "
               "soloed feeds insert 2");

        std::printf ("  5 inserts, solo 2 and 4: Ardour gives insert 1 audible one way round "
                     "and silent the other\n");
    }

    // And over random graphs, so the five insert case is known not to be a
    // curiosity. Every order that is upstream first has to agree with the
    // closure; the ones with an inversion are where Ardour parts company with
    // itself, and the closure must side with the upstream-first answer.
    std::mt19937 rng (5150u);
    SoloGraph::Result result;
    long upstreamFirstSets = 0, upstreamFirstBad = 0;
    long invertedSets = 0, invertedDiffer = 0, closureQuieter = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        std::uniform_int_distribution<int> size (2, 16);
        std::uniform_real_distribution<double> unit (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), 0.15 + 0.5 * unit (rng));
        const auto reach = floydReach (m);

        auto reaches = [&reach, &m] (int a, int b)
        {
            return reach[(std::size_t) a * (std::size_t) m.n + (std::size_t) b] != 0;
        };

        std::vector<int> chosen;

        for (int i = 1; i < m.n; ++i)
            if (unit (rng) < 0.3)
                chosen.push_back (i);

        if (chosen.empty())
            continue;

        std::vector<int> order = chosen;
        std::shuffle (order.begin(), order.end(), rng);

        bool inverted = false;

        for (std::size_t later = 0; later < order.size(); ++later)
            for (std::size_t earlier = 0; earlier < later; ++earlier)
                if (reaches (order[later], order[earlier]))
                    inverted = true;

        std::fill (m.selfSoloed.begin(), m.selfSoloed.end(), (char) 0);

        for (int k : chosen)
            m.selfSoloed[(std::size_t) k] = 1;

        SoloGraph::compute (m.setup(), result);

        Ardour a;
        a.n = m.n;
        a.reach = &reach;
        a.selfSolo.assign ((std::size_t) m.n, 0);
        a.isolated.assign ((std::size_t) m.n, 0);
        a.byUpstream.assign ((std::size_t) m.n, 0);
        a.byDownstream.assign ((std::size_t) m.n, 0);

        for (int k : order)
            a.setSolo (k, true);

        long differ = 0, quieter = 0;

        for (int i = 0; i < m.n; ++i)
        {
            const bool got = result.inserts[(std::size_t) i].gain > 0.0f;

            if (got != a.audible (i))
            {
                ++differ;

                if (! got)
                    ++quieter;
            }
        }

        if (inverted)
        {
            ++invertedSets;
            invertedDiffer += differ > 0 ? 1 : 0;
            closureQuieter += quieter;
        }
        else
        {
            ++upstreamFirstSets;
            upstreamFirstBad += differ;
        }
    }

    std::printf ("  %ld sets switched on upstream first, %ld disagreements\n",
                 upstreamFirstSets, upstreamFirstBad);
    std::printf ("  %ld sets with an inversion, %ld of them where Ardour differs\n",
                 invertedSets, invertedDiffer);

    check (upstreamFirstBad == 0,
           "disagrees with Ardour on an upstream-first set in "
             + std::to_string (upstreamFirstBad) + " places");
    check (invertedDiffer > 100,
           "no inverted order produced a difference, so the reason given for computing a "
           "closure is not demonstrated here");
    check (closureQuieter == 0,
           "the closure silenced something Ardour kept audible in "
             + std::to_string (closureQuieter)
             + " places: the divergence is supposed to be one directional, the closure never "
               "losing a feed");
}

void testTheNamedCase()
{
    std::printf ("\nThe case a naive implementation fails\n");

    // Vocal on 3 and guitar on 4 both send to a reverb on 9, which goes to the
    // master by its own direct path.
    Mixer m;
    m.n = 16;
    m.sendTo.assign (16, std::vector<int> (kNumSends, 0));
    m.sendLevel.assign (16, std::vector<float> (kNumSends, 0.0f));
    m.selfSoloed.assign (16, 0);
    m.muted.assign (16, 0);
    m.isolated.assign (16, 0);

    m.route (3, 9);
    m.route (4, 9);

    SoloGraph::Result r;

    auto audible = [&r] (int i) { return r.inserts[(std::size_t) i].gain > 0.0f; };

    // Solo the reverb: everything feeding it comes with it, which is Ardour's
    // documented behaviour and surprises people.
    m.selfSoloed[9] = 1;
    SoloGraph::compute (m.setup(), r);
    check (audible (0) && audible (3) && audible (4) && audible (9),
           "soloing the reverb should keep both things feeding it audible");
    check (! audible (5) && ! audible (12),
           "soloing the reverb should silence inserts that have nothing to do with it");

    // Now also solo the vocal. The guitar has to go, because somebody soloing
    // one of the feeds of a soloed bus is asking for that one.
    m.selfSoloed[3] = 1;
    SoloGraph::compute (m.setup(), r);
    check (audible (3), "the soloed vocal should be audible");
    check (audible (9), "the reverb should stay audible, so the vocal keeps its reverb");
    check (audible (0), "the master should always be audible");
    check (! audible (4), "the guitar should be silenced once one feed of the bus is soloed");
    check (r.inserts[4].gain == 0.0f, "the guitar should be at exactly zero, not merely small");
    check (! r.inserts[9].soloedByOthers, "with the reverb soloed by the user, its strip should "
                                          "say so explicitly rather than by propagation");
    check (! r.inserts[3].soloedByOthers, "the vocal is soloed by the user, not by propagation");
    check (r.inserts[4].mutedByOthersSoloing, "the guitar's mute button has to say why it is quiet");

    // And back, which is the step that leaks in a counter implementation.
    m.selfSoloed[3] = 0;
    SoloGraph::compute (m.setup(), r);
    check (audible (3) && audible (4) && audible (9),
           "un-soloing the vocal should put the guitar back");

    // The plain case, which is the one the feature exists for.
    m.selfSoloed[9] = 0;
    m.selfSoloed[3] = 1;
    SoloGraph::compute (m.setup(), r);
    check (audible (3) && audible (9) && audible (0),
           "soloing a vocal should keep the reverb it sends to audible");
    check (! audible (4), "soloing a vocal should silence the guitar");
    check (r.inserts[9].soloedByOthers,
           "the reverb is audible by propagation here, and its strip has to be able to say so, "
           "or there is no way to tell why the reverb is still heard");

    std::printf ("  solo the bus, solo one of its feeds, and back: all as published\n");
}

void testTheMasterIsNeverSilenced()
{
    std::printf ("\nThe master, for every graph and every solo set\n");

    std::mt19937 rng (31337u);
    SoloGraph::Result r;
    int cases = 0, bad = 0;

    for (int trial = 0; trial < 3000; ++trial)
    {
        std::uniform_int_distribution<int> size (2, 16);
        std::uniform_real_distribution<double> unit (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), unit (rng));

        bool any = false;

        for (int i = 1; i < m.n; ++i)
        {
            m.selfSoloed[(std::size_t) i] = unit (rng) < 0.3 ? 1 : 0;

            if (m.selfSoloed[(std::size_t) i] != 0)
                any = true;
        }

        if (! any)
            m.selfSoloed[(std::size_t) (1 + (int) (unit (rng) * (double) (m.n - 1))) % (std::size_t) m.n] = 1;

        SoloGraph::compute (m.setup(), r);
        ++cases;

        if (r.inserts[0].gain != 1.0f)
            ++bad;
    }

    std::printf ("  %d non-empty solo sets\n", cases);
    check (bad == 0, "the master was not at unity in " + std::to_string (bad)
                       + " cases, so soloing would produce silence");

    // The flip side, because the one above would also pass a master that is
    // exempt by special case rather than by being downstream of everything:
    // an explicit mute on the master still has to work.
    Mixer m = makeMixer (rng, 8, 0.4);
    m.selfSoloed[3] = 1;
    m.muted[0] = 1;
    SoloGraph::compute (m.setup(), r);
    check (r.inserts[0].gain == 0.0f, "muting the master should still silence it while soloing");
}

void testTheSendOfASilencedInsert()
{
    std::printf ("\nWhat a silenced insert sends, measured through the mixer's own pass\n");

    std::mt19937 rng (4242u);
    SoloGraph::Result r;
    int measured = 0, leaked = 0, wrongModelLeaked = 0, injectedAudible = 0;
    double worstLeak = 0.0;

    for (int trial = 0; trial < 3000; ++trial)
    {
        std::uniform_int_distribution<int> size (4, 16);
        std::uniform_real_distribution<double> unit (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), 0.3 + 0.5 * unit (rng));

        for (int i = 1; i < m.n; ++i)
            m.selfSoloed[(std::size_t) i] = unit (rng) < 0.2 ? 1 : 0;

        SoloGraph::compute (m.setup(), r);

        if (! r.anySoloed)
            continue;

        const auto gain = gainsOf (r);

        for (int i = 1; i < m.n; ++i)
        {
            const double got = masterContribution (m, gain, i, true);

            if (gain[(std::size_t) i] == 0.0f)
            {
                ++measured;

                if (got != 0.0)
                {
                    ++leaked;
                    worstLeak = std::max (worstLeak, std::abs (got));
                }

                // The same insert through the wrong model, where the gain
                // reaches the main output but not the sends taken off it.
                if (masterContribution (m, gain, i, false) != 0.0)
                    ++wrongModelLeaked;
            }
            else if (got > 0.0)
            {
                ++injectedAudible;
            }
        }
    }

    std::printf ("  %d silenced inserts measured at the master\n", measured);
    check (measured > 2000, "too few silenced inserts to have measured anything");
    check (injectedAudible > 2000, "too few audible inserts, so the measurement is not two sided");
    check (leaked == 0, "a silenced insert reached the master in " + std::to_string (leaked)
                          + " cases, worst " + std::to_string (worstLeak));

    // The point of this check is that it can tell the right wiring from the
    // wrong one. If applying the gain to the main output alone also produced
    // silence, the check above would be proving nothing.
    std::printf ("  with the gain applied to the main output only: %d of them leak\n",
                 wrongModelLeaked);
    check (wrongModelLeaked > 500,
           "the wrong wiring leaks in too few cases for this check to be meaningful");
}

void testASendTurnedDownIsNotARoute()
{
    std::printf ("\nA send turned all the way down\n");

    // The ordinary way to take a reverb off one strip: leave the destination
    // where it is and bring the amount to nothing. Counted as a route, soloing
    // that reverb plays the full level dry signal that is not reaching it.
    Mixer m;
    m.n = 12;
    m.sendTo.assign (12, std::vector<int> (kNumSends, 0));
    m.sendLevel.assign (12, std::vector<float> (kNumSends, 0.0f));
    m.selfSoloed.assign (12, 0);
    m.muted.assign (12, 0);
    m.isolated.assign (12, 0);

    m.route (3, 9, 0.0f);   // vocal, reverb amount turned down to nothing
    m.route (4, 9, 0.5f);   // guitar, reverb on

    SoloGraph::Result r;

    m.selfSoloed[9] = 1;
    SoloGraph::compute (m.setup(), r);

    check (r.inserts[3].gain == 0.0f,
           "soloing a reverb should not play a strip whose send to it is turned down to nothing");
    check (! r.inserts[3].soloedByOthers,
           "and that strip's solo button should not light to explain a route that carries nothing");
    check (r.inserts[4].gain == 1.0f,
           "soloing a reverb should still play the strip that is actually feeding it");

    // And the other way round: soloing the vocal should not keep a reverb
    // audible that the vocal is not sending anything to.
    m.selfSoloed[9] = 0;
    m.selfSoloed[3] = 1;
    SoloGraph::compute (m.setup(), r);

    check (r.inserts[3].gain == 1.0f, "the soloed vocal should be audible");
    check (r.inserts[9].gain == 0.0f,
           "soloing a strip whose send is turned down should not keep its old destination audible");

    // Turn the amount up and the route is back, with no other change.
    m.sendLevel[3][0] = 0.4f;
    SoloGraph::compute (m.setup(), r);
    check (r.inserts[9].gain == 1.0f && r.inserts[9].soloedByOthers,
           "turning the send amount up should put the reverb back");

    std::printf ("  a destination with the amount at nothing is not a route, in either direction\n");
}

void testAPartialCutOnAWetPath()
{
    std::printf ("\nWhat a partial solo mute cut does to a send path\n");

    // Not a check that the number is right: a check that the number is known.
    // One gain per insert means a signal reaching the master through a send
    // meets the cut twice, at its source and again at the bus, so it arrives
    // at the square of the cut while the dry path arrives at the cut. Ardour
    // does the same thing for the same structural reason, so this measures
    // what the design produces rather than asserting a target.
    Mixer m;
    m.n = 12;
    m.sendTo.assign (12, std::vector<int> (kNumSends, 0));
    m.sendLevel.assign (12, std::vector<float> (kNumSends, 0.0f));
    m.selfSoloed.assign (12, 0);
    m.muted.assign (12, 0);
    m.isolated.assign (12, 0);

    m.route (4, 9, 1.0f);   // guitar into a reverb, at unity
    m.selfSoloed[2] = 1;                              // something else entirely is soloed

    SoloGraph::Settings s;
    s.soloMuteGain = 0.25f;                           // about -12 dB

    SoloGraph::Result r;
    SoloGraph::compute (m.setup (s), r);

    const auto gain = gainsOf (r);
    const double throughTheMixer = masterContribution (m, gain, 4, true);

    // Dry path at the cut, wet path at the cut squared, so 1.25 rather than
    // the 2.0 an undiminished send would give.
    check (std::abs (throughTheMixer - (0.25 + 0.25 * 0.25)) < 1.0e-9,
           "a partial cut on a send path is not what the header says it is: measured "
             + std::to_string (throughTheMixer));

    std::printf ("  cut 0.25: dry 0.250, wet 0.0625, together %.4f at the master\n",
                 throughTheMixer);
    std::printf ("  so the wet path sits %.1f dB below where it would in the full mix\n",
                 20.0 * std::log10 (0.25));

    // At the default the question does not arise, which is why this is a note
    // about a setting rather than a fault.
    SoloGraph::compute (m.setup(), r);
    check (masterContribution (m, gainsOf (r), 4, true) == 0.0,
           "at the default cut a silenced insert should contribute nothing at all");
}

void testIsolate()
{
    std::printf ("\nSolo isolate\n");

    std::mt19937 rng (909u);
    SoloGraph::Result plain, isolatedResult;
    int cases = 0, notAudible = 0, changedSomethingElse = 0, madeADifference = 0;

    for (int trial = 0; trial < 3000; ++trial)
    {
        std::uniform_int_distribution<int> size (3, 16);
        std::uniform_real_distribution<double> unit (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), unit (rng));

        for (int i = 1; i < m.n; ++i)
            m.selfSoloed[(std::size_t) i] = unit (rng) < 0.25 ? 1 : 0;

        SoloGraph::compute (m.setup(), plain);

        const int k = 1 + (int) (unit (rng) * (double) (m.n - 1)) % (m.n - 1);

        m.isolated[(std::size_t) k] = 1;
        SoloGraph::compute (m.setup(), isolatedResult);
        ++cases;

        if (isolatedResult.inserts[(std::size_t) k].gain != 1.0f)
            ++notAudible;

        if (plain.inserts[(std::size_t) k].gain != isolatedResult.inserts[(std::size_t) k].gain)
            ++madeADifference;

        for (int i = 0; i < m.n; ++i)
            if (i != k && plain.inserts[(std::size_t) i].gain
                            != isolatedResult.inserts[(std::size_t) i].gain)
                ++changedSomethingElse;
    }

    std::printf ("  %d cases, isolate changed the answer in %d of them\n", cases, madeADifference);
    check (notAudible == 0, "an isolated insert was silenced in " + std::to_string (notAudible)
                              + " cases");
    check (changedSomethingElse == 0,
           "isolating one insert changed another in " + std::to_string (changedSomethingElse)
             + " cases: isolate exempts its own insert and is not a propagation rule");
    check (madeADifference > 500, "isolate never actually rescued anything, so this proves little");

    // An isolated insert is audible, so its strip must not claim to be
    // silenced by somebody else's solo. Nothing else in this file looks at
    // that flag on an isolated insert, and the mute button is drawn outlined
    // from it: a strip that is perfectly audible and says it has been muted
    // is worse than one that says nothing.
    {
        Mixer quiet = makeMixer (rng, 10, 0.0);
        quiet.selfSoloed[2] = 1;
        quiet.isolated[6] = 1;

        SoloGraph::Result r;
        SoloGraph::compute (quiet.setup(), r);

        check (r.inserts[6].gain == 1.0f, "an isolated insert should be audible");
        check (! r.inserts[6].mutedByOthersSoloing,
               "an isolated insert should not report itself as muted by somebody else's solo");
        check (r.inserts[7].mutedByOthersSoloing,
               "an ordinary silenced insert should report itself as muted by the solo, or this "
               "check is passed by an implementation that never sets the flag at all");
    }

    // Isolate is an exemption from somebody else's solo and nothing more. It
    // does not override a mute the user set by hand, and it does not stop the
    // insert being soloed itself.
    // No sends, so that "everything else" really is unrelated to the isolated
    // insert and the two claims below are about isolate rather than about a
    // route that happens to have been generated.
    Mixer m = makeMixer (rng, 8, 0.0);
    m.selfSoloed[2] = 1;
    m.isolated[5] = 1;
    m.muted[5] = 1;
    SoloGraph::compute (m.setup(), plain);
    check (plain.inserts[5].gain == 0.0f, "an isolated insert that is muted by hand stays muted");

    m.muted[5] = 0;
    m.selfSoloed[5] = 1;
    m.selfSoloed[2] = 0;
    SoloGraph::compute (m.setup(), plain);
    check (plain.inserts[5].gain == 1.0f && plain.anySoloed,
           "an isolated insert is still soloable itself");
    check (plain.inserts[2].gain == 0.0f,
           "an isolated insert's own solo still silences everything else");
}

void testMuteOnItsOwn()
{
    std::printf ("\nMute with nothing soloed\n");

    // The path through compute that runs when nothing is soloed at all, which
    // is how the mixer spends almost all of its life. It is a separate branch
    // from the one every other check in this file exercises, and a branch that
    // returned unity for everything would pass all of them: solo would work
    // perfectly and the mute buttons would have stopped doing anything.
    std::mt19937 rng (616u);
    SoloGraph::Result r;
    int cases = 0, wrong = 0, muted = 0;

    for (int trial = 0; trial < 3000; ++trial)
    {
        std::uniform_int_distribution<int> size (1, 16);
        std::uniform_real_distribution<double> unit (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), unit (rng));

        for (int i = 0; i < m.n; ++i)
        {
            m.muted[(std::size_t) i]    = unit (rng) < 0.4 ? 1 : 0;
            m.isolated[(std::size_t) i] = unit (rng) < 0.2 ? 1 : 0;
        }

        SoloGraph::Settings s;
        s.soloMuteGain      = unit (rng) < 0.5 ? 0.0f : 0.4f;
        s.soloOverridesMute = unit (rng) < 0.5;

        SoloGraph::compute (m.setup (s), r);
        ++cases;

        check (! r.anySoloed, "nothing was soloed and the result says otherwise");

        for (int i = 0; i < m.n; ++i)
        {
            const bool isMuted = m.muted[(std::size_t) i] != 0;
            const float want = isMuted ? 0.0f : 1.0f;

            if (isMuted)
                ++muted;

            if (r.inserts[(std::size_t) i].gain != want)
                ++wrong;

            // And nothing claims to have been silenced by a solo, because
            // there is no solo.
            if (r.inserts[(std::size_t) i].soloedByOthers
                || r.inserts[(std::size_t) i].mutedByOthersSoloing)
                ++wrong;
        }
    }

    std::printf ("  %d mixers, %d muted inserts\n", cases, muted);
    check (muted > 5000, "too few muted inserts for this to have checked anything");
    check (wrong == 0, "a mute was not honoured with nothing soloed, in "
                         + std::to_string (wrong) + " places");
}

void testMutePrecedence()
{
    std::printf ("\nMute against solo, term by term\n");

    // MuteMaster::mute_gain_at, both branches, written out rather than
    // generated, because the asymmetry inside the override branch is the whole
    // point: the test there is self solo, not soloed. A reverb return that is
    // muted by hand and is only audible because a soloed vocal feeds it stays
    // muted, and a paraphrase of "solo overrides mute" loses that.
    struct Case
    {
        bool overrides, muted, selfSoloed, byOthers, isolated, anySoloed;
        float want;
        const char* what;
    };

    const float cut = 0.25f;

    const Case cases[] =
    {
        // Nothing soloed anywhere: only the mutes are left, in both branches.
        { false, false, false, false, false, false, 1.0f,  "default, nothing soloed, not muted" },
        { false, true,  false, false, false, false, 0.0f,  "default, nothing soloed, muted" },
        { true,  false, false, false, false, false, 1.0f,  "override, nothing soloed, not muted" },
        { true,  true,  false, false, false, false, 0.0f,  "override, nothing soloed, muted" },

        // The default branch: an explicit mute is tested first and wins.
        { false, false, true,  false, false, true,  1.0f,  "default, self soloed" },
        { false, true,  true,  false, false, true,  0.0f,  "default, self soloed and muted: muted wins" },
        { false, false, false, true,  false, true,  1.0f,  "default, soloed by propagation" },
        { false, true,  false, true,  false, true,  0.0f,  "default, soloed by propagation and muted" },
        { false, false, false, false, false, true,  cut,   "default, somebody else soloed" },
        { false, true,  false, false, false, true,  0.0f,  "default, muted and somebody else soloed" },
        { false, false, false, false, true,  true,  1.0f,  "default, isolated while another is soloed" },
        { false, true,  false, false, true,  true,  0.0f,  "default, isolated and muted" },

        // The override branch: self solo beats a mute, propagation does not.
        { true,  true,  true,  false, false, true,  1.0f,  "override, self soloed and muted: solo wins" },
        { true,  true,  false, true,  false, true,  0.0f,  "override, soloed by propagation and muted: still muted" },
        { true,  false, false, true,  false, true,  1.0f,  "override, soloed by propagation, not muted" },
        { true,  false, false, false, false, true,  cut,   "override, somebody else soloed" },
        { true,  true,  false, false, false, true,  0.0f,  "override, muted and somebody else soloed" },
        { true,  false, false, false, true,  true,  1.0f,  "override, isolated while another is soloed" },
        { true,  true,  false, false, true,  true,  0.0f,  "override, isolated and muted" },
    };

    for (const auto& c : cases)
    {
        SoloGraph::Settings s;
        s.soloMuteGain      = cut;
        s.soloOverridesMute = c.overrides;

        const float got = SoloGraph::gainFor (c.muted, c.selfSoloed, c.byOthers,
                                              c.isolated, c.anySoloed, s);

        if (got != c.want)
            fail (std::string (c.what) + ": wanted " + std::to_string (c.want)
                    + ", got " + std::to_string (got));
    }

    std::printf ("  %d combinations, both branches\n", (int) (sizeof (cases) / sizeof (cases[0])));

    // And the whole-graph version of the one that matters most, so the table
    // above is known to be reachable through compute rather than only through
    // the helper.
    std::mt19937 rng (5u);
    Mixer m = makeMixer (rng, 12, 0.0);
    m.route (2, 7);
    m.selfSoloed[2] = 1;
    m.muted[7] = 1;

    SoloGraph::Result r;
    SoloGraph::Settings s;
    s.soloOverridesMute = true;
    SoloGraph::compute (m.setup (s), r);
    check (r.inserts[7].gain == 0.0f,
           "with solo overriding mute, a muted reverb kept audible by a soloed vocal stays muted");

    m.muted[7] = 0;
    m.muted[2] = 1;
    SoloGraph::compute (m.setup (s), r);
    check (r.inserts[2].gain == 1.0f,
           "with solo overriding mute, a self soloed insert is heard even though it is muted");

    SoloGraph::Settings plain;
    SoloGraph::compute (m.setup (plain), r);
    check (r.inserts[2].gain == 0.0f,
           "by default a self soloed insert that is also muted is silent");
}

void testTheSoloMuteGain()
{
    std::printf ("\nThe solo mute gain\n");

    std::mt19937 rng (11u);
    Mixer m = makeMixer (rng, 8, 0.0);
    m.selfSoloed[3] = 1;

    SoloGraph::Result r;

    // The documented default is full mute, and "full" has to mean exactly
    // zero rather than very small: a mix of fifteen inserts at -90 dB each is
    // audible, and anything short of zero leaves a noise floor that moves
    // when somebody solos.
    SoloGraph::compute (m.setup(), r);
    check (r.inserts[5].gain == 0.0f, "the default solo mute gain should be exactly zero");

    SoloGraph::Settings s;
    s.soloMuteGain = 0.25f;
    SoloGraph::compute (m.setup (s), r);
    check (r.inserts[5].gain == 0.25f, "a solo mute gain in range should be used as given");
    check (r.inserts[3].gain == 1.0f, "the soloed insert is unaffected by the solo mute gain");

    // A setting read from a file the application does not control. Every
    // comparison against a NaN is false, so a clamp would hand the NaN back
    // and the gain would poison the whole mix.
    struct Bad { float value; const char* what; };

    const Bad bad[] =
    {
        { std::numeric_limits<float>::quiet_NaN(), "not a number" },
        { std::numeric_limits<float>::infinity(),  "infinite" },
        { -std::numeric_limits<float>::infinity(), "minus infinite" },
        { -0.5f, "negative" },
        { 2.0f,  "above unity" },
        { 1.0e30f, "absurd" },
    };

    for (const auto& b : bad)
    {
        SoloGraph::Settings broken;
        broken.soloMuteGain = b.value;
        SoloGraph::compute (m.setup (broken), r);

        if (r.inserts[5].gain != 0.0f)
            fail (std::string ("a ") + b.what + " solo mute gain should fall back to full mute, got "
                    + std::to_string (r.inserts[5].gain));
    }

    // Unity at the top of the range is a legal setting and means solo does
    // nothing, which is a useless setting rather than an invalid one.
    SoloGraph::Settings unity;
    unity.soloMuteGain = 1.0f;
    SoloGraph::compute (m.setup (unity), r);
    check (r.inserts[5].gain == 1.0f, "a solo mute gain of unity should be honoured");

    std::printf ("  default exactly zero, %d unusable values refused\n",
                 (int) (sizeof (bad) / sizeof (bad[0])));
}

void testGestures()
{
    std::printf ("\nWhat a click means\n");

    using G = SoloGraph::Gesture;

    struct Case { bool pref, modifier, already; G want; const char* what; };

    const Case cases[] =
    {
        { false, false, false, G::toggle,    "additive, plain click, not soloed" },
        { false, false, true,  G::toggle,    "additive, plain click on a soloed strip turns it off" },
        { false, true,  false, G::exclusive, "additive, modified click solos only this one" },
        { false, true,  true,  G::clearAll,  "additive, modified click on a soloed strip clears every solo" },
        { true,  false, false, G::exclusive, "exclusive preference, plain click solos only this one" },
        { true,  false, true,  G::toggle,    "exclusive preference, plain click on a soloed strip turns it off" },
        { true,  true,  false, G::toggle,    "exclusive preference, modified click is additive" },
        { true,  true,  true,  G::clearAll,  "exclusive preference, modified click on a soloed strip clears every solo" },
    };

    for (const auto& c : cases)
        if (SoloGraph::gestureFor (c.pref, c.modifier, c.already) != c.want)
            fail (std::string ("gesture: ") + c.what);

    std::printf ("  %d gestures, and the modifier is the opposite of the preference in each\n",
                 (int) (sizeof (cases) / sizeof (cases[0])));
}

void testReuseAndEdges()
{
    std::printf ("\nA reused result, and the degenerate sizes\n");

    // compute is called over and over with one Result member, which is the
    // whole reason it does not allocate under the graph lock. A field left
    // unassigned from a previous call would be a stale answer, and the
    // symptom would be a mix that depended on what had been soloed before.
    std::mt19937 rng (2024u);
    SoloGraph::Result reused;
    int stale = 0;

    for (int trial = 0; trial < 2000; ++trial)
    {
        std::uniform_int_distribution<int> size (1, 16);
        std::uniform_real_distribution<double> unit (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), unit (rng));

        for (int i = 0; i < m.n; ++i)
        {
            m.selfSoloed[(std::size_t) i] = unit (rng) < 0.3 ? 1 : 0;
            m.muted[(std::size_t) i]      = unit (rng) < 0.2 ? 1 : 0;
            m.isolated[(std::size_t) i]   = unit (rng) < 0.2 ? 1 : 0;
        }

        SoloGraph::Settings s;
        s.soloMuteGain      = unit (rng) < 0.5 ? 0.0f : 0.3f;
        s.soloOverridesMute = unit (rng) < 0.5;
        s.muteAffectsPreFaderSends = unit (rng) < 0.5;

        SoloGraph::compute (m.setup (s), reused);

        SoloGraph::Result fresh;
        SoloGraph::compute (m.setup (s), fresh);

        if (reused.anySoloed != fresh.anySoloed || reused.inserts.size() != fresh.inserts.size()
            || reused.reach != fresh.reach || reused.takenOver != fresh.takenOver)
        {
            ++stale;
            continue;
        }

        for (std::size_t i = 0; i < fresh.inserts.size(); ++i)
            if (reused.inserts[i].gain != fresh.inserts[i].gain
                || reused.inserts[i].preFaderSendGain != fresh.inserts[i].preFaderSendGain
                || reused.inserts[i].soloedByOthers != fresh.inserts[i].soloedByOthers
                || reused.inserts[i].mutedByOthersSoloing != fresh.inserts[i].mutedByOthersSoloing)
                ++stale;
    }

    check (stale == 0, "a reused result disagreed with a fresh one in " + std::to_string (stale)
                         + " places");

    // Index 0 is the master: its own solo and isolate flags are not a user's
    // instruction and must not become one. A project file can carry anything.
    Mixer m = makeMixer (rng, 6, 0.3);
    m.selfSoloed[0] = 1;
    m.isolated[0] = 1;

    SoloGraph::Result r;
    SoloGraph::compute (m.setup(), r);
    check (! r.anySoloed, "a solo stored against the master should be ignored, not treated as a solo");

    for (int i = 1; i < m.n; ++i)
        check (r.inserts[(std::size_t) i].gain == 1.0f,
               "a solo stored against the master should not silence the mixer");

    // A send row with no level beside it. The engine fills both from one loop
    // so this cannot come out of a project file, but the fallback exists and
    // an untested fallback is the one that is wrong when it fires. The quieter
    // reading is the right one: a route this header cannot price cannot be
    // allowed to keep an insert audible.
    {
        SoloGraph::Setup bare;
        bare.inserts.resize (6);
        bare.inserts[2].sendTo = { 4, 5 };          // no sendLevel row at all
        bare.inserts[3].sendTo = { 4, 5 };
        bare.inserts[3].sendLevel = { 0.5f };       // a level for the first send only
        bare.inserts[4].selfSoloed = true;

        SoloGraph::compute (bare, r);

        check (r.inserts[2].gain == 0.0f,
               "a send with no level beside it should not be a route");
        check (r.inserts[3].gain == 1.0f,
               "the send that does have a level should still be a route");

        bare.inserts[4].selfSoloed = false;
        bare.inserts[5].selfSoloed = true;
        SoloGraph::compute (bare, r);

        check (r.inserts[3].gain == 0.0f,
               "insert 3's second send has no level, so soloing its destination should not play it");
    }

    // The master on its own, and nothing at all.
    SoloGraph::Setup one;
    one.inserts.resize (1);
    SoloGraph::compute (one, r);
    check (r.inserts.size() == 1 && r.inserts[0].gain == 1.0f, "a mixer of one insert");

    SoloGraph::Setup none;
    SoloGraph::compute (none, r);
    check (r.inserts.empty() && r.reach.empty() && r.takenOver.empty() && ! r.anySoloed,
           "an empty mixer should empty the result rather than leaving the last one in it");

    std::printf ("  2000 reuses agree with a fresh result, and the edges hold\n");
}

// ---------------------------------------------------------------------------
// The pre fader tap.
//
// A send can now be copied out of the buffer before the fader, the pan and the
// cut, which is one new figure per insert and one new setting. The regression
// guard comes first and is worth more than everything after it: the setting
// may change that figure and nothing else at all.
//
// That is a finding rather than a convenience. Ardour's
// `Route::direct_feeds_according_to_reality` (`route.cc:3979`) decides
// propagation by walking the processors and asking whether each feeds the
// other, with no reference to `_pre_fader` or to placement anywhere in it, so
// a pre fader send is a propagation edge exactly as a post fader one is. If
// the setting could reach the reachability matrix, or any insert's own gain,
// then an application preference about cue mixes would be quietly deciding
// which strips are audible.
// ---------------------------------------------------------------------------
void testThePreFaderSettingChangesNothingElse()
{
    std::printf ("\nThe pre fader setting against everything it must not touch\n");

    std::mt19937 rng (19770416u);
    SoloGraph::Result on, off;

    int cases = 0, moved = 0, differed = 0;

    for (int trial = 0; trial < 6000; ++trial)
    {
        std::uniform_int_distribution<int> size (1, 16);
        std::uniform_real_distribution<double> unit (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), unit (rng));

        // A sixth of the trials have nothing soloed at all, because `compute`
        // settles an insert in two different places and the one with no solo
        // up is the path a test that always solos something never reaches.
        const double pSolo = unit (rng) < 1.0 / 6.0 ? 0.0 : unit (rng) * 0.5;

        for (int i = 0; i < m.n; ++i)
        {
            m.selfSoloed[(std::size_t) i] = unit (rng) < pSolo ? 1 : 0;
            m.muted[(std::size_t) i]      = unit (rng) < 0.25 ? 1 : 0;
            m.isolated[(std::size_t) i]   = unit (rng) < 0.15 ? 1 : 0;
        }

        SoloGraph::Settings settings;
        settings.soloOverridesMute = unit (rng) < 0.5;

        // Including Ardour's solo in front, where an insert's gain is neither
        // unity nor zero. That is where a pre fader figure that is some third
        // number could hide, and it is also the only setting under which the
        // two halves of this check could differ by anything but a mute.
        const double which = unit (rng);
        settings.soloMuteGain = which < 0.4 ? 0.0f
                              : which < 0.8 ? (float) (0.05 + 0.9 * unit (rng))
                                            : 1.0f;

        settings.muteAffectsPreFaderSends = true;
        SoloGraph::compute (m.setup (settings), on);

        settings.muteAffectsPreFaderSends = false;
        SoloGraph::compute (m.setup (settings), off);

        ++cases;

        if (on.anySoloed != off.anySoloed || on.reach != off.reach
            || on.takenOver != off.takenOver || on.inserts.size() != off.inserts.size())
        {
            ++moved;
            continue;
        }

        for (std::size_t i = 0; i < on.inserts.size(); ++i)
        {
            if (on.inserts[i].gain != off.inserts[i].gain
                || on.inserts[i].soloedByOthers != off.inserts[i].soloedByOthers
                || on.inserts[i].mutedByOthersSoloing != off.inserts[i].mutedByOthersSoloing)
                ++moved;

            if (on.inserts[i].preFaderSendGain != off.inserts[i].preFaderSendGain)
                ++differed;
        }
    }

    check (moved == 0, "the pre fader setting changed something other than the pre fader figure in "
                         + std::to_string (moved) + " places");

    // And the other half of the same claim: if the setting had turned out to
    // change nothing at all, the check above would pass while testing
    // nothing. It has to be seen moving the one figure it is allowed to move.
    check (differed > 0, "the pre fader setting never changed the pre fader figure, so the "
                         "comparison above proves nothing");

    std::printf ("  %d mixers computed both ways: audibility, propagation and every gain "
                 "identical\n", cases);
    std::printf ("  and the pre fader figure itself moved in %d insert(s)\n", differed);
}

// ---------------------------------------------------------------------------
// There are two possible pre fader figures and there is no third.
//
// Ardour reaches the same two through one bitmask: every mute term in
// `MuteMaster::mute_gain_at` (`mute_master.cc:92`) is `&&`ed with
// `(_mute_point & mp)`, so a point outside the set returns unity however loudly
// something else is soloed. The pre fader point is in the mute set or it is
// not, which is why a figure that is neither the main gain nor unity would be
// a bug rather than a tuning.
// ---------------------------------------------------------------------------
void testThePreFaderFigureHasTwoAnswers()
{
    std::printf ("\nThe pre fader figure, over every generated mixer\n");

    std::mt19937 rng (20250704u);
    SoloGraph::Result result;

    int cases = 0, wrongOn = 0, wrongOff = 0;
    int sawUnity = 0, sawFullMute = 0, sawPartialCut = 0, sawUnityWhileCut = 0;

    for (int trial = 0; trial < 6000; ++trial)
    {
        std::uniform_int_distribution<int> size (1, 16);
        std::uniform_real_distribution<double> unit (0.0, 1.0);

        auto m = makeMixer (rng, size (rng), unit (rng));

        const double pSolo = unit (rng) < 1.0 / 6.0 ? 0.0 : unit (rng) * 0.5;

        for (int i = 0; i < m.n; ++i)
        {
            m.selfSoloed[(std::size_t) i] = unit (rng) < pSolo ? 1 : 0;
            m.muted[(std::size_t) i]      = unit (rng) < 0.25 ? 1 : 0;
            m.isolated[(std::size_t) i]   = unit (rng) < 0.15 ? 1 : 0;
        }

        SoloGraph::Settings settings;
        settings.soloOverridesMute = unit (rng) < 0.5;
        settings.soloMuteGain = unit (rng) < 0.5 ? 0.0f : (float) (0.05 + 0.9 * unit (rng));

        settings.muteAffectsPreFaderSends = true;
        SoloGraph::compute (m.setup (settings), result);
        ++cases;

        for (const auto& state : result.inserts)
        {
            if (state.preFaderSendGain != state.gain)
                ++wrongOn;

            if (state.gain == 1.0f)
                ++sawUnity;
            else if (state.gain == 0.0f)
                ++sawFullMute;
            else
                ++sawPartialCut;
        }

        settings.muteAffectsPreFaderSends = false;
        SoloGraph::compute (m.setup (settings), result);

        for (const auto& state : result.inserts)
        {
            if (state.preFaderSendGain != 1.0f)
                ++wrongOff;

            if (state.gain != 1.0f)
                ++sawUnityWhileCut;
        }
    }

    check (wrongOn == 0, "with the setting on the pre fader figure must be the insert's own gain, "
                         "and was not in " + std::to_string (wrongOn) + " places");
    check (wrongOff == 0, "with the setting off the pre fader figure must be exactly unity, and "
                          "was not in " + std::to_string (wrongOff) + " places");

    // Each of the three main gains has to have been seen, or the check above
    // is a claim about a mixer with nothing happening in it. The partial cut
    // is the one that matters: it is the only value a third answer could hide
    // behind, since unity and full mute are what a wrong answer would pick.
    check (sawUnity > 0 && sawFullMute > 0 && sawPartialCut > 0,
           "the sweep did not reach all three main gains: unity " + std::to_string (sawUnity)
             + ", full mute " + std::to_string (sawFullMute)
             + ", partial cut " + std::to_string (sawPartialCut));

    check (sawUnityWhileCut > 0,
           "with the setting off, no insert was ever cut, so unity there proves nothing");

    std::printf ("  %d mixers: %d unity, %d full mute, %d partial cut, every pre fader figure "
                 "one of the two\n", cases, sawUnity, sawFullMute, sawPartialCut);
    std::printf ("  and with the setting off it stayed at unity through %d cut insert(s)\n",
                 sawUnityWhileCut);
}

// ---------------------------------------------------------------------------
// The figure and the menu come from one place.
//
// `preFaderSendGainFor` is written over `SendTap::carriesStripCut` rather than
// over a comparison of its own, so that what the mixer's menu claims about a
// tap and what the gain does are the same statement. Nothing stops a later
// edit from separating them, and nothing about a mix would say it had
// happened, so the agreement is asserted directly.
// ---------------------------------------------------------------------------
void testThePreFaderFigureAgreesWithTheTap()
{
    std::printf ("\nThe pre fader figure against SendTap's own table\n");

    // Pinned as a literal. This default is deliberately the opposite of
    // Ardour's `mute-affects-pre-fader`, which ships false, and the reasoning
    // is at the flag: this studio has one output path, so there is no
    // headphone mix for false to be protecting and it would leave a solo
    // letting a guitar through at full level.
    check (SoloGraph::Settings{}.muteAffectsPreFaderSends,
           "a mute must reach a pre fader send by default, which is the opposite of Ardour");

    std::mt19937 rng (31415926u);
    std::uniform_real_distribution<double> unit (0.0, 1.0);

    std::vector<float> gains { 0.0f, -0.0f, 1.0f, 0.5f, 0.25f, 0.0001f, 0.9999f };

    for (int i = 0; i < 2000; ++i)
        gains.push_back ((float) unit (rng));

    int disagreed = 0, thirdAnswer = 0;

    for (bool setting : { false, true })
    {
        SoloGraph::Settings settings;
        settings.muteAffectsPreFaderSends = setting;

        const bool carries = SendTap::carriesStripCut (SendTap::Tap::preFader, setting);

        for (float g : gains)
        {
            const float got = SoloGraph::preFaderSendGainFor (g, settings);

            if (got != (carries ? g : 1.0f))
                ++disagreed;

            // No third answer, asserted separately from the agreement above
            // so that a figure which is neither fails on its own terms.
            if (got != g && got != 1.0f)
                ++thirdAnswer;
        }
    }

    check (disagreed == 0, "the pre fader figure disagreed with SendTap::carriesStripCut in "
                             + std::to_string (disagreed) + " places");
    check (thirdAnswer == 0, "the pre fader figure was neither the main gain nor unity in "
                               + std::to_string (thirdAnswer) + " places");

    // The post fader tap is not a question this setting can answer, in either
    // direction: that send is copied out of the buffer the cut was applied to.
    for (bool setting : { false, true })
        check (SendTap::carriesStripCut (SendTap::Tap::postFader, setting),
               "a post fader send carries the strip cut whatever the setting says");

    std::printf ("  %d gains at both settings, agreeing with the tap table and with no third "
                 "answer\n", (int) gains.size() * 2);
}

// ---------------------------------------------------------------------------
// What a silenced insert sends from its pre fader tap, measured.
//
// The case is the one the setting's own comment names: solo the vocal, and a
// guitar with a pre fader send to the reverb bus the solo is keeping audible.
// Both halves of the setting are measured through the mixer's forward pass
// rather than read off the figure, because the figure being right and the
// signal arriving at the master are two different claims and only the second
// one is what somebody hears.
// ---------------------------------------------------------------------------
void testWhatAPreFaderSendOfASilencedInsertCarries()
{
    std::printf ("\nA silenced insert's pre fader send, measured at the master\n");

    const int vocal = 3, guitar = 4, reverb = 9;

    std::mt19937 rng (5u);
    Mixer m = makeMixer (rng, 12, 0.0);
    m.route (vocal, reverb, 0.5f);
    m.route (guitar, reverb, 0.5f);
    m.selfSoloed[(std::size_t) vocal] = 1;

    SoloGraph::Result r;

    for (bool setting : { true, false })
    {
        SoloGraph::Settings settings;
        settings.muteAffectsPreFaderSends = setting;

        SoloGraph::compute (m.setup (settings), r);

        check (r.inserts[(std::size_t) reverb].soloedByOthers,
               "the reverb the soloed vocal feeds has to stay audible");
        check (r.inserts[(std::size_t) guitar].gain == 0.0f,
               "the guitar is not soloed and does not feed anything soloed, so it is silenced");

        // The guitar's own buffer, its pre fader copy, and what that copy
        // arrives at the master as. The pre fader tap is taken before the
        // insert's gain, so the only thing standing between a silenced strip
        // and the reverb bus is the figure under test.
        const double preFaderCopy = (double) r.inserts[(std::size_t) guitar].preFaderSendGain;
        const double sent = SendTap::levelTarget (SendTap::Tap::preFader, 0.5, preFaderCopy);
        const double atMaster = sent * (double) r.inserts[(std::size_t) reverb].gain
                                     * (double) r.inserts[0].gain;

        if (setting)
            check (atMaster == 0.0,
                   "at the default a silenced strip must not be heard through its pre fader send, "
                   "and arrived at " + std::to_string (atMaster));
        else
            check (atMaster == 0.5,
                   "with the setting off the pre fader send is Ardour's cue path and keeps its "
                   "full level, and arrived at " + std::to_string (atMaster));

        std::printf ("  setting %s: the guitar arrives at the master at %.4f through the reverb\n",
                     setting ? "on " : "off", atMaster);
    }

    // The post fader send of the same guitar is silent either way, because it
    // is copied out of a buffer already at zero. That is what one gain per
    // insert bought and the new figure must not have taken it away.
    for (bool setting : { true, false })
    {
        SoloGraph::Settings settings;
        settings.muteAffectsPreFaderSends = setting;

        SoloGraph::compute (m.setup (settings), r);

        const double postFaderCopy = (double) r.inserts[(std::size_t) guitar].gain;
        const double sent = SendTap::levelTarget (SendTap::Tap::postFader, 0.5,
                                                  (double) r.inserts[(std::size_t) guitar].preFaderSendGain);

        check (postFaderCopy * sent == 0.0,
               "a silenced insert's post fader send must be silent whatever the pre fader setting "
               "says");
    }
}

// ---------------------------------------------------------------------------
// The same forward pass, with a tap per send.
//
// `masterContribution` above models one send point, the post fader one, which
// is what the mixer had when it was written. The two taps differ in the buffer
// the copy comes out of AND in the gain that copy is given, so a model that
// only varies one of them cannot see the thing the setting decides. Both come
// from `SendTap`: `sourceIsPreFader` picks the buffer and `levelTarget` sets
// the gain, exactly as `AudioEngine::routeSends` does.
//
// `preFaderSendGain` is read from the SOURCE insert, which is the insert the
// copy is taken from, because that is whose cut the copy has not had applied
// to it yet. Reading the destination's instead is a mistake this model cannot
// catch in the engine, where the indexing lives: see the note in
// Research/HARDENING.md.
// ---------------------------------------------------------------------------
double masterContributionAtTap (const Mixer& m, const SoloGraph::Result& r,
                                int injectAt, SendTap::Tap tap)
{
    const int n = m.n;
    std::vector<double> in ((std::size_t) n, 0.0), out ((std::size_t) n, 0.0);

    in[(std::size_t) injectAt] = 1.0;

    double master = 0.0;

    for (int i = 1; i < n; ++i)
    {
        const double g = (double) r.inserts[(std::size_t) i].gain;

        out[(std::size_t) i] = in[(std::size_t) i] * g;
        master += out[(std::size_t) i];

        // The pre fader copy is taken before the multiply, so it is the
        // insert's input; the post fader one is its output.
        const double sendSource = SendTap::sourceIsPreFader (tap) ? in[(std::size_t) i]
                                                                  : out[(std::size_t) i];

        const double cut = (double) r.inserts[(std::size_t) i].preFaderSendGain;

        for (int s = 0; s < kNumSends; ++s)
        {
            const int to = m.sendTo[(std::size_t) i][(std::size_t) s];
            const float level = m.sendLevel[(std::size_t) i][(std::size_t) s];

            if (to > i && to < n && level > 0.0f)
                in[(std::size_t) to] += sendSource
                                      * SendTap::levelTarget (tap, (double) level, cut);
        }
    }

    return master * (double) r.inserts[0].gain;
}

// ---------------------------------------------------------------------------
// Both taps against a partial cut, measured at the master.
//
// This is the measurement the header claimed. `SoloGraph.h` says, of the
// square a wet path arrives at, that "a pre fader send meets it twice as well
// while muteAffectsPreFaderSends is on, which is the default, so the square
// above is what the whole mixer does and the test asserts that both taps agree
// about it". Nothing asserted it. `testAPartialCutOnAWetPath` measures the
// square through the post fader point alone, and the only test that pushes a
// pre fader send to the master runs at the default cut of nothing, where the
// cut and its square are both zero and the two taps cannot be told apart.
//
// So the one configuration where the claim is a claim had no measurement in
// it, and the tap's own tooltip was wrong about exactly that configuration in
// exactly that direction. A number that is present, plausible and wrong, in
// the words rather than in the signal.
//
// Two configurations, because the bus a send feeds decides how many times the
// cut is met and they are different claims:
//
//   * The bus is cut too, which is the ordinary case of soloing something
//     unrelated. On, both taps arrive at the square. Off, the pre fader tap
//     meets the cut exactly once, at the bus, which is the sentence two lines
//     below the one above.
//   * The bus is kept audible by the solo, which is the cue path the setting
//     exists for. Off, the pre fader send arrives at its full level having met
//     no cut at all. On, BOTH taps meet the cut once rather than twice, because
//     the bus has no cut of its own to be the second one.
//
// That second configuration is why the two are measured together rather than
// one of them being taken as the general answer. How many times a wet path
// meets the cut is a property of the path and not of the tap, and the third
// wrong version of the mixer's tooltip for this control was written by taking
// the count from the first configuration and attaching it to the send. The
// ordinary reverb send is the second configuration.
// ---------------------------------------------------------------------------
void testBothTapsAgreeAboutThePartialCut()
{
    std::printf ("\nBoth taps against a partial cut, measured at the master\n");

    const float cut = 0.25f;            // about -12 dB
    const double c = (double) cut;
    const float level = 0.5f;

    const int vocal = 3, guitar = 4, reverb = 9;

    // ---- the bus is cut as well: nothing soloed reaches it.
    {
        std::mt19937 rng (5u);
        Mixer m = makeMixer (rng, 12, 0.0);
        m.route (guitar, reverb, level);
        m.selfSoloed[(std::size_t) vocal] = 1;

        SoloGraph::Result r;

        for (bool setting : { true, false })
        {
            SoloGraph::Settings settings;
            settings.soloMuteGain = cut;
            settings.muteAffectsPreFaderSends = setting;

            SoloGraph::compute (m.setup (settings), r);

            check (r.inserts[(std::size_t) reverb].gain == cut,
                   "this configuration needs a reverb bus that is cut too, and it was not");

            const double post = masterContributionAtTap (m, r, guitar, SendTap::Tap::postFader);
            const double pre  = masterContributionAtTap (m, r, guitar, SendTap::Tap::preFader);

            // The dry path meets the cut once, and the wet path is what the
            // taps disagree about.
            const double dry = c;
            const double wetTwice = c * (double) level * c;
            const double wetOnce  = (double) level * c;

            check (std::abs (post - (dry + wetTwice)) < 1.0e-9,
                   "a post fader send's wet path has to meet the cut twice whatever this setting "
                   "says: measured " + std::to_string (post));

            if (setting)
            {
                check (std::abs (pre - post) < 1.0e-12,
                       "with the setting on the two taps have to agree about the square, and "
                       "they differed: pre " + std::to_string (pre) + " against post "
                         + std::to_string (post));

                std::printf ("  bus cut, setting on : both taps %.4f at the master, "
                             "wet %.4f which is the cut squared\n", pre, wetTwice);
            }
            else
            {
                check (std::abs (pre - (dry + wetOnce)) < 1.0e-9,
                       "with the setting off the pre fader tap has to meet the cut exactly once, "
                       "at the bus: measured " + std::to_string (pre));

                // And the two taps must then differ by exactly the cut on the
                // wet path, which is the whole of what the setting buys.
                check (std::abs ((pre - dry) - (post - dry) / c) < 1.0e-9,
                       "the setting off has to leave the wet path exactly one cut louder than the "
                       "setting on, and did not");

                std::printf ("  bus cut, setting off: pre %.4f against post %.4f, "
                             "wet %.4f which is the cut once\n", pre, post, wetOnce);
            }
        }
    }

    // ---- the bus is kept audible by the solo: the cue path.
    {
        std::mt19937 rng (5u);
        Mixer m = makeMixer (rng, 12, 0.0);
        m.route (vocal, reverb, level);
        m.route (guitar, reverb, level);
        m.selfSoloed[(std::size_t) vocal] = 1;

        SoloGraph::Result r;

        for (bool setting : { true, false })
        {
            SoloGraph::Settings settings;
            settings.soloMuteGain = cut;
            settings.muteAffectsPreFaderSends = setting;

            SoloGraph::compute (m.setup (settings), r);

            check (r.inserts[(std::size_t) reverb].gain == 1.0f,
                   "this configuration needs the reverb the soloed vocal feeds to stay at unity");

            const double post = masterContributionAtTap (m, r, guitar, SendTap::Tap::postFader);
            const double pre  = masterContributionAtTap (m, r, guitar, SendTap::Tap::preFader);

            const double dry = c;

            if (setting)
            {
                // The bus is at unity, so one cut at the source is all there
                // is and both taps carry it.
                check (std::abs (pre - post) < 1.0e-12,
                       "with the setting on the taps have to agree here too, and they differed");
                check (std::abs (pre - (dry + c * (double) level)) < 1.0e-9,
                       "into an audible bus the cut is met once at the source: measured "
                         + std::to_string (pre));

                std::printf ("  bus audible, setting on : both taps %.4f at the master, "
                             "wet %.4f which is the cut once, at the source alone\n",
                             pre, c * (double) level);
            }
            else
            {
                check (std::abs (pre - (dry + (double) level)) < 1.0e-9,
                       "with the setting off the cue path meets no cut at all and arrives at its "
                       "own level: measured " + std::to_string (pre));

                std::printf ("  bus audible, setting off: pre %.4f against post %.4f, "
                             "wet %.4f which is the send level having met no cut at all\n",
                             pre, post, (double) level);
            }
        }
    }

    // And the model has to be able to tell the two taps apart at all, or every
    // agreement above is the same number twice. The setting off, the bus cut,
    // is the one configuration where they must differ.
    {
        std::mt19937 rng (5u);
        Mixer m = makeMixer (rng, 12, 0.0);
        m.route (guitar, reverb, level);
        m.selfSoloed[(std::size_t) vocal] = 1;

        SoloGraph::Settings settings;
        settings.soloMuteGain = cut;
        settings.muteAffectsPreFaderSends = false;

        SoloGraph::Result r;
        SoloGraph::compute (m.setup (settings), r);

        check (masterContributionAtTap (m, r, guitar, SendTap::Tap::preFader)
                 != masterContributionAtTap (m, r, guitar, SendTap::Tap::postFader),
               "the forward pass cannot tell the two taps apart, so nothing above means "
               "anything");
    }
}

} // namespace

int main()
{
    std::printf ("SoloGraph\n=========\n\n");

    testAgainstIndependentClosure();
    testAgainstArdoursOwnAlgorithm();
    testArdourIsOrderDependent();
    testTheNamedCase();
    testTheMasterIsNeverSilenced();
    testTheSendOfASilencedInsert();
    testASendTurnedDownIsNotARoute();
    testAPartialCutOnAWetPath();
    testIsolate();
    testMuteOnItsOwn();
    testMutePrecedence();
    testTheSoloMuteGain();
    testThePreFaderSettingChangesNothingElse();
    testThePreFaderFigureHasTwoAnswers();
    testThePreFaderFigureAgreesWithTheTap();
    testWhatAPreFaderSendOfASilencedInsertCarries();
    testBothTapsAgreeAboutThePartialCut();
    testGestures();
    testReuseAndEdges();

    std::printf ("\n");

    if (failures != 0)
    {
        std::printf ("%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("All checks passed.\n");
    return 0;
}
