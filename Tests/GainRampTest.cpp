// ---------------------------------------------------------------------------
// Checks what a moving gain actually does to the signal it is multiplying.
//
// This is the thing in a mixer least able to announce that it is wrong. A gain
// ramped over the wrong span, or over a span that quietly depends on the
// buffer size, does not error, does not look wrong on a meter, and sounds like
// the mix. So the properties below are about the audio rather than about the
// formula:
//
//   * THE ARTIFACT ITSELF IS MEASURED. A gain held constant across a block and
//     stepped between blocks is a zero order hold of the control, and the
//     derivation in GainRamp.h says what that puts into the signal: sidebands
//     at multiples of the block rate either side of every component of it, at
//     dg/(2 pi k) of the signal entering the gain. The measurement is checked
//     against that derivation on the stepped version first, and only then
//     turned on the ramped one. A check that only looked at the ramp's shape
//     could not say whether the ramp was worth having.
//
//   * AGAINST THE IDEAL, NOT AGAINST A FLOOR THIS TEST CHOSE. The ramped
//     version is compared with a gain that moves continuously, computed per
//     sample with no blocks at all, so the comparison does not depend on the
//     measurement's own noise floor. That is the trap `Fx/WaveFolder.h`
//     records: a window whose sidelobes sit at -55 dB makes every reading -55
//     dB however good the thing being measured is.
//
//   * BLOCK SIZE INVARIANCE, BIT FOR BIT. The same gesture at twelve buffer
//     sizes from 1 to 2048 has to give the same samples. Playback and export
//     are two paths over the same graph here, so a smoothing time that
//     depended on the buffer size would make a bounce differ from what was
//     heard, which CLAUDE.md calls among the worst bugs a studio can have. It
//     is also the check that caught the first version of this very change,
//     which applied one ramp across each block and so stretched any move that
//     arrived early across the whole buffer: 42.7 ms at 2048 samples for a
//     move that should take five.
//
//   * NO DISCONTINUITY AT A BLOCK BOUNDARY, measured as a boundary against the
//     inside of a block rather than in absolute terms. A ramp whose state is
//     not carried across blocks looks perfect inside a block.
//
//   * EXACT ARRIVAL AND EXACT STEADINESS, as bitwise equality, because a gain
//     that merely approaches its target leaves a mute 100 dB down rather than
//     silent and a steady mix irreproducible. Both halves of that: arriving
//     lands exactly, and nearly arrived does not report itself settled, which
//     is the half with the consequence because the engine stops advancing a
//     ramp it believes has arrived.
//
//   * AND THE TWO SPANS, PINNED, because every other check here takes its
//     expectation from the span it is checking and so cannot see one move. A
//     factor of four in the level span changes the sound of every fader, mute
//     and solo in the studio and reads identically everywhere else below.
//
//   ./Tests/run.sh
// ---------------------------------------------------------------------------

#include "GainRamp.h"
#include "PanLaw.h"
#include "RealFFT.h"

#include <algorithm>
#include <complex>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

static int failures = 0;

// Capped, because a property checked over thousands of samples can fail
// thousands of times and nobody reads past the first few. The count is still
// complete and is what the exit code comes from.
static void fail (const std::string& what)
{
    ++failures;

    if (failures <= 20)
        std::printf ("  FAIL  %s\n", what.c_str());
    else if (failures == 21)
        std::printf ("  ... further failures not printed\n");
}

static void check (bool ok, const std::string& what)
{
    if (! ok)
        fail (what);
}

/** A figure in exponential form, for the quantities in here that are fractions
    of one step. `std::to_string` gives six decimal places, which prints every
    one of them as a flat zero and so says nothing in the message that is
    supposed to report what went wrong. */
static std::string exponential (double v)
{
    char buffer[32];
    std::snprintf (buffer, sizeof (buffer), "%.3e", v);

    return buffer;
}

static const double pi = 3.14159265358979323846;

// ---------------------------------------------------------------------------
// The mixer's own arithmetic, written out once so that every check below is
// measuring what the engine does rather than something near it: the control is
// read once a block, and the ramp advances a sample at a time within it.

struct Gesture
{
    struct Point { int atSample; double target; };   // the target from here on

    std::vector<Point> points;

    double targetAt (int sample) const
    {
        double t = points.empty() ? 0.0 : points.front().target;

        for (const auto& p : points)
            if (sample >= p.atSample)
                t = p.target;

        return t;
    }
};

static std::vector<double> rampedGains (const Gesture& g, double start, double step,
                                        int totalSamples, int blockSize)
{
    std::vector<double> out;
    out.reserve ((size_t) totalSamples);

    GainRamp::Ramp ramp { start };

    for (int at = 0; at < totalSamples; at += blockSize)
    {
        const int    n      = std::min (blockSize, totalSamples - at);
        const double target = g.targetAt (at);   // the atomic, loaded once a block

        for (int i = 0; i < n; ++i)
            out.push_back (ramp.next (target, step));
    }

    return out;
}

/** What the mixer did before any of this: one constant per block. */
static std::vector<double> steppedGains (const Gesture& g, int totalSamples, int blockSize)
{
    std::vector<double> out;
    out.reserve ((size_t) totalSamples);

    for (int at = 0; at < totalSamples; at += blockSize)
    {
        const int    n     = std::min (blockSize, totalSamples - at);
        const double value = g.targetAt (at);

        for (int i = 0; i < n; ++i)
            out.push_back (value);
    }

    return out;
}

// ---------------------------------------------------------------------------
// Measurement
//
// A Hann window, and the reason is the lesson in CLAUDE.md about a window's
// own sidelobes becoming the floor of every reading. Rectangular was tried
// first and its floor was -49 dB, because the gain at one end of the window is
// not the gain at the other and the wrap is a step: that is the same order as
// the artifact being measured, so nothing could be seen. A Hann window's
// sidelobes fall 18 dB an octave, and the sidebands here sit 48 bins from the
// carrier, which puts its floor far below anything that matters.
//
// Its coherent gain is a half, which is divided out, so what comes back is the
// amplitude of a component as it is in the signal.

static double windowedMagnitude (const std::vector<double>& x, double cyclesInWindow)
{
    const double n = (double) x.size();
    double re = 0.0, im = 0.0, weight = 0.0;

    for (size_t i = 0; i < x.size(); ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (double) i / n);
        const double phase = 2.0 * pi * cyclesInWindow * (double) i / n;

        re += w * x[i] * std::cos (phase);
        im -= w * x[i] * std::sin (phase);
        weight += w;
    }

    // Twice, because a real sinusoid of amplitude A puts A/2 at each of its
    // two bins, so without this every reading is 6 dB low. The derivation it
    // is checked against is in amplitude, and the first version of this
    // measurement was exactly 6 dB under it for this reason alone.
    return 2.0 * std::sqrt (re * re + im * im) / weight;
}

static double toDb (double amplitude)
{
    return amplitude > 0.0 ? 20.0 * std::log10 (amplitude) : -1000.0;
}

// ---------------------------------------------------------------------------
// 1. The artifact, measured, and the measurement checked against the
//    derivation before any of it is trusted.

static void checkTheArtifact()
{
    const double rate        = 48000.0;
    const int    blockSize   = 512;
    const int    window      = 24576;            // 48 blocks, half a second
    const double fadeSeconds = 1.0;

    // Whole cycles in the window, so the component sits exactly on a bin, and
    // deliberately NOT a whole number of cycles per BLOCK.
    //
    // That second condition was learned the hard way and is the reason this
    // measurement exists in the shape it does. The first version used 480
    // cycles, which is exactly 10 per 512 sample block, and read the stepped
    // gain's sidebands at -300 dB: a signal that repeats every block,
    // multiplied by a gain that is constant within every block, puts nothing
    // at all at a neighbouring bin, because over one block two different bins
    // are orthogonal. The staircase was there and the measurement could not
    // see it. It is the same fault as the one in `Synth/WaveTable.h`'s notes,
    // a test waveform that does not exercise the thing under test.
    const double carrierCycles = 481.0;                                  // 939.5 Hz
    const double blockCycles   = (double) window / (double) blockSize;   // 48, i.e. 93.75 Hz

    const int    total = (int) (rate * fadeSeconds);
    const double step  = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);

    // The fade is written as a target that moves every block, because that is
    // what a volume automation curve is: the lane is read once a block and the
    // figure written into the atomic the mixer loads.
    Gesture fade;
    for (int at = 0; at < total; at += blockSize)
        fade.points.push_back ({ at, 1.0 - (double) at / (double) total });

    const auto stepped = steppedGains (fade, total, blockSize);
    const auto ramped  = rampedGains  (fade, 1.0, step, total, blockSize);

    std::vector<double> ideal ((size_t) total);
    for (int i = 0; i < total; ++i)
        ideal[(size_t) i] = 1.0 - (double) i / (double) total;

    // How far the gain moves in one block, which is what the derivation is in
    // terms of.
    const double perBlock = (double) blockSize / (double) total;

    // A window starting a quarter of the way into the fade, on a block
    // boundary, so neither end of the fade is in shot.
    const int from = (total / 4 / blockSize) * blockSize;

    struct Case { const char* name; const std::vector<double>* gains; };
    const Case cases[] = { { "ideal", &ideal }, { "stepped", &stepped }, { "ramped", &ramped } };

    double sidebandDb[3] = { 0.0, 0.0, 0.0 };

    for (int c = 0; c < 3; ++c)
    {
        std::vector<double> signal ((size_t) window);

        for (int i = 0; i < window; ++i)
        {
            const double phase = 2.0 * pi * carrierCycles * (double) i / (double) window;
            signal[(size_t) i] = std::sin (phase) * (*cases[c].gains)[(size_t) (from + i)];
        }

        const double lower = windowedMagnitude (signal, carrierCycles - blockCycles);
        const double upper = windowedMagnitude (signal, carrierCycles + blockCycles);

        // Absolute, because the signal entering the gain has an amplitude of
        // one, which is exactly what the derivation is relative to. Dividing
        // by the measured carrier instead would divide by the fade itself.
        sidebandDb[c] = toDb (std::max (lower, upper));

        std::printf ("  %-8s first sideband at %7.2f dB of the signal\n",
                     cases[c].name, sidebandDb[c]);
    }

    const double predicted = GainRamp::stepSidebandDb (perBlock, 1);
    std::printf ("  the derivation says the stepped one should be %7.2f dB, which is %.4f dB away\n",
                 predicted, std::abs (sidebandDb[1] - predicted));

    // The measurement against the derivation. If these disagree then either
    // the derivation in the header is wrong or this transform is, and until
    // they agree no reading here means anything.
    //
    // The bound comes from what the two actually agree to, 0.004 dB, rather
    // than from a round number. A decibel of slack is 250 times that, and
    // what fits in the gap is a constant in the derivation being wrong by a
    // few per cent: pi written as 3 moves this reading by 0.40 dB and passed a
    // bound of one. Thirteen times the observed agreement is loose enough that
    // only a changed derivation or a changed transform can fail it, which is
    // what the check is for.
    check (std::abs (sidebandDb[1] - predicted) < 0.05,
           "the measured sideband of a per block constant gain disagrees with the derivation: measured "
               + std::to_string (sidebandDb[1]) + " dB, derived " + std::to_string (predicted) + " dB");

    // The ideal is the floor of this measurement, and it has to be far below
    // the thing being measured or nothing above means anything. That is the
    // check `Fx/WaveFolder.h` records the absence of: a probe whose window
    // sidelobes sat at -58 dB read -55 dB however much oversampling was thrown
    // at it.
    check (sidebandDb[0] < sidebandDb[1] - 40.0,
           "the measurement's own floor is within 40 dB of the artifact, so it cannot see it: floor "
               + std::to_string (sidebandDb[0]) + " dB, artifact " + std::to_string (sidebandDb[1]) + " dB");

    // AND THE LIMIT OF WHAT THE RAMP DOES, WHICH IS WHY THIS CHECK IS HERE
    // RATHER THAN A CLAIM IN A COMMENT.
    //
    // A ramp does not improve this reading and is not expected to. The target
    // comes from a control read once a block, and a slew limiter travels the
    // whole of a fader in five milliseconds, which at a 512 sample buffer is
    // less than half a block: so it arrives at each block's target within a
    // few samples and then holds, and what it holds is the same staircase.
    // What the ramp removes is the discontinuity at the joins, which is what
    // the next check measures, and that is the part that is audible as a click
    // rather than as a buzz.
    //
    // Removing the staircase itself needs the target to move within the block,
    // which means reading an automation curve per sample rather than per
    // block. Ardour does exactly that, fetching the curve into a per sample
    // buffer and filtering that (amp.cc:106-116), and it is the next step
    // here. It is recorded in Research/BACKLOG.md rather than attempted
    // tonight, because the automation writer is a different mechanism from
    // the mixer's gains.
    //
    // Asserted as "no worse" so that the limit is pinned rather than
    // described: if a later change does improve it, this fails and somebody
    // reads this comment.
    check (sidebandDb[2] < sidebandDb[1] + 0.5,
           "the ramp made the once per block staircase worse: ramped " + std::to_string (sidebandDb[2])
               + " dB against stepped " + std::to_string (sidebandDb[1]) + " dB");

    // The derivation's own shape, since the header publishes it: 6 dB for
    // every doubling of the gain change per block, and 6 dB down for each
    // doubling of the sideband order.
    check (std::abs ((GainRamp::stepSidebandDb (perBlock * 2.0, 1) - predicted) - 6.0206) < 1.0e-3,
           "the derivation does not scale at 6 dB per doubling of the gain change per block");
    check (std::abs ((GainRamp::stepSidebandDb (perBlock, 2) - predicted) + 6.0206) < 1.0e-3,
           "the derivation does not fall at 6 dB per doubling of the sideband order");

    // Which direction the gain moved cannot matter, and that is not a
    // formality: the everyday case is a fader going DOWN, so the figure the
    // engine's own gesture hands this is negative, and everything measured
    // above hands it a positive one. A derivation that read a fade out as
    // silent would have reported the one artifact this header exists to
    // describe as absent, for half of all the moves there are.
    const double downward = GainRamp::stepSidebandDb (-perBlock, 1);

    check (std::abs (downward - predicted) < 1.0e-12,
           "the derivation reads a gain moving down differently from the same move up: "
               + std::to_string (downward) + " dB against " + std::to_string (predicted) + " dB");

    // A gain that is not moving puts nothing anywhere, and has to be reported
    // as far below everything rather than as a level. This figure is read in
    // decibels relative to the signal, where zero is the loudest it can be, so
    // a floor written as zero would report a still fader as the worst case
    // there is.
    check (GainRamp::stepSidebandDb (0.0, 1) < -300.0,
           "a gain that does not move is not reported as putting nothing into the signal: "
               + std::to_string (GainRamp::stepSidebandDb (0.0, 1)) + " dB");

    // And a nonsense sideband order gives a number, for the same reason
    // stepPerSample guards its two inputs: whatever is measuring prints this
    // beside its own readings, and an infinity or a NaN there would spread
    // into every figure next to it rather than announcing itself.
    for (int k : { -2, -1, 0, 1, 2, 7 })
        check (std::isfinite (GainRamp::stepSidebandDb (perBlock, k)),
               "the derivation is not a usable number at sideband order " + std::to_string (k));
}

// ---------------------------------------------------------------------------
// 1b. What the ramp is actually for: a control being moved by hand.
//
// This is the case that matters daily and it is not the same case as an
// automation curve. A fader being dragged is written by the interface at its
// own rate, tens of times a second, so what reaches the mixer is a sequence of
// JUMPS rather than a smooth curve. Applied flat across a block each jump is a
// step in the gain, and a step is a click: its spectrum falls at only 6 dB per
// octave, so it is heard across the whole band at roughly the level of
// whatever was playing. Sixty of those a second is the sound of dragging a
// fader.
//
// Two things are measured, and the second is the one that cannot be argued
// with: the largest jump the gain makes in one sample, which is what a click
// is, and how much of the error against a smooth drag lands high up the band,
// which is where a click is heard and a fader move is not.

static void checkAFaderBeingDragged()
{
    const double rate      = 48000.0;
    const int    blockSize = 512;
    const int    total     = 32768;          // a power of two, for the transform

    // Unity to silence over a third of a second, written by the interface
    // every 800 samples, which is 60 times a second.
    const int    dragSamples = (int) (rate * 0.3);
    const int    uiPeriod    = 800;
    const double step        = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);

    Gesture drag;
    for (int at = 0; at <= dragSamples; at += uiPeriod)
        drag.points.push_back ({ at, std::max (0.0, 1.0 - (double) at / (double) dragSamples) });
    drag.points.push_back ({ dragSamples, 0.0 });

    const auto stepped = steppedGains (drag, total, blockSize);
    const auto ramped  = rampedGains  (drag, 1.0, step, total, blockSize);

    // What the drag was asking for: the straight line it was drawn along.
    std::vector<double> ideal ((size_t) total);
    for (int i = 0; i < total; ++i)
        ideal[(size_t) i] = std::max (0.0, 1.0 - (double) i / (double) dragSamples);

    struct Case { const char* name; const std::vector<double>* gains; double jump, highDb; };
    Case cases[] = { { "ideal", &ideal, 0.0, 0.0 },
                     { "stepped", &stepped, 0.0, 0.0 },
                     { "ramped", &ramped, 0.0, 0.0 } };

    RealFFT fft (total);
    std::vector<std::complex<double>> bins ((size_t) fft.getNumBins());

    // Above 2 kHz, which is well clear of the drag itself and of the
    // interface's own rate and its first few harmonics, and is squarely where
    // a click is heard.
    const int firstHighBin = (int) (2000.0 * (double) total / rate);

    for (auto& c : cases)
    {
        for (size_t i = 1; i < c.gains->size(); ++i)
            c.jump = std::max (c.jump, std::abs ((*c.gains)[i] - (*c.gains)[i - 1]));

        std::vector<float> error ((size_t) total);
        for (int i = 0; i < total; ++i)
            error[(size_t) i] = (float) ((*c.gains)[(size_t) i] - ideal[(size_t) i]);

        fft.forward (error.data(), bins.data());

        double energy = 0.0;
        for (int k = firstHighBin; k < fft.getNumBins(); ++k)
            energy += std::norm (bins[(size_t) k]);

        // Root mean square of the part of the error above 2 kHz, as a
        // proportion of full scale.
        c.highDb = toDb (std::sqrt (2.0 * energy) / (double) total);

        std::printf ("  %-8s largest change in one sample %.6f, error above 2 kHz %7.2f dB\n",
                     c.name, c.jump, c.highDb);
    }

    // The click, as the gain step that causes it. The ramp cannot move faster
    // than its slew rate by construction, so this is really a check that the
    // interface's jumps are bigger than that, which is what makes the whole
    // thing worth doing: if a drag moved the gain by less than the slew rate
    // per sample there would be nothing to smooth.
    check (cases[1].jump > cases[2].jump * 8.0,
           "a dragged fader does not step further than the ramp allows, so there is nothing to fix: "
               "stepped " + std::to_string (cases[1].jump) + ", ramped " + std::to_string (cases[2].jump));

    check (cases[2].jump <= step * (1.0 + 1.0e-9),
           "the ramped gain moves faster in one sample than the slew rate allows");

    // The click itself, in decibels, which is the claim worth making: the gain
    // no longer moves in one sample by more than the slew allows, so a jump of
    // any size becomes a ramp rather than a step.
    check (toDb (cases[1].jump / cases[2].jump) > 20.0,
           "the largest change in one sample is reduced by less than 20 dB: "
               + std::to_string (toDb (cases[1].jump / cases[2].jump)) + " dB");

    // And the part of it that is heard, which is the honest figure rather than
    // the flattering one. 8 dB is this project's own floor, set under the 11.7
    // measured so that it fails on a regression rather than on a rounding
    // difference, and nothing publishes a figure for how much of this is
    // acceptable.
    //
    // ELEVEN DECIBELS IS NOT THIRTY, AND THAT IS WORTH KNOWING RATHER THAN
    // ROUNDING UP. A slew limiter's smoothing time is proportional to the size
    // of the move, so a small jump is smoothed over few samples: the 0.056 one
    // the interface makes here is spread over 13 of them, a quarter of a
    // millisecond, and a quarter of a millisecond does not reach far down the
    // band. What it does remove completely is the discontinuity, which is the
    // check above and is the audible part, because a step's spectrum falls at
    // only 6 dB an octave where this one falls at twelve.
    //
    // A one pole, which is what Ardour uses, smooths every move over the same
    // time whatever its size, and at its 6.38 ms time constant takes 42.59 dB
    // off this reading rather than 11.71. That is measured, by
    // Tests/GainRampProbe.cpp, which runs this same drag through both laws;
    // an earlier version of this comment estimated it at "about 30" and an
    // audit found the estimate four times out in amplitude, in the direction
    // that flattered the law that was kept.
    //
    // What the better law costs is in the probe too: it reaches -40 dB of a
    // mute in 29.3 ms and exact silence in 73.3 ms, against 5.02 ms here, and
    // five milliseconds is the figure this studio chose for a mute and a solo
    // on purpose. That is the trade, and it is recorded rather than settled,
    // so a later night can take it with the numbers in hand.
    check (cases[1].highDb - cases[2].highDb > 8.0,
           "the ramp removes less than 8 dB of the error above 2 kHz: stepped "
               + std::to_string (cases[1].highDb) + " dB, ramped " + std::to_string (cases[2].highDb) + " dB");

    // The ideal reads -1000 dB here and that is arithmetic rather than a
    // measurement: the error is the gain minus the ideal, and for this case
    // the gain IS the ideal, so the array is identically zero whatever the
    // transform, the window or the bin range do.
    //
    // It is kept as a check on this harness, which is all it ever was, and
    // labelled as such. An earlier version of it claimed to be the floor of
    // the measurement, in the manner of the window that `Fx/WaveFolder.h`
    // records reading -55 dB whatever was put into it, and it could not have
    // been: a reading that cannot fail cannot stand behind anything. What this
    // measurement's credibility actually rests on is the floor in
    // checkTheArtifact, which is a real -122.65 dB against a real -55.40, and
    // on the stepped reading there landing on the derivation.
    check (cases[0].highDb == -1000.0,
           "the harness reports error where the gain is the ideal itself, so something other than "
           "the gain is being differenced");
}

// ---------------------------------------------------------------------------
// 2. The same gesture at twelve buffer sizes has to give the same samples.

static void checkBlockSizeInvariance()
{
    const double rate  = 48000.0;
    const double step  = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
    const int    total = 2048 * 16;

    // The targets move on multiples of 2048 so that every buffer size tested
    // reads the same target at the same sample. A control that changed mid
    // block would be read at a different moment at each buffer size, which is
    // a fact about when the interface writes rather than about the ramp.
    Gesture g;
    g.points.push_back ({ 0,         1.0 });
    g.points.push_back ({ 2048 * 2,  0.0 });                  // dropped to silence
    g.points.push_back ({ 2048 * 5,  3.1622776601683795 });   // and up to the fader's ceiling
    g.points.push_back ({ 2048 * 9,  0.5 });
    g.points.push_back ({ 2048 * 12, 0.5 });                  // a target that does not change

    const int blocks[] = { 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048 };
    const auto reference = rampedGains (g, 1.0, step, total, 2048);

    double worst = 0.0;

    for (int b : blocks)
    {
        const auto got = rampedGains (g, 1.0, step, total, b);

        if (got.size() != reference.size())
        {
            fail ("block size " + std::to_string (b) + " produced a different number of samples");
            continue;
        }

        for (size_t i = 0; i < got.size(); ++i)
            worst = std::max (worst, std::abs (got[i] - reference[i]));
    }

    std::printf ("  worst disagreement across buffer sizes 1 to 2048: %.3e\n", worst);

    // Bit for bit, and it can be: the recursion does not know what a block is,
    // so the same sample index gets the same arithmetic in the same order
    // whatever the buffer size. Anything above zero here means something in
    // the chain has learned about blocks.
    check (worst == 0.0,
           "the same gesture gives different gains at different buffer sizes, worst "
               + std::to_string (worst));
}

// ---------------------------------------------------------------------------
// 3. No discontinuity at a block boundary, measured against the inside of a
//    block so that a ramp which forgets its state cannot pass.

static void checkNoBoundaryDiscontinuity()
{
    const double rate = 48000.0;
    const double step = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
    const int    blockSize = 256;
    const int    total = blockSize * 64;

    Gesture g;
    g.points.push_back ({ 0, 1.0 });
    g.points.push_back ({ blockSize * 4, 0.0 });
    g.points.push_back ({ blockSize * 24, 1.0 });

    const auto gains = rampedGains (g, 1.0, step, total, blockSize);

    double worstInside = 0.0, worstBoundary = 0.0;

    for (size_t i = 1; i < gains.size(); ++i)
    {
        const double d = std::abs (gains[i] - gains[i - 1]);

        if ((int) i % blockSize == 0)
            worstBoundary = std::max (worstBoundary, d);
        else
            worstInside = std::max (worstInside, d);
    }

    std::printf ("  largest sample to sample change: inside a block %.6e, at a boundary %.6e\n",
                 worstInside, worstBoundary);

    check (worstBoundary <= worstInside + 1.0e-12,
           "the gain jumps further at a block boundary than inside a block: boundary "
               + std::to_string (worstBoundary) + ", inside " + std::to_string (worstInside));

    // And neither may exceed the slew rate, which is what makes the span the
    // span it claims to be.
    check (worstInside <= step * (1.0 + 1.0e-9),
           "the gain moves faster than the slew rate allows");
}

// ---------------------------------------------------------------------------
// 4. Arrival: exact, and taking the time the span promises at every rate.

/** How many samples a ramp takes to get from `start` to `target`. */
static int samplesToArrive (double start, double target, double step, int limit)
{
    GainRamp::Ramp ramp { start };
    int samples = 0;

    while (! ramp.settled (target) && samples < limit)
    {
        ramp.next (target, step);
        ++samples;
    }

    return samples;
}

static void checkArrival()
{
    const double rates[] = { 44100.0, 48000.0, 96000.0, 192000.0 };

    for (double rate : rates)
    {
        const double step    = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
        const int    samples = samplesToArrive (1.0, 0.0, step, (int) rate);
        const double ms      = 1000.0 * (double) samples / rate;

        std::printf ("  %6.0f Hz: unity to silence in %.4f ms (%d samples)\n", rate, ms, samples);

        // The time, not the sample count, is what has to be the same at every
        // rate. A coefficient held constant instead would be 4.3 times as fast
        // at 192 kHz as at 44.1.
        //
        // Within one sample, which is the honest bound rather than a round
        // number: the step is a reciprocal that does not divide the travel
        // exactly, so the sum of the steps falls a few parts in 1e16 short and
        // one more sample finishes it. At 48 kHz that is 241 samples where 240
        // is the arithmetic.
        const double oneSample = 1000.0 / rate;

        check (std::abs (ms - 1000.0 * GainRamp::levelSeconds) < oneSample * 1.5,
               "unity to silence does not take the published span at " + std::to_string (rate)
                   + ": " + std::to_string (ms) + " ms");

        GainRamp::Ramp ramp { 1.0 };
        for (int i = 0; i < samples; ++i)
            ramp.next (0.0, step);

        check (ramp.value == 0.0,
               "a ramp to silence does not reach exactly zero at " + std::to_string (rate));
    }

    // A move of a quarter of the travel takes a quarter of the time, which is
    // what makes this a slew rate rather than a fixed ramp length. JUCE's
    // SmoothedValue is the other convention, where every move takes the full
    // span whatever its size, and the two are not interchangeable.
    {
        const double rate = 48000.0;
        const double step = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
        const double ms   = 1000.0 * (double) samplesToArrive (1.0, 0.75, step, (int) rate) / rate;

        check (std::abs (ms - 1000.0 * GainRamp::levelSeconds * 0.25) < 1000.0 / rate * 1.5,
               "a quarter of the travel does not take a quarter of the span: " + std::to_string (ms) + " ms");
    }

    // The fader's ceiling is +10 dB, a gain of 3.16, so a move from the top of
    // the travel to silence is 3.16 times as far and takes 3.16 times as long.
    // Written down because it is the one consequence of a slew rate that could
    // be mistaken for a fault.
    {
        const double rate = 48000.0;
        const double step = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
        const double top  = 3.1622776601683795;
        const double ms   = 1000.0 * (double) samplesToArrive (top, 0.0, step, (int) rate) / rate;

        std::printf ("  the fader's +10 dB ceiling to silence takes %.3f ms\n", ms);

        check (std::abs (ms - 1000.0 * GainRamp::levelSeconds * top) < 1000.0 / rate * 1.5,
               "a move from the fader's ceiling does not take proportionally longer");
    }
}

// ---------------------------------------------------------------------------
// 5. A steady control is one exact constant.

static void checkSteadiness()
{
    const double step = GainRamp::stepPerSample (48000.0, GainRamp::levelSeconds);

    GainRamp::Ramp ramp { 0.4 };
    check (ramp.settled (0.4), "a ramp already on its target does not report itself settled");

    for (int i = 0; i < 512; ++i)
        check (ramp.next (0.4, step) == 0.4,
               "a steady ramp does not hand back exactly its own value");

    // Arriving mid block has to leave the ramp exactly on the target, so the
    // next block takes the constant path rather than a ramp of nearly zero
    // length. Exact equality is the whole point: anything approximate here is
    // a mute at -100 dB and a mix that does not render the same twice.
    GainRamp::Ramp arriving { 1.0 };
    for (int i = 0; i < 512; ++i)
        arriving.next (0.999, step);

    check (arriving.settled (0.999), "a ramp that arrives mid block is not exactly on its target");
    check (arriving.value == 0.999, "a ramp that arrives is not bitwise on its target");

    // And the other half of exact equality, which is the half that has a
    // consequence: a ramp that is NEARLY there is not settled. The engine
    // multiplies by `ramp.value` on the settled path and stops advancing the
    // ramp at all, so one that reports itself settled while it is short of its
    // target is a gain stuck off target for as long as nothing else moves. A
    // mute would sit a hair above silence and a fader a fraction of a decibel
    // from where the law put it, neither of which can be heard and both of
    // which make a steady mix something other than the product of its own
    // controls, which is the one claim this header makes about it.
    //
    // Asked with the smallest gap there is, the next double above unity, which
    // is the only size that pins the claim rather than a reading of it: any
    // larger gap leaves room for an epsilon smaller than it, and below this
    // one there is nothing to ask about, because no two distinct gains of this
    // order are closer together than this. A gap this small is also invisible
    // in float, so a comparison made in float fails here too.
    GainRamp::Ramp aHairShort { 1.0 };
    const double justPast = std::nextafter (1.0, 2.0);

    check (! aHairShort.settled (justPast),
           "a ramp short of its target reports itself settled, so a gain can stick off its target");

    check (aHairShort.next (justPast, step) == justPast,
           "a ramp one representable step short of its target does not land exactly on it");

    // A ramp nobody has placed anywhere is at silence. The engine relies on
    // that in writing: the fader, the pan and the send ramps are left default
    // constructed because opening a device latches them, and the solo ramps
    // are filled with unity by hand precisely because zero would open the
    // studio with every insert fading up. Any other default is a send that has
    // never been touched starting at full level.
    GainRamp::Ramp untouched;

    check (untouched.value == 0.0, "a ramp nobody has placed anywhere does not start at silence");
    check (untouched.settled (0.0), "a default constructed ramp does not report itself settled at silence");

    // And a latch, which is what a render and a device opening do, has to
    // leave nothing to fade. This is the property nothing else can catch: a
    // bounce that opened with the mixer catching up would sound like a quiet
    // first beat and nothing in the file would say why.
    GainRamp::Ramp latched { 0.0 };
    latched.latch (0.8);
    check (latched.settled (0.8), "a latched ramp is not on its target");

    GainRamp::Ramp unlatched { 0.0 };
    const double first = unlatched.next (0.8, step);
    check (first < 0.8, "a ramp that was not latched arrived in one sample, so the latch proves nothing");
}

// ---------------------------------------------------------------------------
// 6. Mute reaches true silence, in float, which is where it is applied.

static void checkMuteIsSilent()
{
    const double rate = 48000.0;
    const double step = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
    const int    blockSize = 128;

    Gesture g;
    g.points.push_back ({ 0, 1.0 });
    g.points.push_back ({ blockSize, 0.0 });

    const auto gains = rampedGains (g, 1.0, step, blockSize * 16, blockSize);

    // One slew's worth after the mute, rounded up to a block, plus a block of
    // slack for the control being read at the top of one.
    const size_t settledBy = (size_t) (blockSize * 2 + (int) (rate * GainRamp::levelSeconds) + blockSize);
    bool reachedZero = false;

    for (size_t i = settledBy; i < gains.size(); ++i)
    {
        // As the engine applies it: cast to float and multiplied into the
        // buffer. A gain that is merely small leaves a muted insert feeding
        // the master at -100 dB, which a long reverb tail can be heard
        // through.
        const float applied = (float) gains[i];

        if (applied == 0.0f)
            reachedZero = true;
        else
            fail ("a muted gain is " + std::to_string (applied) + " rather than exactly zero");
    }

    check (reachedZero, "the mute never reached silence at all");
}

// ---------------------------------------------------------------------------
// 7. The pan, which is the one place the span had to be chosen by measurement.
//
// A position is two gains, and ramping the two gains is not ramping the
// position: the straight line between two constant power pairs dips in the
// middle. The question the span answers is how long that dip is allowed to
// last, so what is measured is the energy lost through the move, in decibel
// milliseconds, rather than whether a dip exists at all.

static double panEnergyDeficitDbMs (double seconds, double rate, int blockSize, PanLaw::Law law)
{
    // Through GainRamp::Strip, with the level step and the pan step passed
    // separately exactly as the mixer passes them, so that this measures what
    // processInsert does rather than something near it. That matters for one
    // mutation in particular: advancing the two pan gains at different rates
    // swings a pan move through an image the law never specifies and makes the
    // dip last the longer of the two spans, and it is this measurement that
    // sees it.
    const double levelStep = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
    const double panStep   = GainRamp::stepPerSample (rate, seconds);

    const auto from = PanLaw::gains (PanLaw::Mode::pan, law, -1.0);
    const auto to   = PanLaw::gains (PanLaw::Mode::pan, law,  1.0);

    // What the law holds its power at, read off its own endpoints rather than
    // assumed to be unity: a compensated law is the same curve scaled so that
    // centre is unity, so its constant is 2 rather than 1.
    const double reference = 10.0 * std::log10 (from.left * from.left + from.right * from.right);

    GainRamp::Strip strip;
    strip.latch ({ 1.0, 1.0, from.left, from.right });

    const GainRamp::Targets targets { 1.0, 1.0, to.left, to.right };

    const int total = (int) (rate * seconds * 4.0) + blockSize;
    double deficit = 0.0;

    for (int at = 0; at < total; at += blockSize)
    {
        const int n = std::min (blockSize, total - at);

        for (int i = 0; i < n; ++i)
        {
            const auto gain = strip.next (targets, levelStep, panStep);
            const double power = gain.left * gain.left + gain.right * gain.right;
            const double db = power > 0.0 ? 10.0 * std::log10 (power) : -1000.0;

            // Only a shortfall against what the law holds counts. An excess
            // would be a different fault and there is none: a chord between
            // two points on a circle lies inside it.
            if (db < reference)
                deficit += (reference - db) * 1000.0 / rate;
        }
    }

    return deficit;
}

// ---------------------------------------------------------------------------
// 7b. The strip itself: four gains, two channels, and the two things that go
//     wrong when the arithmetic lives in the engine where nothing can compile
//     it. Both of these were found by mutation testing `AudioEngine.cpp` by
//     hand, and the answer to both was to move the arithmetic in here.

static void checkTheStrip()
{
    const double rate      = 48000.0;
    const double levelStep = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
    const double panStep   = GainRamp::stepPerSample (rate, GainRamp::panSeconds);

    // One call, two channels, one advance. A ramp advanced once per channel
    // would halve every span and hand the left channel the first half of each
    // move while the right got the second, which is a pan on every gain
    // change. Checked by driving the strip and a bare pair of ramps side by
    // side: the strip's own level has to match a level advanced once.
    {
        GainRamp::Strip strip;
        strip.latch ({ 1.0, 1.0, 1.0, 1.0 });

        GainRamp::Ramp solo { 1.0 }, fader { 1.0 };
        const GainRamp::Targets targets { 0.0, 0.25, 1.0, 1.0 };

        for (int i = 0; i < 512; ++i)
        {
            const auto gain = strip.next (targets, levelStep, panStep);
            const double level = solo.next (0.0, levelStep) * fader.next (0.25, levelStep);

            check (gain.left == level && gain.right == level,
                   "the strip advanced its level more than once for one sample pair");
        }
    }

    // The two pan gains travel at the pan rate and the level gains at the
    // level rate, and the two rates are not the same. A strip that used one
    // step for everything would pass every other check in this file.
    {
        GainRamp::Strip strip;
        strip.latch ({ 1.0, 1.0, 0.0, 0.0 });

        const GainRamp::Targets targets { 0.0, 0.0, 1.0, 1.0 };

        for (int i = 1; i <= 16; ++i)
        {
            strip.next (targets, levelStep, panStep);

            check (std::abs (strip.left.value - (double) i * panStep) < 1.0e-12
                       && std::abs (strip.right.value - (double) i * panStep) < 1.0e-12,
                   "a pan gain did not travel at the pan rate");
            check (std::abs (strip.solo.value - (1.0 - (double) i * levelStep)) < 1.0e-12,
                   "the solo gain did not travel at the level rate");
        }

        check (strip.left.value == strip.right.value,
               "the two pan gains did not travel together");
    }

    // Both channels differ only by their pan, which is what the multiply order
    // is for: each channel computing its own product of three would let them
    // differ by a rounding step in the level as well, and a stereo image that
    // wanders by a rounding step whenever a fader moves is not something
    // anybody would find by listening.
    //
    // Checked on the moving path as well as the settled one, with generated
    // values, because the settled check alone could not see it: an audit broke
    // the grouping inside next and it survived, since the cases here happened
    // to hold a pan gain at unity or to group the same way. A single rounding
    // step is inaudible, so this is a claim being held to rather than a bug
    // being prevented, which is reason enough: a comment that says a thing is
    // load bearing should be covered or should not say so.
    {
        GainRamp::Strip strip;
        strip.latch ({ 0.3, 0.7, 0.6, 0.8 });

        const auto gain = strip.gains();

        check (gain.left == 0.3 * 0.7 * 0.6 && gain.right == 0.3 * 0.7 * 0.8,
               "a settled strip's two gains are not the level times each pan gain");
    }

    {
        std::mt19937 rng (0x51D4u);
        std::uniform_real_distribution<double> value (0.0, 3.1622776601683795);

        for (int trial = 0; trial < 2000; ++trial)
        {
            GainRamp::Strip strip;
            strip.latch ({ value (rng), value (rng), value (rng), value (rng) });

            const GainRamp::Targets targets { value (rng), value (rng), value (rng), value (rng) };
            const auto gain = strip.next (targets, levelStep, panStep);

            // The ramps now hold what that sample used, so the two gains are
            // reconstructible exactly, and only under one grouping.
            const double level = strip.solo.value * strip.fader.value;

            check (gain.left == level * strip.left.value && gain.right == level * strip.right.value,
                   "a moving strip's channels are not one level times each pan gain");
        }
    }

    // And the settled path has to agree with the moving one, because the mixer
    // takes one or the other for a whole block: a strip that arrives mid
    // gesture must not change the gain by a rounding step as it settles.
    {
        GainRamp::Strip moving, still;
        const GainRamp::Targets targets { 0.5, 1.25, 0.9, 0.1 };

        moving.latch (targets);
        still .latch (targets);

        const auto stepped = moving.next (targets, levelStep, panStep);
        const auto constant = still.gains();

        check (stepped.left == constant.left && stepped.right == constant.right,
               "a settled strip's constant does not match what one more sample would give");

        check (still.settled (targets), "a latched strip does not report itself settled");
    }

    // Every one of the four, asked separately. A settled strip takes the
    // constant path for the whole block and stops advancing, so a strip that
    // overlooks one of its gains leaves that gain frozen wherever it had got
    // to for as long as nothing else moves: a fader move that stops halfway
    // and finishes only when somebody touches the pan. Asked one at a time
    // because a strip that is off on three of four is unsettled whichever of
    // them it happens to look at, which is what an earlier version of this
    // check could not tell apart.
    {
        const GainRamp::Targets at { 0.5, 1.25, 0.9, 0.1 };

        const GainRamp::Targets moved[] = { { 0.4, 1.25, 0.9, 0.1 },
                                            { 0.5, 1.20, 0.9, 0.1 },
                                            { 0.5, 1.25, 0.8, 0.1 },
                                            { 0.5, 1.25, 0.9, 0.2 } };
        const char* named[] = { "solo", "the fader", "the left pan gain", "the right pan gain" };

        for (int i = 0; i < 4; ++i)
        {
            GainRamp::Strip strip;
            strip.latch (at);

            check (! strip.settled (moved[(size_t) i]),
                   std::string ("a strip reports itself settled while ") + named[(size_t) i]
                       + " still has somewhere to go");
        }
    }

    // A strip default constructed is at unity solo and silent everywhere else,
    // which is what AudioEngine.h relies on in writing for the ramps it leaves
    // default constructed.
    {
        const GainRamp::Strip fresh;

        check (fresh.solo.value == 1.0, "a fresh strip does not start with solo at unity");
        check (fresh.fader.value == 0.0 && fresh.left.value == 0.0 && fresh.right.value == 0.0,
               "a fresh strip does not start silent, so a device opening would not be a latch "
               "but a jump");
    }
}

static void checkPanSweep()
{
    const double rate = 48000.0;

    // The constant power laws only, and that is the point rather than a gap.
    // These are the two whose power the law itself holds flat across the whole
    // sweep, so anything measured through a move is the ramp's own doing. The
    // compromise curve dips 1.5 dB at centre by design and the linear one dips
    // 3, which is what those laws are, and `PanLawTest` is where that belongs:
    // measured here they would report a law's definition as a ramp artifact.
    // The linear law is the degenerate case worth knowing about, since it is
    // the straight line itself, so ramping its two gains IS ramping its
    // position and the ramp costs it exactly nothing.
    for (auto law : { PanLaw::Law::minus3, PanLaw::Law::minus3Compensated })
    {
        const double atPan   = panEnergyDeficitDbMs (GainRamp::panSeconds,   rate, 64, law);
        const double atLevel = panEnergyDeficitDbMs (GainRamp::levelSeconds, rate, 64, law);

        std::printf ("  hard left to hard right: %.4f dB ms lost at the pan span, %.4f at the level span\n",
                     atPan, atLevel);

        // The bound is this project's own and comes from the measurement
        // rather than from a reference, because nothing publishes a figure for
        // how much energy a pan move may lose. A full width jump is the worst
        // case the control can be given, and the compensated law travels a
        // factor of root two further, so it takes that much longer and costs
        // that much more: 2.80 and 3.95 dB ms measured, bounded at 6. Those
        // two figures are what the printf below prints, and an audit caught
        // them stale here once already after the measurement moved.
        check (atPan < 6.0,
               "a full width pan jump loses more than 6 dB ms of energy: " + std::to_string (atPan));

        // And the reason the pan span is shorter than the level span, asserted
        // rather than claimed: the same move costs proportionally more when it
        // is allowed to take longer.
        check (atLevel > atPan * 2.0,
               "the level span does not cost more than the pan span through a full width move, so "
               "the shorter pan span has nothing to justify it");
    }

    // The dip itself, for the record: the straight line from (1, 0) to (0, 1)
    // passes through (0.5, 0.5), whose power is half, which is 3.01 dB down.
    // Pinned so that a span changed without reading GainRamp::panSeconds's
    // comment fails rather than drifts.
    {
        const double step = GainRamp::stepPerSample (rate, GainRamp::panSeconds);
        const auto from = PanLaw::gains (PanLaw::Mode::pan, PanLaw::Law::minus3, -1.0);
        const auto to   = PanLaw::gains (PanLaw::Mode::pan, PanLaw::Law::minus3,  1.0);

        GainRamp::Ramp left { from.left }, right { from.right };
        double worstDb = 0.0;

        for (int i = 0; i < (int) (rate * GainRamp::panSeconds * 4.0); ++i)
        {
            const double l = left .next (to.left,  step);
            const double r = right.next (to.right, step);
            worstDb = std::min (worstDb, 10.0 * std::log10 (l * l + r * r));
        }

        std::printf ("  the deepest point of a full width pan jump is %.3f dB\n", worstDb);

        check (worstDb > -3.02 && worstDb < -2.99,
               "the worst power through a full width pan jump is not the 3.01 dB the geometry says: "
                   + std::to_string (worstDb));
    }

    // How long the move takes, which bounds how long that dip can last.
    {
        const double step = GainRamp::stepPerSample (rate, GainRamp::panSeconds);
        const double ms   = 1000.0 * (double) samplesToArrive (1.0, 0.0, step, (int) rate) / rate;

        std::printf ("  a full width pan move takes %.4f ms\n", ms);

        check (std::abs (ms - 1000.0 * GainRamp::panSeconds) < 1000.0 / rate * 1.5,
               "a full width pan move does not take the published pan span: " + std::to_string (ms) + " ms");

        // Shorter than the level span, which is the whole reason there are two
        // figures. Ardour's own manual pan ramp is at most 64 samples, 1.33 ms
        // at 48 kHz, for exactly this reason.
        check (GainRamp::panSeconds < GainRamp::levelSeconds,
               "the pan span is not shorter than the level span");
    }
}

// ---------------------------------------------------------------------------
// 8. The guards on the step, both of which have reached code like this before:
//    a sample rate read before a device has opened, and a span of zero from a
//    preference that has not been loaded.

static void checkStepGuards()
{
    for (double rate : { 0.0, -1.0, 0.5, 48000.0 })
        for (double seconds : { 0.0, -1.0, 1.0e-9, GainRamp::levelSeconds })
        {
            const double step = GainRamp::stepPerSample (rate, seconds);

            check (std::isfinite (step) && step > 0.0,
                   "stepPerSample is not a usable number at rate " + std::to_string (rate)
                       + " and span " + std::to_string (seconds));
        }

    // What a nonsense rate does is worth pinning rather than guarding against,
    // because there is no ramp to be had at no sample rate and pretending
    // otherwise would hide a real fault: it arrives at once. Nothing reaches
    // this in practice, since opening a device latches every ramp and the
    // mixer does not run before one is open.
    GainRamp::Ramp ramp { 1.0 };
    ramp.next (0.0, GainRamp::stepPerSample (0.0, GainRamp::levelSeconds));
    check (ramp.value == 0.0, "a ramp with no sample rate behaves unpredictably rather than arriving");

    // The published spans are the ones the engine uses, and both are in the
    // range where they are a few milliseconds rather than a few seconds. A
    // span fat fingered by a factor of a thousand would pass every other check
    // in this file.
    check (GainRamp::levelSeconds > 0.001 && GainRamp::levelSeconds < 0.05,
           "the level span is not a few milliseconds");
    check (GainRamp::panSeconds > 0.0005 && GainRamp::panSeconds < 0.01,
           "the pan span is not a few milliseconds");

    // And the two figures themselves, pinned.
    //
    // Everything else in this file takes its expectation from the constant it
    // is checking, which it has to: the span is what says how long a move
    // should take, so there is nothing else to compare the move against. The
    // consequence was measured rather than guessed at. A level span of 4.5 ms
    // instead of 5, and one of 20 ms instead of 5, both passed every other
    // check in this file, and so did a pan span of 0.8 ms instead of 1.5. Each
    // of those changes the sound of every fader, mute, solo, pan and send in
    // the studio.
    //
    // These two numbers are the whole of GainRamp.h's argument, taken against
    // the two references that publish theirs, so moving one is a decision to
    // be made with that comment open rather than a knob to turn. This is what
    // says so.
    check (GainRamp::levelSeconds == 0.005, "the level span is not the published five milliseconds");
    check (GainRamp::panSeconds == 0.0015, "the pan span is not the published one and a half");
}

// ---------------------------------------------------------------------------
// 9. Thousands of generated gestures, because hand picked cases have
//    repeatedly been the weaker half of a test in this project.

/** The closed form read must equal the iteration, exactly.

    `valueAfter` exists so that a gain can be read at an arbitrary offset into
    a block by a loop that is not a loop over samples:
    `AudioEngine::renderAudioClips` loops over clips and then over samples, and
    several clips can land on one insert, so stepping the ramp in there would
    step it once per clip. The arrangement's own gate reads it that way.

    Everything about that rests on one equality: the value `valueAfter (t, s, n)`
    gives must be the value `next (t, s)` gives on its `n + 1`th call, because
    `next` advances before it returns. A closed form one step out of agreement
    with the iteration is a gain half a sample away from every other gain in
    the mixer, which is the shape of fault nothing would ever report: no click,
    no level error, nothing to see.

    Not bitwise equality, and the first version of this check asked for that
    and failed, which is worth recording rather than quietly relaxing. Adding
    one step `n` times and multiplying one step by `n` round differently, so
    the two disagree on a sizeable fraction of samples by a few parts in ten
    thousand million million. The worst disagreement is 8.7e-15, which is
    1.9e-12 of one step.

    The rate and the sample count are printed rather than written down,
    because an audit caught the first version of this quoting both from a
    scratch sweep that was not this one.

    So the bound asserted here is a fraction of one step rather than zero, and
    it is set twelve orders of magnitude tighter than the thing it has to
    catch: a real off by one in the closed form is out by a whole step, and
    rounding is out by a millionth of a millionth of one. A test that cannot
    tell those apart would be useless, and this one has six orders of
    magnitude of room either side.

    Two things are still exact, and both are pinned, because the engine
    depends on them. A step of zero must hold the value bitwise, which is the
    case a block of no travel produces. And both forms must arrive at exactly
    `target`, because `settled` compares for equality and a ramp that stopped
    a rounding error short of its target would never report itself settled.

    Randomised over thousands of starts, targets, steps and lengths, including
    the degenerate ones: a step of zero, a target already reached, and a step
    far larger than the distance, all of which the clamp has to hold.
*/
static void checkTheClosedFormRead()
{
    std::mt19937 rng (0x3C7Fu);
    std::uniform_real_distribution<double> gain (-0.5, 1.5);
    std::uniform_int_distribution<int>     lengthDist (1, 512);
    std::uniform_int_distribution<int>     kindDist (0, 2);

    // A millionth of one step. Six orders of magnitude above the rounding this
    // has to tolerate and six below the one step error it has to catch, so it
    // is not a number that had to be tuned to make the test pass.
    const double allowedFractionOfAStep = 1.0e-6;

    double    worstAbsolute = 0.0, worstFractionOfAStep = 0.0;
    int       worstLag = 0;
    long long compared = 0, disagreed = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        const double start  = gain (rng);
        const double target = gain (rng);

        // Three kinds of step, because the interesting failures are at the
        // ends: zero must hold, a step bigger than the whole distance must
        // arrive on the first sample and stay there, and a realistic one must
        // travel. Drawn once rather than redrawn per branch, which the first
        // version did and which made the mix of kinds impossible to reason
        // about.
        const int kind = kindDist (rng);

        const double step = kind == 0 ? 0.0
                          : kind == 1 ? 10.0
                          : GainRamp::stepPerSample (44100.0, GainRamp::levelSeconds)
                                * (double) (1 + (int) (rng() % 64));

        const int n = lengthDist (rng);

        GainRamp::Ramp iterated; iterated.value = start;
        GainRamp::Ramp read;     read.value     = start;

        for (int i = 0; i < n; ++i)
        {
            const double byRead = read.valueAfter (target, step, i);
            const double byNext = iterated.next (target, step);
            const double diff   = std::fabs (byRead - byNext);

            if (step == 0.0)
            {
                check (byRead == byNext,
                       "a zero step must agree bitwise at sample " + std::to_string (i));
                continue;
            }

            check (diff <= step * allowedFractionOfAStep,
                   "valueAfter drifted from next by more than a millionth of a "
                   "step at sample " + std::to_string (i));

            // Arrival has to be exact in both, or `settled` can never fire.
            if (byNext == target)
                check (byRead == target,
                       "the closed form must arrive at exactly the target, not "
                       "near it, at sample " + std::to_string (i));

            worstAbsolute        = std::max (worstAbsolute, diff);
            worstFractionOfAStep = std::max (worstFractionOfAStep, diff / step);

            ++compared;
            if (diff != 0.0)
                ++disagreed;
        }

        // And the advance a caller owes the ramp must land it where the
        // iteration left it, or the next block starts from the wrong gain.
        read.advance (target, step, n);

        const double landed = std::fabs (read.value - iterated.value);

        check (step == 0.0 ? read.value == iterated.value
                           : landed <= step * allowedFractionOfAStep,
               "advance must land where the iteration did: n=" + std::to_string (n));

        worstLag = std::max (worstLag, n);
    }

    // A zero length advance must not move the ramp, which is the case a block
    // of no samples produces and the one an off by one in `advance` would
    // show up in.
    {
        GainRamp::Ramp r; r.value = 0.25;
        r.advance (1.0, 0.1, 0);
        check (r.value == 0.25, "a zero sample advance must not move the ramp");
    }

    // The closed form must not overshoot, for the same reason the iteration
    // must not: a gain past its target is momentarily wrong in a direction
    // nothing clamps downstream.
    {
        GainRamp::Ramp up;   up.value   = 0.0;
        GainRamp::Ramp down; down.value = 1.0;

        for (int i = 0; i < 1000; ++i)
        {
            check (up.valueAfter (1.0, 0.01, i) <= 1.0, "no overshoot upward");
            check (down.valueAfter (0.0, 0.01, i) >= 0.0, "no overshoot downward");
        }
    }

    // And the measurement is held to a ceiling of its own, which is what stops
    // the paragraph in GainRamp.h that quotes it going stale a third time. The
    // millionth of a step above is what catches a drift; this is what keeps
    // the quoted figure honest. Three orders of magnitude above the 1.885e-12
    // of a step this actually produces, so no plausible difference between
    // compilers or platforms reaches it, and nine orders below the one step
    // drift that would be a real fault, so it is not tuned to pass either.
    //
    // An audit put it here: the header quoted a worst case of 8.7e-15 from the
    // 102 million sample sweep the note below discards, and credited this
    // check with asserting it. This check asserted nothing of the kind, so
    // nothing anywhere stopped the closed form's agreement with the iteration
    // degrading by five orders of magnitude while the header went on promising
    // 1.9e-12 of a step. A relative error of 1e-10 on `travelled` is the
    // concrete case: it passes the millionth of a step above and fails this.
    check (worstFractionOfAStep < 1.0e-9,
           "the closed form's worst disagreement with the iteration has grown "
           "past a thousand millionth of a step: "
               + exponential (worstFractionOfAStep) + " of one step, measured "
               "as " + exponential (worstAbsolute));

    // Printed rather than asserted, and quoted in GainRamp.h from here rather
    // than from a probe nobody kept: an audit found the header quoting a rate
    // and a sample count that nothing in the repository produced.
    std::printf ("  closed form against the iteration, %lld samples compared, "
                 "%lld disagreed (1 in %.0f)\n",
                 compared, disagreed,
                 disagreed > 0 ? (double) compared / (double) disagreed : 0.0);
    std::printf ("  worst %.3e, which is %.3e of one step, over blocks up to %d\n",
                 worstAbsolute, worstFractionOfAStep, worstLag);
}

/** A bounce is never gated, and this is the check that was missing.

    `gatedGain` is the decision `AudioEngine::renderAudioClips` makes once per
    sample for every clip on a gated insert, and the whole reason it lives in
    this header rather than in the engine is that the engine version was wrong
    and nothing here could see it.

    What the engine had was the ramp's TARGET forced to one for a render, with
    the read left alone. During a render nothing advances the ramp, because the
    live mixer is paused for the whole of one, so a gate frozen closed by live
    playback travelled from where it sat towards one over five milliseconds
    from the start of every block and then began again. The bounce came out
    with an amplitude sawtooth on it at the block rate.

    Measured below rather than asserted, so the figure is this file's own: with
    the gate frozen at silence and the target forced to one, a 48 kHz render at
    a 128 sample buffer, which is what somebody tracking a guitar is running,
    comes out with a mean gain of 0.27, which is 11.4 dB down, chopping at
    375 Hz. The old form is reconstructed here explicitly rather than taken
    from history, so this check demonstrates the fault against the thing that
    had it rather than against a reimplementation, which is the discipline
    `Tests/TunerProbe.cpp` records.

    The property itself is one line and holds over everything: while rendering,
    the gain is exactly one, whatever the ramp, the target, the step or the
    offset.
*/
static void checkABounceIsNeverGated()
{
    std::mt19937 rng (0x8E21u);
    std::uniform_real_distribution<double> position (-0.5, 1.5);
    std::uniform_int_distribution<int>     offsetDist (0, 4095);

    // Exactly one, over the whole space. Not "close to one" and not "one
    // after the first block": a bounce has to be bit for bit what an ungated
    // bounce would have been, or the export carries a monitoring decision.
    for (int trial = 0; trial < 50000; ++trial)
    {
        GainRamp::Ramp gate; gate.value = position (rng);

        const double target = position (rng);
        const double step   = GainRamp::stepPerSample (48000.0, GainRamp::levelSeconds)
                                * (double) (1 + (int) (rng() % 32));
        const int    n      = offsetDist (rng);

        check (gate.gatedGain (target, step, n, true) == 1.0,
               "a render must be ungated exactly, at ramp "
                   + std::to_string (gate.value));
    }

    // And the degenerate cases by hand, because a generator will not produce
    // them: a gate sitting exactly at silence, which is the state the real
    // fault needed, and one sitting exactly at unity.
    for (double where : { 0.0, 1.0, 0.5 })
        for (double target : { 0.0, 1.0 })
        {
            GainRamp::Ramp gate; gate.value = where;

            check (gate.gatedGain (target, 1.0e-4, 0, true) == 1.0,
                   "a render must be ungated at the first sample");
            check (gate.gatedGain (target, 1.0e-4, 4095, true) == 1.0,
                   "a render must be ungated at the last sample of a long block");
        }

    // Live, it must be the ramp and nothing else, or the gate does not work at
    // all. The pair of checks together is what pins the exemption as being
    // about the render rather than about the gain always being one.
    {
        GainRamp::Ramp gate; gate.value = 0.0;
        const double step = GainRamp::stepPerSample (48000.0, GainRamp::levelSeconds);

        check (gate.gatedGain (0.0, step, 0, false) == 0.0,
               "a closed gate must stay closed when not rendering");
        check (gate.gatedGain (1.0, step, 0, false) > 0.0,
               "a gate opening must travel when not rendering");

        GainRamp::Ramp open; open.value = 1.0;
        check (open.gatedGain (1.0, step, 1234, false) == 1.0,
               "an open gate staying open is exactly unity, which is the fast "
               "path every ungated clip takes");
    }

    // The fault, measured through the form that had it, so the number in the
    // header's comment comes from something that still runs.
    std::printf ("  the old form, for the record:\n");

    for (int block : { 2048, 512, 128 })
    {
        GainRamp::Ramp frozen; frozen.value = 0.0;

        const double step = GainRamp::stepPerSample (48000.0, GainRamp::levelSeconds);
        double sum = 0.0, worst = 1.0;

        for (int i = 0; i < block; ++i)
        {
            // What the engine used to compute: the target forced to one, the
            // read left alone, and nothing advancing the ramp between blocks.
            const double g = frozen.valueAfter (1.0, step, i);
            sum += g;
            worst = std::min (worst, g);
        }

        const double mean = sum / (double) block;

        std::printf ("    48 kHz, %4d sample blocks: mean gain %.3f (%.1f dB), "
                     "chopping at %.0f Hz\n",
                     block, mean, 20.0 * std::log10 (mean), 48000.0 / (double) block);

        // And it really was a fault rather than a cosmetic one, which is what
        // stops somebody later reading this as a tidy up: at the buffer size
        // somebody tracking a guitar uses, the bounce is more than 6 dB down.
        if (block == 128)
            check (mean < 0.5,
                   "the old form must measurably have chopped the bounce, or "
                   "this check is demonstrating nothing");
    }
}

/*  A LATCHED GATE DOES NOT MOVE, which is what makes the engine's start of
    playback latch a remedy rather than a shorter fade.

    The clip gates travel while the transport is stopped, so under
    `Rule::tapeMachine` an armed, monitored strip's gate is sitting at silence
    when somebody presses play and its target for that block is unity.
    `MonitorRuleTest` is what pins that cell. This is the other half of it:
    what the gate does with such a block, read rather than argued.

    The artifact is measured here rather than asserted, so the figure in the
    notes comes from something that still runs, and the latched case is
    asserted exactly rather than closely.

    WHY EXACTLY, stated correctly on the second attempt, because the first
    attempt was this project's own named fault in the argument rather than in
    the signal. It said a latch landing a thousandth short of unity would
    still put a fade on the front of the arrangement, only a shorter one. It
    would not, and the arithmetic says so without a measurement: one step at
    48 kHz is 1/240, which is four times a thousandth, so the very first sample
    clamps to unity and there is no fade at any rate this studio offers. An
    audit caught it. Measured through this header at the four rates, a latch to
    0.999 leaves zero samples below unity at every one of them, and a latch of
    zero scaled by 0.999 is still exactly zero, so it settles too.

    What inexactness really costs is narrower and is about the rest of the
    mixer rather than about this gate: `gatedGain`'s fast path and `settled`
    both compare for exact equality, deliberately, because that is what lets a
    block that is not moving be one constant multiply. A latch that lands near
    its target leaves every open gate paying a per sample read until the next
    advance brings it back. The fade needs an error of a whole step before it
    exists at all: measured, a latch landing a tenth short gives 22 samples
    below unity at 44.1 kHz, 23 at 48 and 95 at 192, which is the artifact
    below in miniature. `Research/monitor-media-mutations.py` carries both as
    mutations, with that distinction written beside them.

    The contrast is in here on purpose. A check that a latched ramp sits on its
    target proves nothing on its own, because a ramp that arrived in one sample
    would satisfy it too, which is the trap `checkSteadiness` already names.
*/
static void checkALatchedGateDoesNotMove()
{
    const double step = GainRamp::stepPerSample (48000.0, GainRamp::levelSeconds);

    // The artifact, measured: a gate left at silence by a stopped transport,
    // read from the first sample of playback with its target at unity.
    {
        GainRamp::Ramp slewed; slewed.value = 0.0;

        double sum = 0.0, sumsq = 0.0;
        int    below = 0;

        for (int n = 0; n < 8192; ++n)
        {
            const double g = slewed.gatedGain (1.0, step, n, false);

            if (n < 128)
            {
                sum   += g;
                sumsq += g * g;
            }

            if (g < 1.0)
                ++below;
        }

        const double mean = sum / 128.0;

        // Both figures, named, because they are not the same quantity and an
        // audit was right to say so. The first is the average of the gain, and
        // 20 log of an average gain is not a level; the second is the mean
        // square, which is what `CLAUDE.md` asks a level to be measured as.
        std::printf ("  unlatched, the arrangement arrives over %d samples "
                     "(%.2f ms at 48 kHz); over the first 128 the mean gain is "
                     "%.4f and the energy is %.2f dB below unity\n",
                     below, 1000.0 * (double) below / 48000.0, mean,
                     -10.0 * std::log10 (sumsq / 128.0));

        check (below > 0 && mean < 0.9,
               "the unlatched gate must really fade, or the latch below is "
               "being credited with nothing");
    }

    // Latched, at both ends of the travel, over a whole block rather than at
    // its first sample: a gate that moved later in the block would put the
    // fade a few milliseconds further in rather than remove it.
    for (double target : { 0.0, 1.0 })
        for (double from : { 0.0, 0.25, 1.0 })
        {
            GainRamp::Ramp gate; gate.value = from;
            gate.latch (target);

            for (int n = 0; n < 4096; ++n)
                if (gate.gatedGain (target, step, n, false) != target)
                {
                    check (false, "a latched gate moved at sample "
                               + std::to_string (n) + " of a block, from "
                               + std::to_string (from) + " to "
                               + std::to_string (target));
                    break;
                }
        }

    // And over generated values, because the two the gate really takes are not
    // what makes this a property: `latch` is general, and the next thing to
    // reach for it will not be a gate.
    std::mt19937 rng (0x5C3Du);
    std::uniform_real_distribution<double> level (0.0, 1.0);
    std::uniform_int_distribution<int>     offsetDist (0, 4095);
    std::uniform_int_distribution<int>     multiple (0, 32);

    for (int trial = 0; trial < 50000; ++trial)
    {
        GainRamp::Ramp gate; gate.value = level (rng);

        const double target = level (rng);

        // A multiple of zero is in range deliberately: a step of nothing is
        // the device that has not been told its rate yet, and a latch has to
        // hold there too.
        //
        // Drawn into named values rather than into the call's own arguments.
        // Function arguments are indeterminately sequenced, so two draws in
        // one expression generate a different sequence on another compiler,
        // and `CLAUDE.md` records that exact pattern as a bug this project has
        // already shipped once. An audit found it here.
        const double thisStep = step * (double) multiple (rng);
        const int    offset   = offsetDist (rng);

        gate.latch (target);

        check (gate.gatedGain (target, thisStep, offset, false) == target,
               "a latched ramp must read back exactly its target, at target "
                   + std::to_string (target));
    }
}

static void checkRandomGestures()
{
    std::mt19937 rng (0x9A1Du);
    std::uniform_real_distribution<double> gain (0.0, 3.1622776601683795);
    std::uniform_real_distribution<double> rateDist (8000.0, 192000.0);
    std::uniform_int_distribution<int> blockDist (1, 2048);
    std::uniform_int_distribution<int> countDist (1, 8);

    int gestures = 0;

    for (int trial = 0; trial < 3000; ++trial)
    {
        const double rate      = rateDist (rng);
        const int    blockSize = blockDist (rng);
        const double step      = GainRamp::stepPerSample (rate, GainRamp::levelSeconds);
        const double start     = gain (rng);
        const int    changes   = countDist (rng);

        // Long enough for the last move to finish, whatever rate and buffer
        // size came up: the longest possible move is the whole of the fader's
        // travel and takes that many times the span.
        const int settleSamples = (int) (rate * GainRamp::levelSeconds * 3.1622776601683795) + 2;
        const int spacing       = blockSize * 4;
        const int total         = spacing * (changes + 1) + settleSamples + blockSize;

        Gesture g;
        for (int c = 0; c <= changes; ++c)
            g.points.push_back ({ spacing * c, gain (rng) });

        const auto gains = rampedGains (g, start, step, total, blockSize);
        ++gestures;

        bool outOfRange = false, tooFast = false;

        for (size_t i = 0; i < gains.size(); ++i)
        {
            // Never past the target it is heading for, and never away from it.
            // Those two together are monotone arrival with no overshoot, which
            // is what Ardour's own pan ramp fails: it overshoots by about 12
            // per cent and crosses zero on one side, a momentarily inverted
            // gain.
            const double target   = g.targetAt ((int) (i / (size_t) blockSize) * blockSize);
            const double previous = i > 0 ? gains[i - 1] : start;
            const double lo = std::min (previous, target);
            const double hi = std::max (previous, target);

            if (gains[i] < lo || gains[i] > hi)
                outOfRange = true;

            if (i > 0 && std::abs (gains[i] - previous) > step * (1.0 + 1.0e-9))
                tooFast = true;
        }

        if (outOfRange)
            fail ("a generated gesture overshot or reversed at rate " + std::to_string (rate)
                      + " and buffer " + std::to_string (blockSize));

        if (tooFast)
            fail ("a generated gesture moved faster than the slew rate at rate " + std::to_string (rate)
                      + " and buffer " + std::to_string (blockSize));

        // And it has to have arrived, exactly, by the end.
        if (gains.back() != g.points.back().target)
            fail ("a generated gesture had not arrived by the end at rate " + std::to_string (rate)
                      + " and buffer " + std::to_string (blockSize));
    }

    std::printf ("  %d generated gestures held every invariant\n", gestures);
}

// ---------------------------------------------------------------------------

int main()
{
    std::printf ("GainRamp\n");

    std::printf (" the artifact, measured against its derivation\n");
    checkTheArtifact();

    std::printf (" a fader being dragged, which is what the ramp is for\n");
    checkAFaderBeingDragged();

    std::printf (" the same gesture at every buffer size\n");
    checkBlockSizeInvariance();

    std::printf (" no discontinuity at a block boundary\n");
    checkNoBoundaryDiscontinuity();

    std::printf (" arrival\n");
    checkArrival();

    std::printf (" steadiness, and the latch\n");
    checkSteadiness();

    std::printf (" mute\n");
    checkMuteIsSilent();

    std::printf (" the strip\n");
    checkTheStrip();

    std::printf (" the pan sweep\n");
    checkPanSweep();

    std::printf (" the guards on the step\n");
    checkStepGuards();

    std::printf (" the closed form read, against the iteration\n");
    checkTheClosedFormRead();

    std::printf (" a bounce is never gated\n");
    checkABounceIsNeverGated();

    std::printf (" a latched gate does not move\n");
    checkALatchedGateDoesNotMove();

    std::printf (" generated gestures\n");
    checkRandomGestures();

    if (failures > 0)
    {
        std::printf ("\n%d check(s) failed.\n", failures);
        return 1;
    }

    std::printf ("\nAll checks passed.\n");
    return 0;
}
