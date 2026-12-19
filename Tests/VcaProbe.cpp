// ---------------------------------------------------------------------------
// Why this studio has a VCA master and not a route group.
//
// NOT RUN by Tests/run.sh, which skips *Probe.cpp. This is a measurement that
// decided a design, kept so the decision can be rechecked rather than taken on
// trust. See CLAUDE.md on what a probe is for.
//
//     g++ -std=c++20 -O2 -I Source -I Tests/juce-stub -o /tmp/vcaprobe
//         Tests/VcaProbe.cpp && /tmp/vcaprobe
//
// The decision was which grouping model to build. A route group makes the
// members' own faders move; a VCA adds a second gain stage and never writes
// them. The research found that **no manufacturer documents what a group move
// does when it pushes a member past the end of its travel**: Avid's,
// Steinberg's, PreSonus', Apple's, Harrison's and Lawo's own documentation are
// all silent on it. Ardour is the only readable reference implementation.
//
// So the rejection rests on a claim about Ardour's code, and a claim about
// somebody else's code is exactly the kind this project should be able to
// recheck. This file reimplements Ardour's algorithm from the source at tag
// 9.11, commit 4f6d47efb69fe3f3a9508084530af16869fd7c98, and measures what it
// does to the members' balance.
//
// `libs/ardour/control_group.cc`, `GainControlGroup::set_group_value`, lines
// 319 to 385. The two lines the whole argument is about:
//
//     line 361:  control->set_value (val, Controllable::ForGroup);   // the FULL request
//     line 373:  gc->inc_gain (factor);                              // the CLAMPED factor
//
// The dragged fader moves the whole distance the mouse asked for. The
// followers move only as far as the most limited member's headroom allows.
// They are two different amounts, so the offsets between members do not
// survive, and because the dragged fader has already gone the whole way there
// is nothing left to put them back with.
//
// What this probe is NOT: a test of anything in this repository. Nothing here
// calls Source/VcaGroup.h except the comparison at the end, which is the
// point. It exists so that "Ardour loses the offsets" is a figure somebody can
// reproduce rather than a sentence in a header.
// ---------------------------------------------------------------------------
#include "VcaGroup.h"
#include "FaderLaw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

namespace Ardour
{
    // Ardour's own constants, from the files named beside each.
    //
    // max_gain ships at 2.0, which is +6.0206 dB, in
    // rc_configuration_vars.inc.h:230. It is a configuration choice of theirs
    // and not a standard: this studio's fader stops at +10 dB. The probe uses
    // Ardour's own figure, because the question is what Ardour's algorithm
    // does, not what it would do under this studio's ceiling.
    constexpr double maxGain = 2.0;

    // control_group.cc:328-335. The dragged control's gain and the requested
    // value are each floored at this, which is -120 dB, so that the ratio
    // below has a defined reference when a fader sits at the bottom.
    constexpr double tiny = 0.000001;

    /** control_group.cc:292-317, verbatim in structure.

        Note what it compares: `g + g * factor` against the ceiling, member by
        member, returning 0 the moment one is ALREADY at or above it, which
        refuses the whole move rather than clamping it.
    */
    double maxFactor (const std::vector<double>& gains, double factor)
    {
        for (const double g : gains)
        {
            if ((g + g * factor) <= maxGain)
                continue;

            if (g >= maxGain)
                return 0.0;

            factor = maxGain / g - 1.0;
        }

        return factor;
    }

    /** control_group.cc:319-385 for the relative branch, with
        gain_control.cc:93-108 for what each follower then does.

        `dragged` is an index into `gains`, and `wanted` is the gain the mouse
        is asking that member for. Returns false when the whole move is
        refused, which is Ardour's behaviour when a member is already on the
        rail.
    */
    bool setGroupValue (std::vector<double>& gains, size_t dragged, double wanted)
    {
        double usable = gains[dragged];
        if (usable < tiny) usable = tiny;

        double delta = wanted;
        if (delta < tiny) delta = tiny;

        delta -= usable;

        if (delta == 0.0)
            return true;

        double factor = delta / usable;

        if (factor > 0.0)
        {
            factor = maxFactor (gains, factor);

            if (factor == 0.0)
                return false;            // line 349: the whole move, refused
        }

        // The dragged control takes the FULL request, clamped only by its own
        // range: gain_control.cc:110-119, actually_set_value, which clamps to
        // [0, max_gain].
        gains[dragged] = std::min (std::max (wanted, 0.0), maxGain);

        // And everybody else takes the clamped factor.
        for (size_t i = 0; i < gains.size(); ++i)
        {
            if (i == dragged)
                continue;

            // gain_control.cc:93-108. A member below GAIN_COEFF_SMALL, which
            // is -140 dB, is resurrected to -120 dB plus the factor, under a
            // comment its own author wrote as "// really?! what's the idea
            // here?".
            const double desired = gains[i];

            gains[i] = std::fabs (desired) < 0.0000001
                ? tiny + tiny * factor
                : desired + desired * factor;
        }

        return true;
    }
}

static double toDb (double gain)
{
    return gain > 0.0 ? 20.0 * std::log10 (gain) : -std::numeric_limits<double>::infinity();
}

static double toGain (double db)
{
    return std::pow (10.0, db / 20.0);
}

int main()
{
    std::printf ("Ardour 9.11's route group, and this studio's VCA, on the same case\n");
    std::printf ("==================================================================\n\n");

    // ---------------------------------------------------------------------
    // The case quoted in VcaGroup.h and in the backlog.
    // ---------------------------------------------------------------------
    {
        std::printf ("Three members at 0, +3 and +5 dB. Drag the first to +4 dB.\n\n");

        std::vector<double> gains { toGain (0.0), toGain (3.0), toGain (5.0) };

        const double before1 = toDb (gains[1]) - toDb (gains[0]);
        const double before2 = toDb (gains[2]) - toDb (gains[0]);

        Ardour::setGroupValue (gains, 0, toGain (4.0));

        std::printf ("  after the move:   %.3f / %.3f / %.3f dB\n",
                     toDb (gains[0]), toDb (gains[1]), toDb (gains[2]));
        std::printf ("  offsets:          0 / %+.2f / %+.2f   (were 0 / %+.2f / %+.2f)\n",
                     toDb (gains[1]) - toDb (gains[0]), toDb (gains[2]) - toDb (gains[0]),
                     before1, before2);

        // And back down, which is the half that matters: if the offsets came
        // back there would be no fault, only a temporary squeeze.
        Ardour::setGroupValue (gains, 0, toGain (0.0));

        std::printf ("  dragged back to 0: %.3f / %.3f / %.3f dB\n",
                     toDb (gains[0]), toDb (gains[1]), toDb (gains[2]));
        std::printf ("  offsets:          0 / %+.2f / %+.2f   <-- NOT RESTORED\n\n",
                     toDb (gains[1]) - toDb (gains[0]), toDb (gains[2]) - toDb (gains[0]));

        std::printf ("  Ardour's own manual states the invariant this breaks:\n"
                     "  \"the difference of the gains remains the same\".\n\n");
    }

    // ---------------------------------------------------------------------
    // The same three strips under a VCA, through this studio's own header.
    //
    // The VCA is moved far enough that the composite goes well above the
    // fader's ceiling, which is where a route group loses the offsets. A VCA
    // has no rail to hit there, because it never writes the members.
    // ---------------------------------------------------------------------
    {
        std::printf ("The same three strips under a VCA, through Source/VcaGroup.h.\n\n");

        const double a = FaderLaw::dbToPosition (0.0);
        const double b = FaderLaw::dbToPosition (3.0);
        const double c = FaderLaw::dbToPosition (5.0);

        for (const double vcaDb : { 0.0, 4.0, 10.0, -60.0, 0.0 })
        {
            const double v = FaderLaw::dbToPosition (vcaDb);

            const double da = toDb (Vca::composite (a, v));
            const double dbb = toDb (Vca::composite (b, v));
            const double dc = toDb (Vca::composite (c, v));

            std::printf ("  VCA at %+6.1f dB:  %8.3f / %8.3f / %8.3f dB   offsets 0 / %+.2f / %+.2f\n",
                         vcaDb, da, dbb, dc, dbb - da, dc - da);
        }

        std::printf ("\n  The offsets are 0 / +3.00 / +5.00 on every line, including the one\n"
                     "  whose composite is +15 dB, which is five decibels past anything a\n"
                     "  fader here can reach. Nothing was written to the strips to do it.\n\n");
    }

    // ---------------------------------------------------------------------
    // Where Ardour refuses a move outright, which is the second and
    // inconsistent behaviour: not a clamp but a refusal, and the dragged
    // fader does not move either.
    // ---------------------------------------------------------------------
    {
        std::printf ("A member already on Ardour's ceiling, +6.02 dB. Drag another one up.\n\n");

        std::vector<double> gains { toGain (0.0), Ardour::maxGain };

        const bool moved = Ardour::setGroupValue (gains, 0, toGain (1.0));

        std::printf ("  the move was %s, and the dragged fader is still at %.3f dB\n",
                     moved ? "accepted" : "REFUSED", toDb (gains[0]));
        std::printf ("  so a group with one member at the top cannot be raised at all,\n"
                     "  while a group merely approaching the top is clamped and loses its\n"
                     "  offsets. Two different answers to the same question.\n\n");
    }

    std::printf ("Conclusion, which is why this studio built a VCA:\n"
                 "  A route group's load bearing case has no published specification and\n"
                 "  the one readable implementation of it is internally inconsistent. A VCA\n"
                 "  never writes a member's gain, so it has no rail to hit and no offset to\n"
                 "  lose, and it is not a bus: no inputs, no outputs, no inserts, no sends,\n"
                 "  so it adds nothing to the signal graph at all.\n");

    return 0;
}
