// ---------------------------------------------------------------------------
// Checks the automation curve: the beat to value mapping a drawn curve
// describes, and the bend that shapes each of its segments.
//
// AutomationCurve.h has no JUCE in it precisely so this can be built and run
// on its own, with sanitizers, in a few seconds. CI runs it on every push, and
// ./Tests/run.sh runs it the same way here.
//
// This is arithmetic that fails quietly rather than loudly. A curve that
// overshoots by a percent still sounds like a sweep; it just takes a filter
// somewhere it was never drawn to go, and the producer hears a resonance peak
// they did not ask for and blames the plugin. A curve that is a hair off at a
// point looks right and plays wrong. So the properties are checked over dense
// sweeps and over tens of thousands of randomly generated curves, including
// the lists a mouse actually produces: points dropped on top of each other,
// points added in the wrong order, and bends held at the ends of their travel.
//
// The properties, in the order they are checked below:
//
//   exact      the value at a point is the value drawn there, for every bend
//   bounded    a segment never leaves the range of the two values it joins
//   monotonic  a segment that rises never falls on the way, and vice versa
//   continuous no step anywhere except where two points share a beat
//   clamped    before the first point and after the last, the curve holds
//   stable     normalising sorts, clamps, and drops nothing it should keep
//   bent       the curve actually uses the bend, in the drawn direction and
//              by the drawn amount
//   defended   a beat, a value or a bend that is not a number is contained,
//              and is contained at a pinned value rather than merely finitely
//
// The last two were added after mutation testing, and the first of them is
// worth a word because its absence was not obvious. Every property above it is
// satisfied by a straight line. So the shape function could be swept at twenty
// thousand positions for nine bends, the point list could be swept over twelve
// hundred random curves, and the lookup could still have stopped calling the
// shape function altogether: a bend that did nothing, or did the opposite of
// what was drawn, passed all of it. Research/automation-curve-mutations.py
// keeps those two mutations, 23 and 24, so they cannot come back.
// ---------------------------------------------------------------------------

#include "AutomationCurve.h"
#include "FaderLaw.h"

#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <string>
#include <vector>

static int failures = 0;

static void fail (const std::string& what)
{
    std::printf ("  FAIL  %s\n", what.c_str());
    ++failures;
}

static void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

static void checkClose (double a, double b, double tol, const std::string& what)
{
    if (! (std::abs (a - b) <= tol))
        fail (what + "  (" + std::to_string (a) + " vs " + std::to_string (b)
                    + ", off by " + std::to_string (std::abs (a - b)) + ")");
}

// The bends worth checking every property at: straight, gentle either way,
// and held hard against both ends of the travel, where the shape function is
// closest to degenerating.
static const double kBends[] = { 0.0, 0.25, -0.25, 0.75, -0.75, 1.0, -1.0,
                                 // past the ends, as a damaged project file
                                 // would hand them over
                                 2.5, -2.5 };

// ---------------------------------------------------------------------------
// The shape function on its own, before any point list is involved.

static void testShape()
{
    std::printf ("the segment shape\n");

    for (double bend : kBends)
    {
        const std::string b = "bend " + std::to_string (bend);

        // Exact at both ends is what makes a point land on its own value
        // however its neighbour is bent.
        checkClose (autoCurveShape (0.0, bend), 0.0, 0.0, b + ": does not start at zero");
        checkClose (autoCurveShape (1.0, bend), 1.0, 0.0, b + ": does not end at one");

        // Outside the segment too, since a rounding error can put t a hair
        // either side of its range.
        checkClose (autoCurveShape (-0.5, bend), 0.0, 0.0, b + ": reads below zero before the start");
        checkClose (autoCurveShape (1.5, bend), 1.0, 0.0, b + ": reads past one after the end");

        double previous = 0.0;
        for (int i = 1; i <= 20000; ++i)
        {
            const double t = i / 20000.0;
            const double w = autoCurveShape (t, bend);

            check (w >= 0.0 && w <= 1.0, b + ": left 0..1 at t = " + std::to_string (t));
            check (w >= previous, b + ": fell back at t = " + std::to_string (t));
            previous = w;
        }

        // Strictly increasing, not merely non decreasing: a flat stretch
        // inside a segment would be a bend that had collapsed into a hold.
        check (autoCurveShape (0.5, bend) > autoCurveShape (0.25, bend),
               b + ": the middle of the segment is flat");
    }

    // A bend of zero is a straight line, exactly, because that is the case
    // nearly every curve is made of and it must not be approximately linear.
    for (int i = 0; i <= 1000; ++i)
    {
        const double t = i / 1000.0;
        checkClose (autoCurveShape (t, 0.0), t, 1.0e-15, "no bend is not a straight line");
    }

    // Mirror image either way. The two directions are inverse functions, so
    // reading one at t and the other at its own output must come back to t.
    for (double bend : { 0.1, 0.4, 0.8, 1.0 })
        for (int i = 0; i <= 500; ++i)
        {
            const double t = i / 500.0;
            checkClose (autoCurveShape (autoCurveShape (t, bend), -bend), t, 1.0e-9,
                        "bending one way then the other is not a mirror image");
        }

    // Which way is which. Positive holds the value near the point it is
    // leaving, so it must sit below the straight line, and negative above.
    check (autoCurveShape (0.5, 0.75) < 0.5, "a positive bend does not hold back");
    check (autoCurveShape (0.5, -0.75) > 0.5, "a negative bend does not run ahead");

    // At full travel the midpoint has moved a thirty-second of the way, which
    // is the documented limit. Checked so that changing the limit has to be a
    // decision rather than an accident.
    checkClose (autoCurveShape (0.5, 1.0), 1.0 / 32.0, 1.0e-12,
                "full bend is not as steep as documented");
    checkClose (autoCurveShape (0.5, -1.0), 31.0 / 32.0, 1.0e-12,
                "full bend the other way is not as steep as documented");

    // A NaN must come out as a defined value rather than propagating into the
    // parameter write. A project file is not to be trusted this far.
    checkClose (autoCurveShape (std::nan (""), 0.0), 0.0, 0.0, "a NaN position is not contained");
    check (std::isfinite (autoCurveShape (0.5, std::nan (""))), "a NaN bend is not contained");

    // And which defined value: a straight line. Asserting only that it is
    // finite accepted a NaN bend read as full travel, which is the steepest
    // shape there is rather than the mildest, so a damaged file would have
    // loaded as a set of holds and steps where it should load as plain ramps.
    checkClose (autoBendBias (std::nan ("")), 0.5, 0.0, "a NaN bend is not a straight line");
    for (int i = 0; i <= 500; ++i)
    {
        const double t = i / 500.0;
        checkClose (autoCurveShape (t, std::nan ("")), t, 1.0e-15,
                    "a NaN bend does not behave as no bend");
    }

    // An infinite bend is a different question from a NaN one and must not get
    // the same answer. A NaN has no direction, so a straight line is the
    // neutral reading of it. An infinity does have a direction, and every
    // finite bend approaching it clamps to full travel, so answering it with a
    // straight line puts a reversal in the middle of the control: a bend of
    // 1e300 was the steepest shape available and a bend of infinity was the
    // mildest. Checked by walking out towards it rather than at infinity
    // alone, because the fault was a discontinuity rather than a wrong value.
    const double inf = std::numeric_limits<double>::infinity();
    for (double wild : { 1.0, 2.0, 1.0e9, 1.0e300, inf })
    {
        checkClose (autoBendBias (wild), kMinAutoBendBias, 0.0,
                    "a bend past full travel is not full travel, at " + std::to_string (wild));
        checkClose (autoBendBias (-wild), 1.0 - kMinAutoBendBias, 0.0,
                    "a bend past full travel the other way is not full travel, at "
                        + std::to_string (-wild));
    }

    // And the bias never turns back on itself anywhere, which is the property
    // the reversal above broke. Walked over the whole travel and past both
    // ends, with the infinities as the last step either side.
    double previousBias = 2.0;
    for (double bend : { -inf, -1.0e300, -2.0, -1.0, -0.5, 0.0, 0.5, 1.0, 2.0, 1.0e300, inf })
    {
        const double bias = autoBendBias (bend);
        check (bias <= previousBias, "the bias reverses direction at bend " + std::to_string (bend));
        previousBias = bias;
    }
}

// ---------------------------------------------------------------------------
// The properties every normalised curve has to satisfy, whatever it is.

static void checkInvariants (const std::vector<AutoCurvePoint>& points, const std::string& label)
{
    if (points.empty())
    {
        checkClose (autoCurveValueAt (points, 3.0, 0.42), 0.42, 0.0,
                    label + ": an empty curve does not read its fallback");
        return;
    }

    // Sorted, in range: what normalisation promises.
    for (size_t i = 1; i < points.size(); ++i)
        check (points[i].beat >= points[i - 1].beat, label + ": not sorted by beat");
    for (auto& p : points)
    {
        check (p.value >= 0.0 && p.value <= 1.0, label + ": a value is out of range");
        check (p.bend >= -1.0 && p.bend <= 1.0, label + ": a bend is out of range");
        check (std::isfinite (p.beat), label + ": a beat is not finite");
    }

    // Exact at every point. This is the one a producer notices: a point is a
    // promise that the parameter is at this value on this beat. Where points
    // share a beat the last of them is the promise, since the earlier ones
    // have been stepped past.
    for (size_t i = 0; i < points.size(); ++i)
    {
        const bool lastAtThisBeat = (i + 1 == points.size()) || points[i + 1].beat > points[i].beat;
        if (! lastAtThisBeat)
            continue;

        checkClose (autoCurveValueAt (points, points[i].beat), points[i].value, 1.0e-12,
                    label + ": point " + std::to_string (i) + " is not exact");
    }

    // Held flat outside the drawn span, at the edge and far beyond it.
    for (double away : { 1.0e-9, 0.5, 4.0, 1.0e6 })
    {
        checkClose (autoCurveValueAt (points, points.front().beat - away), points.front().value,
                    0.0, label + ": does not hold before the first point");
        checkClose (autoCurveValueAt (points, points.back().beat + away), points.back().value,
                    0.0, label + ": does not hold after the last point");
    }
    checkClose (autoCurveValueAt (points, points.back().beat), points.back().value, 0.0,
                label + ": the last point is not exact");

    // Continuity, checked where it can actually break: at the joins. Inside a
    // segment the shape is a continuous function of the beat, so the only
    // place a jump can appear is where one segment hands over to the next, and
    // that is where getting the segment lookup wrong would show.
    //
    // The approach from the left is measured a span-relative hair before the
    // join rather than a fixed distance, so the tolerance can be derived
    // rather than guessed. The steepest the shape gets is s + 1 in position
    // per unit of time, with s bounded by the bend limit, so coming in from
    // u of the way back leaves at most |rise| * (s + 1) * u to go.
    const double steepest = 1.0 / kMinAutoBendBias;   // s + 1 at full bend, which is 32
    for (size_t i = 1; i < points.size(); ++i)
    {
        const double span = points[i].beat - points[i - 1].beat;
        if (! (span > 0.0))
            continue;    // a shared beat is a step on purpose, checked separately

        const double u = 1.0e-7;
        const double rise = std::abs (points[i].value - points[i - 1].value);
        const double left = autoCurveValueAt (points, points[i].beat - span * u);

        // What the segment before is heading for is the first point on that
        // beat, which is the one the segment actually ends at. Where several
        // share the beat, the later ones are the step.
        size_t firstAtBeat = i;
        while (firstAtBeat > 0 && points[firstAtBeat - 1].beat == points[i].beat)
            --firstAtBeat;

        checkClose (left, points[firstAtBeat].value, rise * steepest * u + 1.0e-12,
                    label + ": a step appeared at the join before point " + std::to_string (i));
    }

    // In range, bounded by its own segment, and monotonic within it. Swept
    // densely rather than at a few points, because a bend going wrong goes
    // wrong in the middle of a segment where no point pins it.
    const double from = points.front().beat - 1.0;
    const double to   = points.back().beat + 1.0;
    const int    steps = 2500;

    const auto segmentFor = [&points] (double beat)
    {
        return std::upper_bound (points.begin(), points.end(), beat,
                                 [] (double b, const AutoCurvePoint& p) { return b < p.beat; });
    };

    double previous     = autoCurveValueAt (points, from);
    auto   previousSeg  = segmentFor (from);

    for (int i = 1; i <= steps; ++i)
    {
        const double beat = from + (to - from) * i / steps;
        const double v    = autoCurveValueAt (points, beat);
        const auto   hi   = segmentFor (beat);

        check (v >= 0.0 && v <= 1.0, label + ": left 0..1 at beat " + std::to_string (beat));

        if (hi != points.begin() && hi != points.end())
        {
            const auto lo = hi - 1;
            const double low  = std::min (lo->value, hi->value);
            const double high = std::max (lo->value, hi->value);

            // No overshoot. The whole reason the bend warps time rather than
            // value: a bent segment stays between the two values it joins.
            check (v >= low - 1.0e-12 && v <= high + 1.0e-12,
                   label + ": overshot its segment at beat " + std::to_string (beat));

            // Monotonic in the segment's own direction. Only compared against
            // a reading from the same segment, since two consecutive readings
            // either side of a point say nothing about either segment's shape.
            if (hi == previousSeg)
            {
                const double step = v - previous;
                if (hi->value > lo->value)
                    check (step >= -1.0e-12, label + ": a rising segment fell at beat " + std::to_string (beat));
                else if (hi->value < lo->value)
                    check (step <= 1.0e-12, label + ": a falling segment rose at beat " + std::to_string (beat));
                else
                    checkClose (v, lo->value, 1.0e-12,
                                label + ": a flat segment moved at beat " + std::to_string (beat));
            }
        }

        previous    = v;
        previousSeg = hi;
    }
}

static void testHandPicked()
{
    std::printf ("curves worth naming\n");

    checkInvariants ({}, "empty");
    checkInvariants ({ { 4.0, 0.3, 0.0 } }, "one point");
    checkInvariants ({ { 0.0, 0.0, 0.0 }, { 8.0, 1.0, 0.0 } }, "a straight rise");
    checkInvariants ({ { 0.0, 1.0, 0.9 }, { 8.0, 0.0, -0.9 } }, "a bent fall");
    checkInvariants ({ { 0.0, 0.2, 1.0 }, { 4.0, 0.9, -1.0 }, { 6.0, 0.9, 0.0 }, { 16.0, 0.1, 0.5 } },
                     "a four point sweep with both bends at full travel");

    // A single point reads as a flat offset everywhere, which is how a curve
    // is used to park a parameter somewhere for a section.
    const std::vector<AutoCurvePoint> one { { 4.0, 0.7, 0.0 } };
    for (double beat : { -100.0, 0.0, 4.0, 4.5, 1000.0 })
        checkClose (autoCurveValueAt (one, beat), 0.7, 0.0, "one point is not flat everywhere");

    // The bend on the last point shapes nothing, so changing it must not
    // change a single reading. If it ever does, the segment lookup is reading
    // the wrong end of the segment.
    std::vector<AutoCurvePoint> a { { 0.0, 0.0, 0.3 }, { 8.0, 1.0, 0.0 } };
    std::vector<AutoCurvePoint> b { { 0.0, 0.0, 0.3 }, { 8.0, 1.0, -1.0 } };
    for (int i = 0; i <= 2000; ++i)
    {
        const double beat = -1.0 + 10.0 * i / 2000.0;
        checkClose (autoCurveValueAt (a, beat), autoCurveValueAt (b, beat), 0.0,
                    "the last point's bend changed the curve");
    }

    // The flat case, which is the one that would hide a bend applied to the
    // value instead of to time: bending a segment between two equal values
    // cannot move it.
    std::vector<AutoCurvePoint> flat { { 0.0, 0.55, 1.0 }, { 8.0, 0.55, 0.0 } };
    for (int i = 0; i <= 2000; ++i)
        checkClose (autoCurveValueAt (flat, 8.0 * i / 2000.0), 0.55, 1.0e-15,
                    "a bend moved a flat segment");
}

// ---------------------------------------------------------------------------
// That the curve actually uses the bend, which is the gap mutation testing
// found and the reason this section exists.
//
// Everything above this point checks the shape function on its own, at twenty
// thousand positions for each of nine bends, and the point list on its own,
// over twelve hundred randomly generated curves. Neither of those notices if
// the lookup stops calling the shape function. Replacing
// `autoCurveShape (t, lo->bend)` with a plain `t`, or negating its argument,
// passed the whole suite: the bend did nothing, or did the opposite of what
// was drawn, and every property asserted over a point list, exact at its
// points, bounded by its segment, monotonic within it, continuous at the
// joins, in range, is satisfied by a straight line.
//
// So these checks are about the join between the two halves, and they are
// written against the closed form the header documents rather than against
// another evaluation of the same expression. A check that reimplements the
// code it is checking demonstrates nothing.

static void theBendShapesTheSegment()
{
    std::printf ("the bend reaching the curve\n");

    // One segment, long enough that the midpoint beat is exact in binary and
    // nothing here is about rounding.
    const double b0 = 0.0, b1 = 8.0, mid = 4.0;

    // Both directions of travel, because a bend holding back on a rise and a
    // bend holding back on a fall are the same claim about position and
    // opposite claims about value, and getting that round the wrong way is
    // what inverting the argument looks like.
    struct Segment { double from, to; const char* what; };
    const Segment segments[] = { { 0.1, 0.9, "a rise" }, { 0.9, 0.1, "a fall" } };

    for (auto seg : segments)
    {
        const std::string w = seg.what;
        const double rise = seg.to - seg.from;

        // The documented limit, read through the curve rather than through the
        // shape function. At full bend the midpoint of a segment has travelled
        // a thirty-second of the way, so a curve drawn from 0.1 to 0.9 with a
        // full positive bend is at 0.125 half way along it. This single number
        // pins the direction and the amount at once, and it is the header's
        // own documented figure rather than an evaluation of the formula.
        std::vector<AutoCurvePoint> hard { { b0, seg.from, 1.0 }, { b1, seg.to, 0.0 } };
        checkClose (autoCurveValueAt (hard, mid), seg.from + rise / 32.0, 1.0e-12,
                    w + ": a full bend does not hold the segment back by the documented amount");

        std::vector<AutoCurvePoint> hardOther { { b0, seg.from, -1.0 }, { b1, seg.to, 0.0 } };
        checkClose (autoCurveValueAt (hardOther, mid), seg.from + rise * 31.0 / 32.0, 1.0e-12,
                    w + ": a full bend the other way does not run ahead by the documented amount");

        // No bend is the straight line, exactly, through the curve as well as
        // through the shape function.
        std::vector<AutoCurvePoint> straight { { b0, seg.from, 0.0 }, { b1, seg.to, 0.0 } };
        for (int i = 0; i <= 800; ++i)
        {
            const double beat = b0 + (b1 - b0) * i / 800.0;
            checkClose (autoCurveValueAt (straight, beat),
                        seg.from + rise * (beat - b0) / (b1 - b0), 1.0e-12,
                        w + ": an unbent segment is not a straight line");
        }

        // Which side of the straight line a bend puts the curve, at every
        // position inside the segment rather than only at its midpoint. A
        // positive bend holds the value near the point it is leaving, so it is
        // behind the line all the way along; negative is ahead of it all the
        // way. Strict, because a bend that changed nothing would sit exactly
        // on the line and that is what "the bend is never applied" looks like.
        for (double bend : { 0.25, 0.5, 0.75, 1.0 })
        {
            std::vector<AutoCurvePoint> held  { { b0, seg.from, bend }, { b1, seg.to, 0.0 } };
            std::vector<AutoCurvePoint> ahead { { b0, seg.from, -bend }, { b1, seg.to, 0.0 } };

            for (int i = 1; i < 400; ++i)
            {
                const double beat  = b0 + (b1 - b0) * i / 400.0;
                const double line  = seg.from + rise * (beat - b0) / (b1 - b0);
                const double onward = (beat - b0) / (b1 - b0);   // the position, which is what is warped

                // Said as a position rather than as a value, so that the rise
                // and the fall are one claim instead of two with the
                // inequality flipped between them.
                const double heldPosition  = (autoCurveValueAt (held, beat)  - seg.from) / rise;
                const double aheadPosition = (autoCurveValueAt (ahead, beat) - seg.from) / rise;

                check (heldPosition < onward,
                       w + ": a positive bend did not hold the curve back at beat " + std::to_string (beat));
                check (aheadPosition > onward,
                       w + ": a negative bend did not run the curve ahead at beat " + std::to_string (beat));

                // And the two are mirror images of each other about the line,
                // measured as positions, which is the property the header
                // claims for equal and opposite bends.
                checkClose (autoCurveShape (heldPosition, -bend), onward, 1.0e-9,
                            w + ": equal and opposite bends are not mirror images through the curve");
                (void) line;
            }
        }

        // More bend holds it back further, so the control has a direction
        // rather than merely an effect. A bend that is ignored gives the same
        // reading for every amount, and a bend applied inverted gives them in
        // the opposite order; both are mutations that survived without this.
        double previous = 2.0;   // positions are at most one
        for (double bend : { -1.0, -0.75, -0.5, -0.25, 0.0, 0.25, 0.5, 0.75, 1.0 })
        {
            std::vector<AutoCurvePoint> pts { { b0, seg.from, bend }, { b1, seg.to, 0.0 } };
            const double position = (autoCurveValueAt (pts, mid) - seg.from) / rise;

            check (position < previous,
                   w + ": turning the bend up did not hold the curve back further, at bend "
                       + std::to_string (bend));
            previous = position;
        }
    }

    // The bend belongs to the segment it leaves, not to the whole curve. With
    // three points and a bend on the first only, the second segment has to be
    // straight: a bend read from the wrong point, or applied to every segment,
    // shows up here and nowhere else.
    std::vector<AutoCurvePoint> two { { 0.0, 0.0, 1.0 }, { 8.0, 0.5, 0.0 }, { 16.0, 1.0, 0.0 } };
    checkClose (autoCurveValueAt (two, 4.0), 0.5 / 32.0, 1.0e-12,
                "the first segment is not shaped by its own bend");
    checkClose (autoCurveValueAt (two, 12.0), 0.75, 1.0e-12,
                "the second segment was shaped by the first point's bend");
}

// ---------------------------------------------------------------------------
// A beat that is not a number.
//
// The finite guard at the top of the lookup is the only thing in front of a
// dereference of end(): with it removed, every comparison against a NaN is
// false, so upper_bound's predicate is false for every point, it returns
// end(), and hi->beat reads past the vector. Address sanitizer says so at once
// once something asks, and until this was written nothing asked.
//
// Reachability is a separate question from whether the guard is held. The play
// head advances by bpm / 60 / sampleRate, which is a NaN only if a device
// reports a zero sample rate while the tempo is also zero, so this is probably
// not reachable today. What makes it worth pinning is that nothing upstream
// filters it either: AudioEngine::applyCurve is guarded by
// `beat < curve.start || beat >= curve.end`, and both of those are false for a
// NaN, so a non-finite play head is handed straight to this lookup.

static void aBeatThatIsNotANumber()
{
    std::printf ("a beat that is not a number\n");

    const double nan = std::nan ("");
    const double inf = std::numeric_limits<double>::infinity();

    std::vector<std::vector<AutoCurvePoint>> curves {
        { { 4.0, 0.7, 0.0 } },                                              // one point
        { { 0.0, 0.2, 0.8 }, { 8.0, 0.9, -0.8 } },                          // one segment, bent
        { { 0.0, 0.1, 0.0 }, { 4.0, 0.8, 0.0 }, { 4.0, 0.3, 0.0 }, { 9.0, 0.6, 0.0 } },  // a step
        { { 2.0, 0.4, 0.0 }, { 2.0, 0.5, 0.0 }, { 2.0, 0.6, 0.0 } },        // no span at all
    };

    for (size_t c = 0; c < curves.size(); ++c)
    {
        auto points = curves[c];
        normaliseAutoCurve (points);
        const std::string label = "curve " + std::to_string (c);

        // Documented answer: the first point's value. A defined value matters
        // more than which one, since the alternative is a read past the end
        // of the list on the audio thread, but it is pinned so that changing
        // it has to be a decision.
        checkClose (autoCurveValueAt (points, nan), points.front().value, 0.0,
                    label + ": a NaN beat does not read the first point");

        // An infinity is a different question and must not get the same answer.
        // A curve holds flat outside the span it covers, so a beat infinitely
        // late is the last point's value: that is what every finite beat out
        // to 1e300 already read, and reading the first point instead put a
        // discontinuity at infinity into the one function in this header whose
        // whole job is to hold flat out there. Walked out towards it for that
        // reason rather than asserted at infinity alone.
        for (double away : { 1.0, 1.0e6, 1.0e300, inf })
        {
            checkClose (autoCurveValueAt (points, points.back().beat + away), points.back().value, 0.0,
                        label + ": a beat far ahead does not read the last point, "
                            + std::to_string (away) + " past the end");
            checkClose (autoCurveValueAt (points, points.front().beat - away), points.front().value, 0.0,
                        label + ": a beat far behind does not read the first point, "
                            + std::to_string (away) + " before the start");
        }

        // And whatever comes back is usable: a NaN reaching a parameter write
        // would be a plugin handed a value it is entitled to do anything with.
        check (std::isfinite (autoCurveValueAt (points, nan)), label + ": a NaN beat came back as a NaN");
        check (std::isfinite (autoControlValue (AutoTargetKind::insertPan,
                                                autoCurveValueAt (points, nan))),
               label + ": a NaN beat reached a control as a NaN");
    }

    // An empty curve reads its fallback whatever the beat is, including a beat
    // that is not a number, because the empty test comes first.
    checkClose (autoCurveValueAt ({}, nan, 0.42), 0.42, 0.0, "an empty curve at a NaN beat lost its fallback");
}

static void testSharedBeats()
{
    std::printf ("points sharing a beat\n");

    // Two points at one beat is how an instant jump is drawn. The last one
    // wins from that beat on, and the value just before it is the one the
    // segment before was heading for.
    std::vector<AutoCurvePoint> step { { 0.0, 0.0, 0.0 }, { 4.0, 1.0, 0.0 },
                                       { 4.0, 0.0, 0.0 }, { 8.0, 0.5, 0.0 } };
    normaliseAutoCurve (step);
    check (step.size() == 4, "normalising dropped a point stacked on a beat");

    checkClose (autoCurveValueAt (step, 4.0), 0.0, 1.0e-12, "the step did not land on the beat");
    checkClose (autoCurveValueAt (step, 3.999999), 1.0, 1.0e-5, "the approach to the step is wrong");
    checkClose (autoCurveValueAt (step, 6.0), 0.25, 1.0e-12, "the segment after the step is wrong");
    checkInvariants (step, "a step");

    // Three on one beat, which a double click produces. Still the last.
    std::vector<AutoCurvePoint> three { { 0.0, 0.1, 0.0 }, { 4.0, 0.2, 0.0 },
                                        { 4.0, 0.3, 0.0 }, { 4.0, 0.4, 0.0 },
                                        { 9.0, 0.9, 0.0 } };
    normaliseAutoCurve (three);
    checkClose (autoCurveValueAt (three, 4.0), 0.4, 1.0e-12, "three on a beat did not read the last");
    checkInvariants (three, "three on a beat");

    // Every point on the same beat, which is a curve with nowhere to go. It
    // must read as a step rather than dividing by a zero span: the first of
    // the stack on the approach, the last of it from the beat onwards, which
    // is the same rule as every other stacked beat above rather than a
    // special case for this one.
    std::vector<AutoCurvePoint> all { { 2.0, 0.1, 0.0 }, { 2.0, 0.6, 0.0 }, { 2.0, 0.3, 0.0 } };
    normaliseAutoCurve (all);
    checkClose (autoCurveValueAt (all, -5.0), 0.1, 0.0, "a curve with no span misreads its approach");
    checkClose (autoCurveValueAt (all,  2.0), 0.3, 0.0, "a curve with no span misreads its own beat");
    checkClose (autoCurveValueAt (all,  5.0), 0.3, 0.0, "a curve with no span misreads afterwards");
}

static void testNormalise()
{
    std::printf ("normalising a point list\n");

    // Points added out of order, which is what drawing right to left does.
    std::vector<AutoCurvePoint> shuffled { { 8.0, 0.8, 0.0 }, { 0.0, 0.1, 0.5 },
                                           { 16.0, 0.2, 0.0 }, { 4.0, 0.4, -0.5 } };
    auto sorted = shuffled;
    normaliseAutoCurve (sorted);

    check (sorted.size() == shuffled.size(), "normalising lost a point");
    check (sorted[0].beat == 0.0 && sorted[1].beat == 4.0
           && sorted[2].beat == 8.0 && sorted[3].beat == 16.0, "normalising did not sort");

    // The bend travels with its own point, not with the position it ended up
    // in. Getting this wrong would shape the wrong segments.
    checkClose (sorted[0].bend, 0.5, 0.0, "a bend was left behind by the sort");
    checkClose (sorted[1].bend, -0.5, 0.0, "a bend was left behind by the sort");
    checkInvariants (sorted, "sorted from shuffled");

    // Order within one beat is the order given, so a point drawn on top of
    // another lands after it rather than somewhere decided by the sort, and
    // which of them the curve reads at that beat is therefore decided by the
    // drawing rather than by the standard library.
    //
    // The list is long enough on purpose. An unstable sort still happens to
    // preserve order on a handful of elements, because the implementation
    // falls back to an insertion sort below a threshold, so a short list
    // cannot tell a stable sort from an unstable one.
    std::vector<AutoCurvePoint> stacked;
    for (int beat = 0; beat < 16; ++beat)
        for (int k = 0; k < 8; ++k)
            stacked.push_back ({ (double) (15 - beat), 0.05 + 0.1 * k, 0.0 } );

    auto stackedSorted = stacked;
    normaliseAutoCurve (stackedSorted);

    check (stackedSorted.size() == stacked.size(), "normalising lost a stacked point");
    for (size_t i = 0; i < stackedSorted.size(); ++i)
    {
        // Beats ascending, and within each beat the eight values in the order
        // they were given.
        const double wantBeat  = (double) (i / 8);
        const double wantValue = 0.05 + 0.1 * (double) (i % 8);
        checkClose (stackedSorted[i].beat, wantBeat, 0.0,
                    "the sort put a stacked point on the wrong beat");
        checkClose (stackedSorted[i].value, wantValue, 1.0e-15,
                    "the sort reordered points sharing a beat");
    }

    // Out of range values and bends are brought in rather than refused: an
    // older or damaged file should load as something playable.
    std::vector<AutoCurvePoint> wild { { 0.0, -3.0, -9.0 }, { 4.0, 7.0, 9.0 } };
    normaliseAutoCurve (wild);
    checkClose (wild[0].value, 0.0, 0.0, "a value below range was not clamped");
    checkClose (wild[1].value, 1.0, 0.0, "a value above range was not clamped");
    checkClose (wild[0].bend, -1.0, 0.0, "a bend below range was not clamped");
    checkClose (wild[1].bend, 1.0, 0.0, "a bend above range was not clamped");

    // Anything that is not a number goes, because sorting a list with a NaN
    // in it is undefined behaviour and the sanitizers would be right to say so.
    std::vector<AutoCurvePoint> nasty { { 0.0, 0.5, 0.0 },
                                        { std::nan (""), 0.5, 0.0 },
                                        { 4.0, std::nan (""), 0.0 },
                                        { 6.0, 0.5, std::nan ("") },
                                        { std::numeric_limits<double>::infinity(), 0.5, 0.0 },
                                        { 8.0, 0.5, 0.0 } };
    normaliseAutoCurve (nasty);
    check (nasty.size() == 2, "normalising kept a point that is not a number");
    checkInvariants (nasty, "after dropping the nonsense");

    // The cap, so that a damaged file cannot hand the audio thread any length
    // of list it likes.
    std::vector<AutoCurvePoint> many;
    for (size_t i = 0; i < kMaxAutoCurvePoints + 500; ++i)
        many.push_back ({ (double) i, 0.5, 0.0 });
    normaliseAutoCurve (many);
    check (many.size() == kMaxAutoCurvePoints, "the point cap was not applied");

    // Which four thousand are kept, and that is not the same check. The list
    // above arrives already in beat order, so it cannot tell a cap applied
    // after the sort from one applied before it: both leave four thousand
    // points in ascending order. Shuffled, the difference is the whole curve.
    // Capping first keeps four thousand points chosen by whatever order the
    // file happened to store them in, which takes the gaps out of the middle
    // of the curve; capping after the sort drops the tail, which is what the
    // span the curve covers is supposed to mean.
    std::vector<AutoCurvePoint> backwards;
    for (size_t i = kMaxAutoCurvePoints + 500; i > 0; --i)
        backwards.push_back ({ (double) (i - 1), 0.5 + 0.0001 * (double) (i % 3), 0.0 });
    normaliseAutoCurve (backwards);
    check (backwards.size() == kMaxAutoCurvePoints, "the point cap was not applied to a reversed list");
    checkClose (autoCurveLastBeat (backwards), (double) (kMaxAutoCurvePoints - 1), 0.0,
                "the cap kept points chosen by file order rather than the earliest beats");
    for (size_t i = 0; i < backwards.size(); ++i)
        if (backwards[i].beat != (double) i)
        {
            fail ("the cap did not keep the earliest beats, at index " + std::to_string (i));
            break;
        }

    // Interleaved rather than merely reversed, which is what a hand edited or
    // partly re-sorted file looks like: the surviving beats must still be the
    // lowest ones present rather than every other one.
    std::vector<AutoCurvePoint> woven;
    for (size_t i = 0; i < kMaxAutoCurvePoints + 500; ++i)
        woven.push_back ({ (double) ((i * 7919) % (kMaxAutoCurvePoints + 500)), 0.5, 0.0 });
    normaliseAutoCurve (woven);
    check (woven.size() == kMaxAutoCurvePoints, "the point cap was not applied to a woven list");
    checkClose (autoCurveLastBeat (woven), (double) (kMaxAutoCurvePoints - 1), 0.0,
                "the cap on a woven list did not keep the earliest beats");

    // Normalising twice is the same as once, which is what lets every edit
    // path call it without having to know whether somebody already did.
    auto once = shuffled;
    normaliseAutoCurve (once);
    auto twice = once;
    normaliseAutoCurve (twice);
    check (once == twice, "normalising is not idempotent");

    // And the last beat, which is what the interface sizes a curve by.
    checkClose (autoCurveLastBeat (once), 16.0, 0.0, "the last beat is wrong");
    checkClose (autoCurveLastBeat ({}), 0.0, 0.0, "an empty curve has a last beat");
}

static void testRandom()
{
    std::printf ("randomly generated curves\n");

    // Hand picked cases check what was thought of. These check what was not:
    // every combination of point count, spacing, stacking and bend that the
    // generator can reach, against the properties above.
    std::mt19937 rng (0x9e3779b9);
    std::uniform_int_distribution<int> countOf (0, 9);
    std::uniform_real_distribution<double> beatOf (-4.0, 24.0);
    std::uniform_real_distribution<double> valueOf (0.0, 1.0);
    std::uniform_real_distribution<double> bendOf (-1.3, 1.3);
    std::uniform_int_distribution<int> stackOf (0, 3);

    for (int trial = 0; trial < 1200; ++trial)
    {
        std::vector<AutoCurvePoint> points;
        const int n = countOf (rng);

        for (int i = 0; i < n; ++i)
        {
            // Sometimes on a beat another point already uses, which is the
            // case the lookup has to get right and the one a mouse produces.
            const double beat = (! points.empty() && stackOf (rng) == 0)
                                  ? points[(size_t) (rng() % points.size())].beat
                                  : beatOf (rng);
            points.push_back ({ beat, valueOf (rng), bendOf (rng) });
        }

        normaliseAutoCurve (points);
        checkInvariants (points, "random curve " + std::to_string (trial));

        if (failures > 20)
        {
            std::printf ("  (stopping early, too many failures)\n");
            return;
        }
    }
}

static void testFarOut()
{
    std::printf ("curves far out in the arrangement\n");

    // A curve at bar four thousand, where a beat is a large number and the
    // difference between two of them is a small one. The division that finds
    // the position within a segment is where that loses precision, so the
    // exactness at the points is checked out there too.
    for (double origin : { 0.0, 1.0e3, 1.0e5, 1.0e7 })
    {
        std::vector<AutoCurvePoint> points { { origin, 0.2, 0.7 },
                                             { origin + 0.25, 0.9, -0.7 },
                                             { origin + 64.0, 0.1, 0.0 } };
        normaliseAutoCurve (points);

        for (auto& p : points)
            checkClose (autoCurveValueAt (points, p.beat), p.value, 1.0e-12,
                        "a point far out in the arrangement is not exact");

        // And still bounded and in range across the whole span.
        for (int i = 0; i <= 5000; ++i)
        {
            const double beat = origin + 64.0 * i / 5000.0;
            const double v = autoCurveValueAt (points, beat);
            check (v >= 0.0 && v <= 1.0, "a far out curve left 0..1");
        }
    }
}

// ---------------------------------------------------------------------------
// What a curve reading means for each kind of target.
//
// This is the quietest arithmetic in the feature. A fader whose automation
// cannot reach the top, or a pan whose automation is off centre by a hair,
// produces a mix that is subtly wrong and a number that looks reasonable,
// which is the failure this codebase has been bitten by before.

static void testControlRanges()
{
    std::printf ("the range each kind of target has\n");

    const AutoTargetKind kinds[] = { AutoTargetKind::channelParam, AutoTargetKind::insertVolume,
                                     AutoTargetKind::insertPan,    AutoTargetKind::insertFxParam };

    for (auto kind : kinds)
    {
        const std::string k = "kind " + std::to_string ((int) kind);

        // A curve reading and the control value it means are the same journey
        // in both directions, or a new curve would not start where the control
        // it is aimed at is already sitting.
        for (int i = 0; i <= 1000; ++i)
        {
            const double v = i / 1000.0;
            checkClose (autoCurveValueFor (kind, (double) autoControlValue (kind, v)), v, 1.0e-6,
                        k + ": the round trip through the control range moved the value");
        }

        // The ends of the curve are the ends of the control's travel.
        checkClose (autoCurveValueFor (kind, (double) autoControlValue (kind, 0.0)), 0.0, 1.0e-9,
                    k + ": the bottom of the curve is not the bottom of the travel");
        checkClose (autoCurveValueFor (kind, (double) autoControlValue (kind, 1.0)), 1.0, 1.0e-9,
                    k + ": the top of the curve is not the top of the travel");

        // Nothing out of range survives in either direction, since a damaged
        // project file reaches both of these.
        for (double wild : { -5.0, -1.0e9, 2.0, 1.0e9 })
        {
            const double back = autoCurveValueFor (kind, wild);
            check (back >= 0.0 && back <= 1.0, k + ": an out of range control value was not clamped");
        }

        check (std::isfinite (autoControlValue (kind, std::nan (""))),
               k + ": a NaN reading was not contained");

        // Which value a NaN reading becomes, not merely that it is finite.
        // Pointing it at the top of the travel instead of the bottom passed
        // the finiteness check, and on a fader that is a strip jumping to
        // +10 dB rather than to silence.
        checkClose ((double) autoControlValue (kind, std::nan ("")),
                    (double) autoControlValue (kind, 0.0), 0.0,
                    k + ": a NaN reading does not land at the bottom of the travel");

        // A reading out of range going in, which the inverse direction was
        // already checked for and this one was not. The clamp here is what
        // stands between a curve value that should not exist and a control
        // write, and an insert's pan is the case that shows it: twice a
        // reading of two, less one, is three.
        for (double wild : { -5.0, -1.0e9, 1.5, 2.0, 1.0e9 })
        {
            const double out = (double) autoControlValue (kind, wild);
            const double low = (double) autoControlValue (kind, 0.0);
            const double high = (double) autoControlValue (kind, 1.0);
            check (out >= std::min (low, high) && out <= std::max (low, high),
                   k + ": an out of range reading left the control's travel ("
                       + std::to_string (out) + " from " + std::to_string (wild) + ")");
        }
        checkClose (autoCurveValueFor (kind, std::nan ("")), 0.0, 0.0,
                    k + ": a NaN control value was not contained");
    }

    // The named positions, so that changing a range has to be a decision
    // rather than an accident.
    //
    // Which of these checks is load bearing is worth being exact about,
    // because the comment here used to credit the wrong one. It said the
    // decibel check was the strengthening and dismissed the comparison
    // against the range's own constant as two numbers in the same file
    // agreeing. It is the other way round.
    //
    // The decibel check cannot see a curve that overshoots the top of the
    // travel, because FaderLaw::positionToDb clamps its argument before it
    // branches: it answers exactly +10 dB for a position of 1, of 1.25, of 2
    // and of a billion alike. So it catches an undershoot and is blind to an
    // overshoot, which is the direction a return of the old 1.25 travel would
    // come from. The comparison against FaderLaw::maxPosition is what catches
    // that, and a mutation scaling both directions of the conversion by 1.25
    // was caught by that line alone.
    //
    // Both are kept, one for each direction of the error, and the overshoot
    // is now also asserted on the raw position where the law's clamp cannot
    // reach it.
    const double curveAtTop = (double) autoControlValue (AutoTargetKind::insertVolume, 1.0);

    checkClose (curveAtTop, FaderLaw::maxPosition, 1.0e-9,
                "a curve at the top does not reach the top of the fader");
    check (curveAtTop <= FaderLaw::maxPosition,
           "a curve at the top overshoots the fader's travel, where the law's clamp would hide it");
    checkClose (FaderLaw::positionToDb (curveAtTop), FaderLaw::ceilingDb, 1.0e-9,
                "a curve at the top is not the fader's ceiling");
    checkClose ((double) autoControlValue (AutoTargetKind::insertVolume, 0.0),
                0.0, 0.0, "a curve at the bottom does not silence the fader");
    check (FaderLaw::positionToGain (autoControlValue (AutoTargetKind::insertVolume, 0.0)) == 0.0,
           "a curve at the bottom is not exact silence");
    checkClose (autoCurveValueFor (AutoTargetKind::insertVolume, FaderLaw::unityPosition),
                FaderLaw::unityPosition, 1.0e-9,
                "the resting fader does not come back as its own position in a curve");
    checkClose (FaderLaw::positionToDb (autoControlValue (AutoTargetKind::insertVolume,
                                            autoCurveValueFor (AutoTargetKind::insertVolume,
                                                               FaderLaw::unityPosition))),
                0.0, 1.0e-9, "a curve drawn at the resting fader does not play back at 0 dB");

    checkClose ((double) autoControlValue (AutoTargetKind::insertPan, 0.5), 0.0, 1.0e-9,
                "the middle of a pan curve is not centre");
    checkClose ((double) autoControlValue (AutoTargetKind::insertPan, 0.0), -1.0, 1.0e-9,
                "the bottom of a pan curve is not hard left");
    checkClose ((double) autoControlValue (AutoTargetKind::insertPan, 1.0), 1.0, 1.0e-9,
                "the top of a pan curve is not hard right");

    // A plugin parameter is already normalised, so the mapping is the identity
    // and must stay exactly that rather than approximately.
    for (auto kind : { AutoTargetKind::channelParam, AutoTargetKind::insertFxParam })
        for (int i = 0; i <= 1000; ++i)
        {
            const double v = i / 1000.0;
            checkClose ((double) autoControlValue (kind, v), v, 1.0e-7,
                        "a plugin parameter is not passed through unchanged");
        }
}

int main()
{
    std::printf ("automation curve\n");
    testShape();
    testHandPicked();
    theBendShapesTheSegment();
    aBeatThatIsNotANumber();
    testSharedBeats();
    testNormalise();
    testFarOut();
    testControlRanges();
    testRandom();

    if (failures == 0)
        std::printf ("all automation curve checks passed\n");
    else
        std::printf ("%d automation curve checks FAILED\n", failures);

    return failures == 0 ? 0 : 1;
}
