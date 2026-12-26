// ---------------------------------------------------------------------------
// WHAT A NaN READ POSITION ACTUALLY DOES, which four comments described
// backwards and nothing reproduced.
//
// A probe and not a test, deliberately, for a reason that is itself the
// finding: the last of the three things it measures is undefined behaviour,
// and `Tests/run.sh` builds with `-fno-sanitize-recover=undefined`, so a test
// that reached it would halt the suite. `run.sh` does not run `*Probe.cpp`.
//
// The claim this exists to keep honest, in `TrackOffset::clampMs` and in three
// places that copied it: "every comparison against a NaN is false, so the clip
// span test would reject every sample and the strip would play nothing". The
// premise is true. The conclusion is inverted, and the inversion is the whole
// of the mistake: BOTH span tests in `AudioEngine::renderAudioClips` were
// written as refusals, and a refusal assembled out of comparisons that are all
// false refuses nothing. So a NaN was accepted twice and handed to
// `ClipResampler::read`.
//
// The three measurements, in the order the engine reaches them:
//
//   1. the per sample span test, as the engine wrote it, against a NaN beat
//   2. the range test in front of the read, as the engine wrote it, against
//      the NaN frame that beat produces
//   3. `ClipResampler::read` at a NaN position
//
// The third is why this file is here. `(int) NaN` is undefined, gives
// -2147483648 on the hardware this studio runs on, and the tap loop then adds
// a negative offset to it, which is a signed overflow. A release build arrives
// at silence anyway, because -2147483648 fails the kernel's own bounds test
// and every tap is dropped, so the OUTCOME the old comment named is roughly
// what somebody would observe. It is reached through undefined behaviour on
// the audio thread rather than through a refusal, and the difference matters
// twice over: a reader who checked the stated mechanism found it false and was
// free to conclude the guard was belt and braces, and undefined behaviour is
// not a thing to leave on the audio thread on the strength of what one
// compiler does with it today.
//
// `TrackOffset::spanCouldBeRead` and `TrackOffset::spanHoldsBeat` are written
// as acceptances now, so 1 and 2 are refusals and 3 is unreachable from a NaN
// offset. The old forms are kept here, written out, so the measurement is of
// what was shipped rather than of a description of it: CLAUDE.md records that
// a probe demonstrating a fault against its own reimplementation of the code
// demonstrates nothing, which is the opposite risk and the reason the
// comparisons below are copied character for character out of the diff.
//
//   g++ -std=c++20 -O1 -g -fsanitize=address,undefined
//       -fno-sanitize-recover=undefined -I Tests/juce-stub -I Source
//       -o /tmp/TrackOffsetProbe Tests/TrackOffsetProbe.cpp
//   /tmp/TrackOffsetProbe
//
// (one command: the lines are split for width, not continued)
//
// Expected: the first two report that the shipped refusals ACCEPT a NaN and
// that the acceptances written in their place REFUSE it, and the third halts
// the probe with a signed integer overflow inside ClipResampler.h. A run that
// reaches the end without halting is a run whose compiler or library has
// changed what the cast does, and the conclusion has to be re-measured rather
// than assumed to still hold.
// ---------------------------------------------------------------------------
#include "ClipResampler.h"
#include "TrackOffset.h"

#include <cstdio>
#include <limits>
#include <vector>

int main()
{
    // Unbuffered, because the last measurement aborts the process and a
    // buffered report of the first two would be lost with it. The first
    // version of this file printed nothing at all for exactly that reason.
    std::setvbuf (stdout, nullptr, _IONBF, 0);

    const double nan = std::numeric_limits<double>::quiet_NaN();

    // A clip somewhere in the arrangement, and a block that does reach it, so
    // that nothing but the NaN is unusual about any of this.
    const double clipStart = 4.0;
    const double clipEnd   = 12.0;
    const double lo        = 3.0;
    const double hi        = 5.0;

    std::printf ("A NaN READ POSITION, THROUGH THE THREE TESTS IN FRONT OF THE READ\n\n");

    // First, that the rewrite is the old comparison negated for every pair of
    // ordinary numbers, which is what makes a NaN the only behaviour change.
    // Swept rather than asserted at one point, because a complement that holds
    // at one beat and not at a boundary would be the same class of fault as
    // the one being fixed.
    {
        int disagreements = 0;

        for (int b = -200; b <= 1600; ++b)
        {
            const double beat = (double) b / 100.0;

            if (TrackOffset::spanHoldsBeat (beat, clipStart, clipEnd)
                  == (beat < clipStart || beat >= clipEnd))
                ++disagreements;

            if (TrackOffset::spanCouldBeRead (clipStart, clipEnd, beat, beat + (hi - lo))
                  == (clipEnd <= beat || clipStart > beat + (hi - lo)))
                ++disagreements;
        }

        std::printf ("0. the rewrite against the comparisons it replaced, over 1801 beats\n");
        std::printf ("   positions where they disagree: %d\n\n", disagreements);
    }

    // ---- 1. the per sample span test --------------------------------------
    const bool shippedSampleRefuses = (nan < clipStart || nan >= clipEnd);
    const bool nowAccepted          = TrackOffset::spanHoldsBeat (nan, clipStart, clipEnd);

    std::printf ("1. the per sample span test\n");
    std::printf ("   as it was shipped, `beat < start || beat >= end`: %s\n",
                 shippedSampleRefuses ? "refuses the NaN"
                                      : "ACCEPTS the NaN, which is the inversion");
    std::printf ("   as an acceptance, spanHoldsBeat:                 %s\n\n",
                 nowAccepted ? "ACCEPTS the NaN" : "refuses the NaN");

    // And the clip level test beside it, which has the same shape and the same
    // consequence one loop out: a clip let through here is read per sample.
    const bool shippedClipRefuses = (clipEnd <= nan || clipStart > nan);
    const bool clipNowAccepted    = TrackOffset::spanCouldBeRead (clipStart, clipEnd, nan, nan);

    std::printf ("   the clip level test, `end <= lo || start > hi`:  %s\n",
                 shippedClipRefuses ? "refuses a NaN window"
                                    : "ACCEPTS a NaN window, the same inversion");
    std::printf ("   as an acceptance, spanCouldBeRead:               %s\n\n",
                 clipNowAccepted ? "ACCEPTS a NaN window" : "refuses a NaN window");

    // ---- 2. the range test in front of the read ----------------------------
    // The frame a NaN beat produces: the engine computes
    // `clip.readOffset + (beat - clip.start) * secondsPerBeat * clip.rate`
    // and multiplies by the source rate, and every one of those carries the
    // NaN through.
    const int    frames = 480;
    const int    reach  = 40;
    const double frame  = nan;

    const bool shippedRangeRefuses = (frame < -(double) reach
                                        || frame >= (double) (frames + reach));
    const bool rangeNowAccepted    = (frame >= -(double) reach
                                        && frame < (double) (frames + reach));

    std::printf ("2. the range test in front of the read\n");
    std::printf ("   as it was shipped, a refusal:                    %s\n",
                 shippedRangeRefuses ? "refuses the NaN frame"
                                     : "ACCEPTS the NaN frame, the same inversion");
    std::printf ("   as an acceptance:                               %s\n\n",
                 rangeNowAccepted ? "ACCEPTS the NaN frame" : "refuses the NaN frame");

    // ---- 3. the read itself ------------------------------------------------
    std::printf ("3. ClipResampler::read at a NaN position\n");
    std::printf ("   calling it now. Under the suite's own sanitizer flags this\n");
    std::printf ("   is expected to halt the probe inside ClipResampler.h, on a\n");
    std::printf ("   signed integer overflow of (int) NaN plus a tap offset.\n\n");

    const ClipResampler::Kernel kernel;
    std::vector<float> left ((std::size_t) frames, 0.5f);
    std::vector<float> right ((std::size_t) frames, -0.25f);

    const auto out = ClipResampler::read (kernel, left.data(), right.data(),
                                          frames, nan, 1.0);

    std::printf ("   it did not halt: the read returned %.9g / %.9g\n",
                 (double) out.left, (double) out.right);
    std::printf ("   RE-MEASURE. This compiler or library no longer does what the\n");
    std::printf ("   comment in TrackOffset::clampMs says was measured here.\n");

    return 0;
}
