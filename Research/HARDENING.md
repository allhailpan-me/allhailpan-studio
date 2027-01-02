# Hardening log

## 2027-01-01: the fade at every clip edge, which nothing had audited

### Status: done, 49 mutations, 44 caught, 5 checked no-ops, no fault in the header, three faults above it that this run may not touch

### What was looked at

`Source/ClipFade.h`, 471 lines, and `Tests/ClipFadeTest.cpp`, 1284 of them, plus
every call site: the one `gainAt` in `AudioEngine::renderAudioClips`,
`MainComponent::pushArrangement` where the window is built, `Project::resolvedFadeFor`
and `Project::edgeIsJoined` where the automatic fade is granted or declined, and
`PlaylistComponent`'s fade handles and shape menu.

What it is: the ramp at each end of an audio clip. Three shapes with a law each,
the de-click fade every edge gets whether anybody asked for one, the resolution
of two requested lengths into what the clip can carry, the conversion into beats,
and the gain the renderer multiplies every sample of every audio clip by, in
playback and in the bounce alike.

### Why this target

The brief's first heading is exhausted for the eighth time: `Fx/Unit.h` is still
the only JUCE free header in `Source` with no test and nothing still includes it.
The second and fourth headings pointed here. `ClipFade.h` had never been audited
and appeared in this log once, in a list of test programs another night happened
to run, and unlike `Fx/Unit.h` it is live.

### The header is sound

**No fault was found in the gain arithmetic**, by 49 mutations or by a separate
auditor pass over the header, the engine's use of it, the project model and the
playlist. `risingGain`'s three closed forms, the exact endpoints, the two laws,
the clamping and the non-finite guards, `resolve`'s split rule including the
clamp-first ratio, `windowFor`'s three clamps and `gainAt`'s two exclusive
branches all do what they claim.

The auditor swept 400000 geometries over the engine's real conversion route and
compared `gainAt` against an independent ramp written from the resolved seconds:
worst disagreement 4.9e-09, and that case is the `endBeat` clamp absorbing the
conversion round trip at a large `startBeat`, which is the clamp doing its job.
Playback and export cannot disagree: the window lives in the `Snapshot` and
`renderOffline` calls the same `renderAudioClips` over it, with `gainAt` applied
at exactly one place. The picture and the sound cannot disagree either: the
playlist's `paintFades`, `fadeHandleX` and `maxFadeSeconds` and the arrangement
push all go through the single `Project::resolvedFadeFor`. And the four things
rule holds for the four per clip fade fields: saved, loaded, cleared with the
clips, and in `sameClip` for undo.

### Mutation testing: 49 breakages, 44 caught, 5 checked no-ops

`Research/clip-fade-mutations.py`, kept so the score can be rechecked, with every
broken copy compiled using exactly `run.sh`'s flags: sanitizers,
`_GLIBCXX_ASSERTIONS` and `float-cast-overflow` included. The harness fails the
run on a stale anchor or a replacement that changes nothing, because an unmutated
file passes and would otherwise be reported as a survivor, and it reports in the
other direction too: a recorded no-op that starts being caught is a reason in this
file that has gone stale.

Run against the test as it stood: **42 of 49 caught.** Two survivors are now
caught and the other five are no-ops, each checked rather than assumed. Three of
the five are bit identical to the shipped code, and what makes each identical is
a property the test already asserts, which is the only kind of no-op worth
trusting:

- The two boundary comparisons in `gainAt`, `<` to `<=` and `>=` to `>`, are
  identical because `risingGain (s, 1.0)` is exactly 1.0 and `testShapes` pins
  that. At the instant the two ramps meet, the shipped code and the mutant reach
  unity by different routes and agree to the bit.
- Weakening `endBeat <= startBeat` to `<` is identical because at
  `endBeat == startBeat` the normal path collapses all four bounds onto the start
  by itself: the lengths are non-negative, so the min picks `endBeat` and the max
  picks `startBeat`, and the two are equal.
- The `startBeat` clamp in `windowFor` is dead exactly as the header proves, given
  non-negative lengths on a non-degenerate span.
- `out.out` computed as a proportion rather than as the remainder is within a
  couple of units in the last place, measured over 1.7 million splits. The
  shipped remainder form overshoots by up to 7.1e-15 as well, because
  `in + (clip - in)` is not `clip` in floating point either, and `windowFor`'s
  `max` absorbs whichever it is.

The second survivor now caught is collapsing the degenerate window onto
`endBeat` instead of `startBeat`. That is a no-op through `gainAt`, since every
bound takes one value either way, and the header's reason for preferring the
start turned out to distinguish nothing, which is finding 5 below. It is now
pinned rather than left free, because a choice nothing asserts is a choice that
drifts and the next reader cannot tell drift from intent.

### The gap: a tempo that is not positive

`windowFor` lists `beatsPerSecond <= 0.0` among the degeneracies it refuses and no
sweep in the file ever built one: every `bps` came from a tempo between 20 and 300
bpm. Dropping that term from the guard passed the whole suite.

`AudioEngine::setBpm` clamps to [20, 400], so it is defensive rather than load
bearing, and that is the reason it could rot unnoticed. The two halves fail
differently, which is why `testNonPositiveTempo` checks both: at exactly zero the
arithmetic arrives at the same window the guard does, so only the fields
distinguish them; below zero it puts `inEnd` before the clip's own start, which
breaks the containment the header advertises and which `gainAt` cannot see,
because it goes on reading unity everywhere.

### Findings: six claims, five of them in comments

**1. The comment on the load bearing clamp named a case in which nothing
happens.** `windowFor`'s last line raises `outStart` to `inEnd`, and the header
said removing it "produces overlapping ramps at ordinary places, such as a four
beat clip forty minutes into a session at 128 bpm". Measured, that case does not
cross, and not by luck: a clip with one fade filling it resolves the other end to
zero, which puts `outStart` at exactly `endBeat` while `inEnd` is clamped to
`endBeat` from below, so no geometry of that shape can cross. **0 of 400000** such
spans cross over the tempos and lengths the engine can produce.

The crossing needs a clip shorter than the two fades asked for, so that `resolve`
has split it and both ends are non-zero, each converted back into beats by its own
multiplication. **34377 of 176598** splits cross unclamped, worst 9.1e-13 beats.
The comment now says which kind of case reaches the line, and
`ClipFadeTest::testSplitCrossing` measures both halves with a worked geometry
behind them: a dotted quarter at 80 bpm two bars in, asking for a 50 ms fade in
and a fade out longer than the clip, overlaps by 1.8e-15 beats unclamped.

Worth saying what the line actually buys, because the old comment implied audio.
The overshoot is a fraction of a sample at any rate the studio opens at, so no
sample is ever multiplied by both ramps in practice. What it protects is the
window's own invariant, which is what `gainAt` is documented to rely on for its
two branches being exclusive.

**2. `Project::edgeIsJoined` declines the de-click fade at any sample exact
abutment, and the comment justifying that asserts something the snap grid
disproves.** Not fixed here: `Project.h` is changed by open pull requests #77 and
#79, and this run's brief is to work somewhere else.

`edgeIsJoined` compares position and nothing else. Its doc says "a join that is
exact was made exact by the studio rather than by hand, and it is the only case
where the audio either side is continuous", and that two clips dragged to within
a millisecond "still want de-clicking". Snapping is how clips are placed. At
120 bpm with snap at one bar, a two second clip at beat 0 ends at beat 4.0
exactly and anything dropped on the next bar starts at beat 4.0 exactly, so two
unrelated files meet with both edges declining the automatic fade and `gainAt`
returning exactly 1.0 on the last sample of one and the first of the other. That
is a step of up to two full scale with the 6 dB per octave spectrum the header's
own opening paragraph calls "the click". The auditor measured the trim round trip
as landing within 1e-13 beats of a snapped target, four orders inside the 1e-6
tolerance, so dragging an edge flush does it too.

The information to tell the continuous case from the abutting one is already in
the clip: a `Project::split` join has `o.sample == c.sample` and
`o.offset + o.length == c.offset`, and neither holds for two different files.
Nothing checks either. This is the project's recurring shape, a guard defeating
the feature it guards, and it is not a regression against having no de-click fade
at all, which is presumably why nothing noticed.

Two narrower cases of the same mechanism, also unfixed and also in `Project.h`:
a clip whose file has gone missing is dropped by `pushArrangement` but still
counts as a join, so its neighbour hard cuts into silence, which is the one case
the de-click fade is unambiguously for; and a take folder counts as a join at its
nominal `endBeat` even where `buildCompSpans` has clamped the last stretch well
short of it.

**3. Changing the project's automatic de-click length never marks the project
dirty.** Not fixed here: `MainComponent.cpp` and `PlaylistComponent.cpp` are both
changed by open pull request #77.

`autoFadeSeconds` is saved, loaded and reset by `clearAll`, and deliberately
outside the undo history, which `Project.h` states and which is the sentence that
makes the missing fourth thing look deliberate. `PlaylistComponent` sets it and
calls `changed()`, with a comment saying `markDirty` is "left to the same path the
loop range uses". That path is an explicit per field comparison in
`MainComponent::changeListenerCallback` with no term for `autoFadeSeconds`, and
`commit()` cannot see it either because `sameArrangement` compares tracks, clips
and groove. So: open a project, set the de-click fade to Off, hear the session
change, get no asterisk, close without a prompt, and reopen with 4 ms back on
every edge. The loop range's own comment two lines above spells out exactly this
failure for itself.

**4. Choosing a fade shape at a joined edge creates the hole the flags exist to
prevent.** Not fixed here: `PlaylistComponent.cpp` is changed by #77.

The shape menu sets `fadeIn = autoFadeSeconds` on an edge with no fade of its
own, with a comment saying this makes the fade explicit "at the length it was
already sounding". At a joined edge the length it was already sounding is zero,
because `autoIn` declined it. A drawn fade is never declined, by design, so this
turns a declined edge into a 4 ms ramp from silence in the middle of a continuous
waveform: split a clip, select the right half, right click its left edge, choose
Equal power. Worst gain error at the join 1.0 of full scale, which is the figure
`testAbuttingJoin` prints for "this is the fault".

**5. The degenerate branch's reason distinguished nothing.** It said collapsing
both ramps onto the start is what keeps `inEnd <= outStart` true for a reversed
span. Collapsing onto the end keeps it equally well, since the branch sets all
four bounds to one value, and a mutation that does so passes the whole test.
Corrected to say that one value is what matters, that which one is arbitrary, and
why the start was picked.

**6. Three smaller claims, corrected.** "Three milliseconds of silence" at a
granted join came from no measurement in this repository and holds only if -12 dB
counts as silence: measured through the shipped code, the composite gain is under
half for the whole 4 ms of the two ramps, under a tenth for 1.6 ms and under a
hundredth for 0.5 ms, and the test prints all three. The `Window` doc said an
entry wholly inside the clip is outside both windows, "which is every comped
stretch but the first and the last", which is true of the 4 ms automatic fade and
not of a drawn fade seconds long. And the header's Reaper citation claimed two
quantities per end where Reaper's automatic length is per item and this one is per
project, so the divergence is now named instead of sitting inside the citation.

### Also: the resolve sweep does not resemble a session

`testResolveProperties` asks for up to 45 seconds of fade on clips as short as
half a millisecond, so 170780 of its 200000 trials land in the split branch and
only 4360 reach the de-click path at each end. That is the right distribution for
finding faults in the split and the wrong one for the geometry a person can
actually hear, where almost every edge is the 4 ms automatic fade on a clip
seconds long and the split never runs. A session sized sweep now sits beside it:
100000 clips between a quarter of a second and five minutes, one edge in ten
drawn, which splits on 58 of them and asserts that an ordinary edge gets exactly
four milliseconds and exactly the de-click shape.

### What a later night should pick up

Findings 2, 3 and 4, in that order, once #77 and #79 have merged. Finding 2 is
the only one of the three that is audible on an ordinary gesture, and it wants a
decision as well as a fix: declining at a continuous join is right, and at a
snapped abutment of two unrelated files both answers are poor, since granting puts
a 4 ms hole in and declining leaves a step. The material for telling the two apart
is already on the clip.

## 2026-12-31: the driver search and the buffer the studio opens with

### Status: done, 38 mutations, 36 caught, 2 documented no-ops, one fault found and fixed, and four more found by auditing the fix

### What was looked at

`Source/AudioDefaults.h`, 332 lines, and `Tests/AudioDefaultsTest.cpp`, 560 of
them. It had never been audited here. It appears in this log twice and both
times only as the home of a constant somebody else was clamping with, never as
a target.

What it is: the driver preference order, the buffer size chosen on first run,
and the arithmetic that turns what a driver reports about its own latency into
a number the search can rank. It decides whether somebody who plugs an
interface in and presses a key can play through the result, before they have
opened a settings panel.

Why it was worth a night. It is the file that answers the complaint the whole
feature exists for, and two of the rules in it are load bearing in a way that
does not announce itself:

- `playable` has to refuse a reported zero, because a driver that does not
  answer scores zero and zero is the best possible score. An audit caught that
  before it shipped and CLAUDE.md records that the whole ASIO fix would have
  been defeated by it. Nothing had re-checked it since.
- `maxLatencySamples` exists so that a driver reporting something absurd
  cannot overflow an addition rather than merely give a wrong answer.

The second of those is where the night went.

### The fault: a bound applied by one of the two siblings and not the other

`maxLatencySamples` sat **between** the two functions that turn a driver's
report into a round trip, and that is how only the one below it came to use it.

`roundTripSamples` clamped each reported figure into the believable range
before adding them. `roundTripMs` added the two raw ints. It is the one
`AudioSettingsPanel` calls, on whatever `getInputLatencyInSamples` and
`getOutputLatencyInSamples` hand back, which is the driver's word for it and
nothing else.

Measured with the values laundered through `volatile` and compiled with exactly
`Tests/run.sh`'s flags:

```
roundTripSamples(INT_MAX, INT_MAX, 128) = 8388608
AudioDefaults.h:231:46: runtime error: signed integer overflow:
    2147483647 + 2147483647 cannot be represented in type 'int'
```

So the guard was present, correct, documented, and protecting the wrong half.
The existing test passed `roundTripMs` nothing larger than 480, and the one
case it did build out of `maxLatencySamples` was pointed at the sibling.

**Nobody will have heard this.** No driver JUCE 9.0.3 ships reports anything
near INT_MAX, and the file's own survey of what the backends return puts the
slowest of them at one and a half buffers each way. It is a guard that was not
guarding, found by reading the constant's comment and then checking which
functions actually honoured it, which is the shape this log keeps recording: a
claim in a comment that one of the code paths it describes does not meet.

### The second thing, which is reachable with smaller numbers

The clamp was symmetric, `[-maxLatencySamples, maxLatencySamples]`, so a
negative figure survived it and was then added. A negative latency in samples
is not a small latency, it is not a report at all: a latency is a duration.
Letting one through meant nonsense from one side subtracted from whatever the
other side reported honestly.

Measured against the shipped header before the change:

```
roundTripSamples(-480, 1000, 128) = 520        (the honest side alone is 1000)
roundTripMs(-480, 1000, 48000)    = 10.833 ms  (the honest side alone is 20.833)
```

That figure is not only a ranking. `RecordAlign::claimedRoundTripSamples` places
a recorded take by it, so a round trip understated by 480 samples is a take
written down 480 samples late against the arrangement: ten milliseconds at
48 kHz, audible against anything already on the grid, with nothing on screen to
say why.

The existing test had the right instinct and stopped one case short. It
asserts that `roundTripSamples (-480, 0, 128)` and `(-480, -480, 0)` do not
come out negative, so somebody had thought about negative reports. Neither case
mixes signs, and mixing signs is the only way the cancellation shows: with both
figures negative the sum is not above zero either way and the caller falls
through to the buffer, which is the same answer before and after.

Whether a driver ever reports a negative figure is not settled here and the fix
does not depend on it. What is settled is that two of the three possible
answers were being produced by code that had been written for one of them.

### The fix

`maxLatencySamples` moves above both functions, and the addition happens once,
in a new `reportedLatencySamples`, which both call. The bound cannot be applied
by one and not the other again without deleting the call.

The clamp in it is `[0, maxLatencySamples]`: a figure below zero is discarded
rather than subtracted.

**What moves, stated per caller, because the first version of this entry said
it generally and was wrong.** For `roundTripSamples`, which clamped before it
added, only the mixed sign case moves: all-positive was already bounded, and
all-negative still falls through to the buffer because the sum is not above
zero either way. For `roundTripMs`, which had no bound at all, the all-negative
case moves too, from a negative number of milliseconds to zero, and so does
every reported figure above the bound. Measured both ways round from `main` and
the branch:

| in, out | `roundTripSamples` before, after | `roundTripMs` before, after |
|---|---|---|
| 240, 264 | 504, 504 | 10.5000, 10.5000 |
| 0, 0 | 256, 256 | 0.0000, 0.0000 |
| -480, -480 | 256, 256 | **-20.0000, 0.0000** |
| -480, 1000 | 520, 1000 | 10.8333, 20.8333 |
| 2000, -3000 | 256, 2000 | -20.8333, 41.6667 |
| 5000000, 5000000 | 8388608, 8388608 | **208333.3333, 174762.6667** |

None of the moved cases crosses a `playable` or `tooSlowToPlay` boundary, so
nothing behaves differently on account of them. The point of writing them down
is that "only the mixed case moves" is true of one caller of a shared function
and false of the other, which is the comment drift this file keeps recording.

**And the mixed case is worse than first described.** At an input of 2000
against an output of -3000 the old readout gave **5.33 ms, which `playable`
accepts**: a driver reporting nonsense read as a perfect device. That is the
same failure shape as the reported-zero fault an audit caught here before it
shipped, and it is a better argument for the change than the one this entry
originally gave.

### What the new checks are, and why each one exists

All three were written because a mutation survived without them.

**The `volatile` laundering in them is insurance and is not what makes them
work, which is the opposite of what this entry first claimed.** A signed
integer overflow is instrumented by `-fsanitize=undefined` whether or not its
operands are constant. Measured: `add (2147483647, 2147483647)` from pure
literals aborts at -O0, -O1 and -O2 alike, and all four overflow mutations are
caught with the laundering stripped out entirely, at both -O1 and -O2. The
check at the top of `roundTripInSamples` passes three bare literals and catches
mutation 20 without any laundering at all, which is the counter-example sitting
in the same file.

The `SpectralEdit.h` trap CLAUDE.md records is a different one: a double to int
conversion, which GCC folds and **saturates**, so the test asserts the right
value against code that is wrong at run time. That is a hazard for a check on a
value, not for a check that a program does not abort. The laundering is kept as
cheap insurance for the value equalities and is no longer advertised as load
bearing. Recorded because this is exactly the shape the file warns about: a
justification that is present, plausible, and carried over from a different
kind of undefined behaviour without being measured here.

- **`nothingADriverClaimsMayOverflow`.** The readout, the samples figure, the
  buffer the estimate is doubled from, and the agreement between the ranked
  figure and the readout, all at INT_MAX. Under the sanitizers the addition
  aborts, so reaching the comparison at all is half of what this checks.
- **`theBoundIsTheSizeItClaims`.** Asserted in seconds rather than against the
  constant. See the gap below, which is the reason.
- **`nonsenseFromOneSideDoesNotEatTheOther`.** Mixed signs both ways round, the
  take placement figure stated as the number rather than as an equality, and
  the all-negative case pinned as unchanged.

### Mutation testing

Thirty eight mutations, compiled with the sanitizers exactly as `Tests/run.sh`
has them. The first run, against the header as it stood, caught 30 of 33. The
three survivors were all in the same place, which is what turned a reading into
a finding: **the bound was the one thing in this header that nothing checked
beyond its existence.**

| # | mutation | first run | now |
|---|---|---|---|
| 0 | plain Windows Audio back on the preferred list | caught | caught |
| 1 | ASIO not preferred first | caught | caught |
| 2 | exclusive mode listed among the sharing drivers | caught | caught |
| 3 | the taking drivers tried first | caught | caught |
| 4 | a taking driver not flagged as one | caught | caught |
| 5 | every driver flagged as taking | caught | caught |
| 6 | the taking drivers dropped from the order | caught | caught |
| 7 | `takesTheDevice` always false | caught | caught |
| 8 | the target has to be beaten rather than met | caught | caught |
| 9 | the largest size meeting the target wins | caught | caught |
| 10 | the first size meeting the target wins | caught | caught |
| 11 | the running maximum is a running last | caught | caught |
| 12 | the floor of sixty four dropped | caught | caught |
| 13 | the floor halved to thirty two | caught | caught |
| 14 | the target truncated rather than rounded | caught | caught |
| 15 | no fallback for a driver below the target | caught | caught |
| 16 | a sample rate of zero let through | caught | caught |
| 17 | the target is five milliseconds | caught | caught |
| 18 | a reported zero is believed | caught | caught |
| 19 | the estimate is one buffer rather than two | caught | caught |
| 20 | the believable bound dropped | caught | caught |
| 21 | a negative report cancels an honest one | **survived**, the fault | caught |
| 22 | the readout adds the raw figures | not tried | caught |
| 23 | only the input figure is bounded | not tried | caught |
| 24 | the buffer fallback not clamped | **survived**, gap | caught |
| 25 | the bound doubled, `1 << 23` | not tried | **survives, no-op** |
| 26 | the bound quadrupled, `1 << 24` | not tried | caught |
| 27 | the bound caps the sum, not each side | not tried | **survives, no-op** |
| 28 | the bound a thousand times smaller | **survived**, gap | caught |
| 29 | milliseconds and samples stop agreeing | caught | caught |
| 30 | the round trip is in seconds | caught | caught |
| 31 | output latency ignored | caught | caught |
| 32 | the readout divides by an unknown rate | caught | caught |
| 33 | `playable` believes an unmeasured zero | caught | caught |
| 34 | `playable` reaches past the warning | caught | caught |
| 35 | `playable` stops one millisecond early | caught | caught |
| 36 | the warning never fires | caught | caught |
| 37 | the warning fires on everything | caught | caught |

**38 mutations, 36 caught, 2 survivors, both genuine no-ops with the reason
recorded in the harness.** The numbering is the final one; the first run had 33
and the three the audit suggested were added afterwards.

Mutations 22 and 23 are the fault itself, added so it is pinned rather than
merely fixed: 22 restores the raw addition in `roundTripMs`, and 23 is the
half-applied guard, one side through the bound and one side raw, which is the
shape the original had.

**The two survivors are no-ops and are kept as no-ops rather than chased.**
Widening the bound to `1 << 23`, and capping the total instead of each side,
both leave every figure a real driver can produce untouched and every
downstream sum in `RecordAlign.h` well inside an int, so no input separates
them from the shipped code. A test that failed on either would be asserting
which constant somebody wrote rather than what the code answers. Both were
identified by the audit as mutations that ought to survive, and were run rather
than assumed. The direction that does matter is downward, where legitimate
figures start being clipped, and that is caught at `1 << 12`; upward is caught
at `1 << 24`. So the window is pinned at both ends and the two survivors sit
inside it.

Kept as `Research/audio-defaults-mutations.py`, which reports a stale anchor as
a failure rather than as a survivor, so a later edit to the header cannot turn
this score into a number measured against text that is no longer there.

### The two gaps, and why both are worth recording as shapes

**Mutation 24, the buffer fallback's clamp.** Correct in the code, and no test
reached it. The check that looked like it covered the bound passed INT_MAX in
all three arguments, so the reported branch returned first and the doubling was
never evaluated at all. The fallback is only reachable with **both** reported
figures at zero, which is the one combination that check did not use. A guard
behind an early return needs the input that gets past the early return, and an
argument list where every value is extreme is the least likely to supply it.

**Mutation 25, the size of the bound.** This is the better one. The existing
check was

```
check (huge > 0 && huge <= 2 * AudioDefaults::maxLatencySamples, ...)
```

which is written **against the constant it is checking**, so it scales with any
mutation of it and can only ever fail if the clamp is missing entirely.
Shrinking the bound by a factor of a thousand, to 4096 samples, passed: that is
85 ms at 48 kHz, well inside what a genuinely slow driver legitimately reports,
so a bad round trip would have been clipped into looking like a fine one and
every assertion in the file would have agreed. The bound's size is now asserted
in seconds, and separately every figure a real driver might report is required
to pass through untouched.

**A threshold checked against itself is not checked.** That is the same shape as
the tear rates in `Tuner.h`, which were measured at capacities chosen either
side of the requirement rather than across it, and it survived two audits there
for the same reason it survived here: every number in the assertion moves
together, so nothing can disagree.

### What was checked and found sound

Said so the next night does not redo it.

- **The driver order.** Eight mutations over the two lists, their combination,
  and the classification: all caught, including plain Windows Audio going back
  on the preferred list and exclusive mode being tried before something that
  shares. The test asserts the property rather than the literal list, so adding
  a driver does not mean editing it but putting the wrong one in does.
- **The buffer size arithmetic.** Ten mutations, all caught, including the
  documented regression of asking for five milliseconds instead of two and a
  half. The randomised comparison against an independently shaped reference is
  doing real work: it was the only thing that caught truncation in place of
  rounding.
- **`playable` and `tooSlowToPlay`.** Five mutations, all caught. The refusal
  of a reported zero, which is the audited fault CLAUDE.md records, is covered
  twice over: directly, and through the estimate that exists to feed it.
- **`chooseBufferSize` cannot return a zero or negative size**, as its comment
  claims. Checked by the randomised sweep and by the mutation that turns the
  running maximum into a running last, which returns -256 and is caught.

### What the audit of the fix found, which was four more things

The fix was reviewed by an auditor that had not written it, which is what
CLAUDE.md requires for anything touching timing. Four of its six findings were
real and all four are addressed above or below. Two were in sentences written
in this very entry, which is worth recording as plainly as the original fault:
a round whose finding was "a claim that is present, plausible and wrong"
shipped two of them in its own write-up.

- **The header claimed generally what was true of one caller.** Corrected above,
  with the measurement.
- **The justification for the `volatile` was false here.** Corrected above, with
  the measurement.
- **Two assertions in the new test were written against the constant they
  check**, which is this round's own headline finding reintroduced three lines
  from where it was found. They are asserted in seconds now.
  `theBoundIsTheSizeItClaims` is the only thing in the file that pins the
  bound's size, and it now fails both downward at `1 << 12` and upward at
  `1 << 24`, so the window is closed at both ends. The older check of the same
  self-referential shape in `roundTripInSamples` is deliberately kept, with a
  note saying what it can and cannot see: it is a check that a clamp happens at
  all, which is a different question.
- **The fix left two readouts reading the same pair of integers differently from
  the figure printed beside them.** This is the one that was a new fault rather
  than a bad sentence, and it is the cost of changing a shared quantity without
  walking every reader of it:
  - `AudioEngine::monitoringLatencyIsEstimated` did a second raw addition of the
    same two device figures. `deviceSearchReport` prints it next to
    `monitoringRoundTripMs`, and before the change both read the raw sum so
    they agreed about whether the driver had spoken. After it, at an input of
    -2000 against an output of 1000 at a buffer of 256, the report reads
    "Monitoring is 20.8 ms round trip on ASIO. That is estimated from the
    buffer size, because this driver does not report its own latency." The
    20.8 ms is the driver's own output figure, which is the one thing it is
    not. That line was also itself an unbounded `int + int` on the same pair.
    It goes through `reportedLatencySamples` now.
  - `AudioSettingsPanel` built the breakdown in brackets from the raw figures,
    so the parts stopped adding up to the total: "20.8 ms round trip for
    monitoring (in -10.0 ms, out 20.8 ms, buffer 256 at 48.0 kHz)". Bounded at
    the point they are read now, so the two halves sum to the figure beside
    them.
  - `MainComponent.cpp:2366` adds the same pair raw for the status bar, so the
    status bar and Audio settings can now show 10.8 ms and 20.8 ms for the same
    device at the same moment. **Left alone, because pull request #77 holds that
    file.** It is one line and the fix is the same call. Whoever is next in
    `MainComponent.cpp` should make it.

### What the audit settled that this entry had left open

- **Where an absurd figure could come from.** The comment on
  `maxLatencySamples` said it guarded "a driver reporting something absurd, or
  a settings file edited by hand". The second half could not be supported for
  the arguments this header actually takes: both latency figures arrive from
  `getInputLatencyInSamples` and `getOutputLatencyInSamples` on an open device,
  and the buffer from `getCurrentBufferSizeSamples` on the same device, so
  nothing here is reachable from a stored setting. `Prefs::recordTrimMs` is a
  stored setting and `Figures::midiInputLatency` is a slot awaiting a MIDI
  loopback probe, but both of those reach the bound through `RecordAlign` and
  not through these functions. The comment now says what it guards here, which
  is a driver that misreports, and says where the other claim belongs. Carried
  over unexamined when the constant was moved, which is how a justification
  outlives the thing that justified it.
- **Whether a driver can report a negative figure at all.** The entry above said
  it was not settled and that the fix did not depend on it. It is settled now.
  All nine backends JUCE 9.0.3 ships were read: WASAPI, CoreAudio, JACK, ALSA,
  DirectSound and the Android paths all build their figures as sums of
  non-negative quantities, and `juce_ASIO_windows.cpp` returns
  `inputLatency` and `outputLatency` straight out of the third party driver's
  `getLatencies`. So ASIO is the only backend that can produce one, which is
  the same population the reported-zero fix was written for.
- **A trim already measured and stored becomes wrong by the same amount, once,
  on an affected device.** `RecordAlign.h` names this as the reason the quantity
  is not to be changed casually, and the first version of this entry did not
  mention it. `LatencyProbe::trimMsFor` is `measured - claimedRoundTripSamples`,
  so at an input of -480 against an output of 1000 at a buffer of 256 with a
  true round trip of 1000: before, the claim was 520, the probe measured 1000,
  and a stored trim of +10.0 ms gave an offset of 1000, which is right. After,
  the claim is 1000 and the same stored trim gives 1480, so the take is pulled
  ten milliseconds **early** until the user measures again. The fix is still
  the right answer, and the direction is now written down rather than
  discovered. It affects only a studio that has run the loopback calibration on
  a driver reporting a negative figure on one side.

### Left for another night, with the reasoning rather than the intention

- **The search itself is in `AudioEngine.cpp` and nothing here compiles it.**
  The loop that walks `searchOrder`, opens each type, ranks it and breaks on the
  first playable one is the policy; this header is only its arithmetic. Reading
  it found nothing wrong, and its two load bearing decisions already carry
  comments recording the audits that produced them, including reading
  `bestTakesIt` back off the device manager rather than carrying it along. Not
  pursued further because a test for it would have to stub a device manager,
  which is a larger job than one night and is a different kind of test from
  everything else in `Tests/`.
- **`chooseBufferSize` at an absurd sample rate.** `(int) std::lround (rate *
  targetSeconds)` is undefined for a rate above about 8.6e11, and `lround` is a
  library call so neither `float-cast-overflow` nor `-fsanitize=undefined` sees
  it. Not pursued because every call site reads the rate off an open device and
  `tightenBufferSize` already refuses a rate at or below zero, so unlike the
  latency figures there is no path from a settings file into it. Recorded
  rather than fixed, so that whoever gives this file a second caller knows the
  conversion is not laundered.

## 2026-12-30: the hold pedal, which decides whether a note ever stops

### What is being looked at

`Source/HoldPedal.h`: the receiver model for controller 64. What a key is
doing (`silent`, `sounding`, `latched`), what the threshold is, what arrives
from the wire changes, and `releaseSequence`, the messages that leave a
conformant receiver with nothing sounding plus the model updated to match.

### Why this target

Four things picked it, and the fourth is the one that settled it.

- **No night has audited it.** It appears nowhere in this log: 0 mentions
  across 8759 lines before this entry.
- **It is audible, and in the worst way a studio can be.** What goes wrong
  here is a note that never stops, or a note cut off while a foot is still
  down. Both are things the player hears immediately and can do nothing
  about.
- **It has a published definition**, which is the territory CLAUDE.md's
  research section is about: MIDI 1.0 on the hold pedal against Note Off and
  All Notes Off, and the receiver's 0-63 / 64-127 threshold.
- **There is no mutation harness for it in `Research/`.** Almost every other
  header of this kind has one checked in: `meter-ballistics-mutations.py`,
  `plugin-latency-watch-mutations.py`, `send-pan-mutations.py` and thirty
  more. `hold-pedal-mutations.py` does not exist, and PR #87's own history
  ("Close four gaps the hold pedal test's mutation run found") says a run
  happened and was not kept, so the score cannot be rechecked and the gaps it
  closed cannot be shown still closed.

Targets considered and put down, recorded so the next night does not redo the
search:

- **`#141`, the mono take, merged this morning.** The obvious category 3
  pick, and read in full first: the diff, `Recorder.h` entire, the engine's
  record tap, `InputSource::takeChannels`, every reader of a
  `SampleData::audio` in the tree, the WAV writer and the pad byte. It
  already carries a researcher pass, an auditor pass and 21 mutations, and
  nothing in this reading contradicted any of it. Re-auditing it is the
  lowest marginal value of the four categories despite being the newest
  thing in the tree.
- **`Fx/Unit.h`**, for the ninth time. Still the only JUCE free header in
  `Source` with no test, still reached by nothing, and the fault recorded
  against `toIndex` on 2026-12-16 is still unfixed and still unreachable.
  Nothing has changed since that entry, so its reasoning stands.
- **`MeterBallistics.h`** and **`PluginLatencyWatch.h`**, the other two
  never-audited headers. Both already have a mutation harness checked in.

### Mutation testing: 53 breakages, 51 caught, 2 survived

`Research/hold-pedal-mutations.py`, kept so the score can be rechecked, which
is the thing PR #87's own run could not leave behind. Every broken copy
compiled with exactly `run.sh`'s flags, sanitizers, `_GLIBCXX_ASSERTIONS` and
`float-cast-overflow` included. The harness fails the run on a stale anchor or
a replacement that changes nothing, because an unmutated file passes and would
otherwise be reported as a survivor.

Run against the test as it stood: **52 of 53 caught**. One survivor was a gap,
one was a genuine no-op, and the gap is below. Both survivors are now named in
the harness with their reasons, so a later night that closes one gets a
`NO LONGER A SURVIVOR` line rather than silence.

The threshold, the three key states, `needsNoteOff` in both directions,
retriggering under the pedal, the deferral itself, what a lift releases on each
row, every malformed and mode message from the wire, the order of the release,
the room it counts against the room it uses, the row selection, the MIDI
channel and the refusal are all covered. So is the one mistake the header's
loudest section is about: putting the pedal back down to let a latched note off
through, which `theReleaseNeverPressesThePedal` catches.

### The gap: the same off by one, caught in two loops and invisible in a third

`HoldPedal.h` has three loops over `kNotes`, two in `releaseSequence` and one
in `setPedal`. The same mistake was written into all three.

| where | what the test did |
|---|---|
| `releaseSequence`, the loop that counts the room | caught: a release with exactly enough room was refused |
| `releaseSequence`, the loop that writes the offs | caught: note 0 was sent two note offs where one was owed |
| `setPedal`, the loop that clears the latched keys | **survived** |

The difference is not the mistake, it is what the mistake produces. The two in
`releaseSequence` each produce a message somebody counts. The one in `setPedal`
produces a byte, and nothing was looking at the bytes outside a row.

**What that byte is, in the engine.** `AudioEngine::liveNotes` is one
`std::vector<uint8>` of `kNumChannels * 16 * 128` bytes and `pedalChannel`
hands out a pointer at a 128 byte stride into it. So the byte after one
receiver's row is key 0 of the next MIDI channel's row on the same slot. An
over-running clear reads that key, finds it `latched`, and records it `silent`.
The engine has then forgotten a note that is genuinely sounding on another MIDI
channel, so no later stop sends an off for it: a hung note on a channel nobody
touched, caused by lifting a pedal somewhere else. That is the exact fault this
header was written to end, arriving through a neighbour's row. On the last slot
and the last MIDI channel it is past the end of the vector outright, and
`clipNotes` is laid out the same way at `slot * 128`.

**Neither sanitizer could see it, and the reason is the test's own data
structure.** `Storage` in `HoldPedalTest.cpp` is

```
    unsigned char live[HoldPedal::kNotes] {};
    unsigned char clip[HoldPedal::kNotes] {};
    unsigned char down = 0;
```

so `live[128]` is `clip[0]` and `clip[128]` is the pedal byte: the write lands
inside the same object's allocation and address sanitizer has nothing to say
about it. `_GLIBCXX_ASSERTIONS` does not look either, because the access goes
through a plain `unsigned char*` rather than through a container. CLAUDE.md
already records this shape, under `VoiceAllocator.h`, as having fooled an audit
here: the two halves of one mistake behave differently, which is exactly how it
hides. Worth noting that `noteOn`'s and `noteOff`'s bounds guards, removed as
mutations 13, 14 and 19, WERE caught by the sanitizers. So the suite is not
blind to this class in general, only where the over-running access is a
conditional write of a value that happens to land on a neighbour.

**The fix is the rig rather than the assertion.** `GuardedRows` reproduces the
engine's layout instead of one receiver's: a neighbouring row's worth of bytes
either side of each row, saved and compared after every operation. The guard
pattern starts at `latched`, because that is the one value an over-running
clear acts on. A guard filled with something no key can hold would be read,
found uninteresting, and left alone, which is a guard that proves nothing. The
check is pointed at two deliberately over-running loops first, so it has to
prove it can fail before any of its passes mean anything.

`nothingIsWrittenOutsideTheRows` drives every entry point over 400 trials with
both pedal positions, both row selections, keys at both ends of the row, and
768 guard bytes watched per trial. It also asserts that no emitted message
carries a data byte of 128 or more, which is what a write loop one past the row
emits before it touches a key.

### The other survivor is a genuine no-op, and is recorded as one

`return needed` in place of `return count` at the end of `releaseSequence`.
The two figures are equal in every reachable state for a structural reason:
both loops walk the same rows in the same order under the same `needsNoteOff`
call, the only thing the writing loop changes is the key it has just written
for, and the two rows are never the same array, so neither loop can see the
other's writes. `theRoomCountedIsTheRoomUsed` already asserts the equality over
60000 releases. No input can separate the two expressions, so a check that
caught this would be a check on which one was written rather than on what it
answers. Kept in the harness because the equality is an invariant somebody
could break later by putting a second condition on one loop and not the other.

The expected survivor the header predicts, dropping `&& ! liftPedal` from
`stillDown`, survived as the header says it does, which is the point of keeping
it: that line's comment tells the next reader to remove the term and NOT the
trailing `setPedal (c, 0)`, and mutation 36 shows what removing the call
instead costs.

### The claim that was marked unverified, read at last, and short of its point

The header carried one quotation marked **not verified**, the only one in the
file, because the page holding it could not be reached and an earlier audit had
looked for it on the two pages the file cites and found it on neither. It is
load bearing twice over: it is why individual note offs go out ahead of All
Notes Off, and why this model does not act on an incoming All Notes Off at all.

It has now been read, in two mirrors of the MMA printing and in two document
versions five months apart, under ALL NOTES OFF in CHANNEL MODE MESSAGES at
printed page 24:

    "Since recognition of All Notes Off is not required of the receiver, all
    notes should first be turned off by transmitting individual Note-Off
    messages prior to sending an All Notes Off."

- version 4.2.1, February 1996, at ccrma.stanford.edu, where the contents and
  the page header agree on page 24
- version 4.2, September 1995, at git.circuitlocution.com, where the page sits
  between footers numbered 23 and 25

**And the mark was hiding that the quotation was short of its own point.** The
version carried in the header and in `BACKLOG.md` stopped at "individual Note
Off messages". The sentence goes on "prior to sending an All Notes Off", and
that clause is the order `releaseSequence` emits in. So the order was being
justified by the half of the sentence that does not state it. The order was
right; its citation was not. The hyphen in "Note-Off" is restored for the same
reason: a quotation that has been checked should look like the thing it was
checked against.

Nothing follows from either half for the other thing the sentence is cited for.
Recognition not being required of a receiver is the same premise whichever way
the sentence ends, so an incoming All Notes Off still moves nothing in this
model.

The receiver threshold sentence was read a second time while that copy was
open, under CONTROLLER NUMBERS on printed page 12, which is the section name to
use for it rather than Control Change.

### One residual risk the header's own inventory did not name

`HoldPedal.h` has a section headed WHERE THE POLICY ACTUALLY LIVES, which
names three boolean literals in `AudioEngine.cpp` and says an earlier draft of
that list was one short. Every call site was walked again and the three are
right: `stopTrackedNotes` is reached from exactly two places, with
`silence.sustainUp` and with a bare `true`, and `releaseStaleClipNotes` passes
a bare `false` to `needsNoteOff`.

A fourth thing sits there and it is not a boolean. The order the messages
leave in is the header's; the order they ARRIVE in is
`juce::MidiBuffer::addEvent`'s, because `stopTrackedNotes` hands every one of
them over at sample 0. Appending keeps the order. Inserting in front of what is
already at that timestamp would put the pedal lift behind the note offs it
exists to get in front of, and a conformant receiver would latch every one of
them: the right bytes, in the order that makes them useless, with nothing
failing anywhere and no check here able to see it, because every check of the
order stops at what `releaseSequence` wrote.

JUCE appends. `MidiBufferHelpers::findEventAfter` skips while
`getEventTime (d) <= samplePosition`, so a new event goes past everything
already at its own time. **Read in a mirror of JUCE's source and not in the
9.0.3 tree this project pins**: the contents API is scoped to this repository
and the raw host needs an approval a scheduled session cannot answer. A 2021
JUCE forum post reports the opposite from an older revision, quoting a
different body of the same function, so this is recorded with its provenance
rather than taken on trust. `BACKLOG.md` carries the one line that settles it
from a tree with JUCE in it, and the engine's comment at that loop names the
comparison so the dependency is visible where it is relied on.

### Nothing in the header was wrong

No fault was found in `HoldPedal.h` itself. The threshold is the receiver's
rule at both ends, the three key states transition as the specification
describes, a latched key is reported sounding, `needsNoteOff` asks the right
question in both directions, a retrigger clears the release it was owed, a lift
releases both rows, the release emits the pedal first and the backstop last,
the worst case fits the constant exactly, and nothing in it can be made to
press the pedal.

What was wrong was one gap in the test, one quotation, and one unstated
dependency, which is the same shape as the PanOneParams night of 26 November:
the header held and its surroundings did not.

### What is now proven that was not

- nothing the model does writes outside the 128 bytes of a row, over 400
  generated trials across every entry point, with the engine's own neighbouring
  rows either side and the check proved able to fail first
- the same off by one in all three loops over `kNotes` is caught, where before
  it was caught in two of them
- no message the release emits carries a data byte of 128 or more
- the score is 51 of 53 and can be rechecked, with both survivors named and
  argued in the harness rather than in a pull request nobody will reread
- the sentence the whole ordering rests on is normative text with a section, a
  page and two document versions behind it, and reads as printed

---

## 2026-12-29: the spectral repair mask, and a class of undefined behaviour the whole suite was blind to

### What is being looked at

`Source/SpectralEdit.h`: the region of the time against frequency plane that a
spectral repair is drawn as, and the multiplier it asks for at each point of
that plane. `spectralRegionCoverage` is the raised cosine ramp from untouched
to covered, `regionGainAt` combines the time and frequency ramps into one
multiplier, and `applySpectralRegion` walks the frames and bins the region can
reach and multiplies each complex bin by it.

### Why this target

The routine's first category, a JUCE free header in `Source` with no test at
all, is exhausted: `Fx/Unit.h` is the only one left and the night of the 27th
passed it over on purpose, for reasons recorded below that have not changed.

So this is the second category. `SpectralEdit.h` had never been a night's
target and appeared once in this whole log, in passing. It is JUCE free, it is
entirely arithmetic, and what it decides is how much of somebody's recording
survives a repair.

### The fault: half a degenerate box still edited audio nobody selected

`spectralRegionCoverage` carries a guard written in the negative,
`if (! (distance < fade))`, and a paragraph saying why: a region comes from a
rectangle somebody dragged, a drag against a degenerate scale is one divide
away from producing a value that is not a number, and such a value has to fall
out as untouched rather than being carried into the cosine and multiplied into
somebody's audio.

The guard only half worked, and the half it missed is worse than the half it
caught.

With BOTH edges of an axis not a number, nothing reaches that guard at all.
`std::max (0.0, nan)` is 0.0, so a fade that is not a number is a region with
no fade, and the early return for a region with no fade takes it first. That
is the case the test covered, and it was never the case the guard was for.

With ONE edge not a number, which is what a drag that lost a corner gives, the
axis that still had an edge went on building its ramp. Measured at the shipped
defaults, a box with a start of 0.01 s and an end that is not a number:

```
  coverage of the time axis, low = 0.01, high = nan, fade = 0.02
    -0.0200 -> 0.000000
    -0.0100 -> 0.000000
    +0.0000 -> 0.500000
    +0.0050 -> 0.853553
    +0.0099 -> 0.999938
    +0.0101 -> 0.000000
    +0.0200 -> 0.000000
```

Two faults in one. The ramp is a repair applied to twenty milliseconds of
material nobody selected, reaching 0.99994 of full depth. And then it falls to
nothing in one step the instant the position passes the edge it does know
about, which is precisely the discontinuity this entire header exists to keep
out of a repair: the file's own first paragraphs are an argument that a step in
a mask is a new artefact standing where the old one was.

Nothing errors, nothing is infinite, and the audio is quietly wrong by 0.002 at
the shipped defaults.

**And the other edge is worse**, which this night's first write-up missed and
the audit found. With the LOW edge missing rather than the high one, `x < low`
is false for every x, so the distance is measured from the high edge and goes
NEGATIVE everywhere below it. A negative distance does not trip the guard
against a distance past the fade, so `t` runs past one without bound and the
ramp is not a ramp at all, it is a comb: full depth every fade's width, all the
way down the axis.

```
  spectralRegionCoverage (x, nan, 500.0, 50.0), on the header as it stood
    x     0.0 -> 1.000000      x   250.0 -> 0.000000
    x    25.0 -> 0.500000      x   300.0 -> 1.000000
    x    50.0 -> 0.000000      x   400.0 -> 1.000000
    x   100.0 -> 1.000000      x   450.0 -> 0.000000
    x   150.0 -> 0.000000      x   475.0 -> 0.500000
    x   200.0 -> 1.000000      x   499.0 -> 0.999013
```

Measured through the audio, a 1 kHz tone at 0.5 with a 500 to 1500 Hz notch
whose start time was what the degenerate divide lost: 0.359 of departure in the
first millisecond of the clip, which is 72 per cent of the signal, as a step.

Why that is confined to the first frame rather than the whole clip is an
accident of argument order and is worth writing down, because nothing in either
file said it. `std::min (a, b)` is `b < a ? b : a` and `std::max (a, b)` is
`a < b ? b : a`, so a value that is not a number propagates from the FIRST
argument and not from the second. `std::max (0.0, nan)` is therefore 0.0, which
is how a fade that is not a number becomes no fade, and `std::min (nan, x)` is
nan, which is how a start that is not a number collapses the walk to frame
zero. The containment is not a design.

Fixed by refusing a box that is missing an edge, which is what the guard
further down already intended for a box missing both:

```cpp
    if (std::isnan (low) || std::isnan (high))
        return 0.0;
```

### The second finding, which is about the suite rather than this header

A mutation that moved `toIndex`'s clamp from before the conversion to after it
survived the check written to catch it, and the reason is worth more than the
mutation.

`toIndex` turns a dragged position into an index, and the comment above it is
right that converting a double outside the range of an int is undefined
behaviour rather than a large int. What nobody had noticed is that **running
the suite cannot find that particular undefined behaviour**. GCC does not put
`float-cast-overflow` in `-fsanitize=undefined`, and does not cover it with
`-fno-sanitize-recover=undefined` either, so the conversion quietly yields the
most negative int and the sanitizers say nothing:

```
$ g++ <exactly the flags run.sh uses> ub.cpp && ./ub
-2147483648 -2147483648
exit=0
```

Worse, the first version of the check passed literals, and a compiler is free
to evaluate undefined behaviour itself:

```
  constant 1e300 -> 1024        the right answer, folded at compile time
  volatile 1e300 -> 0           what the processor does, at the wrong end
  constant 1e18  -> 1024
  volatile 1e18  -> 0
```

So the check was testing GCC's constant folder, which saturates and gets it
right, and not the function, which lands on bin zero. In the studio a position
is always a runtime value, because it comes from a time or a frequency somebody
dragged, and a region above Nyquist would have been repaired at the bottom of
the spectrum instead of the top.

Two things done about it. Every position in that check now goes through a
`runtime` helper that launders it through a volatile. And `Tests/run.sh` gains
`float-cast-overflow` in both its sanitizer list and its no-recover list, so
the rest of the project stops being blind to the same thing. **All 74 test
programs pass with it on**, so this costs nothing and closes a class of fault
that CLAUDE.md's own doctrine assumes is already covered.

### The claim that does not hold: the time taper

The header argued for its two time fades as the frequency argument a quarter
turn round: a bin on in one frame and off in the next is a step in that bin's
envelope, a step has energy at every frequency, so switching a band off
abruptly sprays a click up and down the spectrum.

It does not, and the reason is in `Spectrogram` rather than here. Every output
sample is a sum of the frames whose windows reach it, four of them at the
default hop, each tapered by the synthesis window on the way out, so the
fastest a bin's contribution can change is a window length however abruptly the
mask switches. Weighted overlap-add has applied a raised cosine before anybody
asks for one.

Measured, a 2 kHz tone with 1800 to 2200 Hz taken out over 0.4 to 0.6 s, as
energy landing between 4 and 20 kHz:

```
  hop  512,  0 ms of time taper: spray -117.6 dB, unedited tone's own leakage -116.4 dB
  hop  512, 20 ms of time taper: spray -117.7 dB
  hop  512, 80 ms of time taper: spray -118.2 dB
  hop 1024,  0 ms of time taper: spray -117.7 dB
  hop 1024, 20 ms of time taper: spray -117.7 dB
  hop 1024, 80 ms of time taper: spray -118.2 dB
```

Every reading is below the floor of the measurement, which is the tone's own
leakage. The frequency argument, by contrast, holds and is now asserted: 33.6
dB of ringing with a hard edge against 66.7 dB with 400 Hz of taper.

The first write-up of this put a number on the fall and the audit was right to
ask what measured it. Nothing did, and the number was wrong. Measured, as the
time from nine tenths of the tone to one tenth:

```
                        hop 256    hop 512   hop 1024
  no taper               15.0 ms    14.0 ms     7.5 ms
  20 ms of taper         19.5 ms    19.0 ms    10.5 ms
  80 ms of taper         49.0 ms    49.0 ms    48.0 ms
```

So it is not thirty milliseconds and it is not independent of the fade. What is
true is the narrower and more useful claim: with no taper at all the fall is
already shorter than the 43 ms window that is setting it, so the fade is not
NEEDED for smoothness. It does lengthen the fall, by a factor of three and a
half at 80 ms, so it is a control over how long the repair takes to arrive as
well as over how early it starts. What it cannot do is make the edge cleaner
than the synthesis window has already made it. The header says that now and the
test measures all three of those: the spray, the fall time against the window,
and that a wider fade lengthens it.

One more piece of wording the audit caught: both the header and the test
claimed these figures hold "at either end of the range of hops this class
allows", and `Spectrogram` allows any hop from 1 to half the window while the
test ran two of them. The test now runs an eighth, a quarter and a half of the
window and says so, and the audit's own sweep of every hop from 2 to 1024 found
the spray ratio between 0.751 and 0.781 against a threshold of 1.05, so the
claim was true and the evidence named for it was not the evidence that
existed.

### What was weaker than it looked, and is not now

**No check on the depth a repair delivers.** Every check in the file used a
gain of nothing or a gain of one, and those are exactly the two values where
reading an amplitude as a power, or a power as an amplitude, makes no
difference at all: zero squared is zero and one squared is one. A repair asked
for -18 dB and delivering -36, or -9, passed the whole file. It is now checked
at six gains, as the multiplier where the region fully covers the plane and as
decibels measured off the audio:

```
  a gain of 1.00000  asks for   +0.00 dB and the audio moved   -0.00 dB
  a gain of 0.50000  asks for   -6.02 dB and the audio moved   -6.02 dB
  a gain of 0.25000  asks for  -12.04 dB and the audio moved  -12.04 dB
  a gain of 0.12500  asks for  -18.06 dB and the audio moved  -18.06 dB
  a gain of 0.03125  asks for  -30.10 dB and the audio moved  -30.10 dB
  a gain of 2.00000  asks for   +6.02 dB and the audio moved   +6.02 dB
```

**The published taper table was printed and not asserted.** Three plausible
alternative edge shapes are all smooth, all monotonic, all take the tone out
and all leave its neighbour alone, so nothing separated them from the raised
cosine the header claims. Measured:

```
  fade Hz   raised cos       linear  cos squared
        0         33.6         33.6         33.6
      100         39.3         42.8         37.7
      200         51.9         50.5         45.4
      400         66.7         55.4         62.4
      800         79.6         61.4         75.2
```

The table is asserted now at 200 Hz and 400 Hz with about three decibels of
margin, and the overall improvement threshold is 30 dB rather than 25, because
a straight line manages 21.9 and a squared raised cosine 28.8.

**Nothing checked the bounds against the mask.** The comment above the
visiting bounds says they only decide which frames and bins are worth touching,
and that what each is multiplied by is decided by `regionGainAt` alone. If that
is true then the applied mask equals `regionGainAt` over the whole plane and
not merely inside the range the bounds walked. That is now one randomised check
over 240 regions, sizes, hops and rates, and it is what catches every way of
getting the bounds wrong: a fade added where it should be taken off, a loop
stopping one bin short, a fade below zero left unclamped. Worst disagreement
over the 240: 3.33e-16.

**Nothing told a product from the smaller of two ramps.** Taking the smaller is
what somebody would write from the words "inside both", and it agrees with the
product along every edge of the box, differing only in the four corners. Two
properties separate them and both are now checked: a product is separable, so
the ratio between the mask at two frequencies does not depend on the time; and
the smaller of the two creases where the ramps cross. The crease has to be
looked for ACROSS that line and not along it, because along it both ramps are
equal and the smaller of them is one of them, perfectly smooth. Measured across
it, the product's worst second difference is 1.23e-06 and the smaller of the
two turns a corner of 1.6e-03.

Also added: which end a runaway index clamps to, a degenerate drag at the
shipped fades, an unprepared spectrogram, the documented defaults, and the
frequency fade read against the bin spacing it claims as its floor.

### Mutation testing: 45 tried, 42 caught

`Research/spectral-edit-mutations.py`, compiled with exactly the flags
`Tests/run.sh` uses. Against the test as it stood on the 28th, 19 of 39 were
caught and 18 survived. Against the test as it stands now, 42 of 45 are caught
and the three survivors are genuine no-ops with a measurement behind each
judgement rather than an argument.

Six of those breakages were caught by the test only after the test itself was
fixed, and all six are in the commits. Three were found by the harness: the
constant folded index check above, a check on an unprepared spectrogram that
read bin 42 where an edit can only reach bin 0, and randomised regions that
never asked for a fade below zero. Three more were found by the audit, which
aimed three mutations at this night's own new guard rather than at the shipped
code and found that only half of it was pinned: every region in the test with
an edge that is not a number put it on the HIGH edge, so weakening the guard to
`isnan (high)` alone passed the whole file. That is the gap that hid the worse
half of the fault described above.

### The three survivors, each a genuine no-op

**The early out on the time ramp, removed.** Its condition implies the product
below it is zero, so taking it out reaches the same return by the same
arithmetic. Worth trying because an early out that guards a NaN would not be a
no-op and this one looks like one. It is not, and the reason is this night's own
fix: no coverage can be a NaN now that a box with an edge that is not a number
is refused outright.

**The near edge rounded up rather than down, and the far edge rounded down
rather than up.** Both are margin. The frame at the ceiling is the first one at
or after the fade begins, so every frame with any coverage is already inside the
walk and the one the floor adds is multiplied by one; the bin at the floor is
the last one at or below the top of the fade, for the same reason the other way
round.

The first write-up of this said the departure from a multiplication by one was
0.000e+00 over 1272639 positions and left it there. The audit asked for a size,
hop, rate and region where that is false and found one, and it was right to:
that zero came from randomly placed regions, where the near edge of a fade
essentially never lands on a frame time, so it was a fact about where random
regions land rather than a property of the arithmetic. `low - fade` and the two
conversions between seconds and frames are not exact inverses, so a frame can
sit one ulp inside the fade while the bound rounds it one ulp outside.

`Tests/SpectralEditProbe.cpp` now carries the measurement, aimed at the
boundary on purpose across eleven orders of magnitude of fade:

```
  regions dragged anywhere:                12643598 positions, worst 0.000e+00
  near edge aimed at a frame time:          2315478 positions, worst 1.016e-09
  the same, fades of a microsecond and up:   747011 positions, worst 0.000e+00
```

The departure only appears at a fade of a tenth of a picosecond, and is exactly
zero at every fade a person could set. The verdict is unchanged, the reasoning
behind it is not, and it is now in the tree rather than in a scratch directory,
which is what `*Probe.cpp` is for.

### What was checked and found sound

- The arithmetic of the mask itself. Over 240 randomised regions and 400 more
  in a scratch probe, the applied mask agrees with `regionGainAt` to 3.33e-16,
  including regions that start before the clip, end after it, reach below
  direct current and above Nyquist, and are handed over back to front.
- The phase, which an edit must leave exactly where the analysis found it. The
  existing check is sound and the gain is a real multiplier on a complex bin.
- The resynthesis round trip, which `SpectrogramTest` owns and which this
  depends on. Not re-audited: an open pull request, #68, is on that header.
- `applySpectralRegions` stacking, and the existing checks on extreme regions,
  which still hold. One of them holds vacuously and the audit was right to say
  so: `regions[4]`, the one described as infinite, is built from 1e300 rather
  than from an infinity and carries a gain of 1.0, and a gain of 1.0 makes
  `regionGainAt` return exactly 1.0 at every point of the plane whatever the
  geometry does, so its check on the audio cannot fail. It is still worth
  having, because it drives 1e300 through `toIndex` under the sanitizer. Real
  infinities are now checked separately, with a gain of 0.5, because widening
  this night's own guard from "not a number" to "not finite" survived the whole
  file and would have stopped a selection dragged off the top of the display
  from covering anything.
- The index clamp itself, now that it is tested with laundered inputs: in range
  for 20000 random positions including values at 1e290, and on the correct end
  whenever it runs off one.

### The audit, which found five things

Run as the project requires for anything touching audio, on the branch rather
than on the shipped code, and it earned its place. Four of the five are above:
the half guard, the thirty milliseconds, the 0.000e+00, and the vacuous
infinite region. The fifth is wording in the test banner, which claimed all
four figures of the taper table are asserted when two of them are. The hard
edge figure is now described as what it is: a region with no fade never reaches
the cosine, so 33.6 dB is a property of `Spectrogram` and not of the mask, and
it is held only by the monotonic run.

Three claims the audit checked and upheld, recorded so no later night repeats
the work: that the new guard is invisible to every legitimate region, by an
exhaustive sweep of 12^4 combinations of special values through the guarded,
unguarded and guard-after-swap variants, with the new test file printing
byte-identical figures against the old header except for the NaN checks; that
the tightened thresholds have enough margin for Windows and macOS, since the
ringing figures are a deterministic function of `std::cos` and `RealFFT` rather
than a noise measurement and are identical under GCC 13 at four optimisation
levels and under Clang 18; and that `float-cast-overflow` cannot break another
platform, since CI runs `run.sh` on `ubuntu-latest` only and Clang already has
that check inside `-fsanitize=undefined`.

### What is still not covered

- Nothing in `Source` includes `SpectralEdit.h`. Like `Fx/Unit.h` it is ahead
  of its caller, so the UI half, where a box becomes a `SpectralRegion`, does
  not exist to be audited. The guard this night fixed is about a drag against a
  degenerate scale, and whether that drag can ever produce one NaN edge rather
  than two is a question for whoever writes that UI. The header is now correct
  either way.
- The default `timeFadeSeconds` of 0.02 is under half of the 2048 point window
  it will be used with at 48 kHz. Now that the time fade is understood as reach
  rather than smoothing that is a defensible default and not a floor violation,
  which is why the comment was corrected rather than the number changed. Worth
  the owner's judgement when the editor lands.
- A frequency fade set in hertz does not mean the same thing at two window
  sizes, and the probe shows how much: 400 Hz is seventeen bins at 48 kHz and
  2048 points, where it is worth 66.7 dB of ringing, and four bins at 96 kHz and
  1024, where it is worth 37.0. The header names the spacing of one bin as the
  useful floor and that is right; what it does not say is that the useful
  SETTING scales with the same spacing, so a person would have to re-set the
  fade whenever the session rate or the window changed. An editor offering it in
  bins and converting would be the fix, which is a note for whoever builds that
  rather than a fault in the mask.
- `none > 0.3995` in the reach check passes because the loop it reads stops at
  0.3995 and returns a large number, so the printed "at its own edge and not
  before" is inferred and not measured. Harmless, and worth knowing before
  anybody edits that loop bound.
- A repair is judged by ear, and nothing here can do that. What the suite can
  say is that the box is applied where it was drawn, to the depth it asked for,
  with the edge shape the header claims.

---

## 2026-12-27: duplicating an effect, merged the same morning

### What is being looked at

`FxMove::copyTo` and the copy fork in `FxMove::remap`, merged this morning in
#134, and the half of that gesture no test in this repository compiles:
`AudioEngine::applyFxCopy` and `MixerComponent::duplicateFx`.

### Why this target

#134 merged at 11:57 on the 27th and nothing has audited it. It is the first
gesture in the studio that creates a plugin instance rather than relocating
one, and the pull request itself names the fault it was written to prevent as
the quiet kind: reuse the move's answer for the dragged plugin's address and
every automation lane on the original jumps onto the duplicate, leaving the
plugin still in the chain with no automation and the new one driving curves
nobody aimed at it. Nothing errors and the project still loads.

`Source/Fx/Unit.h` was the other candidate, being the one JUCE free header in
`Source` with no test at all. It was passed over because nothing in `Source`
includes it: it is the table infrastructure for effects that do not exist yet,
and the `Fx/Plugin.h` its own comment says wraps it is not in the repository.
Recorded here so a later night does not spend the same half hour finding that
out. Testing it would prove something about code nothing runs.

### Nothing in the shipped arithmetic is wrong

Both harnesses #134 shipped with were re-run against the tree as merged rather
than taken on trust: `fx-copy-mutations.py` reports 23 of 23 caught with no
survivors, and `fx-move-mutations.py` 21 of 23 with its two recorded no-ops
intact and no stale anchors. `AudioEngine::applyFxCopy` and
`MixerComponent::duplicateFx` were read line by line against
`AudioEngine::applyFxMove` and `setFx`, which are the two functions they are
variations of, and the order every comment in them claims is the order they
have. The plan is right, the appliers are right, and the fork in the remap, the
one thing the gesture exists to get right, is right and is swept.

So this is not a night that found a fault in the signal. It is a night that
found three breakages nothing could tell from the code, and one claim corrected
in one place of three.

### The three breakages that survived, worst first

`Research/fx-duplicate-audit-mutations.py` is tonight's harness. It
deliberately does not aim where the other two already do, which is `within`,
`across`, `copyTo` and `remap`'s two branches. It aims at the two predicates
the mixer's MENU is built from rather than the plan, at the shift list read as
a list, and at which free slot is chosen rather than which direction.

**1. Half of every rack is a region nothing may read, and nothing could tell a
bound that respects it from one that does not.** `Rack::occupied` is a fixed
array of `FxMove::maxSlots`, which is 16, and `Rack::slots` says how much of it
means anything. Every rack in the studio is 8. Bounding `Rack::isOccupied`
against the array instead of against the rack survived the whole suite, and so
did the same mistake in `within`'s range check on the destination slot.

The guard as shipped is the right one and both mutations are no-ops on every
rack the studio builds, because they all leave the tail zeroed. The reason that
is worth a check anyway is how invisible it is: the answer is identical on every
real rack, AND the stale entry is a member of the object rather than past the
end of an allocation, so it is the half of an out of bounds read that CLAUDE.md
records as invisible to the sanitizers. A later gesture that reuses a `Rack` and
shortens `slots` would be the first thing to find it, and it would find it as a
plan built from a plugin that is not there.

Closed by dirtying the racks on purpose: every slot past `slots` set occupied,
which no real rack does, and all four plan builders plus both predicates
required to answer exactly as they do on a clean rack. A plan is a function of
the first `slots` entries and of nothing else.

**2. The unequal length rack case was pinned for the copy and not for the
move.** `across` range checking the destination slot against the SOURCE rack's
length survived. The identical breakage in `copyTo` is caught, because the
copy's refusals pin a pair of racks of unequal length. #134's own commit message
explains exactly why that pin exists and why it cannot be seen any other way:
nothing in the studio has two racks of different lengths today, so a destination
checked against the source's length is invisible everywhere else in the file. It
pinned it for the gesture it was adding and left the older one, which more of
the studio reaches, uncovered. Now pinned for `across` too, along with the two
empty rack cases it was also missing.

### The claim corrected in one place of three

#134's own audit found that a duplicate dropped on its own slot does not always
push the original one slot later in the chain: a rack whose only room is above
slides the run upward, and the duplicate ends up the later of the two. It
corrected `FxMove::Plan`'s paragraph and `Research/BACKLOG.md` and left the same
sentence standing in two places.

The one that matters is `MixerComponent`'s menu, which still said a duplicate
"pushes the original one slot later and takes its place" as a flat statement of
what the gesture does. That is the comment a reader meets first, and it is
beside the code that decides whether the gesture is offered at all. The other
was in `Tests/FxMoveTest.cpp`, where it read as the general rule rather than as
the one rack shape the case below it pins. Both corrected.

And the measurement the correction rests on is now reproducible rather than
asserted. `FxMove.h` states it as a measured fact, "a rack full except slot 0
with the original in slot 3: the run slides up, the original lands in slot 2,
and it is the duplicate that is later in the chain", and nothing in the
repository produced that number. Pinned now, and it reproduces exactly: the
original lands in slot 2, the duplicate in slot 3, and the lanes follow the
original to 2.

### The one guard in `applyFxCopy` that was taking a value on faith

Fixed rather than recorded, because it is one line and it closes the only hole
in a guard that is otherwise exhaustive. `applyFxCopy` checks its inserts, its
plan's kind, its slots, its shift list and its `sameRack` flag, and it checks
them against the rack the engine actually holds rather than against the plan, on
the stated ground that a plan is a value and a caller can hand over any value it
likes. Then it stored its `dryBlend` argument straight into the atomic the audio
thread reads, and latched the ramp with it, unclamped.

A blend is a value too. `SlotMix::clampDry` exists for what the unclamped one
does, and `setFxDry` calls it on the way in from the project loader because an
`.ahp` is hand editable XML: a NaN arriving at the audio thread as a gain
silences the insert from that slot down with nothing to say which slot did it.
The only caller today reads the figure off the original's own atomic, where it
is already clamped, so this is defence rather than a fix and changes no
behaviour. It is the same line `setFxDry` already has.

### Mutation testing: 19 tried, 18 caught

Each one is run twice, once against the test as it stands and once against a
copy with this audit's three new sweeps switched off, so the A/B column says
which of them the additions actually earned rather than leaving that as a
claim. Two of the eighteen are caught only with the new sweeps on, and they are
the two in finding 1 above. The third, finding 2, is caught by a pinned case
rather than by a sweep.

The two new sweeps on the engine side caught nothing in this batch, and that is
stated rather than glossed. They hold cross component arguments that no
mutation in `FxMove.h` can reach, because what they are about lives in
`AudioEngine.cpp` and `MixerComponent.h`.

### The one survivor, which is a genuine no-op

**`remap` taking the last matching shift rather than the first.** `remap` walks
the shift list and returns on the first shift whose source matches the address;
both appliers walk the same list in order and mutate as they go. Those are the
same reading of one list only while no slot is the source of two shifts, and
nothing asserted that. While it holds there is at most one match, so first and
last are the same shift and the two readings cannot disagree.

Recorded as a no-op rather than as a gap because the thing it rests on is now
checked instead of assumed: `checkNoSlotShiftsTwice` asserts it for every plan
all three builders produce, since all three fill the list in through
`emitShifts`.

### What was checked and found sound

- `Rack::freeCount` is NOT a self referential oracle, which was the first
  suspicion of the night and the most promising one. The test computes its
  expectation of whether a plan should be allowed from `freeCount`, which is
  production code in the same header and is also what the mixer's menu is gated
  on. It looked like a test comparing a function against itself. It is not: the
  plan decides allowance through `freeBelowThenAbove`, by a completely separate
  route, so the two sides are independent and four separate breakages of
  `freeCount` are all caught. A hypothesis worth recording dead so the next
  night does not chase it.
- `AudioEngine::applyFxCopy`'s two steps, against the three `applyFxMove`
  applies and against the paragraph in `FxMove::Plan` that is the authority for
  both. The shifts come first and there is no lift, which is the whole of the
  gesture. Bypass and blend are carried with every displaced plugin and the
  duplicate arrives with the pair read off the original, which is what makes it
  a duplicate of what was heard rather than of what was loaded.
- `incoming` is declared before the graph lock and destroyed after it, so the
  frees land outside, and everything the audio thread indexes is sized on the
  message thread. `preparePlugin` and `addListener` run before the lock is
  taken, and `updateLatency` inside it, which is CLAUDE.md's standing rule and
  which a duplicate is on the list for twice over.
- The order in `MixerComponent::duplicateFx`: the description, state, bypass and
  blend are read off the original before the instance is asked for, because the
  original is addressed by slot and a copy into its own rack shifts it; the plan
  is made after the wait rather than before it, because the message thread is
  live while a plugin starts; and the listener goes on after the state is
  restored, so a refused duplicate does not leave the project dirty for an edit
  that did not happen. All three are right and all three are reasoned in place.
- A plugin that is missing from this computer cannot be duplicated, and reads as
  an occupied slot everywhere else, which is why the menu says so rather than
  offering an item that does nothing.
- Recording is refused for both gestures at the top of the menu, not only in the
  engine, so the reason reaches the user.
- The missing plugin table is rebuilt rather than edited in place, and curves
  are remapped once each rather than once per clip holding one.

### What is still not covered

- `AudioEngine::applyFxCopy` and `MixerComponent::duplicateFx` are still not
  compiled by anything here, and the two models of them in `FxMoveTest.cpp` are
  transcriptions. If somebody edits the engine and not the models, the sweep
  goes on passing. The section says so in its own comment rather than leaving a
  reader to assume otherwise.
- Nothing exercises the asynchronous path itself: an instance that arrives after
  the rack has changed, or after a take has started, is reasoned about and
  refused in three places and tested in none.
- The duplicate's own `dryAlign` is a fresh delay line that `updateLatency`
  sizes under the graph lock. `setFx` has had the identical shape since long
  before this gesture, so it is not #134's, but whether that sizing can
  allocate is a question for a night on `updateLatency` rather than for this
  one.

### Fx/Unit.h, recorded so the next night does not repeat the search

It is the one JUCE free header in `Source` with no test at all, which is the
top of this routine's target list, and it was passed over on purpose. Nothing
in `Source` includes it, and the `Fx/Plugin.h` its own comment says turns any
of its tables into a hosted plugin is not in the repository. It is
infrastructure for effects that do not exist yet. A test there would prove
something about code nothing runs, and its first real user is what should bring
one.

Its own documentation is already ahead of the tree in one place: it names
`Fx/Plugin.h` as though that file existed. Worth correcting whenever the first
effect lands rather than now, since the paragraph will have to be rewritten then
anyway.

---

## 2026-12-26: the time offset on one strip, merged the same day

### What is being looked at

`Source/TrackOffset.h`, `Tests/TrackOffsetTest.cpp`, and the engine and file
format that carry them: `AudioEngine::setInsertTimeOffsetMs`, the read shift
and search window at the top of `AudioEngine::renderAudioClips`, the latch in
`renderOffline`, and the `offsetMs` attribute in `ProjectIO`.

### Why this target

#132 merged on the morning of the 25th into the 26th and nothing has audited
it. It moves a read position, it is new in both the playback and the export
path, it adds a field to the file format, and it is per insert. Every one of
those is on the auditor's list, and a read position that moves the wrong way
is silence where the music was rather than a wrong number.

### The fault: a NaN read position was ACCEPTED by both span tests, not refused

Four comments said the same thing, and the first half of it is true:

> every comparison against a NaN is false, so the clip span test would reject
> every sample and the strip would play nothing

The conclusion is backwards. Both span tests in `renderAudioClips` were written
as **refusals**, and a refusal assembled out of comparisons that are all false
refuses nothing:

```cpp
if (clipEnd <= lo || clip.start > hi)      continue;   // once per clip
if (beat < clip.start || beat >= clipEnd)  continue;   // once per sample
```

Against a NaN every one of those four comparisons is false, so the condition is
false, so **nothing is skipped**. The NaN beat produces a NaN source time and a
NaN frame, and the range test in front of the read has the same shape and the
same consequence, so the NaN reaches `ClipResampler::read`. There it is cast to
an int, which is undefined, and the tap loop adds a negative offset to the
`-2147483648` that comes out of the cast, which is a signed overflow. Measured,
with exactly the suite's own flags:

```
Source/ClipResampler.h:839:19: runtime error: signed integer overflow:
  -2147483648 + -47 cannot be represented in type 'int'
```

So three tests in a row accept a NaN and the fourth thing it touches is
undefined behaviour on the audio thread.

**What saves it in a release build is the kernel's own bounds test**, which
drops every tap because `centre + i` is nowhere near the buffer, so the read
returns silence and the outcome the old comment named is roughly what somebody
would observe. That is why this survived: the prediction was right about the
symptom and wrong about the mechanism, and the mechanism is the part a reader
checks. A reader who checked it found it false and was free to conclude the NaN
guard in `clampMs` was belt and braces. It is not: it is the only thing between
a hand edited `offsetMs` and that path, and `Research/BACKLOG.md` already
carries an open question about NaN attributes across the rest of the loader,
which is to say the guard may be the only thing standing there for a while yet.

CLAUDE.md already records the same shape twice: "a comment that says the
opposite of the code", which it says two real latency bugs both had, and the
dithering note that "a NaN in the history makes every correction after it a NaN
and then the cast to an integer undefined", which is this exact ending reached
from a different direction.

### What was done about it

The two span tests are now `TrackOffset::spanCouldBeRead` and
`TrackOffset::spanHoldsBeat`, **written as acceptances rather than as
refusals**, which is the whole of the fix: a NaN fails to be accepted and the
sample is skipped, so the defined behaviour is the one every comment claimed it
already had. The range test in front of the read is turned round the same way,
because it is the one call site that can reach `ClipResampler::read`.

For every pair of ordinary numbers an acceptance is the old refusal negated
exactly, and that is measured rather than asserted: the probe sweeps 1801
positions across both tests and finds no disagreement. A NaN is the only
behaviour change.

They live in the header beside `shiftBeats` and `beatRead`, and for the reason
those two are there: a comparison that is a decision is a decision, and this one
cannot announce a mistake. Widen the refusal by one sample and the front or the
back of a clip is silent, with no click, no error and nothing on screen.

`Tests/TrackOffsetProbe.cpp` keeps the measurement. It is a probe and not a
test because the third thing it measures halts a sanitized build, which is the
finding, and `run.sh` does not run `*Probe.cpp`. The shipped comparisons are
copied into it character for character rather than reimplemented: CLAUDE.md
records that a probe demonstrating a fault against its own reimplementation of
the code demonstrates nothing.

Four copies of the wrong conclusion are corrected, in `TrackOffset.h`,
`AudioEngine.cpp`, `AudioEngine.h` and `TrackOffsetTest.cpp`.

### What was weaker than it looked, and is not now

`TrackOffsetTest` was a strong file: it asserts direction, bit identity against
the behaviour before the feature, the same amount of time at every rate, a
symmetric rounding, the travel, the sum, containment of every read beat in the
widened window over twenty thousand random mixers, and the real
`LatencyGraph::compute` either side of every offset the control can produce.
Three things were outside it.

- **The implication the two span tests rest on.** Containment says every read
  beat is inside the widened window. What `renderAudioClips` actually does with
  that is compare a CLIP's span against the window, and the step from one to
  the other is three facts about four comparison operators. It was reasoned
  and the reasoning is correct; nothing asserted it, because both comparisons
  were inline in a file that needs JUCE. Section 9 asserts it directly, with
  clip edges placed exactly on beats an insert reads, three of the four clips
  per trial, because a randomly generated edge lands on a boundary with
  probability zero and the boundary is the whole of what these say. It ends by
  requiring the check to notice a cheap test one sample too tight, so that a
  pass means something.
- **The published travel.** `limitMs` is a choice the header argues for over
  five lines and no assertion pinned it. Mutating it UPWARD survived every
  check in both test files, because both quantify over `limitMs` itself.
  Mutating it downward was caught, by a hardcoded `-50000 .. 50000` sweep bound
  in `ControlTextTest` that does not say it is pinning anything. A published
  figure held up by a coincidence in another file is what CLAUDE.md asks for a
  check against. Pinned in section 10.
- **`Window`'s own defaults.** A default of `-1` in either direction survived
  the whole suite. In the engine it is invisible: `widen` runs once per insert,
  so the first non negative shift overtakes it, and where every shift is
  negative `-1` happens to be exactly tight, since shifts are whole samples.
  Measured, and it is a no-op in the engine as it stands. What it breaks is the
  documented meaning of a `Window` that has been built and not widened, which
  is what the struct exists to define, and the existing unshifted mixer check
  cannot see it because it widens seventeen times before looking. Section 10
  asserts the default on a fresh one.

### Mutation testing: 36 tried, 33 caught

`Research/track-offset-audit-mutations.py`, a second harness rather than an
extension of the author's own, because the auditor must not be the author and a
harness is an argument as much as the code is: a run that reuses the author's
choice of what to break inherits the author's idea of what could go wrong. It
aims at the lines #132's own thirty three never pointed at, and at the pair
this audit moved into the header.

Three survived, all genuine no-ops with measured reasons, and all three
recorded in the harness:

- **the ceiling in samples dropped**, and the same clamp with only its late end
  kept. `clampMs` has already bounded the figure to the travel by the time the
  round happens, so `samples` can never leave `[-ceiling, ceiling]` and neither
  half of that clamp can fire. The header already says it is a guard against a
  future rate rather than against anything reachable today. Recorded rather
  than closed: the only test that could catch it would have to assert on a code
  path no caller can reach.
- **the rate guard widened from `> 0.0` to `>= 0.0`.** A rate of zero that gets
  past the guard multiplies through to zero samples against a ceiling of zero,
  so the answer is the zero the guard returns. A negative rate and a NaN rate
  are both still refused, because `!(x >= 0.0)` is true for either. The
  mutation changes the route to the answer and not the answer.

**And one of this run's own predictions was wrong, which is kept rather than
deleted.** A forward reach widened by the magnitude of any shift rather than
only a negative one was predicted a no-op, on the argument that a window wider
than it needs to be only admits clips the per sample test then rejects. That
argument is true and it is not why the mutation behaves as it does: it was
CAUGHT, by section 1's identity check that the window is exactly the old
`widestClipDelay` loop when no offset is set, which fires on any positive
compensation. A correct verdict reached through an argument that does not hold
is the shape CLAUDE.md records at the tuner's ring, and it is how a fault
survives the next reader, so the wrong prediction stays in the harness with its
correction beside it.

The two mutations that write either span test back as the refusal it replaced
are now caught, by the NaN assertions, and before this run they were not.

### What was checked and found sound

Everything else, and the list is worth having because the next night should not
repeat it.

- **The arithmetic.** No fault, which is also what #132's own audit found. The
  clamp, the conversion to samples and back, the rounding, the sum, the sign
  convention and the window are all what they say.
- **The search window is sufficient for any block, not just an evenly spaced
  one.** The engine takes the minimum and maximum over the block's own beats,
  so the widened span is `[min - back, max + forward]` and the extreme read
  positions are `min - max(shift)` and `max - min(shift)`, which are exactly
  those two. It holds at a loop wrap, where the block is not monotonic at all
  and the span merely becomes conservative. `TrackOffsetTest`'s model assumes a
  monotonic block, which is a faithful special case rather than a weakness.
- **Both call sites of `renderAudioClips` are behind `sequencing`,** and the
  live one is behind the device callback's `offlineActive` early return, so the
  render latch cannot be read by the live path and `renderOffsetSamples` is
  written before anything reads it. The one early `return false` in
  `renderOffline` is ahead of `offlineActive.store (true)`, so the flag cannot
  stick and silence the studio.
- **One reader of `clipDelaySamples`,** and the offset is folded into the shift
  at that one place, so nothing else in the engine can disagree about where an
  insert reads.
- **The four things new state needs.** Saved for every insert including the
  master, restored through the engine so the travel and the NaN are resolved by
  the one function that owns them, reset at `i = 0` rather than at 1 in
  `resetEngine`, and not captured for undo, which matches every other mixer
  control. The load loop's `isPositiveAndBelow (i, kNumInserts)` admits insert
  0, which the header's "it applies on insert 0 like any other" claim depends
  on.
- **A late strip loses that much off the end of a bounce, and it is not a
  divergence.** `renderAudioClips` runs only while the render is inside the
  song, and live playback loses the same material because the transport wraps
  at the end of the song. #132 states it and `Research/BACKLOG.md` carries the
  fix as still to do.
- **The figures in the prose.** A foot of air at 0.888 ms, a first null at
  563 Hz, one sample at 48 kHz as 0.0208 ms and 7.1 mm, `limitMs` at 768 kHz as
  384000 samples, a tenth of a millisecond as a null at 5 kHz: all correct.
- **The UI.** The drag discipline writes on the gesture's end, a typed figure
  applies at once, and the panel refreshes from the engine with
  `dontSendNotification` so that showing a figure is not a change to it.

### One comment corrected beyond the four

`TrackOffset.h` justified its quantisation note with "a control that reads to
three decimal places and acts in whole samples". The control reads to two:
`ControlText::offsetStepMs` is 0.01 and `formatOffsetMs` prints `%+.2f`. The
argument is unaffected and the figure beside it was wrong, which is the thing a
reader checks the comment against.

### What is still not covered

- `renderAudioClips` itself. The span tests, the window and the shift are all
  in the header and tested now, and the loop that calls them needs JUCE and a
  device. What is left unasserted there is the order of the calls, not their
  content.
- The project file, which needs JUCE to parse XML. The reset, the save and the
  load were read rather than executed.
- The cross test between `LatencyGraph` and `TrackOffset`, which #132 recorded
  as belonging to the session that owns the graph. `LatencyGraph.h` is held by
  #72 and is untouched here.
- `Fx/Unit.h`, found while picking a target: a JUCE free header with no test at
  all and, today, no caller anywhere in `Source`. It is the control table every
  effect's patch is meant to be saved through, and the first effect built on it
  will be the first thing to find out whether it works. Worth a night of its
  own once something uses it.

---

## 2026-12-25: the four modulators that are oscillators when driven hard enough

### What is being looked at

`Source/Synth/Lfo.h`, the low frequency oscillator, and `Tests/LfoTest.cpp`.

### Why this target

The brief's second heading. The first is exhausted for the eleventh time:
`Fx/Unit.h` is still the only JUCE free header in `Source` with no test, and
nothing in the tree includes it. Two more headers with no test turned up on the
same sweep and were set aside for the same reason, recorded here so the next
night does not spend the sweep again: `Fx/DelayLine.h` and `SpectralEdit.h` are
both JUCE free, both arithmetic, and neither is included by anything in
`Source`. The third heading was taken by #130's own auditor pass hours before
this run, which found and fixed an audible fault in the send switch and
mutation tested the header 38 ways, so reading it again tonight would be
repeating a night that has already happened.

`Synth/Lfo.h` had never been audited. It appeared nowhere in this log, there was
no mutation script for it in `Research/`, and it is reachable from the front
panel of the shipped instrument: `Synth/Voice.h` owns four of them per voice and
the matrix declares six octaves of rate modulation for each, which is what takes
one from a sweep to an audio rate tone and is the whole reason its edges are
antialiased at all.

### The header is sound

**No fault was found in its arithmetic**, by 63 mutations or by a separate
auditor pass over the header, the voice's use of it and the instrument's. Every
PolyBLEP branch, both edges of the pulse, the phase accumulator, the fade, the
generator and the audio thread rules all hold. Twelve new checks, one fixed
check and four corrected comments is what this night is.

What the auditor established and is worth not re-deriving:

- The two residual windows do overlap and are reachable, at a width of 0.02
  with a step of 0.45, and the output stays bounded because the two residuals
  are read at linked arguments: the plus one end of one always coincides with
  the minus one end of the other. Swept over 401 rates by 201 widths by four
  shapes, and again over 301 steps by 401 widths by 20000 phases, the largest
  magnitude is exactly 1.000000.
- The tempo synced path tops out at 400 bpm over the 1/32 division times eight
  octaves, which is 13653 Hz, under the ceiling at every device rate and well
  under the 25600 Hz the plain dial already reaches. At the other end 20 bpm
  over 32 beats is 0.0104 Hz, above the floor. An unmodulated synced LFO meets
  neither clamp.
- Nothing in the header allocates, locks, logs or throws. Every member is a
  scalar, the only library calls are `sin`, `cos` and `floor`, and `nextRandom`
  is integer arithmetic with defined wraparound, so `reset` and `noteOn` are
  safe from the callback, which is where `Voice::noteOn` and `Voice::kill` call
  them.
- A fade in progress cannot be disturbed by the per sample `setRateHz`:
  `recalculate` writes `increment` and `fadeIncrement`, and `fadeIncrement` is
  a function of `fadeSeconds` and the sample rate alone, so the recomputation
  is bit for bit the same and never touches `faded`.

### Mutation testing: 63 breakages, 58 caught

`Research/lfo-mutations.py`, each compiled with exactly the sanitizer flags
`Tests/run.sh` uses, and every anchor checked to appear exactly once in the
header before it is applied, so a mutation that quietly stopped matching is
reported rather than counted as caught.

| Where | Tried | Caught |
|---|---|---|
| `blep`, the residual every corrected edge is built from | 12 | 12 |
| `shapeAt`, which waveform and which correction it gets | 14 | 14 |
| `pulseAt`, the two edges corrected in opposite directions | 8 | 8 |
| `advance`, the phase and the once a cycle draw | 5 | 3 |
| `recalculate`, the rate and the fade | 5 | 5 |
| the dials and what each clamps to | 7 | 6 |
| the fade, the retrigger and the reset | 8 | 7 |
| the generator | 4 | 4 |

The first pass, against the test as it stood, caught 40 of 60. The three
mutations added after the auditor pass are at the end of the script, under
their own heading, and all three survived the test until tonight's last commit.

### The gaps, worst first

Every one of these is a deliberate breakage of the header that walked past the
whole suite.

**The correction was never checked for being the polynomial it claims.**
Replacing the residual's parabola with a straight line of the same two
endpoints is a different and worse correction, and on stray partials alone it
measures BETTER: -38.60 dB against the parabola's -32.61 on a sawtooth at
2371.3 Hz. Read that way it looks like an improvement, so the antialiasing
check, which is a stray partial measurement, cannot see it. Measured against
additive synthesis, which sees error wherever it lands, the parabola is about
three decibels nearer the band limited waveform at every rate: -25.71 against
-22.78 at 600.7 Hz, -19.68 against -16.49 at 2371.3, -17.06 against -14.14 at
5003.1. This is CLAUDE.md's wavetable lesson in a new place, word for word:
not aliasing and being accurate are different claims.

The second half of why it was invisible is worth as much as the first. **A rate
that divides the sample rate exactly puts the phase exactly on zero and exactly
on one minus the step at every single cycle, and those are the two points where
every residual with the right endpoints agrees.** The harmonic check runs at
10 Hz on 48 kHz for a good reason, so that a whole number of cycles fits the
window and every harmonic lands on a bin of its own, and that same choice makes
the parabola and the straight line bit identical. Measured: identical to 0.01 dB
at 1000, 400 and 100 Hz, and three decibels apart at 2371.3 and 5003.1. Every
rate in the new check is off that grid, and the uncorrected waveform is put
through the same measurement and required to fail the same bar, or none of the
passes would mean anything.

**Nothing checked that the sine and the triangle carry no correction**, which
the header says in as many words. A blep on the sine takes it from exact, which
is -241.84 dB from a sine because `shapeAt` returns `std::sin` of the same
phase, to -14.07 dB. It survived because the harmonic check runs at 10 Hz where
one corrected sample in 4800 is under its tolerance, and the stray partial
check only ever ran a sawtooth and a square. The triangle's own comment, that
its corners throw far less than a step, now has its number: the naive triangle
is 37.93 dB from band limited at 2371.3 Hz where an uncorrected sawtooth at the
same rate is 12.11.

**Nothing checked that any shape reaches full depth or sits centred.** The
bounded check asked only that nothing went too far, which a modulator at half
depth passes comfortably: halving the triangle leaves it running from minus one
to zero, which is half the movement on a note that is also half a unit flat.
Every bipolar shape is now required to reach both ends and to centre on zero,
and a pulse on twice its width less one, which it does to within 5e-7.

**The smooth random's join check was reading one sample to the side of the
turn.** A 20 Hz step on a 48 kHz device is a 2400th, which is not exactly
representable, so the cycle does not turn on sample 2400 and the check compared
two samples inside the same cycle. A raised cosine is flat at both ends, so a
sample either side of the join is flat too and the real code passed. So did a
version with the interpolation running backwards, from this value to the last
one instead of from the last to this, which leaves a jump of up to the whole
range at every cycle: it measured 1.2329 where the steepest legitimate step at
that rate is 0.0013, and the check read 8.3e-07 and passed it. The four
mutations this check did catch were all caught by its other half, the middle
going flat, so the join half had never been load bearing at all. The window is
three samples either side now, and with the interpolation reversed it reads
1.2705 against 0.0000 in the middle. A second check bounds the largest step
anywhere in the render against what a raised cosine across a whole cycle can do.

**A square followed the width dial undetected.** The square is written as the
pulse at a half precisely so that a patch setting or modulating a width cannot
turn it into something else, and every existing check ran it at the default
width, where the two agree exactly. At a width of 0.2 it becomes a fifth duty
pulse sitting at minus 0.6.

**The fade was pinned only to between about 0.6 and 1.95 seconds** for a
nominal one second, so making it take exactly twice as long as the dial says
passed everything. The dial goes to twenty seconds, so that is a vibrato the
panel says arrives after twenty and which arrives after forty, by which time
most notes are over. It is measured now against a second LFO identical but for
the fade, so dividing one by the other gives the fade itself rather than the
fade times a waveform: 0.25, 0.5, 0.75 and 1.0 at the quarters of whatever time
it was given, to within 0.002.

**The fade restarting on every note was never tested**, in either retrigger
setting, though the header's comment is explicit that it restarts whatever that
setting is. Moving the one line that does it inside the retrigger branch, which
is where somebody tidying would put it, leaves every free running patch with a
vibrato present from the attack of every note after the first.

**`reset` honouring the phase offset was invisible**, because `noteOn` sets the
phase too and is the default, so reset and then noteOn cannot see whether reset
did anything. With the retrigger off, which is an ordinary setting, reset is
the only thing that ever puts the phase where the panel says.

**Both ends of the width dial and the bottom of the rate dial were untested.**
Narrowing the width clamp from 0.02 and 0.98 to 0.1 and 0.9, which swallows a
fifth of the travel at each end, passed: the pulse was only rendered at a
quarter, a half and three quarters, and the one check that drives the dial to
its ends drives it with a square, which ignores it by design. The rate floor was
worse: both dropping it to nothing, which freezes the phase, and raising it a
hundredfold to 0.4 Hz, which is above the bottom of the rate dial itself and
would make the slowest two thirds of its travel do nothing, passed everything.
The floor is reachable, which is the point: the dial starts at 0.01 Hz and the
matrix takes it eight octaves down, asking for 3.9e-05 Hz. A minute at the
floor now has to travel 0.48 of the two units a sawtooth spans, which is what
0.004 Hz gives and separates it from frozen at one end and from the next decade
at the other.

**The generator's shift by 33 was unpinned.** Taking the low 23 bits instead
gives a sequence whose lowest bit alternates on every single draw, because the
bottom bits of a linear congruential generator have periods of two, four and
eight. It still covers the range and still passes two seeds disagreeing.
Nothing audible rides on bit 23 of a modulator, so this is pinned for what it
protects rather than for what it sounds like: measured, the real draws flip
their lowest bit on 50.7 per cent of steps and the low bits on 100.0.

### The five survivors, each a genuine no-op with its reason

None is a gap, and none can be closed by a test, which is why each is written
down rather than left for the next night to re-investigate.

**21, sample and hold reading `previousHeld`.** It relabels an independent
sequence by one cycle. The values still change once per cycle, still cover the
range, and after a reset the two are equal anyway, so every property measurable
from outside is shift invariant.

**34, the phase wrapped by `-= 1.0` rather than by `floor`.** While the step is
clamped to 0.45 the phase is under 1.45, so `floor` is always one. Reachable
only in combination with lifting the step clamp, which the harness does not
combine.

**35, a wrap at strictly greater than one.** Structurally a no-op rather than
merely unreached, which is the better answer. The phase does land exactly on
one, at every rate of the form the sample rate over a power of two: 93.75 Hz on
48 kHz gives a step of exactly 2^-9 and every partial sum up to one is exact.
It makes no difference because every shape reads the same value at one as at
zero, the residual being plus one just before the jump and minus one just
after, so both read the middle of it: the saw zero and zero, the square zero
and zero, the triangle minus one and minus one, the smooth random `held` and
`held`. And the phase re-synchronises on the very next sample, because
`floor (1 + dt)` is one. Bit identical over 2048 samples at 93.75, 46.875,
187.5 and 12000 Hz, the only difference anywhere being the sine by
`sin (2 pi)`, which is 2.4e-16.

**44, the rate ceiling at Nyquist rather than 0.45.** The step clamp in
`recalculate` catches it and produces the same step. This and 39, lifting the
step clamp, are two guards on the same thing, and each makes the other
unreachable from the dial, so neither can be caught by breaking it alone.
Lifted together, an LFO asked for a rate at or above Nyquist stops moving
entirely: measured, a constant 0.0000 where the real one is a bipolar 0.3025.
The new check pins that property, and catches neither mutation on its own,
which is correct and is said in the check's own comment.

**49, the fade's settled branch.** Exactly redundant. `faded` never exceeds
one, so whenever the step is one or more the branch below reaches the same one
and clamps to it, and no reachable state can tell the two apart. The header
now says so, because as written it read like a guard somebody must not remove.

### Four comments corrected rather than removed, three of them this run's own

CLAUDE.md records that two real bugs in this project each had a comment above
them claiming the opposite of the code, so these are worth the space.

**The bounded check claimed the corrected edges overshoot by construction**, and
a bound of 1.35 was sitting on that claim. They do not overshoot, at any rate or
any width. Inside the window after the jump the corrected saw is
`x^2 + 2x(dt - 1)`, whose extremum is `-(1 - dt)^2`, and before it
`1 - 2u.dt - (1 - u)^2`, whose extremum is `(1 - dt)^2`, both strictly inside
unity for every step. Swept over four sample rates, six shapes, 101 widths and
121 rates, the largest magnitude anywhere is exactly one, and it belongs to the
triangle, which carries no correction at all. The corrected shapes fall SHORT of
one by a step, which is what the comment in the new depth check says, so the two
comments contradicted each other and the other one was right. The bound is one
now, which asserts the real property: the correction never pushes a modulator
outside the range its destinations are scaled for.

**This run's claim that the step clamp is load bearing was wrong**, and so was
its figure. `PanOne::prepareToPlay` calls `Voice::setSampleRate` and
`Voice::setPatch` in the same loop, and `setPatch` forgets the cached rate
modulation, which forces `setRateHz` on the first sample of the next block and
re-clamps the rate against the new device rate. `Voice::setSampleRate` has no
other caller, so no sample ever reaches anybody through a stale step, and the
clamp is defence in depth. The figure of 10.8 is right for a rate clamped at
the old ceiling, which no dial can ask for, and wrong for the case the check
actually drives, which is a step of 3.2. And the assertion that catches it is
the bipolar one and not a bound on magnitude: at a step of 3.2 the phase orbit
is five points, so the peak depends on where the phase sat when the rate
dropped and runs from 1.2650 to 1.4727 over nearby starting phases, six of
twenty of them under 1.35. That assertion has been removed rather than left to
luck.

**This run's bound on a raised cosine's steepest step was quoted at twice the
figure the line below it computes.** The bound itself is right and is now shown
to be right rather than measured: the largest one sample step between values
`D` apart is `D sin(pi dt / 2)`, and `2 sin(pi dt / 2)` is under `pi dt` for
every step, so `pi` over the cycle is above the worst case for any pair and any
seed. Said in the comment so nobody loosens it.

**In the header, the step clamp justified 0.45 with an argument for one** and
pointed at a correction "below" that is a hundred lines above it. The real
reason for 0.45 is keeping a discontinuity inside one step and keeping a
pulse's two residual windows from swallowing each other. And `setRateHz`'s
ceiling goes stale when the sample rate moves under it, so `getRateHz` can
report a rate above the new Nyquist; that is deliberate, because re-clamping
would lose the rate for good and a device dropping to 8 kHz and back would not
return to the rate it was given. Both now say what they do.

### What is not covered

Nothing added here reaches the LFO through the instrument. `VoiceTest` does,
and the harness takes `VOICE=1` to run against it, but every check added
tonight drives the header directly. The patch to LFO plumbing in
`Synth/Voice.h` is therefore still covered only by `VoiceTest`, which this run
did not touch.

---

## 2026-12-24: the noise colour, which is the one filter here with a published definition

### What is being looked at

`Source/Fx/Tilt.h`, the spectral tilt, and `Tests/TiltTest.cpp`.

### Why this target

The brief's second heading. The first is exhausted for the tenth time:
`Fx/Unit.h` is still the only JUCE free header in `Source` with no test and
nothing in the tree includes it. The third was taken this morning for #128,
which arrived with 1129 lines of test, 38 mutations and a full auditor pass on
its transients, and reading it again tonight would be repeating a night that
has already happened.

`Fx/Tilt.h` had never been audited. No night had read it, there was no mutation
script for it, and it is the filter that turns the instrument's white noise into
pink and brown: `Synth/Voice.h` owns one per voice and `PanOneParams.h` exposes
it as a knob, so it is reachable from the front panel of the shipped
instrument. Its header published nine measured numbers and its test was 387
lines against a 453 line header, the sixth lowest ratio in the suite.

What was visible before a single mutation, and what chose it:

- `TiltTest::gainAt` built a fresh `Tilt`, prepared it and set the slope, for
  every single measurement. So every number in the whole test came from a filter
  in its initial state. `reset()` was never called and a slope was never changed
  on a running filter, and those are the only two things `Synth/Voice.h` ever
  does to it.
- `magnitudeAt` was documented as exposed "because a test that wants to know
  what the filter is supposed to do should be able to ask rather than assume",
  and no test asked. The makeup gain is computed through it.
- The tolerance on the slope was 0.25 dB an octave against a header publishing
  three decimal places, and three numbers were doing the work of sixteen.

### What was tried

43 mutations, in `Research/tilt-mutations.py`, compiled with the sanitizers
exactly as `Tests/run.sh` has them. The first 39 ran against the test as it
stood: **35 caught, 4 survived**. Four more were added afterwards against the
guard this night put into `setSlope`, because a guard that skips work is a
fault the moment it skips work that was needed. Against the test as it now
stands, **43 tried, 40 caught, 0 failed to compile, 3 survived**, all three
established below as genuine no-ops with a measurement behind each.

### The fault that is in the signal

**A setter on the modulation path redesigning what `prepare` had already
fixed.** `setSlope` recomputed every section's pole on every call: a tangent
and an arctangent per section, eight or nine sections depending on the sample
rate. None of that depends on the slope. A pole depends on its own frequency,
on the sample rate, and on a shift that depends only on the DIRECTION of the
slope, so a slope change that does not cross zero leaves every pole exactly
where it was.

That is a fault rather than an untidiness because of the one caller. The noise
colour is a declared modulation destination, and `Synth/Voice.h` line 641 reads
it per sample:

    nextNoise (modulated (destination.noiseColour, patch.noiseColour))

with `nextNoise` pushing the slope whenever it has moved. So any patch that
points an LFO, an envelope or a slope at the noise colour calls `setSlope` once
a sample, for every sounding voice. Measured on the real header, 2 million
samples a run:

| the colour | ns a sample | sixteen voices at 48 kHz |
|---|---|---|
| sitting still | 35.6 | 2.7 per cent of a core |
| modulated, before | 272.9 to 443.9 | 21.0 per cent |
| modulated, after | 203.3 to 301.9 | 16.1 per cent |

The machine this ran on has two cores and the timings scatter, so the figure
that does not scatter is the operation count: per call, 8 tangents, 8
arctangents, 8 powers and 16 square roots before, and 8 powers and 16 square
roots after, with the tangents and arctangents taken only when the slope
crosses zero. This is the same fault CLAUDE.md records taking out of
`Saturator::setDrive` and out of the voice's own retuning, both of which were
worth a fifth of a core, and it is in the same place for the same reason: a
setter that is also a modulation destination.

It is a saving and not a change. The tangent of an argument that has not moved
returns the double it returned before, so the output is bit identical with the
guard and without it, which was checked directly against the pre-fix header
over 130000 values across all five sample rates with the slope swept through
zero in both directions, a re-prepare and a reset in the middle. `TiltTest`
now pins that property from the inside as well, by reaching each slope both
directly and from the far side of zero and comparing bit patterns.

### The faults that are in the claims

**1. The published ripple table was never a measurement of this filter.** The
header printed:

    asked       -1.5    -3.0    -4.5    -6.0
    measures    -1.48   -2.97   -4.47   -5.98
    ripple       0.11    0.15    0.17    0.14  dB

The gradients are right. The ripples are not, and not by drift: the filter in
the tree measures 0.163, 0.181, 0.095 and 0.147, so the column published as the
WORST of the four is in fact the best of the four, by a factor of nearly two.
That ordering cannot come from the same arrangement at a different time, and it
does not reproduce at any single sample rate either: at 44.1 kHz the four read
0.115, 0.133, 0.074 and 0.120.

The shape of how it survived is the part worth keeping. `TiltTest` printed its
own ripple figures on every run, right beside the header quoting different
ones, and bounded them at 0.2 dB falling, loose enough that nothing ever
compared the two. A measured number with a loose bound under it is not a
checked number.

**2. The rising direction was quoted as one figure for a range over which it
varies fourfold.** The header said rising "measures within a tenth of a decibel
per octave of what is asked for as well, but with about 0.30 dB of ripple". At
+3 an octave that is true. The control accepts twelve decibels an octave, and
across that range:

| asked | measures | ripple |
|---|---|---|
| +1.5 | +1.471 to +1.481 | 0.130 |
| +3.0 | +2.925 to +2.948 | 0.347 |
| +4.5 | +4.358 to +4.400 | 0.711 |
| +6.0 | +5.768 to +5.831 | 1.246 |
| +12.0 | +11.107 to +11.256 | 5.422 |

So "within a tenth of a decibel per octave" fails from +4.5 upward and is out by
0.89 at the top, and "about 0.30 dB of ripple" is out by a factor of eighteen
there. And `TiltTest` only ever measured one rising setting, +3.0, which is the
one setting where the quoted figure holds. That is the same shape as the
`SpectrumAnalyser` figures this log already keeps: measured in the one
configuration where everything is comfortable and written down as a general
property.

The falling direction degrades too, which the header never said: -12 an octave
holds its gradient to 0.05 but ripples 1.45 dB.

**3. "More sections do not help" was right, and its figures were not.** The
header said one section every octave and one every three quarters both measure
0.30 like the shipped one and a half. Measured at every rate, the worst rising
ripple at +3 is 0.347 as shipped, 0.386 at one a octave and 0.374 at one every
three quarters: finer is slightly worse, not equal. On the falling slopes it is
worse by much more, 0.095 against 0.159 and 0.200 at -4.5 an octave, which
turns a vague claim into a real argument for the spacing: it is the best of the
three in the direction the filter is specified for.

**4. `magnitudeAt` invited a test to ask it what the filter does, without
saying where the answer is true.** It evaluates the analogue prototype at the
frequency it is handed. The running filter is the bilinear transform of that
prototype, and nothing prewarps the evaluation frequency, so the two part
company towards Nyquist: 0.75 dB apart at a fifth of the rate at -6 an octave.
Harmless where it is used, because the makeup gain is taken at the geometric
centre of the designed span, 465 Hz at 48 kHz, a hundredth of the rate. A trap
for anyone who asked it about the top of the band.

Writing the check for it turned up a figure nobody had: rising is five times
worse here too, 0.454 dB at +6 an octave against 0.032 falling, for the same
structural reason as the ripple. A rising slope shifts every pole up by half
the section spacing, so its top sections sit closer to Nyquist, which is
precisely where the missing prewarp bites.

**5. `Synth/Voice.h`'s `nextNoise` described the voice before this filter
existed.** Its doc comment said "One pole of lowpass on a white source, which
is 3 dB per octave rather than the 3 dB per octave pink is", a sentence that
does not resolve, and concluded "It is not pink and does not claim to be". The
body beneath it is the tilt cascade and its own inline comment says a half is
pink and one is brown. A comment claiming the opposite of what the code does,
which is the fault CLAUDE.md names as this project's recurring one, left where
it would send the next person looking for a feature that is already there.

### The four survivors, and what each one was

**12, `prepare` no longer re-applies the slope: a gap, and an audible one.**
`prepare` designs the cascade for the new rate and then re-applies the slope the
filter already holds. Dropping that last line left the whole suite green,
because every measurement in the file sets the slope after preparing.

The voice does not. It pushes a slope only when the colour has moved, and the
"has it moved" guard, `lastNoiseSlope`, belongs to the voice rather than to the
filter. So a filter that forgot its slope on a re-prepare would never be told
again: every patch's noise would turn white the moment somebody changed the
sample rate or the buffer size in Preferences, and stay white until they took
hold of the colour knob. Nothing errors, nothing looks wrong, and the one
control that would fix it is the one nobody would touch, because the knob is
already where they want it.

Closed by `aSampleRateChangeKeepsTheSlope`, which does to the filter exactly
what `Synth::Voice::setSampleRate` does and nothing else, then asks what it
measures.

**38, `reset()` does nothing: a gap, and an audible one.** The voice calls it on
every note start. The lowest section of the cascade has its pole at 10 Hz, so a
state left behind decays over something like a tenth of a second. Measured, by
giving a used filter and a fresh one the same new note and differencing them:

| slope | a missed reset adds | down to a hundredth of that after |
|---|---|---|
| -3 an octave | 0.0236, which is 32.6 dB down | 54 ms |
| -6 an octave | 0.0809, which is 21.8 dB down | 73 ms |

A low frequency excursion 21.8 dB down arriving under the attack of every note
that happens to reuse a voice is a thump, which is the fault CLAUDE.md's note
about a DC offset into a gate is about.

Closed by `resetClearsTheState`, which checks bit patterns rather than a
tolerance, because the claim is exact: a filter that has been reset is a filter
in its initial state, so it must answer the same input with the same bits as one
that was just built.

**13, `prepare` no longer calls `reset()`: a genuine no-op.** `prepare` does
`sections.assign (n, Section {})` before it, and `assign` replaces every element
with a copy of the value whatever the size was, so the state is already zero by
the time `reset()` runs. The call is defensive and costs nothing, and removing
it changes no output at any rate or slope. Kept, because it is the line somebody
would look for.

**40, the held pole is taken as `poleHz * shift` rather than back out of the
tangent: a genuine no-op, and the comment above it was a false distinction.**
This mutation was written against code this night added, expecting it to be
caught, and it exposed something better than a gap.

`setSlope` sets `g = tan (pi * poleHz * shift / rate)` and then recovers
`poleWarped = atan (g) * rate / pi`, and the comment above it said that this
gives "where the running filter really has the pole rather than where it was
asked for". It does not, because those two are the same thing: the arctangent
inverts the tangent. Measured over every pole this filter can place at all five
sample rates, shifted and not, 67 of 84 come back bit identical and the other 17
differ by at most 1.4e-16 relative, which is the last place of a double.

Which is the point of prewarping, said the wrong way round. The pole IS where it
was asked for, and that is a property to state rather than a discrepancy to
correct. The round trip is kept, because it is the honest way to ask the
question and now costs an arctangent only when the slope changes direction, and
because replacing it would move the makeup gain by an ulp and so give up the bit
exactness against the released build that the rest of this change holds. The
comment is now the measurement instead of the claim.

**4, `ceil` becomes `floor` in the section count: a genuine no-op in behaviour,
and a broken rule.** It drops one section at every rate, taking the spacing from
1.34 to 1.49 octaves up to 1.51 to 1.71, so the stated "one section every one
and a half octaves" stops being true at every one of the five rates. What it
does not do is change anything measurable: the ripple moves by up to 0.02 dB and
in both directions, 0.115 to 0.124 at -1.5 and 0.095 to 0.076 at -4.5. That is
consistent with the header's own finding that the ripple is insensitive to the
spacing, and it means the 1.5 cannot be pinned by a measurement because the
design does not depend on it tightly enough to notice. Recorded as a no-op
rather than closed with a check on the section count, which would be a test of
the code's spelling rather than of what it produces.

### What the new checks are worth

Three of the four mutations aimed at the guard added this night were caught;
the fourth is survivor 40 above, which turned out to be a no-op and a better
result than a catch.
`the guard never notices a direction change` and `the guard is not forgotten on
a re-prepare` are the two ways a cache like this goes wrong, and CLAUDE.md's
note on the voice's own caches is about exactly the second one. The guard is
seeded with a quiet NaN in `prepare` for the same reason and in the same way.
Both are caught, the second by the sample rate check written for survivor 12,
which is the same fault wearing different clothes.

### Where the test ended up

- Five sample rates rather than four. 88.2 kHz was missing from a list whose
  whole purpose is that a figure from one rate is not a property of the filter.
- Nine slope settings rather than six, covering both directions rather than one
  rising setting.
- A gradient and a ripple bound per setting, from the probe's measurement of all
  five rates with about fifteen per cent over it, instead of three numbers for
  sixteen cases. Falling is held ten times tighter than it was. The old rising
  ripple bound had 0.003 dB of margin on it, which is a test that would go red on
  a libm that rounds differently.
- Four checks that did not exist: `reset()`, the slope across a sample rate
  change, the designed response against the running filter, and the guard.
- `Tests/TiltProbe.cpp`, so the published table can be rechecked rather than
  trusted. Not run by `run.sh`, as a probe should not be.

### What is still not proven

The ripple figures are a property of this arrangement of sections and nothing
derives them from the design, so a change to the spacing or the span will move
them and the bounds will need remeasuring rather than reasoning about. The probe
is there to make that a minute's work. And `magnitudeAt` is still the prototype
rather than the filter: it would be possible to prewarp the evaluation frequency
and have it agree everywhere, which is a change to what the function means and
so not a hardening night's business, but it is the obvious next step for anybody
who wants to ask it about the top of the band.

---

## 2026-12-23: the slot mix as the engine applies it, which nothing compiles

### What is being looked at

`Source/AudioEngine.cpp` and `Source/ProjectIO.cpp` as #126 left them, which is
the per slot mix control merged this morning. Not `Source/SlotMix.h`: that
header arrived with 980 lines of test and sixteen mutations, all caught, and
re-auditing it would be repeating a night that has already happened.

### Why this target

The brief's third heading. #126 is the newest work in the tree and the only
merged change no night has read. The first heading is still exhausted, for the
ninth time: `Fx/Unit.h` remains the only JUCE free header in `Source` with no
test and nothing in the tree includes it.

What chose it over the other merged work is the same gap the 2026-12-22 entry
found in the stereo width: the proven part and the shipped part are not the
same part. `SlotMix.h` is arithmetic and is tested. The 193 lines #126 added to
`AudioEngine.cpp`, the 84 it added to `ProjectIO.cpp` and the 77 in
`MixerComponent.h` need JUCE, compile nowhere here, and decide whether any of
that arithmetic reaches a listener correctly. `Research/slot-mix-mutations.sh`
says so in its own words.

### What was tried

28 mutations, in `Research/slot-mix-dry-leg-mutations.sh`, compiled with the
sanitizers exactly as `Tests/run.sh` has them, against the new
`Tests/SlotMixDryLegTest.cpp`. **23 caught, 5 survived**, of which two are
covered by `SlotMixTest` and three are genuine no-ops. The first run of them
caught 19 and the three gaps that opened are recorded below, because each was a
different way of writing a test that cannot see the thing it is about.

### The two faults

Both are in the engine, both are audible, and neither was reachable from any
test that existed. `SlotMix.h` is arithmetic and is proven; what the engine
asks it is not the same question.

**1. The blend at the default position is not the no-op the file format
promises.** `ProjectIO.cpp`'s version 18 note says an older project "mixes
identically, exactly and not nearly: no dry at all is a multiply by one on the
wet and by nothing on the dry". The multiply by one is exact, measured: a float
widened to a double, multiplied by one, added to nothing and narrowed back is
bit identical, over every block size tried. The multiply by nothing is not,
because nothing times an infinity is a NaN and so is nothing times a NaN.

`processInsert` asked one gate where there are two questions. The unprocessed
copy may only be skipped when the delay line holds no state, which is
`canSkipDryTap` and which is right. The blend LOOP may be skipped wherever it is
the identity, which is a weaker condition, and the two were run together. So a
latent slot with its control untouched at the whole of the processed signal,
which is every slot of every project written before this control existed, took
the copy and blended it, and one non-finite sample from anywhere upstream came
out the other side as a non-finite sample on the strip. The plugin in that slot
might have absorbed it. The blend put it back, at a position where the control
reads as doing nothing at all.

The concrete case: a project at format 16 or 17, so no `dry` attribute anywhere
and every control at `noDry`, with a linear phase equaliser reporting 4096
samples in slot 2 of insert 5 and anything upstream emitting one `+inf`, which
is an ordinary way for a hosted plugin to misbehave on a parameter change. The
equaliser's own `processBlock` is not what decides any more.

Fixed by gating the blend on `SlotMix::blendIsIdentity` and the copy on
`canSkipDryTap`, which is what those two functions were already for. The header
said the opposite in as many words, that being the identity was "not on its own
a reason to leave the blend out of a block", and the sentence was reasoning
correctly about the copy and concluding about the blend. That is the same shape
as the `SpectrumAnalyser` sentence this log already keeps: right about a bin,
wrong about a band.

**2. A send level recomputed the whole compensation graph, which since this
control landed empties every slot's dry leg.** `AudioEngine::setSend` called
`updateLatency` unconditionally. `LatencyGraph::Insert` carries `fxLatency`,
`sendTo` and `monitored` and no level of any kind, and the engine fills
`sendTo` alone, so the recompute could not arrive at a different answer than the
one already in the delay lines. `setSendTap` immediately below it already makes
exactly that argument for itself, in those words.

What makes it a fault rather than waste is what a recompute now costs.
`LatencyDelay::prepare` resets whether or not anything grew, and `updateLatency`
calls it for all 136 slots, so every recompute empties every dry leg. One flush
is the 85 ms `SlotMix.h` describes. The send fader has no step, by a deliberate
decision recorded beside it, and pushes on every value change, so a drag was one
flush per pixel. Measured on the real line:

| a flush every | of the gesture silent | the dry leg reads |
|---|---|---|
| never | 4.27 per cent | -0.1894 dB |
| 24000 samples | 17.07 per cent | -0.8127 dB |
| 4800 samples | 84.80 per cent | -8.182 dB |
| 4096 samples | 100 per cent | silence |
| 800 samples | 100 per cent | silence |

A 4096 sample leg refills at one sample per sample, so a flush arriving at or
inside its own delay leaves it silent for the whole gesture however long the
gesture is. The concrete case is the one this control was written for: a
mastering limiter in a master slot at half blend, and somebody trimming a reverb
send on another strip. The whole mix drops for as long as the finger is down.

Fixed by recomputing only when the destination moved. The sends' own lines are
no longer dropped by a level change either, which is a gain rather than a side
effect: a level is not a path, so there was never anything in flight for it to
invalidate.

### The three gaps mutation found in the new test

Each is a different way of writing a check that cannot see what it is about,
and all three are worth more than the fix.

- **A randomised sweep that never visits the position it is about.** The gate
  check drew the ramp's position from a continuous distribution over the whole
  travel, so it was never once sitting exactly at the default, so every trial
  answered "not the identity" for the ramp's sake alone and the control's half
  of the gate was never reached. Replacing the control's equality with a
  tolerance of a billionth survived 20000 trials. A third of them now put the
  ramp exactly at the default. The general lesson is the one `WaveTableProbe`
  already states in another form: a continuous draw has probability zero of
  landing on the one value a test is about.
- **A boundary asserted on both sides and not at it.** The copy's gate was
  checked at a delay of 4096 and at zero and nowhere between, so moving the test
  to `delaySamples <= 1` survived. One sample of delay is one sample of state.
- **The ordinary case left out as though it were an edge.** The line was never
  run at a delay of zero, which is what every plugin reporting no latency puts
  it in, so removing the early return in `LatencyDelay::process` survived. What
  that does is read the position it is about to write, so the sample that comes
  out is whatever was in the ring one whole ring ago: a blended slot on an
  ordinary plugin mixing in audio from a second earlier. Not a small error, and
  it survived because the only delays tried were ones that were not the common
  one.

### The five survivors, with judgements

- **13, the wet gain loses the position** (`{1.0, d}` for `{1.0 - d, d}`), and
  **16, `clampDry` lets the far end run past.** Outside this test's remit, which
  is the gates and the line rather than the law, and **caught by `SlotMixTest`**
  rather than by nobody: checked rather than assumed, 13 fails its transparency
  sweep at `N=0 dry=0.125 block=32 worst=0.235179` and 16 fails "above the top
  is the top".
- **19, `setDelay` does not flush what is in flight.** A genuine no-op as this
  engine uses it, and checked rather than reasoned: every `setDelay` in
  `AudioEngine.cpp` is immediately preceded by a `prepare` on the same object
  (`:582-583, :676-677, :686-687, :695-696, :702-703`), and `prepare` resets
  unconditionally. So the reset inside `setDelay` is reached only by a caller
  that does not exist. It stops being a no-op the day `prepare` becomes
  conditional, which is what `Research/BACKLOG.md` proposes, so it is insurance
  rather than dead weight.
- **23, the write and the read the other way round.** Arithmetic. `process`
  returns early at a delay of zero or less, so `readPos` is never `w`, and
  writing one position then reading a different one is the same as reading then
  writing. This is the "two state updates that do not read each other" case the
  `test-author` description names.
- **26, the ring is one sample short** (`maxDelaySamples + maxBlockSamples` for
  `+ 1`). A genuine no-op, and the reason is the one the slot mix's own audit
  established for a different question. The line is correct whenever
  `size > delay`, because a write at step `j` lands on the read position of step
  `i` only when `j - (i - delay)` is a positive multiple of `size`, and no
  multiple of a `size` above `delay` falls strictly inside `(0, delay)`. With
  `size = delay + block` and `block` at least one, that holds, and `setDelay`'s
  clamp to `size - 1` does not bite either. So the `+ 1` is margin rather than
  necessity, which is worth knowing before anybody trims it: it is the margin,
  not the correctness, that would go.

### What else was checked and found sound

The `auditor` agent read the whole diff first, on the assumption it was wrong,
and these are the things it cleared with evidence rather than impression.

- **Every path that can leave the dry line holding audio flushes it**, and by
  one line: `LatencyDelay::prepare`'s unconditional `reset()`, reached from
  `AudioEngine.cpp:582` on every `updateLatency`. Enumerated over loading,
  replacing and removing a plugin, bypass, reorder, a move between inserts, a
  reported latency change, a device open or rate change, the start and the end
  of a render, and every other setter that recomputes. The one exception is the
  locate path, which is deliberate and whose reasoning is correct: a hosted
  plugin's pipeline is not flushed on a locate either, so flushing the dry leg
  would leave the two legs of one blend disagreeing for exactly the plugin's own
  latency.
- **Export parity holds.** `renderOffline` calls the same `processInsert`, with
  the same step off the same sample rate, and latches the blend's ramp on its
  first block. Its own flush loop does not list the dry lines, but the
  `updateLatency` thirty lines above it has already reset all of them.
- **The four things.** Saved at `ProjectIO.cpp:1088`, restored in both the
  plugin-present and plugin-missing branches, reset in `resetEngine` and in
  `setFx`, and deliberately outside `Project::capture`, which holds no mixer
  control at all.
- **Nothing in the new audio thread code allocates, locks or logs.** The
  allocation is where the comment says it is, in `prepare` under the graph lock,
  and the `maxDryDelay` clamp does bound it: `reportedLatency` clamps negatives
  to zero, so `dryDelay + blockSize + 1` cannot overflow.
- **The claim that `widest` is zero only for a plugin on insert 0** is correct,
  read against `LatencyGraph.h:209-246`: the forward pass starts at insert 1 and
  `outLat[0]` is never written. So the decision to size this line to the
  plugin's own figure has the right reason written beside it, which it did not
  on the first try.
- **A `LatencyDelay` prepared for one block size is correct when handed a wider
  one**, which `renderOffline` and the capacity of twice the block size both
  rely on. Measured rather than reasoned, and the argument above under survivor
  26 is why.

### Two things recorded rather than fixed

- **A latency change deferred by a take leaves the blend combing.**
  `serviceLatencyReports` refuses to recompute while a take or a bounce is
  running, deliberately and rightly. For `fxLatency` the cost is a strip a few
  milliseconds out of line, which is documented. For this line the cost is
  different in kind: the dry leg stays at the old figure while the plugin hands
  back the new one, so a bus compressor at half blend whose lookahead comes on
  mid-take combs at 375 Hz and every 750 Hz above it until the recording stops.
  The deferral is not the thing to change. Nothing said this anywhere, and
  `SlotMix.h` says it now.
- **A missing plugin's blend is live, saved, and invisible.** `getFx` returns
  nothing for one, so the same test that hides the knob on an empty slot hides
  it on a slot whose plugin could not be loaded, while the control genuinely
  holds what was saved. Nothing is lost, because the loader reads it back and
  the save writes it out again, and the row already says the plugin is missing.
  Left as it is and written down in `MixerComponent.h`.

### Verification

`./Tests/run.sh`: all 71 test programs pass. CI: `tests`, `ubuntu-latest` and
`windows-latest` all green on the branch and again on `main` after the merge.

**`macos-latest` has not run since 95f1cb1 at 10:15 this morning, and that is
the runner rather than this change.** It is recorded here because the next night
will see it and should not spend the time diagnosing it twice. The job is
`cancelled` rather than `failure`, it sits queued for fifteen to twenty minutes
and then goes with **no steps recorded at all**, which is a job that never had a
runner assigned. The same thing happened to #126 before any of tonight's work
existed, and to six other runs today. One re-run of the merged commit's job was
requested, which is the most the brief allows, and it was queued and cancelled
the same way.

So the merged change is compiled on Linux and Windows and has never been
compiled on macOS. The diff is plain C++ and JUCE calls that already appear
elsewhere in the same files, so the risk is low, but it is not zero and it is
not proven. Anybody cutting a release should get a green `macos-latest` first,
since a release dispatch builds all three platforms in one run and would carry
this with it.

---

## 2026-12-22: the slew limiter every gain in this mixer is applied through

### What is being looked at

`Source/GainRamp.h` and `Tests/GainRampTest.cpp`. It is the law that every
moving gain in this studio follows: the fader, the mute, the solo, the two pan
gains, the input stage, the VCA, the monitoring gate, the send levels, and as
of this morning the stereo width matrix's own parameter.

### Why this target

The brief's second heading, a test that is weaker than it looks, and it is
picked over the first and third for reasons worth recording.

The first heading is still exhausted. Every header in `Source` with no test is
JUCE heavy GUI or plumbing: `MixerComponent.h`, `PreferencesWindow.h`,
`PanOneEditor.h` and twenty three others, none of them arithmetic. `Fx/Unit.h`
remains the only JUCE free one, and eight nights have now recorded the same
reason for setting it aside.

The third heading pointed at #124, the stereo width, which merged this morning
and is the newest work in the tree. This run read all of it: the matrix, the
engine block, the loader and the strip. It is sound, and the reasons are
recorded below under "what the width audit checked" rather than as a night of
its own, because the interesting finding is where it led. That diff arrived
with its own mutation harness, `Research/stereo-width-mutations.py`, whose
docstring says exactly what it cannot reach:

> the engine, the loader and the mixer strip need JUCE and are not compiled
> here ... A full score here says the matrix is sound and says nothing about
> whether the studio applies it correctly.

The width's matrix is proven. What the width is applied *through* is
`GainRamp::Ramp`, and that has never been the target of an audit. It is cited
by eleven entries in this log and audited by none of them, there is no
`gain-ramp-mutations.py` beside the twenty five other harnesses in `Research/`,
and its test is 1699 lines that nothing has ever tried to break. A header that
every other audit leans on and none has checked is the better target.

It is also the one piece of arithmetic in the mixer that cannot announce that
it is wrong, which the header says of itself: "a ramp that is half a
millisecond too short does not error, does not look wrong on a meter, and
sounds like the mix."

### What was tried

41 mutations, in `Research/gain-ramp-mutations.py`, compiled with the
sanitizers exactly as `Tests/run.sh` has them. **38 caught, 3 confirmed
no-ops, 0 unexpected survivors.** They are aimed at what would be a real
mistake rather than at coverage: both guards on `stepPerSample`, the two
spans, the direction test and the clamp in `next`, the off by one and the
clamp in the closed form `valueAfter`, the off by one in `advance`, the render
exemption and the open gate fast path in `gatedGain`, `latch`, `settled`, the
four ramps and the multiply order in `Strip`, and the sideband derivation.

The test is strong, and that is the main result. Every mutation that would
change what anybody hears was caught, most of them by a check that measures
the property rather than the formula: the level span going ten per cent short
fails on the published five milliseconds, reading before advancing fails on
exact arrival, and removing the render exemption fails on the gain being
exactly one during a bounce.

### The three survivors, all genuine no-ops

- **14, the direction test made inclusive.** `value <= target` instead of
  `value < target`. At `value == target` the else branch returns
  `std::max (target, value - step)`, which is `target`, so both spellings give
  the same answer at the only input that distinguishes them. Arithmetic, not a
  gap.
- **26, the open gate fast path removed.** The header calls it a skip rather
  than a rule and it is: with `value == 1.0` and `target == 1.0`, `valueAfter`
  returns `std::max (1.0, 1.0 - travelled)`, which is one. A confirmed no-op is
  how that claim stops being taken on trust.
- **37, the settled pair as each channel's own product of three.** Bitwise
  identical, because `*` groups left to right and `solo * fader * left` **is**
  `(solo * fader) * left`. This one is paired with 38 deliberately:
  `solo * (fader * left)` is the regrouping the header's "load bearing" claim
  is actually about, it differs on about a third of random draws by at most one
  unit in the last place, and the test catches it. So the claim is enforced
  rather than merely written down, and the survivor beside it is associativity.

### The fault: a worst case nothing produced, credited to a bound nothing asserted

Not in the signal. In the argument, which is where this project keeps finding
them, and in the one paragraph whose entire subject is not doing it.

`GainRamp.h` said of the closed form read:

> The worst disagreement is 8.7e-15, which is 1.9e-12 of one step, and the
> test asserts that bound rather than equality so that a genuine one step
> drift, which is twelve orders of magnitude larger, still fails it.

Three clauses, all wrong, all in the direction that flatters the test.

**8.7e-15 is not what the repository produces.** `checkTheClosedFormRead` is
seeded at `0x3C7F` and deterministic, and prints 8.549e-15, which is 1.885e-12
of one step, on every run of every build made here. The figure is from the 102
million sample sweep the very next paragraph discards as unreproducible: a
larger sweep finds a larger worst case. When an earlier audit corrected the
rate from that sweep, the magnitude standing beside it was left behind.

**The test asserted nothing of the kind.** Its bound is a millionth of one
step, and its own comment argues that number correctly: "Six orders of
magnitude above the rounding this has to tolerate and six below the one step
error it has to catch, so it is not a number that had to be tuned to make the
test pass." So a one step drift is six orders above the assertion, not twelve,
and the twelve was measured from a bound that existed only in the comment.

**And the gap that left was five orders of magnitude wide.** This is the half
with a cost rather than only an inaccuracy: nothing anywhere held the closed
form's agreement with the iteration to the figure the header promised. The
concrete case is mutation 18, a relative error of 1e-10 on `travelled`:

| | worst disagreement | as a fraction of one step | old suite |
|---|---|---|---|
| as shipped | 8.549e-15 | 1.885e-12 | passes |
| with 1e-10 on `travelled` | 1.946e-10 | 3.480e-08 | **passes** |

A degradation of five orders of magnitude, silent. What that would be is the
thing `valueAfter`'s own comment names: a gain half a sample out of agreement
with every other gain in the mixer, which is read by `renderAudioClips` once
per sample for every clip on an insert, so it is the playlist's gains
disagreeing with the strip's. Nothing would ever report it.

### What was done about it

The figures are corrected to the ones the repository produces and the three
quantities are separated, because running them together is what let one of them
be wrong: what the check **measures**, what it **asserts**, and what a real
**drift** would be.

And the claim is now enforced rather than written down. `checkTheClosedFormRead`
holds the measured worst to 1e-9 of a step: three orders above the rounding it
actually produces, so no plausible difference between compilers or platforms
reaches it, and nine below a one step drift, so it is not tuned to pass either.
Mutation 18 fails on it and passes everything else. That is the discipline
`StereoWidth.h`'s `static_assert` already states next door, in its own words: a
sentence in a comment is the thing that goes stale.

The failure message needed an exponential printer to say anything at all, since
`std::to_string` renders every fraction of a step in here as a flat zero.

### What else was checked and found sound

- **Every other number in the header.** `Tests/GainRampProbe.cpp` still runs and
  still produces the figures quoted from it, to the digit: 11.71 dB of error
  removed above 2 kHz against 42.59 for a one pole, exact silence in 5.02 ms
  against the one pole's 29.33 ms to -40 dB and 73.31 ms to silence. The block
  rate spacings, the pan span figures, the 3.16 times for the fader's ceiling
  and the committed sweep's one in 72 all reproduce. The "1 in 107 counting the
  zero step samples" checks out arithmetically too: the committed sweep skips
  zero step samples before counting, and one third of its trials are zero step,
  so 3446536 * 1.5 / 48018 is 107.7.
- **`advance` with a zero length block.** `valueAfter (target, step, -1)` gives
  `travelled = 0` and holds the value, which the test pins directly.

### The width audit this run started from, recorded here rather than as a night of its own

#124 merged this morning and nothing had audited it. It is sound, and these are
the checks rather than an impression:

- **Export parity holds.** The width block is inside `processInsert`, which
  `renderOffline` calls, so a bounce cannot disagree with what was heard. This
  is the rule CLAUDE.md states and the one an audit is for.
- **The order is what the comments claim.** Verified against the code rather
  than read: `takeReading (afterEffects)` at `:3878`, the pre fader copy at
  `:3953`, the width at `:3960`, the strip gains at `:4125`,
  `takeReading (afterStripGains)` at `:4175`. So a pre fader send and a pre
  fader meter are both ahead of the width and a post fader one is behind it,
  which is what `MeterTap.h` and `StereoWidth.h` say.
- **The four things are all there.** Saved in `ProjectIO::save`, restored in
  `load` through `numericAttribute`, and reset in `resetEngine`. Not captured
  for undo, which matches the trim, the pan and the polarity beside it.
- **The ramps cannot start folded.** `widthRamps` is initialised to unity, and
  `latchGainRamps` latches the width, and that function is called by
  `audioDeviceAboutToStart` as well as by `renderOffline`, so neither playback
  nor a bounce starts part way through a move.
- **`numericAttribute` holds at its edges.** `width="1e999"` parses to infinity
  and `resolve` clamps it to two; `width="nan"`, `width=""` and `width="-"` all
  fail the character test and come back at unity rather than at mono.

What is NOT covered anywhere, and is the finding that chose tonight's target:
the width's own harness says so in its docstring, and it is right. The engine
block, the loader and the strip need JUCE and are not compiled. `GainRamp`'s
`Strip` exists so that two faults found by mutating the engine cannot be
spelled there, which is a design answer rather than a tested one, and that
remains true of the width's block as well.

---

## 2026-12-19: the VCA master, merged the same day

### What is being looked at

`Source/VcaGroup.h`, `Tests/VcaGroupTest.cpp`, and the engine, mixer and
project IO changes that came with them in #122, merged this morning. It is the
newest merged work in the tree, it touches mixer gain, the audio thread and the
file format, and no night has audited it. The brief's first heading is
exhausted: `Fx/Unit.h` is still the only JUCE free header in `Source` with no
test, and seven previous nights have recorded the same reason for setting it
aside, so this run takes the brief's third heading instead.

### Why this target

The brief's first heading is exhausted. `Fx/Unit.h` is still the only JUCE free
header in `Source` with no test, and seven nights have now recorded the same
reason for setting it aside: nothing in the tree includes it and `Fx/Plugin.h`
has not been written. So this run took the third heading, an audit of recently
merged work, and #122 is the newest merge in the tree: it landed at 10:24 this
morning, it touches mixer gain, the audio thread and the file format, which is
the exact list `.claude/agents/auditor.md` says to review before merging, and
nothing in this log covers it.

### The fault: a strip's fader and its VCA assignment were written separately

**Unassigning a strip from a VCA master applied that master's contribution
twice, for as long as it took the next thing on the message thread to finish.**

`AudioEngine::insertTargets` reads the strip's own fader and its assignment in
one expression, `Vca::composite (ctl.volume.load(), vcaPosition)`. The mixer
wrote them as two separate stores: the baked fader position first, then the
cleared assignment. A block latched between the two sees a fader that already
contains the master's decibels against a master that is still assigned.

Two call sites had it, and the second is worse than the first:

- `MixerComponent.h`, the "No VCA master" menu item. Between the two stores sat
  the `AlertWindow::showMessageBoxAsync` that reports what the ceiling cost. So
  on exactly the strips that branch is about, the gap is the time it takes to
  build a window, which is longer than a block lasts at any buffer size. The
  intermediate was certain to be heard rather than merely possible.
- `MixerComponent.h`, the strip's "Reset to defaults" item. Between the two
  stores sat six engine calls that each take the graph lock, which guarantees
  the audio thread runs blocks in between.

`Tests/VcaProbe.cpp` now measures it over the whole of both travels, for strips
that were audible to begin with:

| order | worst excursion | where |
|---|---|---|
| fader baked first, master still assigned | 50.00 dB dip | own at 1.000, master at 0.125 |
| master cleared first, fader not yet moved | 69.84 dB jump | own at 0.997, master at 0.042 |

**Neither order is safe, which is why the fix is a lock and not a reorder.**
That was worth measuring rather than reasoning about: the obvious reading is
that one of the two orders must be the careful one.

The worked case that decided it, which is the deterministic one above:

```
a strip at +0.5 dB under a master at +10 dB
  heard before:      +10.50 dB
  between the two:   +20.00 dB   <-- for as long as the box takes
  after both:        +10.00 dB   (the box says it lost 0.5 dB)
```

9.5 dB into the master chain on a strip that was already near full scale, with
a dialog on screen stating the opposite. That is the shape this project keeps
meeting, in the one place it had just finished warning about itself: the commit
message for #122 says an audit found `Vca::bakeIn` reached by nothing at all,
and the fix for that wired it up with the two writes a block apart.

**Fixed** by `AudioEngine::setInsertVolumeAndVca`, which does both stores under
`graphLock`. The device callback only ever tries that lock and skips the block
if it cannot have it, so a block sees both writes or neither. It is the engine's
existing answer for a change the audio thread must see whole, the one
`setSend` uses, and it holds the lock for two atomic stores and a clamp, which
is less work than `updateLatency` already does under it. Both call sites go
through it. Assigning a master, or swapping one for another, still goes through
`setInsertVca`: that writes one atomic and needs nothing holding it together.

Note for whoever reads this next: the regression guard is the probe and the
comments, not a test. The fault is in the engine, which has JUCE in it and
cannot be compiled here, and no mutation of `VcaGroup.h` can reach it.

### The claim that does not hold: a bake in on an automated strip

`MixerComponent.h` said, in capitals, that taking a master away bakes its
contribution into the fader "so what you hear does not change". It does change,
on any strip whose own fader is being automated.

An insert's fader position is an automation target. `AudioEngine::applyCurve`,
the `insertVolume` case, writes the same atomic once a block from the audio
thread, in playback and in `renderOffline` alike, and the lane is offered in the
playlist's automation menu. So with a volume clip under the play head the baked
position survives less than a block: the fader shows the right answer, the next
refresh snaps it back to the curve, and the level jumps by whatever the master
was contributing. The save reads the same atomic, so the bake in is gone from
the project too.

**Not fixed, deliberately, and the comment corrected instead.** Every way of
fixing it is a decision about what automation means rather than a repair:
offsetting the whole lane, refusing the bake in and saying so, or letting the
lane win are three different studios' answers and the references do not settle
it. A lane winning over a control somebody just moved is also the established
behaviour everywhere else in this studio, including when the fader itself is
dragged. It is in `Research/BACKLOG.md` with the figures, for the night that
decides it. A hardening run correcting an overstated sentence is the right
outcome here; a hardening run inventing the answer is not.

### Two comments whose working was wrong where their conclusions were right

Both are the Tuner shape: a figure that is present, plausible and wrong in the
argument rather than in the signal, left where the next reader would recheck
against it.

- **The mixer window's minimum width.** The itemised breakdown at 700 pixels
  summed to 574 while the paragraph below it correctly used 606, each term
  wrong in a direction that cancelled: the inset counted once rather than
  twice, and each "and its gap" naming a figure that excludes its gap. Verified
  against `resized()` a term at a time: 20 of inset, 240 rack, 10 gap, 128
  master, 6 gap, 196 VCA column, 6 gap, which is 606, and 700 - 606 = 94. The
  conclusions, the 94 pixel viewport and the 756 minimum, are right. Corrected,
  with the correction's own reason written beside it, because the comment ends
  by telling the reader to add it up.
- **A stated reason that the code beside it disregards.** The VCA panel's
  tooltip is built as a `juce::String` from the start, said to be because the
  file cannot be compiled here to find out which overload applies. 9.0.3
  declares `operator+ (const char*, const String&)` at `juce_String.h:1407`,
  read out of a sparse clone, and the same panel relies on it twenty lines
  above. Corrected to the real reason.

### Mutation testing

21 new mutations, in `Research/vca-audit-mutations.py`, with the sanitizers on
exactly as `Tests/run.sh` has them. **16 caught, 5 survived.**

The author's own set, `Research/vca-mutations.py`, reports 18 of 18 and still
does. This set exists because that number was produced by the person who wrote
the test, aimed at the mistakes they had in mind, so it aims elsewhere: the two
guards inside `resolveAssignment` taken one at a time rather than together, the
off by one on `canBeAssigned` rather than on `isVca`, the stored numbering
shifted the other way and guarded on the unshifted number, `bakeIn` calling the
forward map where the inverse belongs, and the loss read off the position
rather than off the figure.

All 16 of the real mistakes were caught, including every one aimed at a line the
first set left alone. `Tests/VcaGroupTest.cpp` is a strong test of the header.

**Four of the five survivors are predicted no-ops, and their survival is the
result rather than a gap.** The header argues in three places that something is
redundant, and nothing checked any of those claims until now:

- `bakeIn` clamping the figure before converting it changes nothing, which is
  what says `dbToPosition` saturates as the header claims.
- Taking unity out of the decibel sum changes nothing, which is what says unity
  is exactly 0 dB.
- Dividing `factor` by unity's own gain changes nothing, which is what says
  unity gain is exactly 1.0, the exactness the header rests on when it claims an
  assigned strip is bit identical to an unassigned one.
- Multiplying the composite the other way round changes nothing, which is
  known in advance and kept so the list contains a survivor whose verdict is
  not in doubt.

**The fifth survivor is a judgement, and it is a note rather than a fault.**
Raising `numVcas` from 4 to 5 is not noticed, because the test derives its
bounds from the constant and the header is genuinely indifferent to the count,
which is what the header says it is: "four, which is a choice and not a
standard". Everything in `Source` follows the constant except one figure.
`MixerComponent::vcaW` is a fixed 196 pixels, which is four columns of 46, and
`columnW` divides it by `Vca::numVcas`. At five the columns come out 36 wide
against a `readoutW` of 42, so the typed readouts clip. Left alone, since
nothing today asks for a fifth master, and recorded here so that whoever raises
the count knows the one place that does not follow it.

### What was checked and found clean

So the next reader knows what has already been looked at:

- **Playback and export cannot disagree about a VCA.** The engine reads it in
  exactly one place, `insertTargets`, which the device callback and
  `renderOffline` both reach through `latchGainRamps` and `processInsert`.
  Checked by following both paths rather than by reading the claim.
- **The four things new state needs.** Saved on the root and the strip, loaded
  through the resolving setters, reset in `ProjectIO::resetEngine` with both
  halves reset separately, and correctly outside the undo capture, which is
  where every other mixer control sits.
- **The loader is not trusted.** The one based numbering puts the safe fallback
  where `getIntAttribute`'s failure lands, which is the `PanOne` rule, and both
  directions of it are tested.
- **The audio thread.** Nothing in the change allocates, locks or logs on it.
  `insertTargets` reads three atomics and does two `std::pow`, and the comment
  claiming exactly that is accurate. `ctl.vca` is gated by `Vca::isVca` before
  it indexes `vcaPositions`. The new setter holds the lock on the message
  thread side only.
- **`updateLatency` is correctly not called.** A VCA has no inputs, outputs,
  inserts or sends, so it adds nothing to the graph, and a fader position has
  never been in the compensation graph either. The lock the fix adds is about
  two writes being seen together, not about the graph changing shape.
- **The menu id space**, 100 to 104, collides with none of the nine other
  ranges in that menu.
- **Every JUCE signature the change uses**, read against a 9.0.3 sparse clone
  rather than remembered.
- **The reset path's refusal to bake in** is right, and its argument is right:
  preserving what you hear is the correct answer when somebody removes a master
  and the wrong one when they ask for the strip's defaults.

### What this audit could not reach

The user interface beyond the four VCA call sites, and anything that needs a
click to happen. Noted because the previous audit's finding and this one's are
both in that half: a mutation score over a header says nothing about whether
the header is wired up correctly, and twice now the header has been perfect and
the wiring has not.

---

## 2026-12-18: the folder's clean range, and the voice that multiplies it

### What is being looked at

`Source/Fx/WaveFolder.h`, 344 lines, and `Tests/WaveFolderTest.cpp`, 504 of
them. The header has the thinnest test to header ratio of any arithmetic
header in `Source` that no night has audited, and it appears nowhere in this
log and has no mutation script in `Research/`.

Picked for three reasons.

No night has audited it. `Fx/Unit.h` remains the only JUCE-free header in
`Source` with no test at all, and eight nights have now recorded the same
reason for leaving it alone, so the brief's first heading is exhausted again.

It carries a published table of measured numbers that nothing in the
repository reproduces: the highest note whose stray partials stay below -70 dB
at each drive, which is the fit behind `foldsCleanlyBelow`. There is no
`WaveFolderProbe.cpp`. CLAUDE.md quotes the same measurements.

And there is a suspected fault, stated here before it is measured so that the
measurement is not written to agree with it: **`foldsCleanlyBelow` appears to
be scaled by the oversampling factor twice on the voice's path.** The constant
10500 is fitted against a 48 kHz *base* rate, where the folder's own
oversampler puts the nonlinearity at 192 kHz. `prepareAtRate` stores the
*oversampled* rate instead, so a voice that prepares the folder at 192 kHz
gets four times the figure for a nonlinearity running at exactly the same
192 kHz as the fitted case. If that is right, the voice reports a clean range
four times wider than it has, in the optimistic direction the header says it
deliberately avoided.

Nothing in `Source/LoudnessMeter.h`, `Source/TruePeak.h`, `Source/Project.h`,
`Source/Punch.h`, `Source/Meter.h`, `Source/SongLength.h`,
`Source/NoteSelection.h`, `Source/LatencyGraph.h`, `Source/Spectrogram.h`,
`Source/Fx/BellMatch.h`, `Source/Envelope.h`, `Source/Fx/Svf.h`,
`Source/MainComponent.cpp`, `Source/PianoRollComponent.cpp` or
`Source/PlaylistComponent.cpp` is touched here, because open pull requests are
changing all of them.

### The fault: the voice was told its folder was four times cleaner than it is

`foldsCleanlyBelow` scaled its fit by whatever rate the folder had been told,
and the two entry points are told different quantities.

```
return (rate / 48000.0) * 10500.0 / (1.6 + drive);
```

`prepare` is handed a device rate and oversamples to four times it internally.
`prepareAtRate` is handed the oversampled rate directly, because a caller that
oversamples itself has already done the multiplying. So one `rate` meant 48 kHz
with a fold running at 192, and the other meant 192 with a fold running at 192,
and the same constant was referenced to both.

`Synth/Voice.h` uses the second, so a voice reported four times the clean range
of a standalone folder producing **bit identical samples**. That is not a
figure of speech. Measured over four base rates, seven drives and four
symmetries, the two paths' outputs differ by exactly 0.0, and their claims
differed by 300 per cent.

Measured against where the strays really cross -70 dB, by the new
`Tests/WaveFolderProbe.cpp`:

| drive | the note where it really crosses | what the voice claimed | over by |
|---|---|---|---|
| 1 | 4780 Hz | 16154 Hz | 3.4x |
| 2 | 3416 Hz | 11667 Hz | 3.4x |
| 4 | 2658 Hz | 7500 Hz | 2.8x |
| 8 | 1260 Hz | 4375 Hz | 3.5x |
| 16 | 725 Hz | 2386 Hz | 3.3x |

Optimistic at every drive, which is the direction the header says in as many
words that it deliberately avoided: "the constant here is pulled down from the
fit so the figure is a little pessimistic at every drive rather than a little
optimistic at some."

Three things about the shape of it, which are worth more than the fix.

**Nothing could hear it.** Every sample the folder produced was right, on both
paths. The only thing that was wrong was the advice about which notes are safe,
and a figure that nothing clamps to and no screen yet shows cannot be caught by
playing it. It is the project's own recurring fault class: a number that is
present, plausible and wrong.

**Two comments and a test all agreed with it.** `prepareAtRate`'s comment said
"a folder told 48 kHz while running at 192 would report a quarter of the range
it really has". `Voice.h`'s said the voice's figure "is four times what the same
folder would report at the base rate, because the folder inside this voice
really is running at four times". And `VoiceTest::theFoldsCleanlyFigureKnowsTheRate`
asserted exactly that factor of four and passed. All three are reasoning
correctly about the rate the fold is evaluated at. The constant was fitted
against the base rate. Nothing in the file connected those two facts, and the
test could not: it compares the voice against
`prepareAtRate (48000)`, which really is a quarter of the range, so it was true
before the fix and is true after it. It pinned the factor without ever pinning
what the factor was between.

**The published table was the only thing that could have settled it, and
nothing reproduced it.** There was no `WaveFolderProbe.cpp`. The table said "at
a 48 kHz sample rate" and did not say that the fold therefore ran at 192, and
did not say the input was full scale, which matters: measured at 0.8 of full
scale the same table reads about a quarter higher at the top of the drive range.
Both are written down now.

### The fix

Both entry points store the rate the fold is evaluated at, and the fit is
referenced to 192 kHz, which is where it was measured. The `process` path is
unchanged to the bit, including its scaling with the device rate; the voice path
falls by four.

`Tests/WaveFolderTest.cpp` gains `theTwoEntryPointsAreTheSameFolder`: bit
identical output over four rates, seven drives and four symmetries, and
therefore the same claim. Against the arithmetic that shipped it reports a 300
per cent difference. The alias measurement now runs on the voice's wiring too,
which catches the same fault at a drive of eight and, as its comment records,
**not** at two or four: a sine that high driven that gently folds to a second or
third harmonic and no more, and the rest lands above Nyquist and is filtered
away, so there is almost nothing left for a stray to be measured against. An
alias floor read at the top of the keyboard is a weak measurement, which is why
the agreement property is there as well.

### Mutation testing: 38 tried, 27 caught by the test as it stood

`Research/wavefolder-mutations.py`, run against both `WaveFolderTest` and
`VoiceTest`, compiled with the sanitizers exactly as `Tests/run.sh` has them.

The eleven survivors were not eleven holes but four, and each was something
nothing had ever asked the folder to prove.

**The second order form was never checked against the integral it claims to
compute.** Four mutations walked through: the first order midpoint in place of
the second order fallback, the two fallbacks written as copies of each other,
the ill conditioned threshold widened from 1e-5 to 1e-1 so the fallback fires on
ordinary audio, and the history shifted before it was read. CLAUDE.md already
records this exact check as having killed six breakages on its own in
`Fx/Saturator.h` next door, "including both of the fallbacks that only fire on
nearly steady signals, where no other check is looking". This folder's fallbacks
were in precisely that position and no check was looking. The form is now
compared by Simpson's rule against both halves of its triangular window, over
ordinary steps, over steps below the threshold, and over each fallback
separately, which is the only thing that tells two copies apart. It measures
9.28e-12 and 5.28e-12 against a bound of 1e-9, and reports 1.87e-06 across the
handover without asserting on it: the cancellation there is the reason the
fallbacks exist, and a tight bound would be asserting that double precision is
better than it is.

**Nothing checked that a reset forgets.** Two mutations. The history holds the
last two samples and the integrals at them, so a folder that keeps them folds
its first sample after a reset against whatever was playing before: in the voice
that is a click at every note. Both entry points are now run against a fresh
folder on the same signal and must match to the bit.

**Both knob clamps were removable without any test noticing.** Three mutations.
The check that feeds wild values asks only that the output stays bounded and
finite, and a fold does that by construction however it is driven, so it
asserted the one thing a missing clamp cannot break. The clamps are now read
through something that moves with them: the clean range figure for the drive, a
steady input's own fold for the symmetry. The drive's floor earned a line of its
own, because the figure divides by 1.6 plus the drive, so a drive of about minus
1.6 is a division by zero and anything past it is a negative frequency.

**The folder's reported delay was never measured.** Two mutations. `VoiceTest`
measures the voice's latency, which comes from the voice's own oversampler, so
`WaveFolder::latencySamples` was untested. It is measured now as the slope of
its phase, at a drive small enough that the fold is linear to a part in ten
thousand, at three rates and three frequencies: it claims 75.25, 44.25 and 18.25
samples and has them to eleven decimal places.

**38 of 38 caught after the four were written.** No genuine no-ops: every
survivor was a gap.

### A second finding, measured and deliberately not fixed

**The symmetry control leaves a large DC offset, and the saturator beside it
deliberately does not.** `WaveFolder::foldSample` puts the offset on the signal,
`x = input * drive + symmetry`. `Fx/Saturator.h` puts its bias on the curve,
`g(u) = f(u + bias) - f(bias)`, and its comment gives the reason in terms that
apply word for word here: "A DC offset into a filter wastes its headroom and
into a gate it is a thump at every note." `Synth/Voice.h` puts the folder
**before** the gate on purpose.

Measured at a drive of three with silence going in: 0.3827 at a symmetry of
0.25, -0.5225 at -0.35, 0.7071 at a half. The first two are not hypothetical,
they are what two shipped presets set.

Not fixed, because subtracting the constant would change the sound of presets
somebody may already have used, and that is a decision about the instrument
rather than a hardening fix. It would change no harmonic, since DC is not one.
`Research/BACKLOG.md` carries it with the argument on both sides and what would
decide it, and the header now says the difference from the saturator is an open
question so that the next reader of both does not take it for a mistake in one
of them. Deliberately given no test: pinning the present number would turn an
open question into a settled one.

### Also corrected

A comment in `foldSample` put the antialiasing's delay at "a sixteenth of a
sample of the real one" where the code computes a quarter, which is what it is.

### What was checked and found sound

The second order form itself, derived from the triangular window rather than
read off the paper, and both fallbacks, which are second order accurate rather
than merely finite: the limit of the first term as the step vanishes is
f(x1)/2 + f'(x1)d/6, and `0.5 * foldOnce ((x + 2 x1) / 3)` matches that to
O(d squared) rather than only to O(d). Both closed form antiderivatives. The fit
behind `foldsCleanlyBelow`, which is pessimistic against the measurement at all
eight published drives. The "95 to 105 dB down" claim, which reproduces as -94.6
to -98.9 dB at nine tenths of the claimed range over drives from 1 to 64, and
the window's own floor is about -92 dB so those readings are near it rather than
comfortably clear of it.

The -20 dB figure the header quotes for "a naive sharp fold" **cannot be
reproduced from the repository**, and that is not a fault: the sharp
characteristic was measured and removed, so nothing in the tree can produce it.
The probe measures the naive *sinusoidal* fold instead, which reads -15.0 dB at
a drive of eight and 1760 Hz against this folder's -47.3 dB.

---

## 2026-12-17: the timebase a part leaves this studio through

### What is being looked at

`Source/MidiTimebase.h`, 286 lines, and `Tests/MidiTimebaseTest.cpp`, 631
lines, which covers it. Two other tests reach it as well, because `Quantise.h`
and `NoteSelection.h` both include it: `QuantiseTest` and `NoteSelectionTest`.
Every mutation below is judged against all three.

Picked for three reasons.

No night has audited it: it appears nowhere in this log and there is no
mutation script for it in `Research/`. It is the only arithmetic header in
`Source` of which both of those are true and which no open pull request is
changing.

It is the one place in the studio where the arithmetic crosses a file format
boundary, so its faults are read by somebody else's software. A part exported
a hair off the grid is the fault class CLAUDE.md names as least able to
announce itself, and the header's own comment says so in its first paragraph:
nobody notices until the file is opened in another studio next to a drum loop.

And it carries a set of measured claims that nothing obviously reproduces:
that every division this project can produce lands on a whole tick at 960,
that running the overlap resolver twice changes nothing, and that the clip
window here answers exactly what the engine answers.

Nothing in `Source/LoudnessMeter.h`, `Source/TruePeak.h`, `Source/Project.h`,
`Source/Punch.h`, `Source/Meter.h`, `Source/SongLength.h`,
`Source/NoteSelection.h`, `Source/LatencyGraph.h`, `Source/Spectrogram.h`,
`Source/Fx/BellMatch.h`, `Source/Envelope.h`, `Source/Fx/Svf.h`,
`Source/ControlText.h`, `Source/SendLevel.h` or `Source/MixerComponent.h` is
touched here, because open pull requests are changing all of them.
`Source/Fx/Unit.h` is still the only JUCE-free header in `Source` with no test,
and seven nights have now recorded the same reason for leaving it alone.

### The fault: every SMPTE timed MIDI file was read at the wrong frame rate

`Source/MidiFileIO.cpp` decoded the SMPTE form of a file's division word as

```
const int frameCode = (-timeFormat) >> 8;
```

The word's upper byte is the frame rate as a negative number in two's
complement and the lower byte is ticks per frame. Negating the whole word
borrows from the upper byte whenever the lower one is nonzero, and it is
nonzero in every file that describes anything: a word with no ticks per frame
is refused. So the frame code came out **one too low, in every file that has a
frame rate**.

Measured at the ticks per frame a file carries, over all four legal rates and
all 255 nonzero resolutions, as the word is built rather than from a frame code
somebody worked out:

| in the file | read as | a part lands |
|---|---|---|
| 25 frames | 24 frames | 4.17 per cent late |
| 30 frames | the 29.97 drop rate | 0.10 per cent out |
| 29.97 drop | code 28, no match, the 30 frame default | 0.10 per cent out |
| 24 frames, film | code 23, no match, the 30 frame default | **20 per cent short** |

Twenty per cent is a four bar phrase finishing three bars and a beat in, which
is not a drift but a different piece of music. Nothing errored, nothing looked
wrong on screen, and the import is otherwise complete.

Two things about the shape of it, which matter more than the fix.

**An arithmetic shift of a negative number floors**, so `-(timeFormat >> 8)` is
right by exactly the rounding the shipped spelling gets wrong, and it is what
JUCE's own `convertTicksToSeconds` uses. The two differ by one in the only
direction a frame code can be wrong. A reader checking the line against the
specification sees a negation and a shift, both of which are called for, in an
order that is not.

**And it was in the one place nothing could reach.** The function sat in an
anonymous namespace inside `MidiFileIO.cpp`, which carries JUCE, so no test in
the repository could call it, and the one SMPTE check that existed hands
`midiBeatsFromSmpteTicks` a seconds per tick the test worked out itself. That
is the same post mortem CLAUDE.md already records twice: the figure was in the
window, where nothing tests it.

The decoding is now `midiSmpteSecondsPerTick` in `MidiTimebase.h`, which
carries no JUCE, spelled `-(int) (signed char) ((divisionWord >> 8) & 0xff)` so
that it is right for a sign extended short and for a raw sixteen bit word
alike. Pointed at the old spelling the new test fails on the first word it
tries.

**A frame code the specification does not define is now refused** rather than
defaulted to thirty frames, which is what turned the film rate from a four per
cent error into a twenty per cent one. The caller has carried the message for
that refusal all along: "its header gives an impossible frame rate". An
auditor checked that this costs nothing: across all 32768 words with bit 15
set, the old code produced a rate for 32640 and the new one for 1020, and every
word that now errors has an upper byte the specification forbids and used to
import at a guessed thirty frames. No file that imported with correct timing is
refused now, because no file imported with correct timing.

### The second fault, which the first night's own test introduced

The tick cap was set against the wrong limit, and the test written to pin it
pinned the wrong one too, which is worth recording as a pair.

`kMidiMaxTick` was `1 << 30`, and the comment above it said the bound is the 32
bit int JUCE narrows each timestamp to, `auto tick = roundToInt
(mm.getTimeStamp())`. That int is not what binds. A delta between two events is
a variable length quantity and the specification limits one to four bytes,
0x0FFFFFFF, while JUCE's `writeVariableLengthInt` takes a `uint32` and emits as
many bytes as the value needs. Measured by writing the bytes out:

```
 268435455 -> 4 bytes [FF FF FF 7F]  a four byte reader gets 268435455
 268435456 -> 5 bytes [81 80 80 80 00]  a four byte reader gets 2097152
1073741824 -> 5 bytes [84 80 80 80 00]  a four byte reader gets 8388608
```

So the old cap was four times the format's own limit and was blessing a file
this studio cannot legally write: a note out past 0x0FFFFFFF ticks goes into
the file in a form a conforming reader takes for a note 128 times too early.
The first night's `testTheTickCapHoldsBothItsEnds` asked only whether the cap
fits the int, which it did at four times the format's limit, so **a cap of
2000000000 passed it**, which the auditor measured rather than argued.

The cap is now `kMidiMaxDelta - 1`, the delta limit less the one tick a note's
end can sit past it, and the test asks for that and keeps the int bound beside
it as the weaker of the two. That leaves 279620 beats, 69905 bars of four,
about 38 hours at 120 bpm and 11 and a half at 400, which is the format's
ceiling rather than a choice. One pre-existing check used a tick of
`(1 << 29) - 1`, which the writer cannot legally describe, and now uses the
furthest tick that it can.

### What was weaker than it looked: a check that could not fail

`Tests/MidiTimebaseTest.cpp` had

```
check (midiTicksFromBeats (std::nan (""), kMidiExportPpq) == 0, ...);
```

and it passes with the header's `! std::isfinite (beats)` guard deleted.

The literal is folded by the compiler, which picks zero for a conversion that
is undefined. With the guard gone and a NaN arriving at runtime the function
returns **-9223372036854775808** ticks. The sanitizers do not stand in for it
either: GCC does not include `float-cast-overflow` in `-fsanitize=undefined`,
which this file already recorded on 2026-12-16 against the identical conversion
in `Fx/Unit.h`, and nothing connected that note to the live copy of the same
pattern one header away.

The value now arrives through a `volatile`. Two of the three runtime cases
carry the guard, the NaN and the positive infinity; negative infinity passes
either way because it floors to minus infinity and the `ticks <= 0.0` test
catches it, and the comment says so rather than presenting all three as
evidence. That correction came from the audit, which is the second time a night
here has had to be told which of its own new checks were load bearing.

### The other gaps that were closed

- **The tempo field was not held to rounding.** Every tempo in the test's list
  survives truncation, a microsecond out of sixty thousand being inside the
  bound it allows, so `std::floor (x + 0.5)` was half unasked for. 174 bpm
  tells them apart: 60000000/174 is 344827.586.
- **Nor to three bytes, nor to a nonzero value.** Both clamps are guards
  against a corrupt file rather than against the transport, which offers 20 to
  400 bpm, and the field stops describing a tempo below about 3.58. Neither end
  was reachable from the test's list of tempos. JUCE's `tempoMetaEvent` takes
  the low three bytes of what it is given, so 16777216 would go into the file as
  zero and read back as an infinite tempo, which is the "something else
  entirely" the header's comment is about.
- **The seven bit pitch clamp was unasked for in both directions**, on the way
  in and on the way out.
- **A velocity of zero read out of a file was not held to the quietest note.**
- **The dropped note count was not asked to survive `midiNotesToTicks`**, which
  is the only way it reaches anybody: `MidiFileIO` asks for it there and the
  studio tells the user how many notes the file could not hold. Suppressing it
  is a silent loss, which is the whole thing the count exists to prevent.
- **The SMPTE guard's negative half was unpinned.** A tempo of zero gives
  nothing through the arithmetic as well as through the guard, so it is the
  negative half that makes the guard load bearing.

### The exactness claim, asked of the project's own lists

`MidiTimebase.h` said "every division this project can produce lands on a whole
tick" and the test checked a list of note values written out beside it. The
project's lists are the piano roll's snap menu and the meters it accepts, and
asking those two found the claim is not quite true.

The snaps are **display beats**, and `PianoRollComponent::snapValue` puts each
through `Meter::snapQuartersAt`, which scales it by `4 / denominator`. So the
grid the project produces is the product of the two, and checking the snaps and
the bar lengths separately, which this night's first version did, is the 4/4
case alone. Asked as the product, one pair of the forty eight is not a whole
tick: the finest snap, a quarter of a step, in a meter counted in
thirty-seconds, is **seven and a half ticks**, so a part drawn on that grid
alternates eight and seven ticks apart on the way out.

Half a tick is a quarter of a millisecond at 120 bpm. There is nothing audible
in it and nothing worth changing to chase it; what was worth correcting is a
sentence saying it could not happen. The pair is pinned by name, so a second one
appearing is a failure rather than a figure going up. Found by the audit, not
by this night.

The snaps that do divide sit at worst **3.6e-12 of a tick** off the grid, which
the run prints, against a third of a tick at a resolution that cannot hold
thirds: eleven decimal orders of separation, so the measurement is able to tell
the two apart. The threshold is 1e-6, six orders above anything measured.

### Two claims corrected rather than made true

- **"At any sane tempo thousands of hours"** of the tick cap. It was 155 hours
  at 120 bpm and 47 at 400 under the old cap, and is 38 and 11 and a half under
  the new one. Wrong by an order of magnitude and wrong in the direction that
  makes a cap look safer than it is.
- **The final sort in `midiResolveSamePitchOverlaps`** said it was putting the
  notes "back into playing order, which is the order the events are written in".
  Nothing downstream reads that order. `MidiFileIO`'s writer sorts its own
  events by tick, releases first, then pitch, and the engine's scheduler scans
  every note against its own window and hands them to a `MidiBuffer` that
  inserts by timestamp. Two mutations of that sort survive the whole suite,
  which is how it was found. The sort is kept, as a predictable answer from a
  function whose first act is to sort by something else, and the comment says
  that instead.

An auditor pushed on the second of those and sharpened it: the only hazard an
order could create is a note off and a note on of one pitch on one tick, and the
engine does add both of a note's events inside one iteration, so pattern order
decides that. It is still safe, and not quite for the reason given: the first
sort is by pitch then ascending start, so within a pitch the order is identical
with or without the final sort. "Both are order independent" is true of which
events are emitted rather than of their order, and the conclusion holds.

### Mutation testing

All figures from the same harness, `Research/midi-timebase-mutations.py`, every
mutant built exactly as `Tests/run.sh` builds (`-fsanitize=address,undefined
-fno-sanitize-recover=undefined -D_GLIBCXX_ASSERTIONS -pthread`) and judged
against all three tests that reach the header, `MidiTimebaseTest`,
`QuantiseTest` and `NoteSelectionTest`.

| | caught | of |
|---|---|---|
| `MidiTimebase.h` as it stood | 51 | 66 |
| the same, with this night's checks | 61 | 67 |
| the whole of it, after the two fixes and the audit's corrections | 72 | 80 |

The harness exits zero on the tree as committed: every one of the eight
survivors is in its `EXPECTED_SURVIVORS` with a reason, and it fails if one of
them starts being caught, which would mean the reason has gone stale. It was
red on the tree this night first pushed, on a survivor that had not been
judged, and the auditor was right to say that a tool the next night runs first
had better not be.

### The survivors, with a judgement on each

Eight, and every one is recorded in the harness with its reason, so the harness
fails if one of them starts being caught and a later night does not re-derive
them. Three are claims about arithmetic rather than about reachability and
`Tests/MidiTimebaseProbe.cpp` measures those rather than arguing them, including
a check that the cap boundary is actually reached, because a probe that cannot
reach its own case demonstrates nothing.

- `ticks-ppq-guard-off-by-one`. **Genuine no-op, measured** over 400017 beats
  and sixteen awkward ones: at a resolution of zero every beat multiplies to
  nothing and the floor at zero returns 0, which is what the guard returns. The
  infinite case never reaches it, the finite test being ahead of it.
- `cap-off-by-one`. **Genuine no-op, measured** across the boundary: the two
  spellings differ only when the rounded tick is exactly the cap, and there the
  value returned is the cap either way.
- `velocity-finite-guard-removed`. **Genuine no-op, measured**: `lround` of a
  NaN gives the smallest long on this target and the clamp behind the guard
  takes it to 1, which is what the guard returns. A check written around that
  would be pinning the library rather than the header.
- `sort-is-unstable`. **Genuine no-op.** Stability is observable only between
  two notes equal in pitch, start and end, and of such a pair one is dropped as
  a duplicate: the ticks that reach the file are identical whichever survives,
  and between two notes identical in pitch, start and length there is no right
  answer. An unstable sort is still deterministic for one input, so a project
  exported twice still gives the same file.
- `playing-order-not-restored` and `playing-order-ties-reversed`. **Genuine
  no-ops**, for the reason in the corrected comment above.
- `smpte-upper-byte-not-masked`. **Genuine no-op**, swept over every sixteen bit
  word in both forms: a conversion to `signed char` already truncates to the low
  eight bits, so the mask in front of it cannot change an answer. It is kept
  because it says which byte is meant, on a line this project has got wrong
  once already.
- `smpte-seconds-per-tick-guard-removed`. **Genuine no-op.** Nothing can hand
  that argument a value which is not a number: the only producer is
  `midiSmpteSecondsPerTick`, which returns either 0.0 or one over the product of
  two positive finite numbers. The header now says so beside the guard rather
  than leaving the survivor looking unexamined.

### For the owner to decide: a MIDI file export carries no groove

Not a fault and not touched, and it is here because it is the question this
night's subject raises and the one an auditor raised first.

`MainComponent::pushArrangement` puts every note through `Groove::place` and
every velocity through `Groove::shade` as it builds the snapshot, so playback
and the audio bounce both carry the feel. `MidiFileIO::gather` builds the MIDI
export straight from the stored notes with neither. With a swing dialled in,
the bounce shuffles and the `.mid` is dead straight at the original velocities:
at the default sixteenth base and a 0.6667 swing that is 80 ticks, 41.7 ms at
120 bpm, on every offbeat.

`MidiFileIO.h` records that as deliberate, and the argument is a real one:
writing the swung timing into the file makes the feel permanent in a way that
turning it off afterwards could not undo. The argument the other way is that a
MIDI file handed to somebody else is the part as it sounds, and that the file is
a copy, so permanence in it costs the project nothing. Other studios land on
both sides of this and most expose it as a choice at export time.

What was wrong was not the behaviour but three comments that read as though the
two agree. The one in `MidiFileIO.cpp` is corrected here to say which half is
shared. `MainComponent.cpp:1420` and `Groove.h` carry the other two and are left
alone: `MainComponent.cpp` is being changed by open pull request #77, and
`Groove.h`'s sentence is true of the audio export it is about.

A choice at export time is a feature and belongs to whoever is adding those.

### What is still outside any test's reach

- **The engine's copy of the clip window.** `MidiTimebaseTest` transcribes
  `MainComponent::pushArrangement` and nothing binds the two, so the engine
  moving its window leaves the test pinning a stale copy. The window arithmetic
  itself is shared through `midiClipPlaysNote`, so what can drift is the
  transcription rather than the answer. Deduplicating it means editing
  `MainComponent.cpp`, which #77 is changing.
- **The piano roll's snap list and the meter's bounds**, transcribed into the
  test for the same reason: both files carry JUCE.
- **The engine plays a note at a position that is not a number and the export
  refuses one.** Checked rather than assumed: `on` comes out NaN, `off` with
  it, and the scheduler's `note.on >= a && note.on < b` is false for both, so
  the note is silently never scheduled. Immaterial, and recorded so the next
  reader does not re-derive it.

### Verification

`./Tests/run.sh` green on the branch, all 66 test programs, re-run from a clean
tree after the audit's corrections rather than trusted from the run that was
going while they were being written. CI green on the branch on the `tests` job,
`ubuntu-latest` and `windows-latest`, and green again on `main` after the
squash merge on the same three. macOS was still queued at both points, which is
the usual state of that runner here.

## 2026-12-16: the control table every effect's patch will be saved through

### What is being looked at

`Source/Fx/Unit.h`. It is the only header in `Source` that carries no JUCE and
has no test of any kind, which makes it the target this run's brief puts first.

What it is: the table an effect declares its controls in, plus the round trip
between a patch and a list of parameter values, plus the three helpers that
turn a saved string id into an index and back. It is `PanOneParams.h`'s idea
written once for every effect rather than once for the instrument.

Why it is worth a night even though nothing includes it yet. Two reasons, and
the second is the real one.

- It is scaffolding ahead of use, so a fault in it is not audible today. It is
  also what the next four effects will have their patches saved and restored
  through, so a fault in it would be multiplied rather than isolated.
- The failure it exists to prevent is the one CLAUDE.md names as the worst in
  this project: a choice saved by its index rather than by its id, so that
  inserting one entry in the middle of a list repoints every patch anybody
  ever saved at the next one along. The patch still loads. It still plays. It
  is simply wired to something else.

### The target changed, and the reason is in this log

`Fx/Unit.h` was this run's first pick, under the brief's first heading: it is
the only header in `Source` with no JUCE and no test. It was then put back,
because **six previous nights have already picked it up and put it down**, each
recording the same reason: nothing in the tree includes it, `Fx/Plugin.h` does
not exist, and so nothing in it can be heard. The entries are at 2026-12-12,
2026-12-11, 2026-12-10, 2026-12-09, 2026-12-03, 2026-11-25 and 2026-10-14.
Re-picking it would have been a seventh night re-deciding a decision six nights
had already made and written down.

One observation to add to the three an earlier night left for whoever wires the
first effect through it, because it is a fourth of the same kind and it was
found while reading:

- **`toIndex` looks like it clamps and does not, at the top.** The clamp is
  applied to the `int` after the conversion, so for any value above about
  2.147e9, and for an infinity, the float to int conversion is undefined, the
  compiler emits a saturating instruction that yields `INT_MIN`, and the clamp
  then reads that as below zero and returns **0, the first entry, rather than
  the last**. Measured: with a runtime value, `toIndex (1e30f, 3)`, `toIndex
  (3e9f, 3)` and `toIndex (INFINITY, 3)` all return 0 where the top of the list
  is 2. A NaN also returns 0, which is the fallback the file wants anyway, so
  that half is harmless. `PanOneParams.h` carries the identical function and is
  live, but every call site there funnels through a JUCE parameter's range or
  through `jlimit (0, size - 1, ...)` on an int, so it is not reachable in the
  instrument today.
- And the sanitizers cannot see it. GCC does not include `float-cast-overflow`
  in `-fsanitize=undefined`, so `Tests/run.sh`'s flags pass it silently.
  Compiling the same probe with `-fsanitize=float-cast-overflow` added reports
  it at `Fx/Unit.h:93`.

The target became **`Source/PanLaw.h`**, which has never been audited here and
is not mentioned anywhere in this log. It is JUCE free, it is arithmetic, and
it decides where every sound in the mixer sits in the stereo field, on every
insert, in playback and in the bounce alike.

## 2026-12-16: the pan law, which places every sound in the mixer

### What is being looked at

`Source/PanLaw.h`, 322 lines, and `Tests/PanLawTest.cpp`, 558 of them. Never
audited here. Unchanged since the day it was imported.

It is picked for the consequence of being wrong. The header says it itself, and
it is right: a pan law that is off by a decibel does not error, does not
crackle and does not look wrong on a meter. It just means a mix balanced in
this studio is not balanced anywhere else, and that a mono guitar loses level
every time it is moved off centre. It is also reached from both halves of the
one pairing CLAUDE.md says to check every time the signal flow moves: the
device callback latches the law once per block and `renderOffline` latches it
once per render.

### The engine wiring, read first

Both paths funnel through one function, `AudioEngine::insertTargets`, which is
the only caller of `PanLaw::gains`. Playback reads `panLaw` once above the
insert loop (`AudioEngine.cpp:2752`) and passes it to `processInsert` for
inserts 1 to 15 and then for insert 0. The render reads it once before the
loop (`:5092`) and passes it to `latchGainRamps` and to the same two
`processInsert` calls. So a bounce is mixed under one law and it is the same
law playback used. Nothing to report.

CLAUDE.md's claim that **insert 0 is always a balance control** is enforced in
two places and both are the right two: the menu refuses the item for index 0
(`MixerComponent.h:1837`, guarded by `safe->index > 0`) and the loader forces
it whatever the file says (`ProjectIO.cpp:1249`, `i == 0 ? defaultMode : ...`),
with the reasoning written above it. `panMode` is saved (`:764`), restored
(`:1249`) and reset in `clearAll` (`:517`), which is three of the four things
CLAUDE.md says new state needs.

### Nothing in the shipped arithmetic is wrong, and that is the finding

Said first and plainly, because it is the result. Every figure `PanLaw.h` and
CLAUDE.md state about this header reproduces, measured rather than read back:

| law | power ripple over the sweep | centre |
|---|---|---|
| 0 dB | 5.0e-1 | +0.0000 dB |
| -3 dB | 4.4e-16 | -3.0103 dB |
| -3 dB compensated | 4.4e-16 | +0.0000 dB |
| -4.5 dB | 4.1e-1 | -4.5154 dB |
| -4.5 dB compensated | 4.1e-1 | +0.0000 dB |
| -6 dB | 1.0 | -6.0206 dB |
| -6 dB compensated | 1.0 | +0.0000 dB |

The compensated laws lift their extremes by +3.0103, +4.5154 and +6.0206 dB,
which is Logic's own +3, +4.5 and +6. The uncompensated ones reach exactly 1.0
there. The far side lands on a hard 0.0 under all four curves, and the cosine
form the header says it avoided does leave 6.123e-17 instead, which is the
"6e-17" the header quotes. `centreGain (Curve::flat)` is exactly 1.0.

The header's derivation of `defaultLaw` holds in both directions: of the two
laws flat in power only the compensated one is unity at centre, and of the four
unity at centre only `-3 dB compensated` is flat in power.

### What was weaker than it looked: the test asked the header for its answers

Four one line breakages walked through the whole of `PanLawTest.cpp`, and all
four are the same mistake. Where a check needed to know what a law should do, it
asked `isCompensated` or read `defaultLaw`, so the check became "the header
agrees with itself" and moved with any breakage.

**1. Dropping `Law::minus4point5Compensated` from `isCompensated`'s list.**
Every check lowered its own expectation to match: the centre gain check took the
uncompensated branch and agreed, the extremes check expected unity and agreed,
the sweep comparison stopped dividing and agreed, and the mode switch check took
the "an uncompensated law is quieter at centre" branch and agreed. The -4.5 dB
compensated law would have been the plain -4.5 dB law: 4.5 dB down at centre
under a name saying it is not, and a 4.5 dB step the moment a centred insert was
switched from balance to pan, which is the one thing compensation exists to
prevent.

**2, 3 and 4. Moving `defaultLaw` to any of the other six laws.** The default
appeared twice in the file: in a balance mode sweep, where the law is ignored,
and in a fallback compared against the default itself. `defaultLaw` is what an
insert switched to pan mode is mixed under and what `ProjectIO.cpp:1186` gives a
project whose file carries no law at all.

A second run and then an auditor who had written none of it found five more:
the 0 dB law added to the compensated list, `lawAt`'s own fallback, the two mode
names, three separate mislabellings of the seven law names, and `centreGainDb`
ignoring the mode it is handed.

### The one real fault, and it was in this night's own comment

Worth recording above the rest of the log's own work, because it is this
project's signature failure committed while writing about it.

The new comment naming the two curves the -4.5 dB law is a product of said the
other reading, `sqrt (flat * constantPower)`, "is 2.4 dB away from this one at
worst". **It is 3.0103 dB, and not at worst: at every position in the far half
of the travel.** Below centre `sqrt (min (1, 2t) / t)` is `sqrt (2)` exactly, so
the gap is a flat 3.0103 dB from hard over to centre and only then closes,
reaching 2.4 dB at one point on the near side, t = 0.575, and nowhere being
worst there. The 2.4 came from reading the worst amplitude gap, 0.2463, as
though it were a ratio: `-20 log10 (1 - 0.2463)` is 2.46.

A number present, plausible and wrong, in a comment whose whole argument is that
only a measurement separates two readings. The larger figure is also the one
that makes the point. The test now measures it over a million positions so it
cannot be unbacked again.

### One claim softened, because the audit was right that it was a stretch

The same comment said the old wording "the square root of the product of the
other two" named `flat` and `constantPower` when read against the listing order.
It does not, and reading it that way was closer to inventing a fault than
finding one: the two enumerators either side of `compromise` are
`constantPower` and `linear`, which is the correct pair. The old wording was
under-specified rather than wrong, because a list of four leaves three
candidates for "the other two", and naming them is still the right fix. The
comment now says that instead.

### Mutation testing: 50 breakages, 46 caught, 4 proven no-ops

`Research/pan-law-mutations.py`, compiled with the sanitizers exactly as
`Tests/run.sh` has them, and the unmutated header checked to pass first. The
first run was 40 and 32; the five gaps above are closed and five mutations were
added for the ones the auditor found.

The four survivors are genuine no-ops, and an auditor who did not write the
harness proved each one bit for bit rather than by reasoning, comparing the
mutated function against the shipped one with `memcmp`, so a NaN counts, over
2.8 million inputs spanning -1.5 to 1.5 for all fourteen mode and law pairs plus
both infinities, three kinds of NaN, the denormal minimum and 1e308, and six
million stored values including `INT_MIN` and `INT_MAX`:

- **The NaN guard running after the clamp.** 0 of 2800196 inputs differ.
  `std::clamp` returns its input when neither comparison is true and both
  comparisons against a NaN are false, so the clamp hands the NaN on unchanged.
  Not robust to a rewrite: `std::fmin` and `std::fmax` discard a NaN and return
  the other operand, so the mutated order would then give hard left.
- **Removing `mode == Mode::pan &&` from the compensation scale.** 0 of 2800196.
  Balance mode forces `Curve::flat` two lines above and `centreGain
  (Curve::flat)` is exactly 1.0, so the scale is 1.0 either way. The header calls
  this belt and braces and the test pins the 1.0 so it can be read as
  deliberate.
- **`centreGainDb` reading `g.right`.** 0 of 14 pairs. At position 0 both
  `towardsLeft` and `towardsRight` are `(1.0 +/- 0.0) * 0.5`, the same double.
- **Widening `lawFromStored`'s range check from `>= numLaws` to `> numLaws`.**
  0 of 6000005. It is the outer of two guards on one question, and the stored 7
  it lets through reaches `lawAt`, whose own default branch returns the same
  `defaultLaw`. That stays a no-op only while the inner guard holds, which is
  why `lawAt`'s fallback is now pinned separately: breaking it is caught.

### Corrected after the audit: `insertTargets` is not the only caller

This entry said it was. `Synth/Voice.h:688` is a second one:

```cpp
const auto gains = PanLaw::gains (PanLaw::Mode::pan, PanLaw::defaultLaw, place);
```

Three things follow, recorded rather than acted on:

- **`defaultLaw` is load bearing in a second place.** Moving it changes PAN
  One's per voice panning as well as the mixer's default, and `PanLawTest` is
  not the only test that compiles this header: `GainRampTest`, `MeterTapTest`
  and `VoiceTest` reach it too. The harness runs `PanLawTest` alone, which is
  the right scope for measuring that file's strength and means "46 caught" is a
  statement about one test.
- **That call site hardcodes `Mode::pan` and `defaultLaw`**, so an instrument
  voice is panned under -3 dB compensated whatever the project's law is.
  Probably deliberate, since the instrument is a plugin and has no engine to ask,
  and nothing anywhere says so.
- **It is called per sample per voice**, and `gains` costs two sines and a
  divide for a compensated law, with `centreGain` re-evaluated every call.
  Against CLAUDE.md's performance section, which took a fifth of a core off by
  caching exactly this kind of unchanged value, that is a visible item for
  sixteen voices. Pre-existing, and it is what the missing call site was hiding.

### Checked and found sound, so nobody spends another night on it

- **Playback against export.** Both funnel through `AudioEngine::insertTargets`.
  Playback latches `panLaw` once above the insert loop (`AudioEngine.cpp:2752`)
  and passes it to `processInsert` for inserts 1 to 15 and then 0 (`:2758`,
  `:2775`); `renderOffline` latches once (`:5092`) and passes it to
  `latchGainRamps` (`:5272`) and the same two calls (`:5330`, `:5342`). One
  bounce, one law, and the same law playback used. The two further
  `panLaw.load()` calls at `:2141` and `:2647` only seed ramp targets, so a law
  arriving between them and `blockLaw` slews rather than steps.
- **Insert 0 is always a balance control.** Enforced twice and in the right two
  places: the menu gates the items on `index > 0` (`MixerComponent.h:1630` and
  again on the result at `:1837`) and the loader forces it whatever the file
  says (`ProjectIO.cpp:1249`). A fresh engine defaults every insert to balance
  (`AudioEngine.h:257`).
- **New state has its four things.** `panMode` saved `ProjectIO.cpp:764`,
  loaded `:1249`, reset `:517`; the project's law saved `:740`, loaded `:1185`,
  reset `:459`. Nothing here changes a signal path length, so `updateLatency`
  is not implicated.
- **The audio thread.** `PanLaw::gains` allocates nothing, locks nothing and
  logs nothing: a sine, a square root, a compare and a divide.

### Left for a night with network access, and for another night's judgement

- **The header calls `min (1, 1 +/- p)` "Logic's 0 dB law written out", and an
  audit flagged that as going further than the source states.** Apple's General
  Audio page specifies the level at centre and at the extremes, not the shape in
  between, and `min (1, 1 +/- p)` is a hard knee that holds the near side at
  full level across the whole near half of the travel. The centre and extreme
  claims are safe; the "written out" is the overreach. **Not corrected here,
  because the page could not be read**: both this session and an auditor's
  fetch of `support.apple.com/guide/logicpro/general-audio-settings-lgcp7bb9eb1e/mac`
  came back needing a permission answer that did not arrive. Rewriting a cited
  claim on the strength of not having read the citation is the same fault in the
  other direction, so it is recorded instead. The same is true of Oland and
  Dannenberg's formulas at `cs.cmu.edu/~music/icm-online/readings/panlaws/`:
  checked here for internal consistency and against the decibel figures, not
  against the page.
- **`centreGainDb` has no caller in `Source`.** It exists for the test. Worth
  one sentence in the header saying so, or a caller.


---

## 2026-12-12: the bandlimited read every audio clip is played through

### What is being looked at

`Source/ClipResampler.h`, merged in #98 on 2026-11-28 as "A bandlimited read
for every audio clip, in place of the lerp", and never read by a hardening
night since. It is 856 lines of JUCE free arithmetic, it is mutation tested by
the session that wrote it, and it has never been audited by anybody who was not
the author, which is the one thing `.claude/agents/auditor.md` says the audit is
for.

It is worth a night for the same reason `LatencyGraph.h` is. Every audio clip in
the playlist is read through it, on playback and in the export, and nothing it
can get wrong announces itself: a resampler that is slightly wrong does not
error and does not crackle, it just puts grit on every sample in the session at
a level nobody can place.

### Picked up and finished on 2026-12-15

The night of 2026-12-12 was cut off after opening the draft and got no further
than this note, so nothing below it had been done. Resumed from the same branch.

### Nothing in the shipped read is wrong

Said first and plainly, because a clean audit is a result and this one is
mostly clean. Forty five deliberate breakages, compiled with the `Tests/run.sh`
sanitizer flags, found no fault in what the studio actually plays. Every figure
the header quotes was re-measured and every one of them reproduces, including
the two it is most exposed on: the worst case read gain is 2.9534, which is the
9.4 dB above full scale the header states, and a full scale square wave reads
1.2816, which is its 2.15 dB. The probe's raw per phase figure reproduces to the
decimal: -132.8 dB.

Both engine call sites were read. `renderAudioClips` serves playback and
`renderOffline` calls that same function over the same snapshot, so a bounce
cannot disagree with what was heard, which is the rule in `CLAUDE.md` that this
header's own comment says it is keeping. `renderPreview` serves the browser
audition.

### What was wrong was the test, in two places, and a comment, in two more

**The per phase normalisation was not being checked at all.** The existing
check runs on the shipped kernel, and on the shipped kernel it cannot see the
normalisation: the raw table's worst per phase sum is already 2.88e-07 out as
stored in float, which is -130.8 dB, so a threshold loose enough not to be a
test of float rounding passes the unnormalised table too. Three separate
breakages proved it rather than it being inferred: removing `normalisePerPhase`
entirely, indexing its scale by the crossing rather than the phase, and taking
the phase sum over one tap too many all survived the whole suite.

The header is not wrong about this and says the same thing in as many words:
against a 120 dB target the step is "a nicety that costs nothing at build time
rather than the necessity it was in the oversampler". That is true of the kernel
as shipped and it is not true of the code, which takes three parameters and is
asked for other designs by the probe. The property is now asserted on six short,
weakly attenuated designs whose raw per phase sums are wrong by up to 15 per
cent, where the three breakages move the answer by six orders of magnitude,
and through an actual read as well as through `phaseSum`, because `phaseSum` is
a second expression of the same arithmetic and a read is what the studio does.

**The cutoff fraction was unchecked, and it is the parameter whose whole job is
to keep a measurement honest.** Nothing in the studio passes anything but 1, so
deleting `cutoffFraction` from the sinc's argument changed nothing the suite
measures and survived. What it would have changed is
`Tests/ClipResampleProbe.cpp`, which exists so the header's table of backed off
cutoffs can be re-run, and which would then have printed one kernel three times
under three different headings rather than failing. A probe whose parameter has
stopped working does not fail, it agrees with itself. It is measured by
transform now and the two kernels are 139 dB apart at the probe frequency.

**The paragraph on `maxTrackedStep` had drifted twice.** It said `followTempo`
sets the stretch from a tempo ratio "with no clamp at that site at all";
`retuneTempoFollowers` clamps it to [0.1, 10] now, as do both other sites that
set a stretch. And it said clamping the stretch to four "is a change in
`Project.h`, which an open pull request holds". **There is no such pull
request**, and this night went looking for it through every open one. That is
the worse of the two, because a comment pointing at work somebody else is
supposedly doing is how a known gap stops being anybody's, so the correction
says so rather than quietly deleting the sentence.

Correcting both moves the figure. The claim was that the engine can ask for a
step past the tracked limit "by about a factor of three". The stretch clamp
alone allows 43.5, a 192 kHz file at ten times speed in a 44.1 kHz session,
which is eleven times the step the cutoff follows. And the path that actually
matters is the warp slope, which `WarpMap.h` clamps below and not above at all
five sites that compute it, so a **warped clip's step has no bound at all**.
Both are pinned in the test now, with the 10 the first depends on written down
beside the assertion that uses it, since `Project.h` needs JUCE and cannot be
reached from a test.

No clamp is proposed here. It would make a clip played fast sound different
rather than alias, which is a decision about the product and not about this
kernel.

### Mutation testing

`Research/clip-resampler-mutations.py`, 45 breakages, compiled with address and
undefined behaviour sanitizers and `-D_GLIBCXX_ASSERTIONS` exactly as
`Tests/run.sh` has them. That last flag matters more here than usual: the header
says the range guard inside `read` is caught through `_GLIBCXX_ASSERTIONS`
rather than through any measurement, and it is right, so a harness without it
would have reported the single most load bearing line in the file as untested.

Before the two new checks: **35 caught of 45**. After: **38 of 45**, with all
seven survivors proven rather than argued.

| # | mutation | result |
|---|---|---|
| 0 | I0 summed with k! instead of (k!)^2 | caught |
| 1 | the series argument z^2/2 rather than z^2/4 | caught |
| 2 | convergence tested absolutely rather than relatively | **survived**, proven no-op |
| 3 | beta's 0.1102 written as 0.1120 | caught |
| 4 | beta's 8.7 written as 7.8 | caught |
| 5 | the window's 1 - (n/(M/2))^2 written as 1 - n/(M/2) | caught |
| 6 | I0(beta) sqrt(...) instead of I0(beta sqrt(...)) | caught |
| 7 | the window's half width taken as count rather than count - 1 | **survived**, proven below the floor |
| 8 | no window at all, a bare truncated sinc | caught |
| 9 | the 6.28: 14.36 swapped for 2.285 | caught |
| 10 | 7.95 written as 8.0 | **survived**, no-op the header already names |
| 11 | the exact zero at a whole sample evaluated instead | caught |
| 12 | the centre tap written as zero | caught |
| 13 | the cutoff fraction dropped from the sinc | **survived**, gap, closed |
| 14 | no per phase normalisation at all | **survived**, gap, closed |
| 15 | normalised by the mirror phase | **survived**, proven no-op |
| 16 | the scale indexed by the crossing rather than the phase | **survived**, gap, closed |
| 17 | the phase sum taken over one tap too many | **survived**, proven no-op |
| 18 | the difference table stored backwards | caught |
| 19 | the last difference left uncleared | caught |
| 20 | the step inverted, device over source | caught |
| 21 | the clip's stretch left out of the step | caught |
| 22 | the warped step divides by the source rate | caught |
| 23 | the kernel scaled by the step rather than its reciprocal | caught |
| 24 | the kernel never stretched at all | caught |
| 25 | maxTrackedStep ignored | caught |
| 26 | the unity gain amplitude factor left off | caught |
| 27 | halfTapsForStep truncated rather than rounded up | caught |
| 28 | the same truncation inside read | caught |
| 29 | the read window run over -half..half-1 | caught |
| 30 | the read window stopping one tap early | caught |
| 31 | the absolute distance dropped, so the left wing indexes backwards | caught |
| 32 | the fractional offset ignored | caught |
| 33 | the table range guard deleted | caught, by the sanitizers |
| 34 | the guard written >= count rather than >= count - 1 | **survived**, proven no-op |
| 35 | the between entry fraction taken backwards | caught |
| 36 | the nearest table entry used, no interpolation | caught |
| 37 | centre - i rather than centre + i | caught |
| 38 | the end of the buffer tested with > rather than >= | caught |
| 39 | position truncated towards zero rather than floored | **survived**, no-op the header rates at -144.5 dB |
| 40 | the two channels crossed over | caught |
| 41 | the right channel summed from the left source | caught |
| 42 | the half width cut to 24 crossings | caught |
| 43 | 128 table entries per crossing rather than 512 | caught |
| 44 | the kernel designed to 60 dB rather than 120 | caught |

**The four survivors that are proven no-ops, with the measurement rather than
the argument.** Each was reasoned through first and then measured, because on
this project an argument about a no-op is exactly the kind of sentence that
turns out to be wrong.

- **2**, the absolute convergence criterion, is the *stricter* one at this beta.
  I0(12.26526) is 24430.4, so an absolute threshold sums more terms. The two
  forms return bit identical doubles and the table is identical in all 24577
  entries.
- **15**, normalising by the mirror phase, is the mirror symmetry the header's
  own comment says the one scale per entry depends on. Phase p and phase L - p
  use the identical set of entries, so dividing by either is the same division.
  The table is identical in all 24577 entries.
- **17**, the phase sum over `-crossings..crossings`, is a no-op *because of the
  bounds guard beside it*. The extra term is entry `crossings*L + phase`, which
  exceeds `count - 1` for every phase above zero and is rejected, and at phase
  zero it is `taps[24576]`, which sits on a whole crossing and is an exact zero.
  The table is identical in all 24577 entries.
- **34**, the guard written `>= count`, is safe for a different reason from the
  guard itself and the two are worth separating. `>= count` still bounds every
  subscript, since `taps` and `differences` both hold `count` entries. What
  newly passes is `entry == count - 1` alone, whose tap is an exact zero on a
  whole crossing and whose difference is the one the constructor clears, so the
  contribution is exactly nothing. Identical output on all 400000 randomised
  reads, including whole number positions and steps. Note what that does **not**
  say: deleting the guard is caught, loudly, by the sanitized suite.

**Survivor 7 is a real mistake that cannot be seen here, and it is worth
knowing why.** Taking the window's half width as `count` rather than `count - 1`
is the classic Kaiser M against M-1. The shipped form is the correct one: the
right wing's outermost entry sits at exactly the half width. It is invisible
because that outermost entry is on a whole crossing, where the sinc is written
as an exact zero, so the window's value at its own edge multiplies nothing.
Measured: the worst tap moves by 5.80e-07, which is -124.7 dB against the centre
tap and below the -121.6 dB stopband the design achieves; the stopband itself
moves from -121.63 to -121.62 dB, and the worst per phase sum from 6.11e-08 to
6.39e-08. Recorded so nobody hunts for the test that should have caught it.

### One figure that differs from the header's, and the header is right

The header says the raw table's per phase DC gain "is already correct to
-132.8 dB". Measured through `phaseSum` it is -130.8 dB, two decibels worse. The
difference is the float cast: the probe measures the unnormalised table in
double, before it is stored, and `phaseSum` reads the stored floats. Both are
honest and the probe reproduces its own figure exactly. The one that matters for
what a test can see is the float figure, which is why the new check quotes that
one.

### A smaller note, not acted on

`renderPreview` computes its step by hand as `data->sampleRate / sampleRate`
rather than through `ClipResampler::stepFor`. It is arithmetically the same, and
the result is correct today. It is noted because it is the exact shape the
header's own comment on `stepFor` warns about: the expression lives in the
engine, where nothing can reach it, and an audit has already caught that
expression inverted in `AudioEngine.cpp` with the whole suite green. One line,
one call site, and it touches a file an open pull request may hold, so it is
left for whoever is next in that file rather than taken here.

## 2026-12-11: the noise shaping on the 16 bit export, which no night has read

### What is being looked at

`Source/NoiseShape.h`: the ITU-R BS.468-4 weighting table and its
interpolation, the autocorrelation of that weighting over the band, the
Levinson-Durbin recursion that designs the shaping filter from it, the
theoretical bound the design is judged against, and the weighted gain the
result is reported as.

It arrived with the feature that added it, #100, together with its own test,
its own probe and its own mutation script, and it has never been read by
anybody who did not write it. It does not appear anywhere in this log. At 667
lines of code against 347 lines of test it is the widest gap between a header
and its test in the project.

The subject matter is this project's recurring fault in its purest form. A
noise shaper with a dropped term, a sign the wrong way round or an off by one
in the recursion still designs a filter, still runs, and still exports a file.
What changes is a number nobody can hear directly: where the noise sits in the
band. A shaper that is quietly worse than no shaping at all would look exactly
like one that works.

### Nothing in the arithmetic is wrong

Read against the sources rather than against itself, and the file holds up.

The BS.468-4 table is right, value for value, all 21 points. The interpolation
search, its two flat guards and the power versus amplitude conversion are all
correct. The Levinson-Durbin recursion is the textbook one: the reflection
coefficient, the reflected update, the new tap and the residual update are each
as published, and the sign is flipped once at the end into `c` exactly as the
comment says. The resulting `NTF` is the prediction error filter, so monic and
minimum phase by the standard guarantee on a positive definite Toeplitz system,
which is what the theorem's equality case needs. The bound is the arithmetic
mean of `W^2` over its geometric mean. The autocorrelation integrates over DC
to Nyquist on midpoints with the right normalisation. The feedback loop matches
the equations in the header, and `correction` is minus the weighted sum of the
history with the history's newest entry at index zero.

**Every documented figure in the file reproduces.** The six by five table of
gain, bound, penalty, DC and Nyquist was recomputed and agrees to every digit
printed. So do the peak excursions and their dBFS equivalents, the 0.340 dB
worst margin at order nine, the order 32 improvements, the DC lift at orders 9,
12, 16 and 32, the 12.9 kHz and 20 kHz unity crossings, the 14.7 dB deepest cut
at 7.0 kHz, the fractions of band above 20 kHz, and both wrong rate designs
coming out negative. That is a better record than most nights find.

### One claim was wrong, and it is the third time this file has made it

The comment on `Shaper::largestError`, arguing why the quantiser's own error is
fed back rather than the clipped code's, ended:

> the clamp below holds it under 16.4 steps in any case.

The correction is bounded by the sum of the coefficient magnitudes times
`largestError`. Those sums run from 5.16 to 16.34 over the shipped table, so
the bound runs from 7.74 steps to **24.51 steps at 88.2 kHz**. 16.4 is the
44.1 kHz figure, and "in any case" is false at five of the six rates, by half
again as much at the worst of them.

Measured, and the bound is attained rather than merely respected: driving the
history to the sign pattern opposite each coefficient reaches it exactly.

    rate      sum |c|   correction, steps
    44100    10.9190              16.3785
    48000    13.3520              20.0280
    88200    16.3422              24.5133
    96000    12.5971              18.8957
    176400    5.7134               8.5701
    192000    5.1567               7.7351

**It survived because of where it was measured, not because nobody checked.**
`DitherTest` forms exactly this product and drives the real loop against it. It
does it at 44.1 kHz, which is the one rate of the six where the claim is true.
That is the same fault CLAUDE.md records against the spectrum analyser, whose
published figures were measured in the single configuration where every band
resolved and written down as general properties, and three of them were wrong.

What makes it worth more than its size is that this file had already met the
same mistake twice in its own comments and confessed to both.
`unweightedPenaltyDb` says "**It is a different number at every rate and there
is no single figure for it**, which is worth saying because the first version
of this comment gave one". `peakExcursionSteps` says "**Per rate, not one
figure**". This was the third, two paragraphs below the second.

Nothing audible follows from it. It is a documentation fault in a headroom
figure, and somebody sizing headroom for an 88.2 kHz export from it would have
been given a number 50 per cent too small. The comment now carries the per rate
table, and `NoiseShapeTest` sweeps all six so the figures are produced rather
than asserted.

### Mutation testing: 28 breakages, 22 caught

A second script, `Research/noise-shape-audit-mutations.py`, written without
reference to the first beyond reading what it already covered. Compiled with
address and undefined behaviour sanitizers exactly as `Tests/run.sh` has them,
and run against both `NoiseShapeTest` and `DitherTest`.

**Why a second script rather than more entries in the first.** The feature's
own pass tried 39 breakages and caught 38. That is a real result and it also
has a blind spot: `NoiseShapeTest` pins the shipped coefficient table against
the designer's output to 1e-9, so any mutation that moves a designed
coefficient is caught by construction. It says nothing about the parts of the
file that do not feed the table. So this pass aimed at the reported quantities,
the interpolation search rather than the table, the rate selection, the
feedback loop and the array bounds.

22 of 28 caught on the first run. Of the six survivors, three were genuine
no-ops and three were real gaps.

### Three survivors that are real gaps, now closed

**`autocorrelation` accumulates rather than fills.** Deleting the loop that
clears `r` changes nothing anywhere in the tree, because every caller hands it
a freshly zero initialised array, `design` included. The whole designer still
produced the shipped table bit for bit. The function's contract is that it
fills its output, and the first caller to reuse a buffer would have got
silently doubled correlations and a filter designed against them. Closed by
calling it into a deliberately dirtied array and comparing against a clean one
at exact equality.

**The order is not clamped by anything a test can see.** `design` sizes `r`,
`a`, `next` and `Filter::c` from `maxOrder`, and replacing
`std::clamp (wanted, 0, maxOrder)` with `std::max (wanted, 0)` survived the
whole sanitized suite. The reason is that nothing asks for more: the studio
designs at nine and the sweep stops at `maxOrder` exactly. Removing the clamp
is invisible until somebody raises the order and then it is four stack
overflows rather than a wrong number. Closed by asking for `maxOrder + 1`,
`maxOrder + 7`, 1000 and a million, which aborts under the sanitizers with the
clamp gone, and by checking the clamped filter is still monic and minimum phase
rather than the clamp merely having stopped the write. The negative direction
is checked too.

**An infinity was indistinguishable from the limit.** `accept` guards on
`isfinite`, so a NaN and an infinity are both taken as nothing. Relaxed to
`isnan`, an infinity passes through to the clamp and becomes a full scale error
instead. Every bound in both test files still held, because a clamped infinity
is still bounded, and nothing was looking at which of the two answers it gave.
Zero is what the header argues for, on the grounds that an error the quantiser
cannot produce says nothing about the signal. Closed by asserting that neither
infinity nor a NaN moves the correction, and that neither leaves anything in
the history for the next sample.

### Three survivors that are genuine no-ops, each measured rather than reasoned

**Bracketing the interpolation on the strict side.** `hz <= weighting[i].hz`
to `hz <`. A piecewise linear interpolation is continuous, so which side of a
knot owns it cannot matter: moved to the segment above, the fraction comes out
at exactly zero and the same value is returned. Every tabulated point either
hits one of the two flat guards or lands at a fraction of zero in the next
segment. Worst difference over all 21 knots and a 0 to 200 kHz sweep at half
hertz steps: 4.4e-16 dB, one unit in the last place of a double.

**The bound on the band edges rather than the midpoints.** This is the
quadrature rule, not the point count. It moves the bound by between 8.8e-5 and
1.7e-3 dB, while order nine sits 0.21 to 0.34 dB below the bound, so the design
never gets within three orders of magnitude of the difference. The header's
warning is about the bound and the design using different grid **sizes**, which
is a real hazard and a different mutation; the rule itself is not observable
and a check on it would be a check on the grid rather than on the filter. Left
alone deliberately.

**The recursion accumulating one term too many.** `for (i = 1; i < m)` to
`i <= m`, which adds `a[m] * r[0]`. At the start of iteration `m` the recursion
has only ever written `a[1]` through `a[m-1]`, so `a[m]` is still the zero it
was initialised to and the term is exactly zero every time, deterministically
rather than merely to within rounding. Confirmed by building both recursions
and comparing coefficients with `memcmp` at all six rates and orders 1, 2, 3,
5, 9, 16 and 32: bit for bit identical throughout. It reads outside the logical
range and inside the array, so there is nothing for a sanitizer to see either.
All three are recorded in the script's `EXPECTED_SURVIVORS` with these reasons,
and the script reports if one of them ever stops being a no-op.

### What is now proven that was not

- The correction's bound at every shipped rate, as a measured figure, and that
  it is attained rather than an over estimate. Previously one rate.
- That no sequence a caller can feed the loop, legitimate errors and absurd
  ones mixed, passes that bound at any rate.
- That `autocorrelation` fills its output rather than adding to it.
- That `design` clamps the order it is asked for, in both directions, and that
  what comes back at the clamp is still a usable filter.
- That an error which is not finite, infinity or NaN, is taken as nothing and
  leaves the history clean.

### Left alone deliberately

`Fx/Unit.h` was the night's first candidate and was set aside: nothing in the
tree includes it, and the `Fx/Plugin.h` wrapper its own comment describes does
not exist yet, so it is scaffolding a feature session is mid way through. Worth
a night once something uses it. Its `Table::group` counts are hand written and
nothing checks that they cover the specs, which is this project's recurring
fault in a new place and the thing to look at first.

---

## 2026-12-10: the copying between the audio thread and the take file

### What is being looked at

`Source/Recorder.h`: the ring buffer the device callback writes a capture into,
the background thread that moves it into memory, the split of one continuous
capture into loop passes, and `writeWavFile`, which is the only code in the
studio that turns a finished take into bytes on disk. `MainComponent.cpp` line
1065 calls it once per pass of every audio recording this studio makes.

It had no test of any kind and did not appear anywhere in this log. Last night
hardened `RecordAlign.h`, the arithmetic that decides where a take belongs;
this is the copying either side of that decision, and the header's own comment
claimed the division between them: "What is left here is the buffer copying,
which fails loudly." That claim is what was doubted, and it was false. Four of
the six faults below are silent.

Picked under CLAUDE.md's first heading, with the standing exception five
previous nights have recorded: `Fx/Unit.h` is still the only JUCE free header
in `Source` with no test, nothing in the tree includes it, and `Fx/Plugin.h`
still does not exist, so a fault in it would have no consequence today.
`Source/Recorder.h` was the next target and nothing had looked at it.

### Six faults, all of them in the shipped file

Every one is reproduced as a one line mutation in
`Research/recorder-mutations.py`, so the test that found it cannot quietly
stop catching it. The order is by what a musician would lose.

**1. A device restart part way through a take lost audio, uncounted, and moved
every later loop join.** `prepare()` calls `fifo.setTotalSize`, and
`AbstractFifo::setTotalSize` calls `reset()`. Nothing looked at `active`.
`audioDeviceAboutToStart` calls `prepare` on every recorder on every device
start, and a buffer size change in Preferences > Audio is a device start, so
this is two clicks away while recording.

The writer thread is `drain(); wait (15);` round a loop, so up to a poll
period plus a block sits in the ring at any instant: 1232 frames at 48 kHz
with a 512 buffer, about 26 ms. All of it discarded, and `dropped` untouched,
so `finishAudioRecording`'s "N samples dropped" never fired.

The lost audio is the smaller half. `push` stamps a wrap at `base +` the
accepted count and `end()` slices against what arrived, and those two agree
only while every accepted frame is drained. After the reset `framesPushed` ran
permanently ahead of `total`, so **every** loop join recorded afterwards was
placed about 26 ms late: each pass boundary cut that far into the following
performance, and the join landed mid note. The comp is the performance.

`prepare` now drains before it resizes. Safe where it is: the comment at
`AudioEngine.cpp:1670` already relies on JUCE stopping the device callback
around a restart, so nothing is pushing while it runs.

**2. `writeWavFile` reported success for a file it had not finished writing.**
Not one `out.write` return value was checked, and the verdict was
`out.getStatus().wasOk()` alone. `FileOutputStream::write` returns false for a
**short** write and leaves `status` ok. Read from the real 9.0.3 source rather
than assumed:

```
auto bytesWritten = writeInternal (src, numBytes);
if (bytesWritten < 0) return false;
currentPosition += (int64) bytesWritten;
return bytesWritten == (ssize_t) numBytes;      // status untouched
```

`juce_FileOutputStream.cpp:114-120`, with `juce_SharedCode_posix.h` setting
`status` only when `::write` returns -1. So on Linux and macOS a disk that
filled up half way through a take reported a saved take: `anyToDisk` set,
`unsaved` at zero, the status bar saying where it went. And the session still
sounded perfect, because `cache.adopt` keeps the float audio in memory, so the
loss only appeared when the project was reopened. Windows differs, because
`WriteFile` returning FALSE does set the status, which is the worst kind of
platform difference: it is the two platforms where it is silent.

Every write is checked now, and the status as well, because they see different
failures. A failure at the final `flush()` sets the status and returns nothing
to anybody, since `flush` is void.

**3. A take past about two hours overflowed a signed int working out its own
size.** `dataSize = frames * channels * bytes` and `writeInt (36 + dataSize)`
were both `int`. At 48 kHz stereo 24 bit that overflows at 357913936 frames,
which is **2 h 04 min 16.5 s**, and signed overflow is undefined behaviour
rather than a wrong answer. In a release build the RIFF size field became
negative and `(size_t) dataSize` asked `MemoryBlock` for about 1.8e19 bytes.
A two hour rehearsal capture is not an absurd thing for a band to do.

The arithmetic is 64 bit now and the length is refused before anything is
written. The refusal is its own function, `wavCanDescribe`, for a reason worth
keeping: it is the one decision in the file no test will ever reach by writing
a file, because the boundary is 4 GB of samples. Apart, the boundary can be
asked where it is, which is how the two ways of being wrong are told apart.
Too low refuses a capture the format holds perfectly well; too high is a
negative size in a file that looks finished. The test binary searches it and
reports 715827876 frames of stereo, 4.1425 hours at 48 kHz, so the figure the
comment quotes is reproducible rather than remembered.

**4. A take folder could be built with one more take than a project can
store.** `maxPasses` was 512 **wraps**, and a capture with n wraps is cut into
n + 1 passes, so 513. `CompModel.h:87` sets `kMaxCompTakes = 512` and
`ProjectIO.cpp:1488` stops loading there; `Project::addTakeFolder` does not
clamp. So loop recording a two bar loop at 120 bpm for 34 minutes built a
folder of 513 takes that comped fine, and the next time the project was opened
the 513th was gone and the comp span that pointed at it resolved, through
`CompModel.h:147`, to take 512: the last stretch of the comp playing a
different performance than it did before the save, and the one that had been
chosen no longer existing. The cap is now `kMaxCompTakes - 1`.

**5. A block that could not be read was skipped in silence.** `push` returned
early on a null left channel without counting anything. CLAUDE.md states the
rule it breaks: "A recorder that cannot read its input for a block is padded
with silence, not skipped. Skipping shortens the take and shifts everything
after it earlier against the arrangement with nothing to say so." The engine
honours that where it can, at `AudioEngine.cpp:2082-2089`, and the null is
still reachable: the input tap checks its resolved indices against the
device's channel count but never the pointer, while the tuner tap reading the
same array two hundred lines earlier does check it
(`AudioEngine.cpp:1863`). One of those two is wrong. The block is counted in
`dropped` now, which is the only report there is.

**6. A file that could not be removed was appended to.** `file.deleteFile()`'s
result was ignored, and JUCE's `openHandle` opens an **existing** file
`O_RDWR` and seeks to `SEEK_END` (`juce_SharedCode_posix.h:487-506`). So a
take written where a read only file, or one held open by another application,
already sat was appended to it, under a header describing a fraction of the
result, and reported as written. Refused now.

Two smaller changes came with these. The file is written a few thousand frames
at a time rather than built into one `MemoryBlock` first, so a long take needs
no second copy of itself in memory and a failed allocation cannot throw
`std::bad_alloc` past a function whose caller is reading a `bool`. And a data
chunk of odd length gets the pad byte RIFF requires of every chunk, which no
take reaches, since a take always has two channels and so an even chunk, but
which any mono buffer handed to this function would have needed.

### Three comments corrected

- The file's own claim that the copying left in it "fails loudly". Four of the
  six above were silent, which is the opposite.
- `passCount()`, documented as "one less than the number of takes it will
  produce". It is an upper bound: a pass with nothing audible in it is dropped
  when the capture is split, and the count saturates at `maxPasses`.
- `end()`'s comment that the shorter of the two channel buffers is what the
  slicing is "allowed to read: one of these is indexed with a number the audio
  thread supplied". Neither is. Both are indexed with the same `firstFrame`
  from `RecordAlign::passes`, and `total` is already the minimum of the two.
  The comment made a belt and braces bound sound load bearing, which is the
  wrong way round for whoever touches it next.

### Mutation testing: 67 breakages, 64 caught, 3 proven no-ops

Compiled with the sanitizers, exactly the flags `Tests/run.sh` uses. The
harness is `Research/recorder-mutations.py` and it refuses a mutation whose
anchor text no longer appears exactly once, which is the guard #109's harness
had to learn the hard way.

Six of the sixty-seven are not inventions. They are the six faults above,
reproduced as one line edits so the test that found each one cannot quietly
stop catching it.

The first run caught 57 of 64 and the seven survivors were worth more than the
fifty-seven catches, because four of them were gaps:

- **A loop join inside a block the ring could not take whole.** Two separate
  mutations, the ledger counting the frames offered rather than the frames
  accepted, and the wrap offset left unclamped, both moved the join past the
  end of the capture. `RecordAlign` then clamps it to the end, which does not
  crash and does not error: it loses the boundary, and two performances arrive
  in one pass. The test asked for an overrun and asked for a join, and never
  for both at once.
- **`begin()` called twice with no `end()` between**, which is a public entry
  point. The first capture can be waiting in either of two places, drained
  into memory or still in the ring, and `begin()` has a different line for
  each. Asking only one of the two cases let either line cover for the other,
  so removing either one on its own survived.
- **The header's channel count** was only ever read by the stereo check, so
  writing a hard two in its place survived a loop that runs over mono as well.
- **A stream that fails when it is flushed** rather than when it is written is
  the one failure the per write checks cannot see, because `flush` returns
  void and the small writes of the header sit in the buffer until then. That
  is the half of the verdict the status is there for, and nothing asked it.

Seven more mutations were added for the ground those fixes opened up, and the
last of the seven original survivors was answered by deleting the arithmetic
it covered rather than by testing it twice, which is the entry below.

### The four survivors, with a judgement on each

**Two are proven no-ops rather than argued ones.**

`push`'s `active` check, removed: covered for by `begin()`, which resets every
piece of state a push touches, so a push arriving while nothing is recording
leaves nothing behind that the next take can see. What the check is really for
is the audio thread not touching the ring while the message thread resizes it
in `prepare()`, and that is a race rather than a value, so no single threaded
test can tell it from its absence. Left uncovered deliberately.

The release of the two capture buffers at the end of `end()`, removed:
`begin()` clears them as well, and that clear is the one under test. The proof
is in the other direction rather than in the argument: the two mutations that
remove `begin()`'s clear are both caught, and the one that removes `end()`'s
is not, which places the correctness in `begin()` and leaves `end()`'s as what
it really is, handing the memory back early. A take is 8 bytes a frame across
those two vectors, so without it an hour of stereo sits in the recorder until
the next take starts.

**One is a redundancy this night created.** The early return for a stream that
would not open is now covered by the per write checks, because JUCE's `write`
refuses outright on a closed stream, so the verdict is false either way. It
was load bearing until tonight, when the verdict was the status alone. Kept,
because refusing where the reason is known beats discovering it forty four
writes later.

**One was a gap, and the answer was to delete the arithmetic rather than test
it twice.** The 64 bit cast in the writer's own size calculation survived,
because `wavSizes` refuses anything past 4 GB and the lengths where a 32 bit
multiply goes wrong while that check still passes are between two and four
hours: 2 to 4 GB of samples, which no test reaches by writing a file. So the
cast was doing real work that nothing could see. The sizes are wanted twice,
once to decide whether the file is possible and once to write it down, and two
expressions that have to agree is one of them being wrong later. There is one
function and one multiplication now, and it is the one the boundary check
already asks. Three mutations took its place and all three are caught.

### Found in the wiring around it, and not touched here

These are in `AudioEngine.cpp` and `MainComponent.cpp`, which open pull
requests change, so they are recorded rather than fixed. An auditor who had
not written any of it found them; each one was then read against the real JUCE
source or the surrounding code rather than taken on the report.

**The instrument recorder captures only the first output pair of a multi
output instrument, while the mix folds all of them.** The tap at
`AudioEngine.cpp:2283-2289` is channels 0 and 1 of the channel buffer, and
`mixChannelOutput` at `:3946-3951` folds every output to stereo when
`sumOutputs` is set, which `:1344` sets for every instrument with more than
one bus. So with an eight output drum plugin armed on Rec: Instrument, what
plays is eight outputs folded and what lands in the take folder is outputs 1
and 2. If the kit has the kick on 1/2, the take is the kick alone. This is the
playback-does-not-match-the-recorded-path shape CLAUDE.md warns about, in the
one place in the studio where a bounce is made by recording rather than by
`renderOffline`.

**The outer guard on the input tap defeats the padding the inner one
honours.** `AudioEngine.cpp:2060` requires `numInputChannels > 0 &&
inputChannelData != nullptr` for the whole loop, so switching mid take to a
device with no inputs means the per recorder silence padding twenty lines
below it never runs at all and the take simply stops where the device changed.
The padding rule was written for exactly this and the guard above it skips the
whole block. Same shape: the `numSamples <= (int) silence.size()` guard in
front of both padding paths (`:2086`, `:2381`) gives up rather than padding.
With `dropped` now counting a skipped block, the second of those is at least
reported; the first is not, because it never reaches the recorder at all.

**The instrument take is hard clipped into the file and nothing says so.** The
instrument recorder taps the plugin's output before `mixChannelOutput` and
before any fader, so a synth peaking above full scale is clipped to 1.0 in the
24 bit file while `cache.adopt` keeps the unclipped float buffer the session
plays from. It sounds clean all session, and the same clip is distorted after
a save and a reopen. The clipping itself is right for a 24 bit file; what is
missing is any report of it.

**Take filenames are not made unique.** `MainComponent.cpp:1012-1013` builds
`<insert name> take <stamp>` with one second resolution, and every armed
insert's takes are written in the same `stopAudioRecording` turn, so the
stamps are identical and uniqueness rests on the insert names differing.
`MixerComponent.h:1283` enforces non empty and a length cap, not uniqueness.
Two inserts both named "Vox" for a double tracked part, both armed, gives one
file: the second call deletes the first's and both playlist clips point at it.
Both takes sound right in the session, because each float buffer is held
separately, and after a reopen both tracks play the second performance.
`juce::File::getNonexistentChildFile` is the standard way out and is not used.

Two smaller ones. The tuner tap at `AudioEngine.cpp:1863` null checks the
input channel pointer and the recorder tap at `:2076-2078` does not, reading
the same array: one of those two is wrong, and the asymmetry is how the next
person decides the check does not matter. And the comment at `:1678` says
seventeen rings of four seconds is "a few tens of megabytes", which is true at
44.1 and 48 kHz and is 104 MB at 192 kHz, which the studio offers.

### Checked and found sound, so nobody spends another night on it

- **Nothing can make `end()` index the capture out of bounds.** Proven rather
  than reasoned, by an auditor driving `RecordAlign::passes` over 400000
  randomised captures with the full shape `push` can produce, including wrap
  frames deliberately placed past the end, out of order wrap lists, offsets
  swept over plus and minus 50000 and a zero tempo, performing the exact copy
  `end()` performs, under both sanitizers: 800242 passes emitted, 118262
  iterations carrying a wrap past the end, zero diagnostics. Last night's
  hardening of `RecordAlign.h` is what makes that safe, and its clamp is doing
  real work rather than being defensive.
- **The inputs `end()` hands `RecordAlign` are all in range**: the offset is
  bounded by `AudioDefaults::maxLatencySamples` or zero, the wrap count by
  `maxPasses` by construction, wrap frames are non negative, and `startBeat`
  cannot still be -1 when anything arrived.
- **A mono source is centred.** `InputSource::resolve` returns the same
  channel twice for a mono choice, the call site turns that into a null right
  pointer, and `push` duplicates left into both. Now also a check.
- **`push` is clean for the audio thread**: no allocation, no lock, no logging,
  a fixed size wrap list, and the fifo's "at most one fewer than the buffer"
  property respected by construction.
- **The pre-roll really is performance from before the record point**, which is
  worth having checked rather than assumed: capture frame f was played at
  `punch + (f - offset)`, so the first `offset` frames were played before the
  punch even though the tap only opens at it.
- **The 24 bit packing and every header field are right**, verified
  numerically rather than read: a round trip over all 16777215 codes with zero
  error, and the endpoints, interleave and byte order each checked against the
  specification's own layout.
- **The instrument recorder's silence fallback is correct**, including the
  cases that look like they would catch it out: a channel with no plugin has a
  zero size buffer, so the tap is skipped and the pad runs, and `channelsFor`
  is `max({2, ...})` so a mono out plugin cannot produce a one channel tap.

### Left for another night, with the reasoning rather than the intention

**`begin()` immediately after `end()` with a push still in flight.** `end()`
does not stop the audio callback, so a `push` that has passed `active.load()`
can still be running, and its `ScopedWrite` destructor publishes its frames
after the wrap bookkeeping. If `begin()` runs in between, it resets the fifo
under `dataLock`, which `push` does not take, and the in flight
`finishedWrite` then claims frames written at the old ring position: the new
take opens with a chunk of the previous one. It needs a stop and a restart
inside one audio block, which a human cannot do from the transport button, so
it is a hole rather than a bug today. Fixing it properly wants a generation
counter that `push` checks, which is a change to the audio thread's own path
and wants an audit of its own rather than the tail of a night.

**`prepare()` reallocates the ring that `push` writes into.** It takes
`dataLock`, which `push` does not, so the only thing standing in front of a
use after free on the audio thread is JUCE stopping the device callback around
a restart, which `AudioEngine.cpp:1670` relies on explicitly. It holds, and it
is not a property `Recorder` enforces or writes down, and the comment that
looks like it is about this ("Message thread only ... so the audio thread
never touches either") is about the capture offset instead.

**A take is still built in memory three times over.** At the moment the file
is written there are `takeL` and `takeR` at 8 bytes a frame, the `Take::audio`
copy `end()` made at 8, and, before tonight, the whole file at 6. The file is
streamed now, which takes it to 16 bytes a frame, but a 40 minute stereo take
still wants 1.8 GB live. Worth doing something about, and it is a change to
who owns the capture rather than to the copying.

### Verification

`./Tests/run.sh` on this branch: every test program passes, including the new
one. `Research/recorder-mutations.py` reports 67 mutations, 64 caught by the
test, 0 that would not compile, 3 survivors, all three expected and recorded
above with their reasons, and 0 stale anchors.


---

## 2026-12-09: where a take lands, and the passes a loop recording is cut into

### What is being looked at

`Source/RecordAlign.h` and `Tests/RecordAlignTest.cpp`: the arithmetic that
decides what musical position a captured performance is written down at, how
much of the front of a capture belongs before that position, and where a loop
recording's pass boundaries fall. Live code: `AudioEngine.cpp` latches
`captureOffsetSamples` once per take in `startAudioRecording` and calls
`placeMidiEvent` per event in the device callback; `MainComponent.cpp` turns
the passes into clips in a take folder.

Picked under CLAUDE.md's third heading rather than its first two. The first is
exhausted: `Fx/Unit.h` is still the only JUCE free header in `Source` with no
test, still nothing in the tree includes it, and `Fx/Plugin.h` still does not
exist, which is why five previous nights have passed over it. The newest merged
work, #109's metering point, was read first and is recorded below as audited
clean, including the five engine wiring breakages its own pull request names as
untested.

`RecordAlign.h` was chosen among the unhardened tests for the consequence of
being wrong. CLAUDE.md records four faults in the code this header replaced,
all four of which shipped in releases, and says why: the figure lived in the
window where nothing tested it. One of the four threw away the last
milliseconds of every loop pass. This is also the corner where being wrong is
hardest to notice: nothing errors, nothing crackles, no meter moves, and the
guitar is simply behind the drums.

It has never been audited by anybody who did not write it. It appears in this
log three times and all three are passing references to other targets.

### Mutation testing: 62 breakages, 57 caught, 5 proven no-ops

Compiled with the sanitizers, exactly the flags `Tests/run.sh` uses. The
harness is `Research/record-align-mutations.py` and it refuses a mutation whose
anchor text no longer appears exactly once, which is the guard #109's harness
had to learn the hard way.

Three of the sixty-two are not inventions. CLAUDE.md records four faults in the
code this header replaced, all four of which shipped, and three of them are
reproducible as one-line edits here: the wrap boundaries left where the
transport wrapped, which handed the last milliseconds of every pass but the
final one to the next pass and then skipped them; the head of the capture
dropped rather than kept as pre-roll, which aligns the take and puts the attack
beyond recovery; and the engine's own compensation left out of the offset,
which put every take late again the moment a lookahead plugin was loaded on the
master. All three are caught, the first two by the one property check and the
third by its own figure.

**Nothing in the arithmetic was wrong.** Every one of the fifty alignment and
arithmetic mutations was caught on the first run. The ten survivors of that run
were all in the hostile input guards, and five of them were real gaps.

### The gap: the audio offset's guards had nothing holding them

`hostileFiguresAndPlacements` sweeps twenty thousand randomised hostile
`Figures` through `midiCaptureOffsetSamples` and `claimedOutputSamples`. It
does not call `captureOffsetSamples` or `claimedRoundTripSamples` once, in that
sweep or anywhere else in the file, and the explicit checks went the same way.
The MIDI offset had an infinite trim, an absurd set of figures and a bound on
its result. The audio offset, which is the figure that places every audio take
and the one `AudioEngine::startAudioRecording` latches once per take, had none
of the three.

So three guards that are present and correct in the code had no test over them
at all, and removing each one passed the whole suite:

- `std::min (f.sampleRate, 768000.0)`, the cap that stops a bounded number of
  milliseconds becoming an unbounded number of samples. Removed, a sample rate
  of 1e12 with a legal 50 ms trim converts to 5e10 samples, which is not
  representable as an int, and the offset comes back at its own clamp instead
  of 38904.
- `std::isfinite (f.trimMs)`. Removed, an infinite trim is clamped to a
  perfectly good fifty milliseconds and becomes a real 2400 sample correction
  where the guard gives none.
- the final `std::clamp` on the result. Removed, an absurd set of figures sums
  to 12585312 rather than 4194304.

The infinite trim is worth a paragraph of its own, because the file had already
been here. There is a note in `offsetIsTheSumOfItsParts` saying that removing
the `isfinite` guard will not fail the NaN check on glibc, because `lround` of
a NaN happens to return zero, which is the same answer the guard gives, and
that the guard stays whatever the mutation score says. That note is correct and
it stopped one value short: `std::clamp` of an infinity is fifty, so the
infinite trim decides the guard on every platform rather than on none. The MIDI
section had that check from the day it was written. The audio section did not.

### The two guards in `passes` that a NaN does not reach

The test's own preamble said it swept "tempos and beats that are not numbers",
and it does. Both of the remaining gaps are inside that claim and underneath
it.

`RecordAlign::stamp` pins a beat that is not a position to the start of the
arrangement with `std::max (0.0, rawBeat + beatShift)`, under a guard that
returns 0.0 for anything not finite. But `std::max (0.0, NaN)` is 0.0, because
`0.0 < NaN` is false and the first argument comes back, and `std::max (0.0,
-inf)` is 0.0 as well. So the floor alone handles a NaN beat and a negative
infinity, and **positive infinity is the only value that guard decides by
itself.** The test swept NaNs, which say nothing about it. Removing the guard
entirely passed.

The second is the tempo. The guard is
`! std::isfinite (beatsPerSample) || beatsPerSample < 0.0`, and a NaN fails the
first half while a negative tempo passes it. A negative tempo reaches the
output through one quantity, `beatShift`, which is zero unless the offset is
negative, so it shows on exactly one branch: the one where a take is moved
later as a whole instead of being re-cut. There it is the difference between
moving a take later and moving it earlier, which is the entire purpose of that
branch. Removing the sign half of the guard passed.

Also worth recording, because a `>= 0` test on a beat looks complete: an
infinity passes it. `checkPassInvariants` now requires a pass's beat to be
finite as well as not negative, which is why feeding an infinite beat fails
rather than quietly producing a take at an infinite position that the playlist
cannot draw.

### The five survivors that are genuine no-ops, proven rather than argued

Each was proven by compiling the original and the mutated header into one
program under two namespaces and sweeping them side by side with the
sanitizers on, looking for one differing answer. An audit then repeated the
proof independently. Not one difference in any of them.

- **The lower clamp on the buffer inside the floor.** The floor is two times
  the buffer and the quantity it floors is never negative, because
  `AudioDefaults::roundTripSamples` returns either a positive reported total or
  its own buffer fallback clamped at zero. A negative floor can never win the
  max.
- **The lower clamp on the reported output latency** in
  `claimedOutputSamples`. The same shape one function along: the one buffer
  floor it is compared against is itself clamped at zero, so a negative
  reported output is never the larger of the two.
- **`<` against `<=` at the record point.** At equality both branches return
  the same number, so the case that distinguishes the two forms is the case
  where they agree. The audit found 14 of 603375 cases that differ in the sign
  of a zero, which compares equal and is the same musical instant.
- **The floor on a negative wrap count.** The count is read by nothing except
  the loop bound below it, and a loop from zero to a negative number runs no
  iterations either way. The `nullptr` test above it is what makes the list
  safe, not this.
- **The early return on an empty capture.** A capture of no frames reaches the
  pass loop and every pass it could emit is refused by the audible test,
  because a pass of zero frames cannot have more frames than its pre-roll. It
  is a shortcut rather than a guard. Worth checking rather than assuming,
  because `shiftFrame` would call `std::clamp` with a crossed pair if `from`
  could exceed `totalFrames`, and `-D_GLIBCXX_ASSERTIONS` would abort on it: at
  `totalFrames == 0` both bounds are zero and it never fires.

### What the audit found, which is the part worth keeping

An `auditor` that had written none of it was given the diff, because CLAUDE.md
says the auditor must not be the author. It confirmed that all five new checks
can fail, that the four hard-coded figures are derivable without running the
code, and that the five no-ops are no-ops. Then it found three things in the
prose I had just written, and the first is this file's signature shape one more
time.

**A number present, plausible and wrong, in the argument rather than in the
signal.** I wrote that where the floor on the sum stops binding, "the take
lands up to one buffer late", and put 5.3 ms beside the pinned case. The
arithmetic: with a reported one-sided total `X`, a true total `X + Y` and an
applied offset of `max (X, 2b)`, the lateness for `X >= 2b` is exactly `Y`, the
quiet direction's real latency. That is unknown and has no bound in the buffer
size at all. One buffer is only what a floor per direction would **recover** of
it. A device claiming 5000 samples one way and zero the other has something of
the same order the other way, so the case pinned in the test is a take of the
order of a hundred milliseconds late, which at 120 bpm is an eighth of a beat.
Twentyfold out, and it was precisely the figure that made "a limit of the
chosen form rather than a fault" read as reasonable.

**A universal claim that one platform contradicts.** I wrote that the one-sided
zero is a shape no JUCE 9.0.3 backend produces. ALSA produces it, and Linux is
one of the three platforms this studio builds for. Read in a 9.0.3 sparse clone
rather than taken on trust: `juce_ALSA_linux.cpp` computes each direction's
latency inside its own `ALSADevice` and reads the two separately (:610 and
:646), and sets that latency to 0 when `snd_pcm_hw_params_get_period_size` or
`get_periods` fails (:311-313). It needs no failure at all for a second route,
since the figure is `frames * (periods - 1)` and a direction running one period
is zero. ASIO is the other backend that can report a zero and it is the
harmless one: it zeroes both figures together
(`juce_ASIO_windows.cpp:1030`), which is exactly what a floor on the sum is
for. WASAPI, CoreAudio and DirectSound were each read and each includes the
buffer per direction when that direction's device exists.

**And the pin was not as novel as I said.** Main already refuses a floor per
direction, at the `lopsided` case in `theTwoOffsetsStayInStep`, which pins
`in = 4000, out = 10, b = 256` to 4010 where a per-direction floor gives 4256.
The new case is still worth having, because it claims an exact zero rather than
ten samples and its message says which property it is about, but it is not the
only thing in the way and no longer says it is.

### Why the floor is left as it is

Recorded here because the header and the test both point at this paragraph.

A floor per direction would recover one period of a deficit that is unknown,
and would invent a period of latency for a direction whose device does not
exist, which is an ordinary configuration rather than a hostile one: every
backend above returns zero for an absent direction, and `claimedRoundTripSamples`
is read on the Preferences display path where a playback-only device can be
open. It would also change what `LatencyProbe::trimMsFor` subtracts, and that
function exists precisely so that the trim is measured against the same claim
the compensation adds back, so every trim anybody has already measured would
quietly start meaning something else.

Nothing any floor can do compensates a figure the driver never gave. The trim
is the answer to that and the header already argues for it at length. So the
case is pinned in the test and the limit is written in the header in the terms
above, with the magnitude stated as what it is.

### Two more mutations, both from the audit, both of which survived main

- **The buffer doubled before it is bounded.** `2 * f.bufferSize` in place of
  `2 * std::clamp (f.bufferSize, 0, maxLatencySamples)` overflows an int at a
  hostile buffer size. It survived main's whole test and is caught here, by
  UBSan rather than by an assertion, and only because the hostile sweep now
  reaches the audio pair at all. Neither of the two `check` lines added to that
  sweep is what notices it, which is worth saying plainly: the value of that
  hunk is the call, not the assertions.
- **The beat shift's subtraction.** `frameShift - offsetSamples` is undefined
  at `offsetSamples == INT_MIN`, and it aborts under the suite's own flags. It
  is unreachable through `Recorder`, which only ever passes
  `captureOffsetSamples` or zero and both are bounded, but `passes` advertises
  itself as safe against what a hostile project file can produce and every
  sweep of it used an offset of a few thousand either way. The subtraction is
  done in doubles now, which is the same number for every int and defined for
  one more, and the hostile sweep covers the whole int range.

### Checked and found sound, so nobody spends another night on it

- The one property, that capture frame f ends up at the beat the transport was
  at when f arrived less the offset, over tens of thousands of generated
  recordings including out of order wrap lists and loops shorter than a buffer.
  Fifty mutations aimed at it, fifty caught.
- The relationship between the two offsets, which the file asserts in its
  universal form rather than approximately, and which caught the MIDI block,
  engine and round trip mutations individually.
- `placeMidiEvent`'s clamp to the record point, including that it holds rather
  than drops, which is the deliberate departure from Ardour and is the
  behaviour a pushed downbeat depends on.
- The pass accessors and `placementOf`, all five mutations caught.
- The tempo's magnitude is not bounded in `passes`, and is left alone: it
  arrives as `bpm / 60 / sampleRate` from `AudioEngine`, so its size is bounded
  by the two real quantities it is built from, and the shapes it can take that
  matter are the sign, the zero, the NaN and the infinity, all four of which
  are now swept.

### #109, the metering point, read first and found clean

The newest merged work was read before picking this target, since CLAUDE.md's
third heading is an audit of what just merged. `Source/MeterTap.h`, the engine
wiring in `AudioEngine.cpp` and `AudioEngine.h`, and the pull request's own
claims. It had already had an `auditor` pass that found and fixed eight things,
including one that would have shipped the feature dead.

What was checked here, by reading rather than by mutation: that `pointAt`
really does derive the chain order from `stagesCarried` and returns input, pre
fader, output in that order; that `metersTheCapture` is Ardour's predicate with
`inputAudible` standing only inside the one exception, which is what the
audited fault was about; that exactly one `publishMeter` call happens per
insert per block on both the live and the render path, since `readAt` is an
equality against a stage count and the `input` position is published from
`updateMeterPoints` while the other two are published from `processInsert`;
that `monitorViewFor` allocates nothing and takes no lock, so calling it once
more per insert per block is safe on the audio thread; that every insert is
processed every block on both paths, so no meter is left without a fall; and
that `offlineActive` is set around the whole render loop, so the `rendering`
short circuit is true for every block of a bounce.

One thing to record for whoever extends it. `processInsert`'s comment says
nothing is published if no moment matches, "which cannot happen while every
position reads at exactly one of them". The engine asks `readAt` at three of
the four `Moment`s, not four: `afterInputStage` is never asked, and the header
says so itself. So a fourth position carrying exactly one stage, a tap between
the trim and the slots, would read at no moment the engine asks about and its
meter would decay to silence. That is the safe direction of failure and the
comment says as much two lines later, but the sentence is stronger than the
code, and the header's own invitation to a fourth position is what makes it
worth writing down.

No mutation testing was done on `MeterTap.h`: its own harness reports 38
mutations with none surviving, and re-running somebody else's clean sweep is
worth less than the hour spent on a header nobody has ever tried to break.

### Verification

`./Tests/run.sh` green, 61 test programs. The mutation harness exits zero:
62 mutations, 57 caught, 5 expected survivors, 0 unexpected, 0 anchors stale.

---

## 2026-12-08: the drawn automation curve, which has to agree with the line on the screen

### What is being looked at

`Source/AutomationCurve.h` and `Tests/AutomationCurveTest.cpp`, which turn a
beat into a parameter value when the movement was drawn by hand rather than
generated by a modulator. Live code: `AudioEngine.cpp` reads it on the audio
thread, `PlaylistComponent.cpp` draws the same curve from the same functions,
and `ProjectIO.cpp` saves and loads the points.

Picked under CLAUDE.md's second heading, a test weaker than it looks, because
the first is exhausted: `Fx/Unit.h` is still the only JUCE free header in
`Source` without a test and still nothing in the tree includes it, which is why
four previous nights passed over it. The newest merged audio work, #106, has
had three `auditor` passes already and is recorded here as clean.

This header was chosen among the unhardened tests for three reasons. It is
636 lines of test against 300 of header, the thinnest ratio of anything not
already in an open pull request. Its comment states four properties as
requirements, no overshoot, monotonic within a segment, exact at its points,
and mirror images for equal and opposite bends, which is four falsifiable
claims and a chance that the test asserts fewer of them than the comment does.
And the failure it would produce is the one CLAUDE.md says this codebase takes
most seriously: automation that disagrees with the line drawn on the screen.

### Mutation testing: 46 tried, 34 caught by the test, 1 would not compile

`Research/automation-curve-mutations.py`, with the sanitizers and exactly the
flags `Tests/run.sh` uses. Eleven survived. Four of those are genuine no-ops
with the reasoning recorded against them in the harness, and the other seven
are gaps.

The test that was there is a strong one, and that is worth saying before the
gaps are listed. It sweeps the shape function at 20000 positions for each of
nine bends, checks that the two bend directions are inverse functions, pins the
documented thirty-second of travel at the limit, and runs a property check over
1200 randomly generated curves including stacked beats and bends past their
range. Everything it looks at, it looks at hard. The gaps are all things it
never looks at.

### The gap that matters: nothing tied the shape to the lookup

Two mutations survived that take the bend out of the curve entirely.

| mutation | what it does | caught |
|---|---|---|
| 23 the bend is never applied | every segment a straight line whatever was drawn | no |
| 24 the bend applied inverted | the bend control working the opposite way round | no |

`autoCurveShape` had fourteen mutations aimed at it and caught all fourteen.
`autoCurveValueAt` had thirteen and caught eleven. The two it missed are the
ones that sever the join between them: replace the call to `autoCurveShape`
with a plain `t` and the bend does nothing at all, negate its argument and the
bend does the opposite of what was drawn. Every property the test asserts over
a point list, exact at its points, bounded by its segment, monotonic within it,
continuous at the joins, in range, is satisfied by a straight line, so the one
thing the bend exists to do was the one thing nothing checked.

What that would have been: the header's own example is a filter that sits
closed for four bars and then opens over one. Drawn with a bend, played as a
constant climb. The producer draws the shape, the lane draws it back, and the
sweep is the wrong shape. Nothing errors.

### The gap with a memory fault behind it: a beat that is not a number

Mutation 14 removes `if (! std::isfinite (beat)) return points.front().value;`
and survived. The test never reads a curve at a non-finite beat, and that guard
is the only thing in front of a read past the end of the vector: with it gone, a
NaN beat fails every comparison, `upper_bound` returns `end()` because its
predicate is false for every point, and `hi->beat` dereferences it. Address
sanitizer catches it immediately once something asks, which is the point. Two
other mutations in the same function, 15 and 20, were caught exactly that way
and printed a heap buffer overflow.

Whether a non-finite beat is reachable today is a separate question and the
honest answer is probably not: the play head advances by
`currentBpm / 60.0 / sampleRate`, which is a NaN only if a device reports a zero
sample rate while the tempo is also zero. What makes the guard worth a test
anyway is that `AudioEngine::applyCurve` is reached with whatever the play head
holds: the range test above it, `beat < curve.start || beat >= curve.end`, is
false on both sides for a NaN, so a NaN play head does not get filtered out on
the way in. The defence is correct and nothing held it.

### Five smaller gaps

- **5** `autoBendBias` answering a NaN bend with full travel instead of a
  straight line. The test asserts only that the result is finite.
- **28** the point cap applied before the sort rather than after, so an
  over-long curve keeps four thousand points chosen by file order instead of
  the four thousand earliest beats. The cap check feeds it a list that is
  already in beat order, which cannot tell the two apart.
- **37** the clamp in `autoControlValue` removed, and **38** its NaN fallback
  pointing at the top of the travel instead of the bottom. Nothing passes that
  function anything out of range or non-finite except through the inverse.

### Four genuine no-ops, and three sentences that are not true of the code

The no-ops are recorded in the harness with the argument for each. Three of
them are insurance that cannot fire, and in two cases the comment above the
insurance states a reason that is false. Measured rather than argued, in a
scratch probe:

- **The order of the two short circuits in `autoCurveValueAt` is a no-op.** Its
  comment says it is checked before the front "so that a curve whose points all
  share one beat reads as the last of them rather than the first". Swapping them
  disagrees on **0 of 1019580 readings over 60000 randomly generated sorted
  curves**, sampled at every point's own beat, a hair either side of it, every
  segment midpoint and well outside both ends. The two tests are disjoint for
  any list whose front beat is at or before its back beat, which is every list
  normalisation produces. What actually makes a stack of points on one beat read
  as the last of them is the `>=` in the back test and `upper_bound` rather than
  `lower_bound`, and both of those are load bearing: mutation 15 loosens the
  `>=` and address sanitizer catches it, mutation 18 is `lower_bound` and does
  not compile.
- **`t` is not strictly inside (0, 1).** The comment says it is, "because beat
  is strictly between the two beats". It is not: at a middle point's own beat
  `t` is exactly 0, measured. What is true is `lo->beat <= beat < hi->beat`, so
  `t` is in [0, 1), and the clause after it, that the shape function is exact at
  both ends anyway, is what makes the behaviour right.
- **`t >= 1.0` could be `t > 1.0`.** Mutation 7 survived and is exactly a
  no-op: at `t` of one the denominator is `s * 0 + 1`, so the division returns
  one exactly for **0 of 4001 bends sampled across the whole range**. Kept as
  it is, because the guard reads as the statement of exactness that it is.
- **The cap's own arithmetic is wrong by a factor of four.** The comment calls
  4096 points "one every sixteenth for sixty four bars". One every sixteenth is
  sixteen a bar in four four, so 4096 is **256 bars**, not 64.

None of these three sentences changes what the studio does. They are recorded
because this project's log is full of the same shape: a sentence that reasons
correctly about one quantity and concludes about another, and a comment claiming
the opposite of what the code does. A reader who believed the first of them
would defend the check order and never look at the `>=` that is actually
holding the line.

### Two faults, which are the same fault in two functions

Asking the test for a non-finite beat, which is what gap 14 above needed, found
something the mutations had not: the guard answers a question nobody asked.

**One guard, two questions.** Both `autoCurveValueAt` and `autoBendBias` tested
`! std::isfinite` where they meant `std::isnan`. A NaN has no right answer, so
any defined value will do and the point is only to keep it away from the search.
An infinity is a different question, and in both cases the answer for it is
already written down and already given to every finite number approaching it.

| asked for | what every finite value up to 1e300 gives | what infinity gave |
|---|---|---|
| a beat past the end of the curve | the last point's value, because a curve holds flat outside its span | **the first point's value** |
| a bend past full travel | a bias of 1/32, full travel | **a bias of 1/2, a straight line** |

Measured, not argued: the probe that produced that table is in the commit
message and the walk out towards infinity is in the test now, because the fault
is a discontinuity rather than a wrong value and asserting at infinity alone
would not have shown which of the two was wrong.

So a curve had a discontinuity at infinity in the one function whose whole job
out there is to hold flat, and the bend control reversed direction at one value:
1e300 was the steepest shape available and infinity was the mildest.

**Neither is reachable from the studio as it stands, and that is said plainly
rather than left for a reader to assume either way.** The play head advances by
`currentBpm / 60.0 / sampleRate`, which is non-finite only if a device reports a
zero sample rate, and `normaliseAutoCurve` drops a non-finite bend before any
lookup sees it. What is worth having is not the behaviour at infinity: it is
that these are the two guards standing in front of a dereference of `end()` and
a division by a degenerate bias, and until tonight nothing held either of them.
Mutation 14, which removes the beat guard altogether, passed the whole suite
before this and is caught by address sanitizer now, printing a heap buffer
overflow.

Both are mutations 46 and 47 in the harness, as the exact code that shipped, so
neither can come back.

### What the test holds now

- **The bend reaches the curve**, in the drawn direction and by the drawn
  amount, read through the public lookup rather than through the shape
  function. The load bearing check is the header's own documented limit: a
  curve drawn from 0.1 to 0.9 with a full bend is at 0.125 half way along it, a
  thirty-second of the way. That is a closed form rather than another
  evaluation of the expression under test, which is the distinction CLAUDE.md
  draws about the wavetable's additive reference.
- **Which side of the straight line**, strictly, at 400 positions inside the
  segment for four bend amounts, on a rise and on a fall, stated as a position
  so the two directions are one claim rather than two with the inequality
  flipped. A bend that does nothing sits exactly on the line.
- **The control has a direction**: turning the bend up holds the curve back
  further, over nine amounts, which is what tells an ignored bend from an
  inverted one.
- **A bend belongs to the segment it leaves.** Three points with a bend on the
  first only: the second segment has to be straight.
- **A beat that is not a number**, over four curve shapes including a stacked
  beat and a curve with no span at all, plus the walk out to both infinities,
  plus that what comes back is finite by the time it reaches a control.
- **A NaN bend is a straight line** by value rather than merely finite, and the
  bias never reverses anywhere over the whole travel and past both ends.
- **Which four thousand points the cap keeps**: the earliest beats, checked on
  a reversed list and on an interleaved one, since the list the old check fed
  it was already in beat order and could not tell the sort order from the cap
  order.
- **What `autoControlValue` does with a reading out of range or not a number**:
  inside the travel, and at the bottom of it rather than the top.

### Verification

- `Research/automation-curve-mutations.py`: **48 mutations, 43 caught by the
  test, 1 will not compile, 4 survived.** All four survivors are genuine no-ops
  with the argument for each recorded in the harness, and one of them,
  `front checked first`, is only a no-op because the comment that claimed
  otherwise was corrected rather than the code.
- One expected survivor turned out not to be one, and it is recorded in the
  harness as a lesson rather than deleted: `front check loosened` was argued to
  be a no-op because the segment arithmetic gives a position of zero at the
  first point's own beat and the shape function is exact there. True of a curve
  whose first beat carries one point. The test caught it on random curve 4,
  where several points share the first beat and the right answer is the last of
  that stack. A no-op argued from the ordinary case is not a no-op.
- `./Tests/run.sh`: all test programs pass.

---

## 2026-12-04: the per insert monitor override, merged hours before this run

### What is being looked at

`Source/MonitorRule.h` and `Tests/MonitorRuleTest.cpp` as #104 left them this
morning, together with the engine wiring in `AudioEngine.cpp` and
`AudioEngine.h`, the save and load in `ProjectIO.cpp`, and the strip control in
`MixerComponent.h`.

Picked over a header with no test because there is no longer one worth taking:
every JUCE free header in `Source` has a test except `Fx/Unit.h`, which nothing
in the tree includes and which four nights running have passed over for that
reason. This is the alternative CLAUDE.md ranks next, an audit of recently
merged work, and #104 is the strongest instance of it available: it merged at
11:26 UTC today, it changes what the device callback adds to sixteen inserts,
it moves the delay compensation graph, and it adds per insert state to the
project file. Three of the four categories CLAUDE.md says to check an audio
change against apply to it at once, and the audit it already had was run inside
the same night that wrote it.

### Nothing shipped wrong, and that is the finding

No fault in behaviour. The table is right in every one of its 324 states, the
two predicates agree over the whole space, the engine asks the header rather
than deciding, the new state is saved, restored, reset and consistently not
undoable, and every Ardour citation the feature's argument rests on is
accurate. The gaps found are all in what the test holds, not in what the studio
does, and a strip set to never is silent and one set to always is heard exactly
as #104 says they are.

That is worth saying as plainly as a fault would be, because the last three
nights each found one and the shape of this project invites looking until
something turns up.

### What was weaker than it looked: nothing binds a word to the state it names

Four mutations survived the test as #104 merged it. Three are one family and
the fourth is next door to it.

**In all three naming functions, swapping two words passed the whole file.**
`name`, `overrideName` and `overrideShortName` were each checked for returning
three non-empty strings, for those being different from each other, for none of
them saying "off", which is the gate's word, for none of them saying "mute",
which the strip already has eight rows down, and for the four character ones
all being one width. Every one of those is a property of the words. None of
them is a property of the mapping, so the mapping was free:

| mutation | what it ships |
|---|---|
| the menu names for `automatic` and `never` swapped | a menu item reading "Never monitor this input" that defers to the project rule, and one reading "Follow the project rule" that silences the strip |
| the strip words for `automatic` and `always` swapped | a strip reading `auto` whose input is forced open, and one reading `live` that is following the rule |
| the rule names for `whileArmed` and `tapeMachine` swapped | choosing the tape machine rule sets the rule this studio always had, and the other way about |

**What it would have sounded like.** Nothing, which is the point. The behaviour
is correct in all three, the table is correct, every cell still answers the way
Steinberg and Avid and Apple describe, and the only thing that is wrong is the
word. This is the control room's shape exactly, recorded on 11-27: a control
whose only report of itself is its own word. It is sharper here than it was
there, because the header's own argument for clearing a `never` in "Reset this
strip" is that a strip left on never is silent and somebody cannot see why. The
word is the thing they would be reading when they went looking.

Bound now. The menu sentences are held to the one word a reader tells them
apart by rather than to the whole sentence, since rewording a sentence is a
legitimate thing to do: "tape" has to be in the tape machine rule's name and in
neither of the others, `always` has to say always, `never` has to say never,
and `automatic` has to name the project rule it defers to, which the header
says is the one decision it made in those three strings. The four character
strip words are pinned by name, which is what this file already does to the
stored numbers two functions up and for the same reason: what is left to
protect is a mapping, and writing a mapping down is the cheapest honest way to
hold one.

**And the rule's own fallback was half checked.** The header states the
asymmetry between the two fallbacks in so many words: an unrecognised override
behaves as `automatic`, because that is the answer that changes nothing and
taking a player's input away over an integer nobody recognises would be the
guard defeating the feature it guards, while an unrecognised rule "cannot be
resolved into anything, so silence is the safe answer".
`aBadCastFallsThroughToAutomatic` enumerated the override half over 540 states.
Nothing touched the rule half, and changing its `return false` to `return true`
passed the entire file. Both halves are asserted now, and the implication is
swept over bad rule casts as well as bad override ones.

### Two of my own first three survivors were harness faults, not gaps

Recorded because the pair of them is an argument about how to read a mutation
run, and because this project has been misled by a weak harness before.

- a mutation meant to read the override after the arm added
  `&& overrideChoice != Override::always` to the idle guard. The override
  switch returns above that line, so under `always` the guard is never reached
  and the clause is dead code. Rewritten as the real reordering, it is caught
  by the Apple sentence check in one state.
- a mutation meant to open the input for an unrecognised rule edited the
  comment above the `return false` instead of the line. It changed nothing.

A mutation that cannot be reached reads exactly like a gap in the test. Both of
these would have been written up as findings by a run that trusted its own
survivors, and one of them would have been written up as a gap in a test that
was about to be given a check it did not need.

### The citations, read as bytes rather than trusted: 13 of 13

The 12-03 entry's finding was that a wrong reading of Ardour was what made a
false figure look checked, so #104's own Ardour citations were read from a
sparse clone at the commit it names, `b38ef9be`, rather than taken on trust.
They are accurate, including the three that carry an argument rather than a
fact.

| claim | checked |
|---|---|
| `MonitorChoice` is two bits, `MonitorAuto = 0` through `MonitorCue = 0x3` | `types.h:524-529`, exact |
| `MonitorCue` is the OR of the other two | `types.h:537`, `MonitoringCue = 0x6 = 0x2 \| 0x4` |
| the explicit per route request returns before the session choice, the transport, `auto_input` or the arm | `route.cc:6629` is the branch, `:6641` the return, `:6649` the session switch, `:6667-6671` the four reads. Every number exact |
| `MonitoringSilence` is unreachable from the per route control | the explicit block is entered only when `m != MonitorAuto`, so at least one bit is set and ORed in |
| the rolling and not recording row is decided by `session_rec` | `route.cc:6715` is `if (! session_rec)`, exact |
| the pre-roll window monitors the input | the condition is at `:6728` and the citation says `:6727`, which is the line above it. The only number off anywhere, and the header's own policy is that the function and the commit are the durable half of a citation |
| the explicit path skips `get_input_monitoring_state`, so explicit Input gives software monitoring where the automatic path gives silence | `audio_track.cc:191-203`, exact, and the else branch returns `MonitoringSilence` under `RecLayered` |
| `RecordMode` is read by the monitoring decision rather than decided by it | `audio_track.cc:197`, exact |
| `auto_input` ships true | `session_configuration_vars.inc.h:38`, exact |
| a session wide `MonitorChoice` of the same type exists | `:44`, `session_monitoring`, default `MonitorAuto` |
| `MonitorAuto` is the shipped default twice, and `parameter_descriptor.cc:214` is a range bound and not a third | `monitor_control.cc:33` member init and `:59-61` the `set_state` fallback, both exact. `:214` is `lower = MonitorAuto` |
| Ardour declares the axis itself as three points, Auto, Input, Disk | `parameter_descriptor.cc:211-220`, exact, three scale points |
| its loader reads the number because the bitfield name serialiser collapses every nonzero value | `route.cc:3394-3400`, with that comment, and `enums.cc:366-370` is `REGISTER_BITS (_MonitorChoice)` |
| two latching buttons that each toggle one bit | `route_ui.cc` `monitor_release`, the and/or on one bit at `:939-943` |
| the declick is a one pole whose time constant is 5 ms, which is not a full travel | `disk_reader.cc:1679-1684` is `_a = 800 / sample_rate`, and `apply_gain` holds the gain across `max_nproc = 4` samples and advances it once per group, so the constant is `4 / 800`. 63 per cent at 5 ms, and 23 ms to be 40 dB down, which is the figure Ardour's own comment names |
| the disk side is applied by construction: gain zeroed, read into a scratch buffer, mixed back only for the both state | `disk_reader.cc:330`, `:435`, `:502`, all exact |

### The seam that looked like a gap and is not one

Written down because it is the first thing a reader of this feature notices and
the argument against it takes a minute to reconstruct.

The two predicates are called from two files with **two different readings of
`hasInput`**. `mixMonitorInput` passes `pick.valid`, the assignment resolved
against the open device. `updateLatency` passes `assignment.assigned`, which is
weaker. The test enumerates the implication with one shared value for both, so
the property it proves is not literally the property the engine needs.

It is sufficient anyway, and the reason is that the implication only has
content where the audio path says yes. There, `valid` is true, so `assigned` is
true, because `mixMonitorInput` resolves through a ternary that hands back a
default `Resolved` for an unassigned choice and `InputSource::resolve` is
reached for nothing else. So the graph was evaluated at `hasInput = true`, which
is the row the test already enumerates. No monotonicity argument is needed and
no extra dimension would add anything. A check for it was written and thrown
away rather than committed as insurance against nothing.

What the engine's side of it rests on is the ternary at `AudioEngine.cpp:3311`,
and that is not testable here. It is the one line in this feature where a
plausible edit, resolving unconditionally, would break the implication without
the test noticing, and it is worth a reader's attention for that reason alone.

### The rest of CLAUDE.md's list, checked by reading

- **Export matches playback.** `mixMonitorInput` has no second copy and is not
  reached from `renderOffline`. `updateLatency` keeps
  `! exportingFullyCompensated` in front of the new predicate, so a bounce is
  fully compensated whatever any override says.
- **`updateLatency` is called,** under the graph lock, by
  `setInsertMonitorOverride`, which is the only writer of the array. It stores
  before taking the lock, which is `setMonitorMode`'s own pattern two functions
  up rather than something new.
- **New state has its four things.** Saved at the `INSERT` element, restored
  through the setter rather than into the atomic, reset in
  `ProjectIO::resetEngine`, and not undoable because no mixer state is.
  `resetEngine` runs at `ProjectIO.cpp:963` and the insert loop at `:1084`, so
  every strip is back on `automatic` before any attribute is read: a file with
  fewer than sixteen `INSERT` elements cannot leak the last project's
  overrides.
- **Insert 0 is refused** by the setter at `index <= 0`, the way
  `setInsertInput`, `setInsertTrimDb` and `setInsertPolarity` all are, and the
  strip never builds the control for it: the whole block that adds it, lays it
  out and refreshes it is inside `if (index > 0)`.
- **The menu ids do not collide.** 1 to 4, 10 to 12, 20 to 21, 30 to 36 for
  seven pan laws, 40, 50 to 52 for three rules, 60 to 62 for three overrides.
- **The local figures are real.** The strip is 66 pixels wide, the row is 16,
  the ramp is `GainRamp::levelSeconds` at 0.005, and `Prefs::monitorMode`
  carries three choices, which is what `Choice` has.

### Mutation testing: 36 breakages, 36 caught

`Research/monitor-override-mutations.py`, committed, which is the other half of
tonight's result: #104 reported 62 mutations and 60 caught and nothing in the
repository reproduced it. Every other night that published a score left its
harness behind. This is an independent set with its own number rather than a
transcription of a list nobody kept.

Every broken copy compiled with `Tests/run.sh`'s own flags, sanitizers and
`-D_GLIBCXX_ASSERTIONS` included.

| # | mutation | result |
|---|---|---|
| 0 | the override is read after the gate | caught |
| 1 | the override is read after the arm | caught |
| 2 | `hasInput` is tested after the override | caught |
| 3 | `hasInput` is dropped from the graph | caught |
| 4 | `always` and `never` swapped in the callback | caught |
| 5 | `always` and `never` swapped in the graph | caught |
| 6 | `never` defers instead of deciding | caught |
| 7 | `always` defers instead of deciding | caught |
| 8 | the override is not read by the callback at all | caught |
| 9 | the override is not read by the graph at all | caught |
| 10 | an unrecognised override is silence in the callback | caught |
| 11 | an unrecognised override is silence in the graph only | caught |
| 12 | the graph exempts anything with an input | caught |
| 13 | the graph reads the gate as `always` only | caught |
| 14 | the graph ignores the gate | caught |
| 15 | the idle guard tests the wrong state | caught |
| 16 | the idle guard is gone | caught |
| 17 | being recorded means not idle | caught |
| 18 | the tape machine rule takes both terms | caught |
| 19 | the tape machine rule reads the transport the wrong way round | caught |
| 20 | `whileRecording` collapses onto `whileArmed` | caught |
| 21 | `whileArmed` collapses onto `whileRecording` | caught |
| 22 | an unrecognised rule opens the input | **survived**, now caught |
| 23 | `always` and `never` swap their stored numbers | caught |
| 24 | an unreadable stored override becomes `never` | caught |
| 25 | a stored zero loads as `always` | caught |
| 26 | menu order is off by one | caught |
| 27 | a bad cast stores as `always` | caught |
| 28 | the default override forces every strip on | caught |
| 29 | an unfilled `Insert` forces itself on | caught |
| 30 | `numOverrides` says two | caught |
| 31 | the menu names for `automatic` and `never` swapped | **survived**, now caught |
| 32 | the strip word for `never` is "off" | caught |
| 33 | the rule names for `whileArmed` and `tapeMachine` swapped | **survived**, now caught |
| 34 | the strip words for `automatic` and `always` swapped | **survived**, now caught |
| 35 | the strip words are no longer one width | caught |

No no-ops. Every one of the four survivors was a gap, which is unusual here and
is explained by where they all sit: the three naming functions and the one
fallback nobody enumerated are the parts of this header that are not the table,
and the table is what #104's own pass was aimed at.

### What is now proven that was not

- each of the three monitoring rules is named after itself: "tape" appears in
  the tape machine rule's name and in neither of the others, and the arm
  appears in the one that follows the arm and not in the one that follows the
  recorder
- each of the three overrides is named after itself, in the menu by the word
  that identifies it and on the strip by all four characters of it
- an unrecognised rule is silence, in every state where the rule is the thing
  deciding, over six out of range casts
- the implication the compensation graph rests on survives an unrecognised
  rule as well as an unrecognised override
- the two fallbacks the header contrasts cannot become one answer without a
  failure beside the sentence that contrasts them
- and the whole of it against 36 deliberate breakages, in a harness that is in
  the repository and runs

## 2026-12-03: the input stage at the head of every strip, merged the same day

### What is being looked at

`Source/StripInput.h` (425 lines) and `Tests/StripInputTest.cpp` (1681), which
landed in #102 earlier today, together with the engine wiring in
`AudioEngine.cpp` and `AudioEngine.h` and the save and load in `ProjectIO.cpp`.

Picked over the one remaining JUCE free header with no test, `Fx/Unit.h`, for
the fourth night running and for the same reason: nothing in the tree includes
it, `Fx/Plugin.h` still does not exist, and the three observations an earlier
night recorded about it are still the whole of what can be said about it.
Nothing in it can be heard.

This can. It is a signal path change at the head of all sixteen strips, it is
new state in the project file, and it was a day old. Every category CLAUDE.md
says to check an audio change against applies to it at once.

### What was wrong: a published figure that is a travel and not a time

**`StripInput.h` said "a full flip is 10 ms" with no qualifier.**
`AudioEngine.cpp` said a bounce with a trim set "would fade up to it over the
first 5 ms". `RELEASE_NOTES.md` told the owner the crossover "is ten
milliseconds". All three are true at one setting of the trim and nowhere else.

Two decisions multiply, and neither comment noticed that they do.

The polarity is **folded into the trim's gain as its sign**, which the header
argues for and which is a real decision with three reasons given for it. So a
flip travels twice the trim's gain rather than twice unity. And the ramp is
`GainRamp::Ramp`, a **slew limiter**, not a one pole: `value` moves by a fixed
`step` per sample and clamps on arrival, so the time it takes is the distance
over the step. `GainRamp.h` is explicit about that property on its own account,
"a move from the fader's +10 dB ceiling down to silence takes 3.16 times as long
because it is 3.16 times as far".

A flip therefore takes `2 * trimGain(db) * rampSeconds`. Across the trim's own
range of plus and minus 20 dB that is a factor of ten in each direction.
Measured at all four rates the studio opens at:

| trim | gain | flip at 48 kHz |
|---|---|---|
| -20 dB | 0.1 | 1.02 ms |
| -6 dB | 0.501 | 5.02 ms |
| 0 dB (the detent) | 1.0 | 10.02 ms |
| +6 dB | 1.995 | 19.96 ms |
| +20 dB | 10.0 | 100.02 ms |

**What it would have sounded like.** Flip the polarity on a quiet direct
injection trimmed up to +20 dB with the transport rolling, which is the
workflow the release notes describe, and that strip ducks out and back over a
tenth of a second instead of a hundredth. It never clicks and the blend comes
good at the end of it, so it reads as a button that responds slowly rather than
as a fault, which is why nobody would report it. At the other end of the range
a flip is 1 ms.

### The Ardour corroboration was the load bearing mistake

The sentence that made the figure look checked was: "it is the same order as
the 1.28 ms Ardour's one pole spends there, which is the only corroboration
available for it."

Read from a sparse clone of Ardour rather than from the earlier citation:

- `polarity_processor.cc:70-73` ramps `_current_gain[chn]` toward
  `_control->inverted (chn) ? -1.f : 1.f`. **Plus or minus one only, never
  scaled by the trim**, which is a separate `Amp` entirely.
- `amp.cc:277-283` is `lpf += a * (target - lpf)`, a one pole. **Its time to
  arrive does not depend on how far it has to go.**

So a flip in Ardour is the same duration at every trim for two independent
reasons. This header took **the fold from Ardour's sends**
(`delivery.cc:723-725`, `desired_gain *= -1`, which is a real citation and
checks out) and **the timing from Ardour's routes**, and Ardour never has both
at once. The 1.28 ms figure is comparable to the 1 ms this stage spends near
zero, which is the trim independent number, and to nothing else in it.

The header also said Ardour "keeps a separate processor for a route's polarity
only because its strip is a list of processors". Being separate is what holds
its flip to a travel of two whatever its trim is doing. That its strip is a
list of processors is how it is able to, not why it bothers.

### Why the code is left alone and the claims corrected

The half of the published claim that decides between a dip and a click does not
scale, and that is the whole reason this is a comment fix rather than a code
fix:

- **The worst move from one sample to the next is the step times the sample**,
  so it is the same at every trim. A flip at +20 dB is ten times as long and
  moves no faster. Measured 0.00454 at 44.1 kHz against a step of 0.00454, at
  every trim in the range.
- **The time the gain spends within a tenth of full scale** is two tenths of a
  unit of travel wherever it starts from, so it is about 1 ms at every trim in
  range. At the bottom of the range the whole flip is inside it, which is the
  same number arrived at from the other side.

Making the duration trim independent would mean a separate sign ramp
multiplied into the trim's, which is what Ardour has. That costs the three
things the fold is argued for, one of which is that a flip and a trim moving at
the same moment cannot dip further than either alone, and it is a behaviour
change to a day old feature rather than a hardening one. It is recorded here as
available to a later night, and `StripInputTest` now pins the ratios so that
such a night has to come and change a number rather than quietly make the old
claim true again.

### Mutation testing: 26 breakages, 25 caught, 1 provable no-op

Every broken copy compiled with `Tests/run.sh`'s own flags, sanitizers and
`-D_GLIBCXX_ASSERTIONS` included.

| # | mutation | result |
|---|---|---|
| m1 | the trim range becomes 24 dB | caught |
| m2 | the NaN guard on the trim is removed | caught |
| m3 | the trim is clamped at the top only | caught |
| m4 | the decibel convention becomes the power one | caught |
| m5 | the exact unity early return is removed | **survived**, provable no-op |
| m6 | unity is returned for every negative trim | caught |
| m7 | the polarity bit order becomes Ardour's | caught |
| m8 | the sign arrives through a decibel conversion, -0.999999 | caught |
| m9 | `none()` always says nothing is inverted | caught |
| m10 | a stored character that is not a one reads as inverted | caught |
| m11 | a stored string shorter than the strip is read off the end | caught, by ASAN |
| m12 | the stored form is written channel 1 first | caught |
| m13 | the polarity is dropped from the target | caught |
| m14 | the trim is dropped from the target | caught |
| m15 | unity is tested with an epsilon instead of exactly | caught |
| m16 | the ramps are seeded at silence | caught |
| m17 | only channel 0 is latched | caught |
| m18 | the ramp span is doubled | caught |
| m19 | the gain is read before it is advanced | caught |
| m20 | the skip stops asking whether the ramps have arrived | caught |
| m21 | the skip stops asking whether the controls are at unity | caught |
| m22 | the step is scaled so a flip takes the same time at every trim | caught |
| m23 | both channels read ramp 0 | caught |
| m24 | `applyBlock` walks one past the block | caught, by ASAN |
| m25 | a NaN trim comes back as the top of the range | caught |
| m26 | the step forgets the sample rate | caught |

**The no-op, m5.** Removing the `clamped == 0.0` early return leaves
`std::pow (10.0, 0.0)`, and the C standard requires `pow (x, +-0)` to be
exactly 1 for every `x`, NaN included. So no check can separate the two on a
conforming library, and the test's existing assertion that 0 dB is exactly 1.0
passes either way. The header already says the early return is there to put the
guarantee where a reader can see it rather than to make it true, which is the
honest version, and it is kept as insurance against a library that breaks the
standard. Not bent until it failed.

**The test was not weaker than it looked, and that is worth recording as
clearly as a gap would be.** 25 of 26, with the one survivor provable, is the
strongest first pass any night here has measured. In particular m22, the
mutation that makes a flip take the same time at every trim, is caught by the
test **as it was before tonight**, by the generated gestures' slew rate bound,
which notices a gain moving faster than the step allows. The gap was not in the
test's strength.

**It was in what the test measured versus what the header published.**
`checkFlipDurationIsATime` measures the flip at the detent and says so in its
own comment: "a travel of two gain units". It is correct and honestly scoped.
The header took its answer and published it for every setting. That is the
shape CLAUDE.md already records for the spectrum analyser, whose published
figures were measured in the one configuration of the whole matrix where they
held, and three of them were wrong. Here it is one figure and one of it was
wrong.

### What is now proven that was not

- a flip takes `2 * trimGain * rampSeconds` at seven trims across the range and
  at 44.1, 48, 96 and 192 kHz, to within two samples
- the three figures the header now publishes, 1 ms, 10 ms and 100 ms, come out
  of a measurement in the suite rather than out of a comment
- the ratios between them are 9.981 and 9.816 against a gain ratio of ten,
  asserted, so no trim independent stage can pass without the number being
  changed deliberately
- the worst sample to sample move is the step alone at every trim, scaled by
  the gain's own ulp rather than by the signal's, which is the correction
  check 5 carries and which has to be scaled by the gain and not by the signal
  to hold at +20 dB
- the time within a tenth of full scale is 1 ms at every trim in range

### The wiring around it, which an auditor read separately and found sound

Checked against CLAUDE.md's list, by reading rather than by taking the pull
request's word for it. Recorded so the next night does not repeat it.

- **Export matches playback.** The stage is inside `processInsert`, which has
  exactly four call sites, two in the device callback and two in
  `renderOffline` (`AudioEngine.cpp:2162`, `:2179`, `:4095`, `:4107`). There is
  no second copy of it. The pre fader send tap (`:3066`) and the meter
  (`:3178`) are both downstream of it, and `mixMonitorInput` (`:2150`) runs
  before the insert loop, so monitoring carries it, which is what makes the
  control usable while playing.
- **Both recorders are upstream of it**, as the header claims: the input
  recorders read `inputChannelData` (`:1946`) and the instrument recorder reads
  a channel's own output (`:2136`). A take on disk carries neither control.
- **Insert 0 agrees in all three places.** The engine guards with `index >= 1`
  and the five accessors guard `index <= 0`; `MixerComponent` constructs the
  three components on strip 0 but never configures, adds or lays them out; and
  `ProjectIO` both saves and loads inside `if (i > 0)`. So there is no control
  that does nothing and no file value the engine ignores.
- **New state has all four.** Saved (`ProjectIO.cpp:646`, `:656`), restored
  (`:1093-1099`), reset (`resetEngine`, `:453-454`, reached from both paths
  that start a project), and correctly **not** undoable: `Project::capture`
  holds no mixer state at all, and the trim and polarity call `edited()` the
  way the fader and pan do. The format version is bumped to 12 and a newer file
  is refused.
- **`slot.inputRamps` is not reset on a load, and that is not a fault.** The
  ramps are audio thread state. Worst case is a strip whose ramps are settled
  at 10.0 when a project with no trim opens, which slews back over 45 ms, and
  it is silent because `clearSession` stops and rewinds the transport before
  `resetEngine` and `processInsert` runs on every callback whether or not the
  transport rolls. `stripRamps` is not reset either, so the behaviour matches
  the fader and the pan. Chased, so nobody chases it again.
- **The audio thread is clean.** `insertInputStage` reads two atomics and
  returns a 16 byte trivially copyable aggregate. No allocation, no lock, no
  logging; `toStored`, the one thing in the header that allocates, is reached
  only from the save. The read modify write in `setInsertPolarity` is safe
  because every writer is the message thread and the audio thread reads the
  mask in one load, so it cannot see a strip half flipped.
- **`updateLatency` is not owed a call.** `LatencyGraph::Insert` has three
  fields and neither a sign nor a scalar can contribute to any of them, and
  nothing in the stage holds a sample of history or changes a channel count.
  The header's framing, that the claim is kept true by declaring nothing rather
  than by a check, is the honest one and matches the code.
- **A sample rate or block size change latches the ramps** rather than
  re-timing them under a new step (`:1630`), and `stepPerSample (0.0)` is
  guarded inside `GainRamp::stepPerSample`.

### Two things recorded rather than fixed

**Every send arriving at a strip passes through that strip's trim and
polarity.** `routeSends` adds into `insertSlots[to].buffer` and the rule that a
send may only feed a higher numbered insert means every send into a strip has
landed before `processInsert` runs for it. So a reverb bus with a +12 dB trim
boosts everything sent to it, and a polarity invert on a bus inverts its
returns too. The header's "WHERE THE STAGE SITS" section enumerates what the
stage is ahead of and sends arriving are the one item in the path it never
mentions. Not fixable by moving the line: this engine has no separate return
point, sends and sources share one buffer. Worth knowing before anybody puts a
trim on a bus.

**`Research/BACKLOG.md:382` lists a departure from the sources that is not
one.** "The flip is given its own time rather than the level time." It is given
exactly the level time: `rampSeconds = GainRamp::levelSeconds`, and the header
says so. It is its own *constant* so a later night can change it, which is not
its own *time*. It sits in a numbered list of five departures, so it inflates
the count.

---

## 2026-12-02: the device side of the loopback measurement, which nothing tested

### What was looked at

`Source/LatencyCalibration.h`, 265 lines with no test at all, plus the part of
`Source/AudioSettingsPanel.h` that drives it. Picked because PR #78's own audit
said where the risk was and then left it there: "both serious ones were in the
JUCE side, which is the part nothing tests". That is this file.

What it publishes is a round trip in samples, which `RecordAlign.h` turns into
the place every recorded take is written down. Nothing here errors when it is
wrong. Every take just sits a few milliseconds from where it was played, which
is the fault CLAUDE.md says this calculation is least able to announce. The
other half of the file is the output clear, where the failure is stale scratch
memory summed into somebody's mix at full scale out of a speaker the probe is
not even using.

`LatencyProbe.h`, the arithmetic underneath, was not re-audited: PR #78 gave it
59 mutations and two auditor runs.

### The fault, and what it would have done

**A reading survived the device it was measured on.** `start` clears the
published word; `audioDeviceAboutToStart` did not. A device closing and
reopening is how a sample rate or a buffer size change arrives, and it empties
the demodulator and restarts the clock, so for up to an eighth of a second
afterwards `elapsedSeconds` read zero, which is the panel's "this has only just
begun" gate, while `latest` still returned a fully settled `ok` with a number
in it, measured through the device as it was configured before. A number
somebody can write down and apply.

Held closed in practice by the panel, which compares a device signature before
it keeps a reading and again when the button is pressed, so no live path to a
wrong applied figure was found. It is recorded as a fault rather than a nit
because the class's own contract says `latest` returns "the last complete
reading, or a reading saying nothing came back if there has not been one yet",
and after a restart there has not been one. The reading goes with the
demodulator now, and the test asserts the clock and the reading agree about
whether a measurement has restarted.

### Three more, two of them comments that said the opposite of the code

**The resolve interval claimed a guarantee the expression did not have.** The
comment said "Never zero, because a device can report no rate at all", above
`rate > 0.0 ? (int) (rate / 8.0) : 1 << 20`, which truncates to zero for any
rate under 8 Hz. The same sentence said a zero interval "would resolve every
sample", where it would resolve every block, the test being outside the sample
loop. That distinction is the consequence: `read()` takes and clears the input
peak, so resolving every block leaves the clipping guard deciding from one
block of audio instead of an eighth of a second, which is the fault
`LatencyProbe.h` spends a paragraph warning about. The bound is `rate >= 8.0`
now, which makes the guarantee true, and there is a check that an absurd rate
takes the fallback rather than resolving on every block.

**The elapsed clock said nothing was decided from it.** The panel decides which
of two messages to show from it, twice. It is still approximate on purpose and
the comment now says why that is still fine: what it decides is a message after
a second, and a block of error cannot change that answer.

**The apply button was lit in the one case where pressing it did nothing at
all.** `measurementText` deliberately withholds "Press Use this measurement"
when the trim is under 0.01 ms, and says "which agrees with the measurement.
There is nothing to correct." The button's enabled state did not carry that
condition, so a driver that reports its latency honestly lit a button over a
message saying there was nothing to apply. Pressing it applies the correction
through the slider, and `juce::Slider::setValue` does not notify a value that
has not moved, so nothing happened: no text, no outcome, no response of any
kind. `applyMeasurement`'s own comment calls that "the one failure a person
cannot report usefully". The threshold is one named constant now, used by both
the text and the button, because deciding the same thing from two separate
rules is how they came apart.

**And one thing the header did not say it does not handle.** `AudioEngine`
registers its callback when it starts and removes it only when it is destroyed,
so this is always a later callback, and a later callback's buffer is summed into
the device output after the engine's has already applied the master fader and
the control room. Nothing in the studio can turn the probe down. The header
quotes Ardour's advice to turn the monitoring volume down and then passed on
only the first half of it, which this design needs more than Ardour does rather
than less, because it silences nothing.

### The test

`Tests/LatencyCalibrationTest.cpp`, with the device surface stubbed and
deliberately stricter than JUCE: the stub knows how long each buffer really is,
and `FloatVectorOperations::clear` is a zeromem with no check of its own, so a
negative length is reported rather than reproduced as a memset of eighteen
exabytes. The manager stub behaves as the real one at 9.0.3 does, which matters:
a callback already in the list is not added twice and does not get
`audioDeviceAboutToStart`, and getting that wrong would have made every check a
fiction.

Properties, not arithmetic:

- A cable of a known delay measures that delay, over eight configurations from
  44.1 to 192 kHz, worst error 0.0000 samples. Never channel 0 on either side,
  with the other channels silent, so reading or writing channel 0 or swapping
  the two indices measures nothing and fails rather than passing on a
  measurement of the wrong socket.
- A cable on channels it was not asked about measures nothing, three ways.
- Every output channel comes back silent and none comes back untouched, over 1,
  2, 4 and 8 channels, the probe at each end and the middle, blocks of 1 to 512.
- A block of zero or less writes nothing and counts no time.
- The pairing a name is offered against is the index the callback finds it at,
  over 2000 random layouts of up to 16 channels, both directions chosen
  independently, with bits set past the name array ignored.
- The clock counts samples at the device's rate, exact to a part in a billion.
- The reading is published about eight times a second at six rates, and on the
  interval rather than a block after it.
- A restart drops the reading; a retake drops the delay and the level both.

### Mutation testing: 43 tried, 41 caught, 2 survivors

`python3 Research/latency-calibration-mutations.py`, each mutation applied to a
copy of the whole of `Source` and compiled with the sanitizers and exactly
`Tests/run.sh`'s flags.

**The first pass was 35 of 43, and the eight survivors were worth more than the
score.** Four were real gaps:

- **Both channel index bounds could be loosened.** Every out of range index the
  test tried was well past the end, 5 and 9 against a device with two channels,
  and `<=` in place of `<` admits exactly one index: the channel count itself.
  The same shape CLAUDE.md records for the clip resampler, where every step the
  tap count was asserted at was a whole number ratio. The count itself is now a
  case on each side, and the out of bounds read is what the sanitizers catch.
- **The clock was only asserted to be moving, never to be right.** Counting
  blocks rather than samples runs it a few hundred times slow, which leaves the
  panel on "listening for the signal coming back" instead of telling somebody
  to check the cable, which is the only actionable message of the two.
- **The publish boundary.** A `>` in place of a `>=` shows only at a block size
  that divides the interval exactly, and nothing tested one, so the cadence
  check's tolerance swallowed it.
- **A retake that does not empty the probe.** The demodulated answer
  reconverges in about five milliseconds, twenty five times faster than the
  first publish, so the delay cannot see it at all. The input peak can: it is
  taken and cleared by each read, so the first reading of a new cable carried
  the previous cable's loudness, which is what the panel decides "too hot" and
  "hearing something that is not the tone" from. The retake now moves the cable
  to another pair of sockets and turns it down a long way.

**One mutation was testing nothing.** It claimed to set `running` before the
device is checked and inserted it after the check instead, so the flag was set
twice in the same path and the mutation was a no-op with a misleading name. A
survivor list is only worth what its mutations are worth. Placed properly, it
is caught.

### The two survivors, and both are genuine no-ops

- **`numSamples <= 0` relaxed to `numSamples < 0`.** The two differ only at
  exactly zero, where nothing is read, written or counted either way: the clear
  is a no-op, `Probe::process` refuses a zero length block itself, and the
  counters advance by nothing, so a zero length block cannot even trigger a
  publish. The guard exists for the negative case and the negative case is
  still refused: relaxing it to `== 0` is caught.
- **The published word cleared in `start` as well as in
  `audioDeviceAboutToStart`.** Redundant on every reachable path, because
  `start` reaches `addAudioCallback` only after confirming a device is open,
  which is exactly the condition under which the real manager delivers
  `audioDeviceAboutToStart`. A no-op created by this night's own fix. The line
  stays, with a comment saying it is deliberately redundant, because `start` is
  the documented entry point and should not depend on a JUCE callback firing to
  honour its own contract, and because the next reader would otherwise tidy it
  away.

### Checked and found sound, so nobody spends another night on it

Verified against a real sparse clone of JUCE 9.0.3 rather than from memory:

- **The output clear is sufficient as written and in the right order.** The
  first callback gets the real buffer and every later one gets `tempBuffer`,
  sized `setSize (..., false, false, true)`, and the manager's summing loop
  reads every channel below `numOutputChannels` for every sample
  unconditionally. So all of them must be written, which is what the loop does.
  The null test is dead in the only position this class can occupy, and is
  correct insurance for the first callback case, where JUCE does promise nulls.
- **The pairing claim is true of every desktop backend at 9.0.3.** ALSA, ASIO,
  WASAPI, CoreAudio and DirectSound all hand the callback the active channels
  compacted, ascending, with no gaps, and size the array to the set bit count.
  JACK skips a channel whose port buffer comes back null, which would shift the
  compaction by one, and nothing here could detect that.
- **The lifecycle.** No double registration, nothing left registered after
  destruction, no reading published across a channel change, and the plain
  writes to the two indices are ordered by the same lock the callback chain is
  invoked under. `MainComponent` closes the preferences window before the
  engine that owns the manager, so `stop` never touches a dead manager.
- **`sinceResolve` cannot overflow** and `resolveInterval` cannot be read unset.
- **The audio thread rules.** No allocation, no lock, no logging on the callback
  path. The callback is invoked with the manager's own lock held, which is
  JUCE's doing and not avoidable here, so the header's "no lock goes anywhere
  near the audio thread" is a claim about this file rather than about the
  thread.

### Left for another night, with the reasoning rather than the intention

- **A single `tooHot` is published into a slot that is then overwritten.**
  `read()` consumes the input peak, so one loud transient appears in exactly
  one published word, and the words after it come back `unreliable` while the
  residual recovers, which the panel reports as "something else is in the loop"
  rather than "turn the input gain down". The publish period is 125 ms plus up
  to one block against a 100 ms timer, so one late tick drops the only word
  that carried it. Plugging a jack in while the probe runs is the ordinary way
  to meet this. The fix belongs in the published word, as a sticky bit or a
  resolve counter the panel can see it has skipped, which changes the packed
  format and the panel together: a feature-sized change, not a hardening one.
- **`lookForSomethingFaster` stops the measurement 60 ms before the work it is
  protecting against**, leaving the measure button live in between. The honest
  form is to move `stopMeasurement()` inside the deferred lambda.
- **The `-4` guard's justification is circular.** The comment attributes it to
  "the probe's own test", whose own comment asserts the same thing with no
  measurement and no backend cited; none of the five desktop backends at 9.0.3
  can produce a negative count. The guard and its ordering are right and should
  stay. The comment should say defensive rather than name a source that is only
  another assertion.

## 2026-11-28: the send tap, the cut it meets twice, and the button that said the opposite

### What is being looked at

`Source/SendTap.h`, `Tests/SendTapTest.cpp`, the pre fader figure in
`Source/SoloGraph.h`, the tap's own control in `Source/MixerComponent.h`, and
the two call sites in `Source/AudioEngine.cpp` that act on all of it. The tap
point landed on 2026-11-24 in #90 and has no entry here, so nothing has
audited it since it merged. No open pull request touches any of those files.

Why it is worth a night. A send tap is a choice between two buffers that both
hold the right strip at a plausible level, so every way of getting it wrong is
silent: there is no click, nothing on a meter, and no error. The feature's own
header says so at `sourceIsPreFader`, calling an inverted answer there "the
quietest possible breakage of this whole feature". And the one number that
differs between the two taps is the solo cut, which a send meets twice on its
way to the master, so it is the figure most able to be plausible and wrong.

### What is being audited for

Three things, in order. Whether the cut arithmetic is right at both taps.
Whether the claims made about it in comments are reproduced by anything in the
tree. And whether `Tests/SendTapTest.cpp`, which is a strong test of the
header, can see any of the ways the engine's call sites could act on the
header wrongly.

### What was found: the button described the opposite of the setting it names

`MixerComponent.h`'s tooltip for the tap button, in the branch that runs when
`muteAffectsPreFaderSends` is **on**, which is the shipped default:

> A mute silences either kind, and so does soloing something else, except that
> a partial solo cut set in Preferences reaches a post fader send twice and a
> pre fader one once: that is the project setting on a strip's own menu, and it
> is on.

"Once" is what the setting being **off** buys. With it on,
`SoloGraph::preFaderSendGainFor` hands the pre fader point the insert's own
gain, `SendTap::levelTarget` folds that cut into the send at the source, and
the destination insert applies its own cut again: both taps arrive at the
square. The sentence had been written from the difference between the two taps
and then attached to the setting that removes the difference.

Measured at the master through the mixer's forward pass, at a solo cut of 0.25
and a send level of 0.5 into a bus that is cut as well:

| | wet path at the master | the cut, met |
|---|---|---|
| post fader, either setting | 0.0312 | twice |
| pre fader, setting **on** | 0.0312 | twice |
| pre fader, setting **off** | 0.1250 | once, at the bus |

And into a bus the solo is keeping audible, which is the cue path the setting
exists for, the setting off meets no cut at all: the silenced strip arrives
through its own reverb at 0.5, the send level it was put at, against 0.125
with the setting on.

Why it is a fault and not a wording complaint. The setting is not on the tap
button: it is on the strip's context menu, and the tooltip is where somebody
finds out what it does. Its stated purpose is a cue path that keeps its level
under a solo. A person who wants one reads this tooltip, concludes the studio
already behaves that way, and leaves the setting alone. At a -12 dB cut into a
bus that is cut too, the wet path they were promised 12 dB down sits 24 dB
down, and the control that would have fixed it is the one the sentence told
them was already doing it.

**This is the second time this one tooltip has been wrong about this one
setting**, and the comment above it records the first: an earlier version said
a pre fader send is taken before the fader, the pan "and the mute", which is
Ardour's default and not this studio's. That comment ends "A control whose own
tooltip describes a configuration it is not in is worse than one with no
tooltip", and the next version of it then described the other configuration.

### And the third version, which this night wrote and an audit caught

The first fix for the above counted. It said a partial cut reaches either kind
twice, here and again at the bus, so a wet path arrives at the square of the
cut. **A count is not a property of the tap**, and that sentence is true only
where the destination bus is cut as well.

The case it gets wrong is the ordinary one. A bus the solo is keeping audible
sits at unity, so there is no second cut to meet: with the setting on a send
into it meets the cut once, and with the setting off, not at all. That is the
case `carriesStripCut` itself cites as the reason a post fader send must carry
the cut at all, a guitar silenced by a vocal solo still feeding the reverb the
vocal made audible.

Three things about it worth more than the fix.

**The counterexample was already in the tree, printed, by the test written to
catch the previous version.** `testBothTapsAgreeAboutThePartialCut`'s second
configuration is exactly the audible bus, its output line reads 0.1250 where
the tooltip claimed the square, and its own comment says "the bus is at unity,
so one cut at the source is all there is". The write-up above says it in words
too. The knowledge was in the repository twice and did not reach the sentence
nine files away.

**A second session then re-derived the claim and endorsed the wrong version**,
in the "Reproduced, three days later" note below: it worked
`preFaderSendGainFor` through to the square and concluded "the corrected
tooltip is the one that matches the code". It checked the configuration the
tooltip named rather than the configurations the tooltip generalised over,
which is the same mistake as the sentence it was checking. A derivation that
follows the claim's own setup cannot find the claim's scope wrong.

**So the words now say what happens at the strip and leave the bus to the
bus.** That is all this control decides, and it is true in every
configuration: with the setting on the cut is applied to both kinds here, and
each send then meets whatever cut its destination has of its own; with it off
nothing is applied to a pre fader send at all. `SoloGraph.h`'s own lead
sentences were unconditioned in the same way and are now conditioned, with the
square named as a property of the path.

### The claim that let it happen

`SoloGraph.h`, immediately above the arithmetic the tooltip got wrong:

> A pre fader send meets it twice as well while `muteAffectsPreFaderSends` is
> on, which is the default, so the square above is what the whole mixer does
> **and the test asserts that both taps agree about it**.

Nothing asserted it. The two tests that come closest each miss it in a
different way, and the way they miss it is the interesting part:

- `testAPartialCutOnAWetPath` measures the square through the forward pass,
  but `masterContribution` models one send point. The post fader one. No tap
  argument enters it, so it cannot compare the taps at all.
- `testWhatAPreFaderSendOfASilencedInsertCarries` is the only test that pushes
  a pre fader send through to the master, and it runs at the default
  `soloMuteGain` of 0.0, where the cut and its square are both zero. At a full
  mute the two taps are indistinguishable by construction.

So the one configuration in which the claim is a claim, a **partial** cut
through a **pre fader** tap, had no measurement anywhere in the tree. That is
CLAUDE.md's item 8 exactly: a comment asserting a measurement that nothing
still produces. The test now exists, the header cites it by name and carries
the four figures, and the forward pass takes a tap and varies both halves of
what a tap decides, the buffer through `sourceIsPreFader` and the gain through
`levelTarget`. A model that varied only one could not see the setting.

Also made honest: `SendTap.h` said "the test sweeps outside the range to pin
what that would do, which is to extrapolate rather than to saturate" and no
test swept outside the range. It does now, as collinearity across 50 points
from `t` of -2 to 3 rather than by recomputing the weighted sum, and the
header now also says the engine cannot drive `t` out of range anyway, so the
property is pinned rather than relied on.

### Two silent choices lifted out of the mixing loop

Neither of these was wrong. Both were inline expressions in `routeSends` and
`processInsert` that no test could reach, in a feature where every mistake is
inaudible, so they are now named functions in `SendTap.h` with the reasoning
beside them and an oracle under them.

**The pre fader copy guard.** `processInsert` takes the copy only when a send
is going to read it, so the guard and the reads are two halves of one decision
and a guard narrower than the reads hands `routeSends` a buffer nothing filled
this block: the right strip, a few milliseconds late, with nothing to connect
it to any control. The two places that ask differ by one clause, which reads
exactly like a duplication somebody should tidy into one and is not. They are
asked either side of the moment `routeSends` writes a tap change down, so
`processInsert` has to anticipate from `activeTap` what `routeSends` can later
read off the armed fade.

The property the test asserts is not either formula. It is that neither may
decline a copy something is about to read, across the transition `routeSends`
performs, which is the only check here that relates the two functions to each
other rather than to themselves. Three wrong twins of the pair are required to
be rejected. The test says in its own comment which of its three checks is
strong and which is the guard restated from the reads it guards, because they
are not equally worth anything.

**The fade direction.** `sendTapFade` is armed at one and counted down, so the
loop held what was left and turned it into progress with a subtraction written
in the loop. Getting that backwards is invisible to every check that existed:
the blend stays convex, stays monotone, stays exact at both ends and never
oversteps. It only runs the five milliseconds the wrong way round, which moves
the join the crossfade exists to remove to the far end of it. The subtraction
is now `SendTap::fadeSampleRemaining`, once, next to that reasoning, so the
loop cannot write it backwards, and the test names the two ends by what they
are rather than by their arithmetic.

### Mutation testing

28 mutations across `Source/SendTap.h` and `preFaderSendGainFor` in
`Source/SoloGraph.h`, each a single plausible mistake, every one compiled with
address and undefined behaviour sanitizers at the flags `Tests/run.sh` uses.
`Research/send-tap-mutations.py` is the harness.

**29 mutations, 28 caught, one survivor, and the survivor is a recorded
no-op.** It widens the anticipating copy guard's fade test from a fade that is
running to a fade of nothing, so `processInsert` takes one two channel block
nobody reads. No output moves. It is kept because of the asymmetry it
documents: the routing guard has an independent model of the reads it guards,
so widening that one is caught, while what the anticipating guard must cover
is a state that does not exist yet when it is asked, so the only thing to
compare it against is an implication that requires it not to be too narrow.
Narrowing either is caught four ways over. Widening the anticipating one
cannot be, and the cost is a memcpy. The test's own comment claimed the
stuck-at-true check covered both guards; it covers one, and now says so.

What the score does and does not say, because a clean sweep is easy to
overread. **Twenty three of the twenty nine apply to the header as it stood on
main, and the test as it stood on main caught all twenty three**, measured by
running the harness in a worktree of `main` rather than inferred.
`SendTapTest.cpp` was already a strong test of the header and this night did
not find a gap in it. The six it could not have caught are five mutations over
the three functions that did not exist until tonight, plus the no-op above. So
the night's findings are in the words, in the claims, and in the two choices
that were outside any test's reach, not in the table's coverage.

An earlier draft of this entry said twenty four of twenty eight and "the four
it could not have caught are the three functions", which was 28 minus 24
rather than a count of anything. Corrected after an audit counted the anchors
against `git show main:Source/SendTap.h`.

The harness's own first version is the more useful result in here. It claimed
to run every mutation against both tests, and for every `SendTap.h` mutation
it ran against one while reporting two: a quoted include resolves against the
directory of the including file before any `-I` path, so with a mutated
`SendTap.h` on the include path and the real `Source` behind it,
`Source/SoloGraph.h`'s own `#include "SendTap.h"` picked up the real header
and `SoloGraphTest` never saw the mutation. **It reported a clean sweep either
way**, which is what makes it worth recording: the broken harness and the
fixed one printed the same number. CLAUDE.md documents this mechanism as the
reason a quoted include under `Source` must be written relative to its own
file; it bites a mutation harness identically. The harness now copies the
whole of `Source`, mutates inside the copy, and compiles against the copy
alone.

With it fixed, two mutations are caught by the end to end measurement as well
as by the table's own test, and one is the inversion the header itself calls
the quietest possible breakage of the whole feature: the buffer a send is
copied out of. The forward pass sees it as a post fader wet path that stopped
meeting the cut twice.

### What was looked at and found sound

- **The cut is applied exactly once on each branch.** A post fader send's cut
  is in the buffer it is copied from and `levelTarget` returns the level
  alone; a pre fader send's is folded in at the source from `SoloGraph`'s
  figure. Folding it into both would square it, and the mutation that does so
  is caught, reporting 7372 moved targets. The test's own hand written wrong
  twin reports 7364 on the same sweep: the eight it does not count are the
  unreadable cut values, which the mutation lets through because it bypasses
  the range check and the twin does not. Two figures for two different wrong
  implementations, not one figure quoted twice.
- **The compensation claim holds.** `SendTap.h` says a tap point may not move
  a single number the compensation produces. `LatencyGraph::Setup` and
  `Result` carry no tap, `sendDelay` is built from `inLat` and `outLat` only,
  and both taps sit after all eight effect slots with one gain multiply
  between them, which has no latency. `setSendTap` correctly takes no lock and
  triggers no graph update.
- **Export matches playback.** `renderOffline` and the device callback both
  run `processInsert` then `routeSends` then `align`, and the tap latch and
  the pre fader copy are inside the shared `processInsert`. `latchGainRamps`
  resets every piece of tap and fade state and latches the send ramp through
  `levelTarget`, so a bounce cannot open mid crossfade.
- **The audio thread rules.** No allocation on either path:
  `preFaderScratch` and `sendScratch` are sized in `audioDeviceAboutToStart`,
  the `juce::AudioBuffer` built in `routeSends` is the non owning pointer
  wrapping constructor, and the new functions are arithmetic over scalars.
- **New state's four things** are all present for `sendTap` and
  `muteAffectsPreFaderSends`: saved, restored, reset in the clear path, and
  correctly absent from `Project::capture`, which matches the destination and
  the level.

### What is still outside any test's reach

Recorded rather than fixed, because nothing in a JUCE free header can see
them and a reader should not have to rediscover that. Two are at call sites in
`AudioEngine.cpp` and are named here with the case that would show them:

- **`routeSends` reads `preFaderSendGain[index]`, the source insert's figure.**
  Reading the destination's instead compiles and is wrong in one configuration
  only: with something soloed, a pre fader send from a silenced strip into a
  bus the solo is keeping audible would carry the bus's unity rather than the
  strip's cut, so the silenced strip is heard under the solo. That is the exact
  failure the setting's default was chosen to prevent. Tonight's forward pass
  models the correct indexing, so the property is written down, but the model
  cannot check the engine's subscript.
- **`slot.sendFadeGain[s] = ramp.value`**, the gain the send was actually
  running at when the tap changed. Writing `target` there instead satisfies
  every property `fadeSample` promises, because the function is still handed
  two numbers and still blends them convexly. On a strip muted by somebody
  else's solo it would hand the bus the muted strip's full signal at the new
  target for five milliseconds, which is the burst the crossfade was written to
  remove, arriving up to 85 ms later through the send's alignment line.

And one comment, left alone deliberately: `LatencyGraph.h` line 52 still
argues the monitoring exemption from the premise that "a send is a copy of the
insert taken after its fader", which is now true of half the sends. The
conclusion survives a pre fader tap, since that copy carries more of the
player's input rather than less, but the premise does not. **Open pull request
#72 changes that file**, so it is not touched here. Whoever lands #72 should
take the sentence with them.

### Reproduced, three days later

The run that produced the sections above was cut off before the suite and the
harness had been run end to end on the finished tree, so both were run again
on 2026-12-01, on the same branch with `main` merged into it, before anything
here was marked ready.

- `./Tests/run.sh`: all 57 test programs pass.
- `python3 Research/send-tap-mutations.py`: 28 of 28 caught, 0 survivors,
  **0 stale anchors**, which is the part worth having run again. The harness
  finds its mutation sites by matching the exact text of the header, so a
  later edit to any of them would have left a mutation silently applying to
  nothing while still reporting a clean sweep. It reports a stale anchor
  rather than a pass for exactly that reason, and there are none, so every
  one of the twenty eight is still a real mutation of the shipped text.

The two claims the night rested on were also re-derived from the source rather
than taken from the write-up. `preFaderSendGainFor` hands the pre fader point
`state.gain` while the setting is on, which already carries the solo cut, and
the destination insert multiplies by its own gain afterwards, so both taps do
arrive at the square **where the destination is cut as well**. And the four
things new state needs are all present: `sendTap` is saved at
`ProjectIO.cpp:653`, read back at `1081`, reset to `SendTap::defaultTap` at
`463`, and `muteAffectsPreFaderSends` is saved at `591`, read at `979` and
reset to true at `403`.

**That derivation originally ended "so both taps do arrive at the square and
the corrected tooltip is the one that matches the code", and the tooltip it
endorsed was wrong.** It is corrected in place rather than left standing with a
note, because a wrong derivation in this log is the thing this log exists to
prevent, but what it got wrong is worth keeping: it followed the configuration
the tooltip named, a destination insert that is also cut, and so could not see
that the tooltip stated the result unconditionally. The ordinary reverb send is
the other configuration. The section "And the third version" above is the full
account, and the figure that contradicts the endorsement was being printed by
this branch's own new test at the time the endorsement was written.

### CI on this tree

Green on the tree that was merged, at `4532d5c`: `tests`, `ubuntu-latest` and
`windows-latest` all success. `macos-latest` was cancelled rather than failed,
which is the backed up runner this repository sees routinely and not a result.
Merged as #99.

**That line first named `888c8bd`, which is not the tree that merged**, and it
is worth a sentence rather than a quiet correction because of how it happened.
The session recording it had read the pull request's head once, armed a check
in against the number it got, and then queried the check runs by that literal
number rather than by whatever the head was at the time. A second session
pushed `4532d5c` in between. So the record was green, and true of a commit, and
not of the merge it claimed to describe. Both heads happen to be green here, so
nothing was certified that was not, which is exactly why it would have survived:
**read the head again at the moment of the check, because a subscribed session
is not the only thing that can push to its branch.**

The merge commit itself, `3b7d8c5`, then came green on `tests`,
`ubuntu-latest` and `windows-latest` too, with `macos-latest` still building.
Worth having separately from the branch's own run: the branch was green on the
tree that was pushed, and this is the same three jobs green on the tree that
`main` actually has.

### Verified again on main after the merge

The numbers above are the second session's, so they were reproduced from the
merged tree rather than carried over:

- `./Tests/run.sh`: all 57 test programs pass.
- `python3 Research/send-tap-mutations.py`: 29 mutations, 28 caught, 1
  survivor which is the recorded no-op above, 0 stale anchors.

### A convention nothing enforces, and which three sessions in a row broke

CLAUDE.md says commit messages carry no attribution lines, no generated by
trailers and no co-authors. Six of the eight commits in this work carry a
`Co-Authored-By` and a `Claude-Session` line anyway, and the squash on `main`
inherited them, so they are in the permanent history of #99.

Recorded because the cause will recur rather than because the history can be
fixed. A session running here can be handed boilerplate asking for exactly
those trailers, and CLAUDE.md is the thing that overrides it. Nothing in the
suite can see a commit message, so this is the one convention in the file with
no check behind it at all.

### Verdict

One real fault, and it was in the words rather than in the signal: the tap
button told somebody the opposite of what the shipped default does, in the one
configuration nothing measured, for four days. Fixed, along with the claim in
`SoloGraph.h` whose absence let it stand, which is now a measurement at the
master rather than a sentence. The arithmetic of the tap itself is clean and
was already well tested: twenty four of twenty eight mutations were caught by
the test as it already stood. Two choices that no test could reach have been
given names and an oracle, and two that still cannot be reached are written
down above with the case that would show them.

---

## 2026-11-27: the control room's words, which are the only report of the one control you cannot hear

### What is being looked at

`Source/ControlRoom.h` and `Tests/ControlRoomTest.cpp`. The control room
landed on 2026-11-25 in #94 and has no entry here, so nothing has audited it
since it merged. No open pull request touches either file.

Why it is worth a night. Three of the four controls in here announce
themselves the moment they are pressed: a cut goes silent, a dim goes quiet, a
fold collapses the image. The fourth does not. A polarity invert on both legs
is inaudible on the speaker pair, and an invert on one leg is inaudible on
anything centred until something else joins it. So for that one control the
line of words on the master strip is not a convenience, it is the only report
there is, and `describe` is the function whose whole stated justification, at
its own comment, is "so the words cannot describe a state the matrix does not
have".

`isNeutral` takes that seriously and says so at length: both legs inverted is
reported as not neutral precisely because it is inaudible on its own. The
question this night asks is whether `describe`, sitting ten lines below it,
keeps the same promise.

### The shape of it

455 lines, of which about 80 are code. A per leg stage of cut and polarity
with a dim over both, then an optional fold, expressed as one 2x2 matrix; a
reduction of the state to what one speaker leg can express; a six bit word for
the audio thread; and `describe`, the line of words on the master strip.

### What was found: the words dropped the one control nobody can hear

`describe` reported a polarity invert in 46 of the 64 latch states and dropped
it in the other 18. The states, and what they said:

| State | Matrix | It said | Heard |
|---|---|---|---|
| `mono invL invR` | all -0.5 | "mono" | a fold, upside down |
| `mono` | all +0.5 | "mono" | a fold |
| `cutL invR` | `[0 0; 0 -1]` | "left leg cut" | the right leg, upside down |
| `cutL` | `[0 0; 0 +1]` | "left leg cut" | the right leg |
| `mono cutL invR` | `[0 -0.5; 0 -0.5]` | "mono, right leg only" | the right leg folded, upside down |
| `mono cutL` | `[0 +0.5; 0 +0.5]` | "mono, right leg only" | the right leg folded |

Six states, three pairs, three reports. Character for character the same
sentence for a feed that is the right way up and a feed that is upside down,
and the eighteen are that pattern with the dim and the mirror legs filled in.

Why it is a fault and not a tidiness complaint. Three of the four controls in
this section announce themselves the moment they are pressed: a cut goes
silent, a dim goes quiet, a fold collapses the image. A polarity invert
announces nothing. Both legs flipped is inaudible on the speaker pair, and one
leg flipped is inaudible on anything centred until something else joins it.
`isNeutral`, ten lines above `describe`, argues exactly that at length and
reports an inversion for exactly that reason. So the two functions disagreed
about whether an inaudible inversion is worth reporting, in the same header,
and the one whose entire stated justification is "so the words cannot describe
a state the matrix does not have" was the one dropping it.

What keeps it from being worse: the six buttons each show their own latch, so
the information is on the panel even where the sentence loses it. That is the
honest mitigation and it is why nobody would ever have heard this. It is also
why it survived: the panel looks right, and the sentence is only wrong by
omission. The buttons are in the mixer, which is a separate window and closed
at launch, and the line of words is on the master strip, which is not.

Fixed by giving every reading that can carry a flip a form that carries it:
"mono, both legs inverted", "left leg cut, right leg inverted", "mono, right
leg only, inverted", and their mirrors. The dim is still deliberately not
named in the compound readings and the header now says why: its amount already
sits on the face of its own button, and 6 to 30 dB of level is heard before it
is read.

### Why the test could not see it, which is the larger finding

`ControlRoomTest.cpp` is 1322 lines against 455 and it is genuinely strong on
the arithmetic: the fold's coefficient against four separate justifications,
the dim read back with a logarithm rather than recomputed with `pow`,
`isNeutral` against the matrix in both directions over every state, and the
overflow bound at every intermediate sample of 13.2 million samples of slew
between randomly generated pairs of states. Two of its measurements are
pointed at something known to be wrong first and required to notice it.

On the words it checked five things: the `"control room: "` prefix, that the
mix reading matches `isNeutral`, that the silent reading matches an all zero
matrix, that neither of those is claimed by a state that has neither, that
"mono" appears exactly when the fold is on, and that "difference" appears
exactly when centred content really cancels.

Every one of those predicates is blind to left against right and to how many
legs are involved. So the words could have named the wrong leg in every
reading in the function and the suite would have been green. That is the one
thing `describe` exists to get right, and the one fault it had already shipped
and had fixed before merge was of exactly that shape: a "difference" claim
over a feed that cancelled nothing.

The test now derives from the matrix which input legs reach a speaker and with
what sign, and checks the words against that rather than against the buttons:

- a reading that names the surviving leg names the leg that is heard, and a
  reading that names a cut leg names the leg that is gone;
- a flip is mentioned whenever a leg reaches a speaker with a negative
  coefficient and never otherwise, with the difference reading counting as
  naming it;
- where the words count the flipped legs, the count is right;
- where a flip is pinned to a named leg, it is the leg that is really flipped.

Taking the count off the signal rather than off the buttons is what makes it
correct about `mono cutL invL`, where the flipped leg is the cut one: the
invert is engaged, nothing flipped reaches a speaker, and the words must not
mention it. They do not.

The one output path got the same treatment. It had the gain pinned thoroughly
and said nothing about the words beyond "not a fold, not a difference", which
is the path the earlier audit's fault lived on. It now also checks that a
reduced reading never names the leg that is not there, and that it reports a
flip exactly when the one coefficient actually applied is negative.

### Mutations

42 single realistic mistakes, each a separate copy of `Source` with one edit,
each compiled and run against the strengthened test with exactly the flags
`Tests/run.sh` uses, sanitizers and `_GLIBCXX_ASSERTIONS` included. Harness at
`/tmp` and not kept; the mutation list is below in full so it can be rebuilt.

**40 caught, 2 survived, both proved to be no-ops.**

The words, which leg (6 of 6 caught): the two mono-plus-cut readings' text
swapped; their two conditions swapped; the left and right cut readings' text
swapped; their two conditions swapped; the cut leg polarity suffix reading the
cut leg instead of the survivor; the same on the mono-plus-cut reading.

The words, polarity (7 of 7 caught): "one leg inverted" tested with `||`
instead of `!=`; the mono-plus-both-inverted reading removed, which is the
shipped fault reinstated; the cut leg polarity suffix dropped, likewise;
"both legs inverted" worded as "one leg inverted"; the mono compound reading
forgetting to say mono; the mono-plus-cut reading forgetting to say mono; the
dim fallback claiming the speakers are hearing the mix.

The words, order and guards (3 of 3 caught): the difference claimed above the
cut readings, which is the fault the previous audit caught before merge; the
`isNeutral` early return removed; the both-cut silent reading removed.

The one leg reduction (8 of 8 caught): the absent leg's polarity not cleared;
its cut not cleared; the fold not cleared; off by one on the leg count; a feed
of no legs reduced as well; the surviving leg taking the absent leg's
polarity; `oneChannelGain` reading the other leg's coefficient;
`oneChannelGain` forgetting to reduce.

The arithmetic, re-checked against the strengthened test (16 of 18 caught):
`foldPerLeg` to 0.7071 and the fold applied to the left row only; `dimGain`
reading amplitude decibels as power decibels and its disengaged early return
removed; `legGain`'s polarity sign flipped and its cut guard removed;
`matrixFor` exchanging the legs on the pass-through row, reading the left
leg's polarity from the right leg, and moving the per leg stage after the
fold; `clampDimDb`'s `isfinite` guard removed; `pack` transposing the two cuts
with `unpack` left alone; `unpack` transposing the fold and the dim;
`leftBound` summing rather than summing magnitudes; `rightBound`
copy-pasted from `leftBound`; `dimFloorDb` to -40; `defaultDimDb` to -12.

### The two survivors, and why they are not gaps

Both were proved by enumeration over 12992 states, which is all 64 latch
combinations against 201 dim amounts across the whole clamp range plus two
outside it, rather than by argument. The program is reproduced in this
entry's commit message.

**The mono compound reading's `invertLeft && invertRight` replaced by `||`.**
Reaching that branch means the fold is on, neither leg is cut, and the two
polarities are equal, because every earlier branch has already returned on
those cases. With the two equal, `&&` and `||` are the same function. 0 states
out of 12992 where they differ.

**`isNeutral`'s `leftFromRight == 0.0` conjunct replaced by a second test of
`rightFromLeft`.** Unreachable rather than untested, and for a reason worth
keeping: `isNeutral` requires `leftFromLeft == 1.0`, and under the fold
`leftFromLeft` is `foldPerLeg` times a leg gain, at most 0.5. So no folded
state can pass the first conjunct at all, and every state that does is on the
pass-through branch, where `leftFromRight` is the literal `0.0`. 0 states out
of 12992 where the dropped conjunct could be false. This is the same survivor
the pre-merge audit recorded in `Research/BACKLOG.md` as "argued to be
unreachable", and the argument holds.

### Two comments corrected

Both of the shape this project keeps meeting, and neither found by a mutation.

`ControlRoomTest.cpp` carried a paragraph saying the header's comment claimed
the dim range "covers every published one", that this overstated what the
floor does, and that the overstatement was being "reported rather than
failed". The header says the opposite in two places, explicitly: "the console
side of that spread and not all of it" at the top, and "rather than a claim to
cover everything published" at `dimFloorDb`. And nothing was ever reported:
there is no `printf` for it. So the note was sending the next reader to fix a
sentence that was already right, which is the same failure as a comment
claiming the opposite of its code, pointed the other way.

`MixerComponent.h`'s layout comment said the longest thing the section can say
about itself is the difference listen. The one output note, which is appended
to a reduced reading, had already passed it. Corrected to explain the two
lines rather than to name a winner that goes stale every time a reading is
added.

### What was looked at and found sound

The arithmetic half of this header is the best tested thing this log has
covered. Every arithmetic mutation that could change an output was caught, and
both survivors are provably unreachable. Also checked and found correct, by
reading rather than by test:

- The export containment, which is the one claim in this header that a test
  here cannot make. `applyControlRoom` has exactly one call site, at the end
  of the device callback, and `renderOffline` does not reference it.
  `measureMix` runs upstream of it, so loudness and true peak read the mix and
  not the speaker feed. This is the one place in the engine where not
  duplicating a path is the requirement rather than the hazard, and it holds.
- The audio thread rules. No allocation, no lock, no logging; one `std::pow`
  per block and only with the dim engaged; `describe` returns string literals
  and is never called from the callback.
- New state's four things are not owed here, because the latches are
  deliberately not project state and nothing in `ProjectIO` or `Project`
  touches them.

### The two gaps the control room shipped with

Both are recorded in `RELEASE_NOTES.md` and `Research/BACKLOG.md`, and both
are still only gaps. The dim amount is relearned on every launch, and the test
pins `defaultDimDb` at exactly -20 so the figure a relaunch lands on cannot
drift silently. There is no light on the main window saying the speakers are
not carrying the mix, which nothing in a JUCE free header can check.

Worth noting for whoever closes the first one: nothing asserts that the amount
is absent from the save path, so a half plumbed version of it would not fail
anything, and neither would persisting the latches, which is the decision this
section's whole safety argument rests on.

### CI on the merged tree

`tests`, `ubuntu-latest` and `windows-latest` all green on #97 before the
squash and again on the merged tree. `macos-latest` was still building both
times, which is the usual backlog rather than a signal, and nothing in this
change is Mac specific: the one file here that nothing local can compile is
`MixerComponent.h`, and it is two lines of comment.

### Verdict

One real fault, in the words rather than in the signal, and nobody would have
heard it: the line of words collapsed eighteen states onto six readings,
losing the one control that cannot announce itself. Fixed, with the assertion
that would have caught it. The arithmetic is clean and does not need
re-auditing unless it changes.

---

## 2026-11-26: the control surface of the instrument, which every patch is saved through

### What is being looked at

`Source/PanOneParams.h`, 2523 lines, the largest header in the tree that has a
test and the one with the least test per line of it: 941 lines of
`PanOneParamsTest.cpp` against 2523 of source. It has never been a target
here. It was last touched on 28 October and no open pull request goes near it.

It is the whole control surface of PAN One as data: 240 controls, of which 192
are the modulation matrix at six controls a row, 22 presets at the time
CLAUDE.md was written, the choice lists every one of those draws from, the
groups the editor lays out from, and the translation of what version one of
the instrument saved.

Why it is worth a night. Everything a patch is goes through this table four
times: building the parameters, reading them back into a patch once a block,
writing a preset out to them, and saving and loading them in a project. The
faults it can carry are all of the shape this project keeps meeting. A control
missing from the table is a knob that works and a preset that sounds almost
right. A choice saved by index rather than id is every patch anybody ever
saved pointing one entry along. A choice list whose first entry is not the
safe one is an unrecognised id landing somewhere wrong rather than nowhere. A
version one project whose four orphaned controls are dropped rather than
translated opens with the right envelope times and entirely the wrong sound.
None of those errors, and none of them look broken.

### The shape of it, apart from the data

Most of the 2523 lines are the table itself and the preset bank. The logic that
can be wrong is small and sits in six places:

- `choiceFromId` and `idOfChoice`, the id to index conversion in both
  directions, which every project save and every project load goes through.
- `toIndex`, which clamps a float to a choice list, and `toEnum` on top of it.
  Five call sites pass a hand written count rather than the list's own size:
  `filterTypes` 10, `lfoShapes` 8, `modShapes` 4, `driveCurves` 3,
  `gateModes` 3.
- `divisionFromBeats`, which turns a synced LFO's beats per cycle back into a
  menu entry by nearest match.
- the matrix rows' plus one and minus one, because a row stores minus one for
  an empty row and the control offers "none" as its first entry.
- `toPatch`'s working out of `matrix.count`, which is how far down the matrix
  the engine walks per sample per voice.
- `applyLegacyShape` and `applyLegacy`, the translation of what version one
  saved.

The counts in CLAUDE.md are out of date, which is worth saying because it was
read first: the table is 281 controls and not 240, of which 89 are knobs and
192 the matrix, and the bank is 67 presets and not 22. Corrected in this
change.

### Mutation testing, first batch: 20 breakages, 11 caught, 9 survived

Every broken copy compiled with `run.sh`'s own flags, sanitizers and
`-D_GLIBCXX_ASSERTIONS` included.

The nine survivors are all in one place, and it is the place the whole file
rests on. **Nothing in the test ever hands the id to index conversion anything
but the table's own pointers, and nothing ever hands `toIndex` a float that is
not already an exact integer.** So the layer that exists to convert between
what a project stores and what a control holds is, in both directions, checked
only against itself.

| # | breakage | result |
|---|---|---|
| m01 | an unrecognised id returns 0 rather than -1 | caught |
| m02 | `choiceFromId` drops its null guard | **survived** |
| m03 | `choiceFromId` walks one past the end of the list | caught |
| m04 | `choiceFromId` compares the pointers rather than the text | **survived** |
| m05 | an out of range index falls back to the last entry, not the first | caught |
| m06 | `idOfChoice` accepts an index equal to the size | **survived** |
| m07 | `idOfChoice` drops its empty guard | **survived** |
| m08 | `toIndex` truncates instead of rounding | **survived** |
| m09 | `toIndex` clamps the top to `count` rather than `count - 1` | **survived** |
| m10 | `toIndex` does not clamp a negative value | **survived** |
| m11 | `divisionFromBeats` compares signed distance, not distance | caught |
| m12 | `divisionFromBeats` starts from an index not in the table | **survived** |
| m13 | `divisionFromBeats` never narrows its search | caught |
| m14 | `divisionFromBeats` takes the furthest division | caught |
| m15 | the filter type clamp is one short of its ten responses | caught |
| m16 | the LFO shape clamp is one short of its eight shapes | caught |
| m17 | the routing shape clamp is one short of its four shapes | caught |
| m18 | the drive curve clamp is one short of its three curves | caught |
| m19 | the gate mode clamp is one short of its three modes | caught |
| m20 | the filter type clamp is one past its ten responses | **survived** |

### m04 is the one that matters, and it is the file's own premise

`choiceFromId` compared with `list[i].id == id`, a pointer comparison, passes
the whole suite. The reason is in the test rather than in the header. Its round
trip is

```
const char* id = PanOneParams::idOfChoice (list, i);
if (PanOneParams::choiceFromId (list, id) != i)
```

and `idOfChoice` hands back `list[i].id`, which is the table's own pointer. So
the two calls are reversible under pointer equality and the check cannot tell
the two comparisons apart. The invented id it also tries, `"no-such-id-anywhere"`,
is a different pointer and so is correctly refused either way.

The real caller is not reversible that way. `PanOne::setStateInformation` does

```
const int found = PanOneParams::choiceFromId (list, saved.toRawUTF8());
```

where `saved` is a `juce::String` read out of the project file, so the pointer
is into that string's own buffer and never into the table. Under a pointer
comparison every choice in every saved project and every preset referred to by
id would come back unrecognised and fall back to the first entry of its list:
every wavetable the first wavetable, every filter a low pass, every routing
dropped. The project would load, every envelope time and every knob would be
exactly right, and the sound would be gone. That is this project's recurring
fault, in the one layer that exists to prevent it.

Nothing is wrong in the shipped header. The gap is that the only check of the
id contract is one that cannot fail in the direction the contract is about.

### m08 is the second gap, and it is the same blind spot

`toIndex` exists to round a float onto a choice index. The round trip test
builds its choice values by calling `toIndex` first, so every value it then
feeds back in is already an exact integer, and truncation and rounding agree on
every exact integer. Nothing in the suite ever hands `toIndex` a value like
2.9999998, which is what a normalised host parameter converted back through a
`NormalisableRange` actually produces. Truncating there puts the control one
entry low.

m09, m10 and m20 are the two clamps of the same function, and they survive for
the same reason: no test hands `toIndex` a value outside the list at all. In
the shipped code a parameter cannot exceed its own range, so these three are
closer to a no-op than m08 is, but all four are the same untested boundary and
the fix is the same one test.

### m02, m06, m07 and m12 are four guards nothing stands on

Each is a documented guard with no case behind it.

- m02: no caller passes a null id today, because `juce::String::toRawUTF8`
  never returns null.
- m06: an index exactly equal to the size is the one out of range value the
  test does not try. It tries 9999 and it tries 0 to size minus one.
- m07: no list in the table is empty, and the test asserts that, so the empty
  guard protects a case the table cannot produce. The nearest thing to a real
  caller is `Fx/Unit.h`, which HARDENING already records as reaching nothing.
- m12: `divisionFromBeats` starts from index zero so that a beats value no
  entry is within a billion of still lands somewhere real. Reaching that needs
  a NaN or a vast `beatsPerCycle`, and nothing in the suite produces one.
  Under the mutation such a value returns -1 and the caller reads
  `table[-1]`.

These are gaps rather than no-ops, because every one of them is a guard whose
boundary nothing visits, and a guard nothing visits is how
`Tuner::InputRing`'s blind window survived two audits here.

### Mutation testing, second batch: 18 breakages, 14 caught, 4 survived

Aimed at the matrix row's plus one and minus one, at `toPatch`'s working out of
the row count, at the ranges the table builds, and at `keep`.

The row count and the plus one are both well covered: dropping the minus one,
dropping the plus one, taking two off, reading the destination where the source
was wanted, reading the source where the via was wanted, stopping the count at
the last wired row rather than one past it, counting the unwired rows, stopping
at the first gap, and holding the generated ids in a vector so every pointer
dangles once it grows, all caught.

| # | breakage | result |
|---|---|---|
| m21 | the source setter drops the minus one | caught |
| m22 | the source getter drops the plus one | caught |
| m23 | the destination setter takes two off | caught |
| m24 | the via setter clamps against the destination list | **survived** |
| m25 | the source getter reads the row's destination | caught |
| m26 | the via getter reads the row's source | caught |
| m27 | the row count stops at the last wired row | caught |
| m28 | the row count is not reset before being worked out | **survived** |
| m29 | the row count counts the unwired rows | caught |
| m30 | the row count stops at the first unwired row | caught |
| m31 | `toPatch` walks past the end of the values handed over | **survived** |
| m32 | `toPatch` stops one control short | caught |
| m33 | `fromPatch` leaves its reserve in front of what it reads | caught |
| m34 | a choice's maximum is the list size, not one less | caught |
| m35 | a choice starts at one, so its first entry is unreachable | caught |
| m36 | the matrix starts six controls earlier in the table | caught |
| m37 | one control moves to the next group, the total unchanged | **survived** |
| m38 | the generated ids are held in a vector | caught |

m24 is the via column clamping against `modDestinations()` rather than
`modSources()`. It survives because the destination list is the longer of the
two, so every value inside the via control's own range passes through unchanged
and only a value past the end of it differs. Nothing hands a choice a value
past the end of its list, which is the same hole m09 and m20 fell through.

m28 is `toPatch` not resetting `matrix.count` before working it out. Every
caller today hands it a `Patch` straight off the stack, where the count is
already nothing, so the reset guards a second write and nothing does a second
write. A genuine no-op today, and pinned anyway, because the fault it prevents
is the one found in the matrix itself on 24 November: a row switched off that
still counted as a routing silenced the voice.

m31 is `toPatch` reading one past the end of a short vector. Every caller
passes exactly as many values as the table has controls, so the first condition
of the loop stops it first. The guard exists for a short vector and nothing
hands it one.

m37 moves one control from the end of one group to the start of the next. The
group check adds the counts up and compares the total, so the total and the
knob count both stay right and one control is laid out under the wrong heading.
The only cosmetic fault of the night.

### Mutation testing, third batch: 18 breakages, 12 caught, 6 survived

Aimed at the translation of what version one of the instrument saved, which is
the part of this file a user cannot check for themselves: a project from before
the engine changed either comes back sounding like it did or it does not.

| # | breakage | result |
|---|---|---|
| m39 | version one's sine lands at the far end of the harmonics table | caught |
| m40 | version one's sine lands on the analogue table | caught |
| m41 | the pulse width is undone the wrong way round | caught |
| m42 | the width is undone against the end of the sweep, not its ratio | caught |
| m43 | the width's lower clamp is dropped: a logarithm of zero | caught |
| m44 | version one's triangle lands where its saw does | caught |
| m45 | version one's saw lands where its triangle does | caught |
| m46 | version one's square lands on the analogue table | **survived** |
| m47 | an unknown shape falls through to nothing, not to the saw | **survived** |
| m48 | the translation runs on a project not from version one | caught |
| m49 | a version one project arrives with the folder in circuit | **survived** |
| m50 | a version one project arrives with the drive in circuit | **survived** |
| m51 | the envelope depth is scaled against four octaves, not eight | caught |
| m52 | no depth to carry still arrives with the routing wired | caught |
| m53 | oscillator two takes oscillator one's shape | **survived** |
| m54 | the envelope routing is wired from the cutoff to envelope two | caught |
| m55 | a depth deeper than eight octaves is not held to full depth | **survived** |
| m56 | oscillator one is translated into oscillator two's fields | caught |

**m49 and m50 are a check that could not fail.** The test has

```
check (patch.foldMix == 0.0, "... arrived with the folder mixed in");
check (patch.driveAmount == 0.0, "... arrived with the drive turned up");
```

and the patch it asks is a fresh one, which already rests with the fold mixed
out and the drive at nothing. So it was asking a patch that had never had
either whether it had either, and deleting both lines from `applyLegacy` passed
it. This is the same shape as the fader law's test that could not fail in the
direction it was written for, found on 28 October.

**m46 is a square coming back as a triangle.** The only claim the test made
about a square was that it has no even harmonics, and a triangle satisfies that
too, so a square from version one arriving at the start of the analogue table,
which is a triangle, passed. The third harmonic is what tells them apart, a
third against a ninth, and it measures 0.34 against 0.11.

m53 is oscillator two taking oscillator one's shape. The shape loop gives both
oscillators the same shape and silences oscillator two, so it cannot see this
at all.

m47 and m55 are the two ends of the translation nothing visited: a shape number
version one never wrote, which the switch's `default` says should become a saw,
and a depth deeper than the destination's whole range, which version one's
twelve octave control could carry against a cutoff destination worth eight.

### Mutation testing, fourth batch: 14 fresh breakages, 11 caught, 3 survived

Deliberately designed after the test had been strengthened and aimed at places
the new checks were not written against, so that the score is not just a
measure of fitting the test to the mutations already chosen.

Three survived, and they are **one real gap in three places, and it is the
worst kind this file can carry**.

A choice is stored in the patch as an index. For five of these lists that index
is cast straight to an enum declared in another header, for one it is an index
into another table in this file, and for one it is a bool. Nothing anywhere
said the two orders had to agree, and no check could see it when they did not,
because every check of a choice goes out and comes back through the same
convention and so cannot tell a consistent mistake from a correct answer.

- **Reversing `driveCurves` passed the whole suite.** Choosing "Soft" would
  give the hard clip, and a patch saved on the soft curve would reload on the
  hard one: an instrument that gets brighter and more distorted every time
  somebody opens their project, with the knob still reading Soft.
- **Reversing `offOrOn` passed.** That inverts every switch in the instrument,
  and reloads every saved "on" as off.
- **Reversing `lfoDivisions` against the table of lengths it indexes passed.**
  The control stores the beats from `divisionTable()[index]` and the project
  saves `lfoDivisions()[index].id`, so the two orders differing saves a
  division as a different division: a 1/32 comes back as eight bars. Nothing in
  the patch can see it, because both directions go through
  `divisionFromBeats`.

Four more reorders were then written to the same shape, swapping two entries in
the filter responses, the LFO shapes, the routing shapes and the gate modes
without touching their enums. All four are now caught; all four would have
passed before.

| # | breakage | result |
|---|---|---|
| m57 | the generated ids all point at the first name ever kept | caught |
| m58 | the division menu is built in the opposite order to its table | **survived** |
| m59 | the source list is built without "none" in front | caught |
| m60 | the destination list is built without "none" in front | caught |
| m61 | an eleventh filter response is added to the list | caught |
| m62 | the drive curves are reversed against their enum | **survived** |
| m63 | off and on are the other way round | **survived** |
| m64 | a slope's cycling switch is inverted | caught |
| m65 | an LFO's retrigger switch can never be turned on | caught |
| m66 | `toEnum` goes round the clamp altogether | caught |
| m67 | the matrix starts one control later than it does | caught |
| m68 | a continuous control's range is given the wrong way round | caught |
| m69 | the wavetable list leaves out the first table | caught |
| m70 | the gate mode clamp goes round its own list's size | caught |
| m71 | the filter responses are reordered against their enum | caught after |
| m72 | two LFO shapes are swapped against their enum | caught after |
| m73 | two routing shapes are swapped against their enum | caught after |
| m74 | two gate modes are swapped against their enum | caught after |

### One claim that was not true, and the rule under it that nothing stated

The header and CLAUDE.md both say an id nobody recognises falls back to the
**first** entry of its list. `choiceFromId` does not do that: it returns -1, as
its own doc comment says. This is the same confusion HARDENING already records
in `Fx/Unit.h`, which claims the same thing and also does not do it.

Here the claim does hold, through the caller rather than the function, and the
route to it carries a rule that went unstated. `PanOne::setStateInformation`
reads an unrecognised id as a **number**, because version one wrote numbers in
these attributes and a project from it has to keep loading, and
`juce::String::getIntValue` gives zero for text that is not a number. Zero is
the first entry.

So the documented fallback holds for ids a number parser reads as zero, which
means ids that do not begin with a digit or a sign. An id beginning with a
digit would land on that digit instead: were "8bars" ever to stop being
recognised, it would arrive at entry 8 of its list rather than at entry 0.

Nothing is wrong today, and the reason is luck rather than design. The synced
LFO divisions, "1bar" through "8bars", are the only ids here that begin with a
digit, and the division list is also the only list whose own comment declares
it has no safe fallback at all, so nothing is lost there. Every other list is
now checked: 91 ids, none beginning with a character a number parser reads. The
header comment says what the code does instead of what it wishes it did.

### Mutation testing, final: 74 breakages, 74 caught

70 were run against the test as it was: **48 caught, 22 survived**, a score of
69 per cent on the largest header in the tree that has a test. All 22 are now
caught, along with four more written after the fix. Every broken copy compiled
with `run.sh`'s own flags, sanitizers and `-D_GLIBCXX_ASSERTIONS` included.

Two of the 22 were genuine no-ops rather than gaps and are recorded as such
above, m28 and m31, and both were pinned anyway because each is a guard whose
boundary nothing visited and both have a named fault behind them.

### Nothing in the header was wrong

No fault was found in `PanOneParams.h` itself. Every id is distinct, every
choice list is in its enum's order, every clamp matches its own list, the
matrix's plus one and minus one are right in both directions, the row count is
one past the last wired row, the pulse width is undone against the same 0.06
sweep `Synth/WaveBank.h` builds it with, and the filter envelope depth is
scaled against the eight octaves the cutoff destination declares.

What was wrong was the test, in one specific way worth naming: **every check of
a choice went out and came back through the same convention**, so it could not
tell a consistent mistake from a correct answer. The id round trip fed
`idOfChoice` straight into `choiceFromId` and so could not tell a pointer
comparison from a string comparison. The value round trip built its choice
values with `toIndex` and so only ever handed it exact integers. The list orders
were checked against nothing outside themselves. And two of its assertions were
made against a patch that already satisfied them.

### What is now proven that was not

- an id is found from a copy of its characters, 2872 of them, and not from a
  prefix or a pointer; a null id, an empty id, both ends of `idOfChoice`'s
  range and an empty list all behave
- every choice control rounds to the nearest entry from either side of it, and
  both clamps hold against its own list, which pins all five hand written
  counts
- every choice list agrees with the enum, the table or the bool its index is
  cast to, pinned by name at both ends so either side can still be reordered
  deliberately
- every division round trips, lands on the nearest entry two per cent either
  side, and a NaN or an infinity still lands inside the table
- a patch written twice through the same object loses the rows that were
  switched off, and fewer values than there are controls leaves the rest alone
- every list but the divisions can only fall back to its first entry
- a project from version one arrives with the folder and the drive out of
  circuit even when the patch it loads over had both; its square is a square
  and not a triangle; both oscillators are translated from their own shapes
  across all twelve mixed pairs; a shape it never wrote falls back to the saw;
  and twelve octaves of filter envelope is held to full depth
- each of the eleven editor groups starts on the control it should

---

## 2026-11-25: the warp mapping, which decides where a warped clip reads from

### What is being looked at

`Source/WarpMap.h`, 296 lines, and `Tests/WarpMapTest.cpp`, 603 of them.
Never audited here before.

It is picked for what a fault in it would sound like. Every path that moves a
marker or a clip's left edge goes back through `normaliseWarpMarkers`, and the
invariant it is there to restore, sorted and strictly increasing in both beat
and source, is what makes the mapping monotonic and invertible. A list that
breaks it makes a clip read backwards, which is a stutter, and it makes the
clip's own length in beats meaningless. `warpSourceAtSegment` is the audio
thread's half of it.

Chosen over the one remaining JUCE free header with no test at all,
`Fx/Unit.h`, because that header is not reachable: nothing in the tree
includes it and `Fx/Plugin.h`, the wrapper it is written for, does not exist
yet. Observations about it are recorded at the end of this entry so the night
that builds on it does not start from nothing.

### Mutation testing: 70 breakages, 50 caught

Each one compiled with the sanitizers exactly as `Tests/run.sh` has them, and
the harness checked that the unmutated header passes first.

| Where | Tried | Caught |
|---|---|---|
| `normaliseWarpMarkers` and its two spans | 20 | 14 |
| `warpFallbackSlope`, `warpStretchForSlope` | 6 | 5 |
| `warpSourceAtBeat` | 9 | 7 |
| `warpBeatAtSource` | 6 | 5 |
| `warpSlopeAtBeat` | 5 | 4 |
| `rebaseWarpMarkers` | 4 | 2 |
| `buildWarpSegments` | 10 | 8 |
| `warpSourceAtSegment` | 10 | 5 |

The twenty survivors and what each one is are in the next section. They are not
spread evenly, and the two clusters are the finding: everything to do with
where a clip sits in the arrangement, and everything to do with a marker list
that has just been rebased onto a new left edge.

### Nothing in the header was wrong

No fault was found in `WarpMap.h`. Every formula in it survived being attacked
from every direction tried, and the two places that read as suspicious on a
first pass turned out to be right:

- `warpSourceAtBeat` extrapolates the tail from the marker *before* the last
  one rather than from the last one itself, which looks like an off by one and
  is algebraically the same thing, because the segment's line passes through
  both. Written the other way (mutation S9) the test still passes, as it
  should.
- `warpSlopeAtBeat` reports the rate of the segment *after* a beat that lands
  exactly on a marker, not the one before it. That is the right way round for
  both of its callers, which ask at the point of a cut and then read forward
  from it.

The finding is in the test, and it was a large one.

### The gap: the audio thread's table was only ever checked at bar one

`buildWarpSegments` takes the clip's position in the arrangement as `startBeat`
and every segment it writes has to carry it, because `AudioEngine` looks the
table up at the arrangement's beat, not at a beat into the clip. Dropping that
one term (mutation G2) passed the entire test.

Every marker set in `WarpMapTest.cpp` was built at `startBeat` 0, where the
clip's origin and a beat into the clip are the same number. The one case that
did pass a non-zero origin, `testNoMarkers` at beat 8, has no markers at all,
so the loop that adds the origin never ran. `testSourceScale` does use beat 3,
and compares a scaled table against an unscaled one, so the same mistake was
present on both sides of its comparison and cancelled.

What it would have sounded like is why it is worth writing down. A warped clip
placed anywhere other than the very start of the arrangement would read the
right file at the wrong place, by exactly as many beats as the clip is along.
It still plays, still in time, still at the right speed: it just starts from
the wrong moment of the take. A clip at bar 1 is correct, which is where
anybody checking would put one.

The shape of it is the familiar one from `Synth/ModMatrix.h` last night. The
numbers all had attention and the frame they were measured in had none.

### Mutation testing: 70 breakages, 60 caught, 10 genuine no-ops

The harness is `Research/warp-mutations.py`, kept so the figures can be
reproduced and so the next night does not have to guess what was tried:

```
python3 Research/warp-mutations.py            every mutation
python3 Research/warp-mutations.py G2 R3      only those
```

It compiles each broken copy with the sanitizers exactly as `Tests/run.sh` has
them, and checks the unmutated header passes first.

| Where | Tried | Caught before | Caught after |
|---|---|---|---|
| `normaliseWarpMarkers` and its two spans | 20 | 14 | 20 |
| `warpFallbackSlope`, `warpStretchForSlope` | 6 | 5 | 5 |
| `warpSourceAtBeat` | 9 | 7 | 7 |
| `warpBeatAtSource` | 6 | 5 | 5 |
| `warpSlopeAtBeat` | 5 | 4 | 4 |
| `rebaseWarpMarkers` | 4 | 2 | 3 |
| `buildWarpSegments` | 10 | 8 | 9 |
| `warpSourceAtSegment` | 10 | 5 | 7 |

Six new sections close eleven of the twenty survivors.

### The other gaps that were closed

**A rebased marker list was never checked against the invariant.** `rebase`
is the one operation that can break it, because it moves the frame the markers
are measured in rather than the markers. Removing its call to
`normaliseWarpMarkers` altogether passed the whole test. The split check could
not see it: it compares read positions, and an unnormalised list still
describes the same piecewise line over the beats it looks at, because the
markers the new edge has swallowed sit at negative beats and the segment
through them is the original segment. The playlist's left trim is the caller
that would have felt it, because it asks whether the list came back empty and
hands the clip's stretch ratio the old reading rate if it did. A list that kept
its swallowed markers is never empty, so a trim past the last marker would have
changed the clip's speed. `testRebaseKeepsTheInvariant` asserts the invariant
on what comes back instead of the read positions.

**The cap on the marker count was a comment and nothing else.** It is there so
a corrupt or hostile project file cannot hand the audio thread a segment table
of any size it likes. Removing it, raising it, and putting it off by one all
passed: the largest marker set anywhere in the file was twenty four.

**Nothing said which of the two minimum spans guards which coordinate.** They
are different sizes for different reasons, and using each for the other's
coordinate passed. Every degenerate case in the file stacks markers exactly,
which a span of either size catches, and the random sets draw from continuous
distributions, so landing between 1e-5 and 1e-4 never happened in ten thousand
trials. The new case walks both spans in both coordinates, including exactly on
each one, which is usable, and including against the clip's left edge.

**The stable sort was being relied on and nothing could see it.** The survivor
of several markers on one beat is the first in the list, which is what makes
dragging a marker onto its neighbour leave the neighbour alone rather than
silently moving it. With two or three markers an unstable sort agrees, because
every implementation insertion sorts a list that short, so the cases already
present could not tell the difference. The new case stacks sixty four, where it
does not agree, and need not agree between one standard library and another:
that would be the same project warping differently on Windows and on Linux,
which is the fault `PanOneBreed.h` carries its own random number generator to
avoid.

**The audio thread's lookup was never handed an empty table.** Removing either
half of its guard passed. The null half matters because `data()` on an empty
vector may be null; the count half matters more, because with it gone the
cursor clamp resolves `count - 1` to -1 and the function reads one element
before the table, on the audio thread. Address sanitizer catches that the
moment anything calls it that way, and nothing did. Note that the two halves
need separate cases: calling it with an empty vector's `data()` exercises only
the null half, which is why the first attempt at this check did not bite.

### The ten survivors, and why each one is a no-op rather than a gap

Four are the same observation twice over: a boundary test at a beat that lands
exactly on a marker.

| | |
|---|---|
| S2 | `warpSourceAtBeat`'s `beat < b1` becomes `<=` |
| B2 | `warpBeatAtSource`'s `source < s1` becomes `<=` |
| A1 | `warpSourceAtSegment`'s cursor advance becomes strict |
| A9 | its walk back becomes non strict |

All four are no-ops in the answer. A segment's line passes through the marker
at its end by construction, so at a beat exactly on a marker both sides of the
boundary give the same number, and the cursor being one segment behind or ahead
at that instant changes nothing but which line is evaluated at a point the two
share. L1, the same change in `warpSlopeAtBeat`, is not a no-op in the value
but is one for both of its callers: cutting exactly on the last marker takes
the `i + 1 == markers.size()` arm either way, and cutting exactly on any
earlier marker leaves that marker's successors in the rebased list, so the rate
only sets the stretch ratio of a piece whose own markers govern its reading,
and `buildWarpSegments` scales the table to match whatever that ratio turns
out to be.

**R2, normalising a rebased list against the old left edge instead of the new
one, is a no-op because the mapping is monotonic.** A marker is after the new
edge in beats exactly when it is after it in the source, so the two tests drop
the same markers. They could differ only for a marker a hair past the edge in
beats and less than 1e-5 of a second past it in the source, which needs a rate
no performance has. Worth knowing rather than worth a contrived case.

**The remaining four are guards whose job is done somewhere else, and that is
the thing to write down.**

| | |
|---|---|
| F3 | `warpFallbackSlope`'s `max (1e-6, bpm)` |
| S6 | `warpSourceAtBeat`'s `max (1e-12, slope)` |
| G7 | `buildWarpSegments`' `max (1e-9, sourceScale)` |
| G8 | its `max (1e-12, fallbackSlope)` |

Removing any of them passes, and not because the test is weak. They cannot
fire. `AudioEngine::setBpm` clamps the tempo to 20 to 400 and `ProjectIO::load`
reads the project's tempo back through it, so no tempo near zero reaches here.
`ProjectIO::load` clamps every clip's stretch ratio to 0.1 to 10, and that
ratio is the only thing ever passed as `sourceScale`. `fallbackSlope` is always
the return of `warpFallbackSlope`, which clamps both of its own inputs before
dividing, so it is always positive. And `slope` inside the walk is positive for
any normalised list, which every caller passes, since normalisation is what
makes the list strictly increasing in both coordinates.

So the warp map's own guards are a second line and not the first. Anybody
tempted to take the clamps out of `ProjectIO::load` or `setBpm` should know
that these are what would be left, and that nothing in `Tests/` would notice
them starting to matter. Testing them here would be testing the formulas rather
than the property, so they are recorded instead.

### A note on Fx/Unit.h, which is the remaining untested header

`Source/Fx/Unit.h` is the only JUCE free header in `Source` with no test, and
it was passed over because nothing reaches it: no file in the tree includes it,
and `Fx/Plugin.h`, the wrapper it exists to feed, has not been written. It
landed on 23 October and has not been touched since. Three things noticed while
reading it, for whoever builds on it:

- The class comment says an id nobody recognises "lands there", meaning the
  first entry of the choice list, which is the rule `PanOneParams.h` follows.
  Nothing in the file does that. `choiceFromId` returns -1, as its own doc
  comment says, and the only thing that turns -1 into 0 is `toIndex`. So the
  promise holds only for callers that route every stored id through `toIndex`,
  and the first effect that reads `choiceFromId` directly into a patch field
  will store -1 in it. In `Synth/ModMatrix.h` a -1 is deliberate and means the
  routing is dropped; here it means a choice that does not exist.
- `Table::pick` takes the list's size minus one as the control's maximum.
  `size()` is unsigned, so an empty list gives `SIZE_MAX` cast to float rather
  than an error.
- `toIndex (value, 0)` returns -1 for the same reason.

None of it can be heard today. It is written down so the night that wires the
first effect through this header starts from here.

---

## 2026-11-24: the modulation matrix, which decides what every patch is wired to

### What is being looked at

`Source/Synth/ModMatrix.h`, 548 lines, and `Tests/ModMatrixTest.cpp`, 745 of
them. Never audited here before, and the thinnest test to source ratio of
anything JUCE free that is not pure data.

It is picked for what a fault in it would do rather than for its size. A
routing is saved in an `.ahp` and in every PAN One patch, it is evaluated per
sample on the audio thread, and the whole argument for naming sources and
destinations rather than numbering them is that the failure mode here is a
patch that loads, plays, and is wrong. Nothing in it can fail loudly.

Started on the 21st and finished on the 24th: the first night got as far as
picking the target and was cut off before it broke anything.

### Mutation testing: 50 breakages, 37 caught

Each one compiled with the sanitizers exactly as `Tests/run.sh` has them, and
the harness verified that the unmutated header passes first. Several died on a
sanitizer rather than on a comparison, which is the usual reminder that a plain
`-O2` harness would have called them survivors.

| Where | Tried | Caught |
|---|---|---|
| `shaped`, the clamps and the four shapes | 10 | 10 |
| `evaluate` | 14 | 11 |
| `apply` | 6 | 5 |
| the id lookups | 7 | 6 |
| `Patch`: `add`, `clear`, `isWired`, `anyRouteTo` | 8 | 4 |
| the source and destination tables | 5 | 2 |

`shaped` is covered as well as a function that size can be. Every one of its
ten breakages died, including the two the file's own comments warn about:
folding a bipolar source up by taking its absolute value, and applying a
transform to a source that is already in that polarity.

The thirteen survivors are not spread evenly. Four of them are every single
breakage of `anyRouteTo`, and that is where the finding is.

### The fault: a row switched off still counted as a routing

`Patch::anyRouteTo` answered yes for a row whose own on/off control was off.

That function has exactly one caller, and it is the worst possible one to be
wrong for. `Synth/Voice.h` asks it whether anything drives the gate, and opens
the gate from the amplitude envelope when nothing does, so that an instrument
nobody has patched still makes a sound. A switched off row pointed at the gate
therefore took the envelope away and put the matrix sum in its place, and
`evaluate` skips a switched off row, so that sum is nothing. The gate sits in
series with everything the voice produces.

Measured through the real voice rather than read off the source, because the
size of it is the point. The patch is the same in all three renders, and the
routing is env 1 at full depth on the gate, which is what the default already
does, so the only difference between the first two is whether the row exists:

| | loudest tenth of a second |
|---|---|
| no gate routing at all | 0.160530 |
| the routing switched on | 0.160530 |
| the same routing switched off | 0.000000 |

Not quieter. Silent. And a row's on/off is one of the 240 saved parameters, so
a host can automate it: this is a thing that moves while somebody is playing,
and the only thing on screen to explain the silence would be a row they had
just turned off.

The fix is that `anyRouteTo` now applies the same three tests `evaluate`
applies, in the same order, so the two cannot disagree about which rows are
live. The bound on the source is part of that: a row pointing at a source this
version has never heard of drives nothing, and `evaluate` already read it that
way. `evaluate` itself was right throughout; every one of its breakages that
involved `enabled` died on the existing test.

### Why nothing had caught it

`anyRouteTo` had no check pointed at it. Not a weak one: none. The word
`anyRouteTo` did not appear in `ModMatrixTest.cpp`, which is why all four of
its breakages survived, and the one place that does exercise the behaviour
end to end, `VoiceTest::theGateDefaultYields`, builds its gate routings with
`Patch::add`, which leaves `enabled` at its default of true.

So the gap was not in the arithmetic anybody thought to check. It was a
function whose answer is a yes or a no, in a file where everything else
produces a number, and the numbers had all the attention.

### The second finding: a wider fuzz was a weaker one

`nothingInAPatchCanBreakIt` draws row indices from minus two thousand to two
thousand over twenty thousand trials, and it looks like thorough coverage of
the bounds. It is not. An off by one in a bound admits exactly one index, so
for a row to reach the source bound at all its source has to land on that one
value **and** its destination has to land anywhere inside the table at the
same time: two independent draws of about one in four thousand. That works out
at 0.69 rows in a whole run, and the destination bound at 0.47.

Which is to say the suite caught those two off by ones on a coin toss, and on
the run that matters it lost. Both survived. Narrowing the draw to plus or
minus forty killed both immediately, which is the measurement that settles it:

| index range | the source bound off by one | the destination bound off by one |
|---|---|---|
| plus or minus 2000 | survived | survived |
| plus or minus 40 | caught, on a sanitizer | caught, on a sanitizer |

**A wider fuzz is not a stronger one when what it has to hit is a single exact
value.** The range is drawn narrow four times in five now, with the wide draw
kept for what it is actually good at, which is arithmetic that overflows rather
than arithmetic that is off by one, and the exact edges are tried deliberately
in a check of their own rather than left to arrive.

The same gap, in a plainer form, is why the off by ones in `apply` and
`sourceId` survived: both are only ever called with hand picked indices, and
nobody had picked the first index past the end.

### The third finding: two columns of the tables that nothing read

The existing check on `apply` compares against the range it reads out of the
same table it is testing, so halving the cutoff's declared range survived the
whole file, and with it every saved patch's filter sweep. Declaring an envelope
bipolar survived too: it halves the movement of every routing from that
envelope that asked to be bipolar, and the envelope still looks and sounds like
an envelope.

Neither can be derived from anything, so both are now pinned by name, the way
`PanOneParamsTest` pins the presets, and the check says in its own comment that
this is a pin and not a proof: it does not show the numbers are right, it makes
changing one a deliberate act that appears in a diff.

And swapping the ids of two destinations survived, which is precisely the
failure the whole file exists to prevent: every id still resolves to an index
that resolves back to the same id, nothing is duplicated or empty, and every
patch anybody saved now modulates the other oscillator. What does change is
that the row reading "Osc 1 pitch" carries the id `osc2pitch`, so the menu and
the project file have stopped agreeing. Where an id carries a number the name
now has to carry the same one, which catches any swap inside a numbered family,
and those are the only swaps a copy and paste produces.

### Mutation testing again: 54 breakages, 53 caught

Four of the original fifty had to be rewritten against the fixed
`anyRouteTo`, and four more were added aimed at the fix itself, including the
shipped fault as a deliberate regression.

| Where | Tried | Caught | Before |
|---|---|---|---|
| `shaped` | 10 | 10 | 10 |
| `evaluate` | 14 | 14 | 11 |
| `apply` | 6 | 6 | 5 |
| the id lookups | 7 | 7 | 6 |
| `Patch`, `anyRouteTo` included | 12 | 11 | 4 of 8 |
| the tables | 5 | 5 | 2 |

### The survivors, and both are genuine no-ops

**`Patch::clear` clearing only the rows in use rather than all of them.** The
rows above `count` keep whatever they held, and nothing can read them: both
readers stop at the count, and `add` overwrites a row before it is used.
`clear()` also had no caller anywhere in `Source`, so it is unreachable twice
over. Not a gap, and not worth a check: a test for it would be asserting
something about memory nothing looks at.

**The `destination < 0` half of `anyRouteTo`'s guard.** Remove it and nothing
anywhere notices, because `isWired()` requires a row's destination to be at
least zero, so no row can ever equal a negative argument however the generated
patches are built. Genuinely unreachable, and it stays because the two halves
of one bound belong together.

The null source array check in `evaluate` reads like a third of these and is
not. A count of nothing already refuses every row through the bound on its own
source, so the check looks like dead code, and it is the only thing standing
between a caller whose count and pointer disagree and a null dereference on
the audio thread. There is now a case for exactly that.

### What the auditor found, because this is the part worth keeping

The fix was handed to the auditor before merging, the way CLAUDE.md says
anything touching the audio thread has to be. It could not break the fix:
`enabled` is the right direction, nothing depends on the old answer,
`PanOneBreed` and `PanOneParams` already agreed with the new one, and nothing
on the audio thread was made unsafe. What it did break was four of the checks
written to close the gaps, and the shape is the same one in all four:

**A new check aimed at a bound, placed where it cannot reach that bound.**
`theBoundsAreTriedAtTheirEdge` had a row with both ends one past the end at
once. The tests run in order, so the row was refused on its destination and
the source bound was never reached: an off by one there is a heap overflow and
it survived the whole suite. One end on its bound at a time, with the other
well inside, kills it.

**The new guard tried fifty past its edge and never on it.** The row with a
source that does not exist used `numSources() + 50`. An off by one admits
exactly one index, so two mutations of the one line the fix adds survived,
including the one that counts destinations instead of sources, which is the
shipped fault resurrected by a different route.

**The stale row placed nineteen rows beyond the bound it pins.** Written at
`routes[20]` with a count of one, so walking one row too far reads
`routes[1]` and finds nothing. Written at `routes[count]` it dies.

**A bit for bit comparison between two patches differing in two things.** The
switched off render also set envelope 4, and matched only because nothing
reads an envelope no live row points at. It compares against the same patch
with its matrix emptied now, which is what the comment always claimed.

Which is the same lesson as the fuzz width, three more times: it is not enough
to aim a check at a bound, it has to be placed where the bound is the only
thing that can refuse it. A check one index or one row away from what it is
testing passes for the wrong reason, and reads in the diff exactly like one
that works.

It also caught a claim in this entry that did not reproduce, now corrected
above, and it was right that the figures through the voice came from a harness
that was not in the repository. They are `Tests/ModMatrixGateProbe.cpp` now.

### Mutation testing, final: 61 breakages, 59 caught

The seven the auditor wrote are included. The two survivors are the two
no-ops above.

### Re-run from a cold start, which found two more of the same shape

The audit above was run against the strengthened file a second time, from a
separately written set of 48 breakages, by somebody who had the mutation
results and the diff but not the session that produced them. Five survived
rather than two, and the three extra are:

**A via on the edge of a short array.** `evaluate` bounds a via twice, once
against the source table and once against the length of the array the caller
handed over, and the existing case put a via one past the end of the **whole**
table. There the table bound refuses the row whatever the array bound says,
so an off by one in the array bound reads as covered and is a heap overflow on
the audio thread. A short array is the only place the array bound is the one
doing the refusing, and the short array case had a row on its source bound and
one on its destination bound and none on its via. Closed, and the check also
pins what an unresolvable via does, which is to be ignored rather than to
scale its row to nothing: the row stands at full depth.

This is the auditor's own finding from this entry for the fourth time, in the
one column it had not been applied to. A bound checked twice needs a case
where each check is the only one that can refuse the row, not one case for the
pair.

**The null destination array check had no case, where the source one did.**
The two are mirrors, and the argument written above for the source check, that
a count of nothing already refuses every row so only a disagreeing count and
pointer reach it, is word for word the argument for the destination check.
One got a case and the other did not. Closed with the mirror of it.

**`rows = patch.count < maxRoutes ? patch.count : maxRoutes` with `<=` for
`<`.** A third no-op, and a cleaner one than either above: both forms are
`min` of the same two numbers, so no input distinguishes them.

Nothing in the fix itself failed the second pass, and the two no-ops it
recorded were confirmed independently: `Patch::clear` still has no caller
anywhere in `Source`, and `isWired()` still makes `anyRouteTo`'s negative
guard unreachable.

### Mutation testing, truly final: 63 breakages, 60 caught

The three survivors are the two no-ops the first pass recorded plus the `min`
one above. Every bound in the file now has a case where that bound is the only
thing refusing the row.

---

## 2026-11-20: the transform every spectral measurement is taken through

### What is being looked at

`Source/RealFFT.h`, which has never appeared in this log. It is picked for
leverage rather than for suspicion.

It is JUCE free, it is 184 lines of pure arithmetic, and it is used in two
different ways that both matter:

- In the studio, `Synth/WaveBank.h` takes the spectrum of every waveform it
  defines as a function of phase by transforming it, and `Synth/WaveTable.h`
  builds every mipmap level of every wavetable by inverse transforming a
  spectrum. So every band limited wavetable the instrument ships with comes
  out of this file. `Spectrogram.h` runs its analysis and its resynthesis
  through it too.
- In `Tests/`, it is the measuring instrument. Nine test files take a
  spectrum through it: `WaveBankTest`, `WaveTableTest`, `SaturatorTest`,
  `TiltTest`, `DitherTest`, `GainRampTest`, `ClipFadeTest` and two probes.
  Several of the measured figures quoted in CLAUDE.md are readings taken
  through this transform.

That second use is the reason to audit it ahead of something more obviously
dangerous. A fault here would not read as a fault: it would move the
wavetables and move the measurements of the wavetables in the same direction
at the same time, and the checks would still pass. It is the exact shape this
project keeps meeting, a number that is present, plausible and wrong, sitting
under the instrument that reads the numbers.

### Mutation testing: 44 breakages, 38 caught

Each one compiled with the sanitizers exactly as `Tests/run.sh` has them, and
the harness verified that the unmutated header passes first.

The forward path is covered about as well as a transform can be, and the
reason is one check: `agreesWithTheDefinition` computes the same answer from
the defining sum and compares. Every one of the 16 breakages of `transform`
and `forward` died, including three that died on a sanitizer rather than on a
comparison, which is the reminder that a plain `-O2` mutation harness would
have reported them as survivors:

| Where | Tried | Caught |
|---|---|---|
| `transform`, the bit reversal and the butterflies | 15 | 15 |
| `forward` | 5 | 5 |
| `setSize`, the twiddle table and the scratch | 7 | 7 |
| `setSize`, the refusal of an impossible size | 4 | 3 |
| `inverse` | 13 | 8 |

All six survivors are in `inverse` or in `setSize`'s refusal, and they split
three and three.

### Three survivors that are real gaps

**`inverse` was never run on a transform whose scratch was cold.** Making the
mirror loop start at 2 instead of 1, so the lowest mirrored bin is never
written, survived the whole file. So did stopping it one bin early. The reason
is that the only check that exercised `inverse` at all was the round trip, and
a round trip calls `forward` first, which leaves the complete spectrum sitting
in the very `scratch` buffer the rebuild is supposed to fill. A bin the
rebuild skips is already correct from the call before it, so the test cannot
see the omission.

That is not an academic gap, because the production path is the other one.
`Synth/WaveTable.h` builds every mipmap level of every wavetable by handing
`inverse` a spectrum it assembled itself, harmonic by harmonic, and never
calls `forward` at all.

Measured rather than argued, because the first version of this paragraph
reasoned that the skipped bin would carry the previous frame's value and that
is not what happens. A table built the way `WaveTable` builds one, three
frames through one transform, asking for a fundamental of 1.0: the shipped
header gives 1.0000, 1.0000, 1.0000, and under the skip-bin-one breakage it
gives 0.0000, 0.0000, 0.0001. The fundamental is simply absent. What sits in
that slot after the first call is not the previous frame's spectrum but
whatever that call's butterflies left there, which measures as nothing in
particular.

So every wavetable the instrument ships with would have been built with no
fundamental at all, which is not subtle: it is the bottom missing from every
patch. And the suite stayed green, because the only check that reached
`inverse` reached it through a `forward` that had already written the answer
into the buffer.

**A refused size leaves a transform that was already usable running at the old
length.** The guard in `setSize` sets `n = 0` before returning. Removing that
one line, so a rejected size merely returns, survived: the existing check only
ever constructs a fresh object, where `n` is already 0 and nothing had to
clear it. Reuse of one transform across sizes is exactly what
`Spectrogram::prepare` does, and it decides whether the size was accepted by
comparing `fft.getSize()` against what it asked for.

### Three survivors that are genuine no-ops, and one of them is a finding

Keeping the imaginary part of the direct current bin, keeping the imaginary
part of the Nyquist bin, and letting the mirror loop run through Nyquist all
survived, and all three really do nothing. Verified rather than reasoned: the
shipped rebuild and each variant were run over 200 random spectra at sizes 2,
4, 8, 64 and 256, with imaginary parts deliberately placed on both of the bins
that cannot have one, and the outputs agreed to the last bit. The mirror case
is an ordering accident, since the write at Nyquist is overwritten immediately
afterwards.

The two bins are the finding. `theOutputIsRealWhateverTheBinsSay` was written
to assert that an imaginary part on either of them is dropped rather than
leaking through as a phantom, and it cannot fail in that direction, because
that is not what delivers the guarantee. `inverse` takes `.real()` of every
sample on the way out, and a purely imaginary component on direct current or
on Nyquist contributes nothing to the real part of any sample: both have real
basis functions, 1 and (-1) to the i. So the output was always going to be the
nearest real spectrum whatever those two lines did. The header's comment
credits the two assignments with the result and is the same shape of fault
this project keeps finding in its own comments: not wrong about the behaviour,
wrong about the mechanism, which is how the next person deletes the line that
is load bearing and keeps the one that is not.

### Also uncovered, found while reading for the mutations

The production sizes were outside the tested range in both directions. The
comparison against the defining sum stopped at 1024 and the round trip at
2048, while `inverse` runs at 512 up to 8192 for every wavetable level and
`forward` runs at 16384 for every waveform `Synth/WaveBank.h` defines as a
function of phase. Neither production extreme was exercised at all.

### What was written

- **`theInverseAgreesWithTheDefinition`.** The inverse compared against
  additive synthesis: the real inverse transform written out as its sum of
  cosines and sines, in terms of only the bins a caller supplies, so the
  reference has no mirroring step of its own to agree with the code about. A
  reference that rebuilt the upper half the same way `inverse` does would agree
  with it about the one thing most likely to be wrong. Run at seven sizes from
  2 to 1024 and from three callers: a transform used for nothing else, one that
  has just run a `forward`, and one that has just run another `inverse`, which
  is what `WaveTable` does on every frame after the first.
- **`oneHarmonicComesBackAtTheAmplitudeItAsksFor`.** The convention
  `Synth/WaveTable.h` builds every wavetable on, that a harmonic of amplitude
  A at bin h is a bin of A * n / 2, asserted against the transform that owns it
  rather than only against the table that comes out of it. At two sizes, four
  harmonics and three phases.
- **`theProductionSizesAreCovered`.** 512 to 16384, which is where the studio
  actually runs and where this file used to stop at 2048. Four partials with a
  known closed form, checked for amplitude, phase and what spilled anywhere
  else. Against a closed form rather than the direct sum because the direct sum
  at 16384 is a hundred million trigonometric calls, and a handful of partials
  still drives every pass of butterflies at the real length.
- **`aRefusedSizeClearsATransformThatWorked`.** A usable transform handed six
  impossible sizes in turn, each time checked for a cleared size and bin count,
  called into to prove it is safe, and set up again.
- **`oneTransformReusedAcrossSizesMatchesAFreshOne`.** `Spectrogram::prepare`'s
  arrangement: one transform set to seven lengths in an order that grows,
  shrinks and grows again, required to agree bit for bit with a fresh
  transform of the same length, forward and inverse.

`theOutputIsRealWhateverTheBinsSay` is kept and its comment now says what it
can and cannot see, since two of the survivors proved it is not a check on the
lines it reads like a check on.

The whole file still builds and runs in a little over three seconds with the
sanitizers on.

### Mutation testing again, against the stronger file

The same 44 breakages: **41 caught, 3 survived**, and the three are the three
that were verified to do nothing. Both of the skipped-bin breakages and the
one that left a refused size in place now die on a comparison rather than on a
sanitizer, which is the right way round for arithmetic.

### One comment corrected rather than made true

The doc comment on `inverse` credited the two assignments that drop the
imaginary part of direct current and Nyquist with making the output real. They
do not, `.real()` on the way out does, and the comment now says so and says why
the distinction is worth the paragraph: a reader who believes those two lines
are the guarantee, and who is later told that the rebuild already makes the
spectrum Hermitian so taking the real part is redundant, deletes the line that
is load bearing and keeps the two that are not.

### What is now proven that was not

- The inverse transform is correct against an independent closed form, from a
  cold transform and from a dirty one, which is the arrangement every wavetable
  in the instrument is built in and the one arrangement nothing checked.
- The transform is correct at the lengths the studio runs it at, rather than
  only up to an eighth of the longest.
- The scaling convention `WaveTable` depends on is pinned in the file that
  owns it.
- A size that cannot work leaves no usable transform behind, on reuse as well
  as on construction.

### Nothing in it was wrong

No fault was found in `RealFFT.h`. The forward path was already covered about
as well as a transform can be, by the one check that compares against the
defining sum, and the arithmetic is right at every size tried. What was wrong
was the coverage of the inverse and one comment's account of its own
mechanism.

---

## 2026-11-19: the voice pool, and the panic that was only as fast as the patch

**Target.** `Source/VoiceAllocator.h`, its test, and the one caller that reads
it, `PanOne::handle`, which led into `AudioEngine::scheduleMidi`.

Picked because a mechanical mutation sweep of the allocator left survivors, and
because reading the caller in order to judge those survivors found two
mechanisms wired to nothing: the steal report the allocator computes and
documents, which `PanOne` assigns to a variable and never reads, and
`Synth::Voice::kill()`, which carries a comment saying what it is for and had
no caller anywhere in `Source`.

**Two real faults were found and fixed. Both are audible and neither announces
itself.**

### Fault one: a chord held across a loop point was killed at the loop point

`AudioEngine::scheduleMidi` silenced everything whenever the play head stopped,
jumped **or wrapped**. `sendAllOff` was `jumped || wrapped || (wasRunning && !
isRunning)`, and `wrapped` is set every time the loop comes round, and also
when an arrangement with no loop range plays past its last bar, because
`loopTo` falls back to the song end.

What it cost, in the order somebody would notice:

- `stopTrackedNotes (slot, true, true)` passes `includeLive = true`, so a chord
  held on a controller while a looping arrangement plays was handed note offs
  at the loop point and nothing brought it back. Playing along with a loop is
  the ordinary way to use one.
- The MIDI recorder reads the live input rather than what the engine schedules,
  so a pad held across the wrap was cut in the monitoring and ran straight
  through the wrap in the take. What was heard and what was recorded disagreed,
  which is the thing this studio is least willing to be wrong about.
- Controller 64 went out at every wrap and nothing anywhere tracks the pedal's
  real position, so holding the pedal down through a loop point turned sustain
  off for the rest of that pass.

**The part worth keeping is that this needed no specification to find.**
`audioDeviceIOCallbackWithContext` already says, in two comments 33 lines apart
and about this same wrap, that a wrap is a continuation: it is why the delay
compensation buffers are not dropped there, and why the gain ramps are not
stepped there. Both guard on `jumped` alone. The MIDI half of the same callback
folded `wrapped` in with `jumped` and contradicted both of them. A comment that
says the opposite of the code, in the same function as the code.

### Fault two: the two channel mode messages were one branch

`PanOne::handle` had `else if (message.isAllNotesOff() ||
message.isAllSoundOff())` and gave both the same gentle answer, releasing every
voice. The MIDI 1.0 Detailed Specification, version 4.2.1, MMA document 96.1-4,
gives them different behaviour, and the reason there are two messages at all is
the difference:

- All Notes Off "should force voices to go to the release stage of the
  envelope, and not terminate the sound of the notes abruptly" (Appendix, "Hold
  Pedal and 'All Notes Off'", p. A-5). The code already did this and it was
  right.
- All Sound Off turns off all notes currently on and sets "their volume
  envelopes to zero as soon as possible" ("Channel Mode Messages", p. 25). The
  code did not do this. Controller 120 was added to the specification after
  controller 123 precisely because All Notes Off is not allowed to be abrupt.

So the studio's panic was only ever as fast as the patch. `AudioEngine` sends
the pedal up, then All Notes Off, then All Sound Off, which is the right
sequence; the last message in it did nothing. On a pad with a four second
release, asking for silence gave four seconds of pad.

And the escalation it was supposed to feed had been hollowed out from the other
end. Pressing Stop a second time is documented in `MainComponent` as the panic
button, for plugins that drone on regardless of note offs. The first press
already sent the harshest message there is, so the second press had nothing
left to escalate to.

Worth noting what was **not** true, because the first version of this writeup
said it and an audit took it out. "A hosted VST3 instrument is chopped dead at
every loop wrap" is too strong. JUCE 9.0.3's VST3 host turns a controller
message into a parameter change or drops it, VST3 has no All Notes Off event,
and JUCE built plugins on `juce::Synthesiser` make the same conflation this
code did, so they are gentle too. The instruments that really would have been
cut are Audio Units and LV2, where the bytes are forwarded. The fault at the
wrap is in the note offs, which reach everything, not in the channel mode
messages, which may reach nothing. A plausible number in the argument rather
than in the signal, which is the shape this file keeps recording.

### What was changed

`Source/TransportSilence.h` is new and is the whole of the decision: four
booleans in, five messages out, no JUCE. It is a header of its own for the
reason `LatencyGraph.h` and `RecordAlign.h` are. The decision lived in the
device callback where nothing could reach it, and three faults were living in
it undisturbed, which is the same post mortem CLAUDE.md already records about
`finishAudioRecording`: the figure was in the window, where nothing tests it.

The table: a wrap gets note offs for the clip notes and nothing else, because a
clip note whose off beat lies past the loop end never reaches its off and would
hang, and everything else sounding is a continuation. A stop or a jump gets the
pedal up, note offs for everything tracked, and All Notes Off behind them for
notes the engine is not tracking, which is what a hosted arpeggiator may be
holding by itself. Only a panic gets All Sound Off.

`PanOne` now gives the two messages the two answers, and All Sound Off reaches
for `Synth::Voice::kill()`, which is what it was written for.
`VoiceAllocator::allSoundOff` is the other half of that and is not optional:
silencing the voices without telling the pool leaves it believing sixteen
silent voices are still sounding, so the next chord steals rather than finding
them free, and the symptom turns up on the chord after the one that caused it.

### Mutation testing

All figures from the same harness, so they can be compared. Mutants that do not
compile are not counted.

| | survivors | of |
|---|---|---|
| `VoiceAllocator.h`, as it stood, with the suite's flags as they stood | 14 | 57 |
| the same, with `-D_GLIBCXX_ASSERTIONS` added and nothing else changed | 11 | 57 |
| the same, with tonight's tests | 10 | 57 |
| `TransportSilence.h` with its new test | 0 | 33 |

**Three of those survivors were not survivors.** `-D_GLIBCXX_ASSERTIONS` makes
the subscript on `std::array` a checked one, and the sanitizers cannot do this:
an array that is a member of an object lives inside that object's own
allocation, so reading one past the end of it reads the next member and address
sanitizer has nothing to complain about. Writing past the end of the whole
object it does catch, and that difference is what decides which of these hide.

The three the flag caught, named exactly, because the first version of this
entry got them wrong and an audit measured them:

- the retrigger loop in `noteOn`, `i < NumVoices` to `i <= NumVoices`
- the same off by one in `findOldest`
- `index >= NumVoices` to `index > NumVoices`, the bounds guard in
  `voiceFinished`

The same off by one in `findSilent` is **not** among them: it was already
caught, without the flag, against the old test. That is not luck and it is the
useful part. `findSilent` returning `NumVoices` makes `noteOn` **write**
`voices[NumVoices]`, which is past the end of the whole object and which
address sanitizer sees. `findOldest` and the retrigger loop only **read**
`voices[NumVoices]`, which lands inside the `counter` member sitting after the
array and is invisible. So the same mistake in three loops hides in two of them
and not the third, which is a poor thing to be relying on.

The flag is now in `Tests/run.sh` and all fifty one tests pass with it.

This is the second time this project has been caught by exactly this. CLAUDE.md
already records four deliberate breakages of bounds checks that looked like
survivors and were out of bounds reads the suite caught. Those were in buffers
the sanitizer can see. A member array is not, and the note in CLAUDE.md was not
enough on its own to find that out.

**One survivor was a real gap in the test, and it was the steal policy itself.**
Changing `findOldest (true)` to `findOldest (false)` at the first fallback
collapses the search to a single pass over everything sounding. The documented
policy prefers a voice that is already fading over one the player is holding
down, whatever their ages; the mutant takes the oldest sounding voice of any
kind. `theOldestReleasingVoiceGoesFirst` released the two **oldest** voices, so
the longest releasing voice and the oldest voice of any kind were the same
voice and the two halves of the policy could not be told apart.
`aFadingVoiceGoesBeforeAHeldOneHoweverYoungItIs` releases the **newest** voice
instead, which is the case where the two answers differ. The audible difference
is a note the player is still holding being cut while something was already
fading away.

**The ten that remain are genuine no-ops.** Said individually, because "no-op"
said in bulk is how a gap hides:

- `none = -1` to `-2`. The value is never exposed as a number. Every reader
  either compares it against `none` itself or tests it for being negative, and
  it is only ever returned at all when the pool has no voices.
- `Voice::startedAt`'s default, to 1 or to minus one. Only read on a voice that
  is sounding, and every voice that starts sounding overwrites it from the
  counter. `findOldest` skips the rest.
- `counter`'s initial value in `reset` and in the member initialiser, to 1 or to
  minus one. Only the order of the numbers matters, never the numbers. Minus
  one on an unsigned counter wraps to zero on the first note and counts up from
  there, so the order survives even that.
- `oldest`'s initial value in `findOldest`, to 1 or to minus one. Dead: `best ==
  none` short circuits on the first qualifying voice and sets both.
- `v.startedAt < oldest` to `<=`. Two sounding voices can never share an age, so
  the tie this changes cannot arise. That was an assumption when the sweep found
  it and it is an assertion now: `invariantsHold` checks that no two sounding
  voices share a `startedAt`, after every one of the fifty thousand random
  events. A mutation sweep cannot tell a tie that is impossible from one that is
  untested, so the invariant is what makes the judgement checkable rather than
  argued.

### The flag found one more thing, in a test nobody was looking at

`main` was already failing CI when this branch started, on `TunerTest`, and
adding `-D_GLIBCXX_ASSERTIONS` made it fail nearly every time rather than
sometimes. That is worth separating out, because the flag is not the fault.

The tuner's tear check runs a writer thread against a reader and, at a capacity
meeting the stated requirement, asserts that at least one snapshot is accepted.
Without that, the check above it is satisfied by a bound that refuses
everything, which is a tuner that never shows a note. The loop ran until the
**writer** had written a fixed amount, and the comment above it said that this
"makes this slower rather than flaky" on a machine that schedules the two
threads unevenly.

It does the opposite, and the comment is the thing that was wrong. The writer
is the thread nothing ever slows down. Anything that slows the reader, a loaded
runner with two cores, a sanitizer, a bounds check inside the copy, lets the
writer spend the whole budget while the reader accepts nothing, and the check
fails against a ring that is working perfectly. Measured here, the accepted
count went 517, then 2, then 19 across three runs of the same binary, and zero
on the runner.

Bounded by the reader instead, it runs until 32 snapshots have been accepted,
with a cap on attempts so that a writer which never starts fails the check
rather than hanging the suite. 621 and 1144 attempts on two runs, against a cap
of fifty million.

The general form is worth more than the fix. **A threaded check whose budget is
spent by the thread it is not measuring is a check about the machine.** It
passed on fast hardware for a day and was red on the runner the whole time,
which is also why a red test on `main` should not be left to stand: this one
had been failing since the morning and the next thing to go red would have had
nothing to stand out against.

### What is proven, and what is still only reasoned

The table is proven. Beyond the 33 mechanical mutants, an audit hand built five
semantic mutations the sweep cannot generate, including the one that caused the
original fault, putting the wrap branch ahead of the stop branch so the flags
accumulate again. All five were caught.

**The wiring is not proven, and nothing in `Tests/` can see it**, because
nothing there compiles `AudioEngine.cpp`. Named breakages that leave all fifty
one tests green, so that this is a known gap rather than a vague one:

- swapping the two arguments of `stopTrackedNotes (slot, silence.liveNoteOffs,
  silence.clipNoteOffs)`, which on a wrap sends live note offs and no clip note
  offs: exactly the fault this night removed, put back
- deleting the `if (silence.allSoundOff)` line, which hollows the escalation out
  again
- `&&` for `||` in the guard above the channel mode loop, after which a stop
  sends no channel mode message at all

This is the same gap the fader law night recorded as "nothing executes the
migration's wiring", and the remedy that worked there was a small harness
stubbing the handful of JUCE calls it needed. Here that is
`juce::MidiBuffer::addEvent` and the three `MidiMessage` factories, and
`Tests/juce-stub` is already the precedent. Left for a later night rather than
done badly at the end of this one.

### Not fixed, and recorded in BACKLOG.md

Four things, all found by auditing this work and all deliberately left:

- **A transport edge lost to a failed try lock.** The edges are computed
  outside the graph lock, so a stop landing in the same block as a plugin being
  loaded can leave a clip note sounding until somebody finds the panic button.
  `panicRequest` is consumed inside the lock and is the shape the others want.
  Concurrency rather than policy, and worth reviewing on its own.
- **The sustain pedal is not modelled at all.** It is why neither answer at the
  loop wrap is right, and why the symptom moved rather than went away.
- **`unloadInstrument` reaches for the engine's panic**, which now cuts rather
  than releases, so unloading a plugin on one channel silences a sounding note
  on another. New as of tonight, and the fix is in `MainComponent.cpp`, which an
  open pull request is already changing.
- **Nothing fades a stolen voice, and now nothing fades a killed one either.**
  Measured, `Voice::kill()` steps up to 0.234 of full scale at the voice output.
  The allocator has computed and documented `stolenFrom` for exactly this since
  it was written and `PanOne::handle` has never read it, so a steal already cuts
  without a ramp. The steal is the common case and the panic is the rare one, so
  the ramp belongs with the steal, which is a change of its own.

## 2026-11-14: the swing half of the groove, which is a number other studios own

### What is being looked at

`Source/Groove.h`, 351 lines, and `Tests/GrooveTest.cpp`, 414 lines, which
covers it. A priority 2 target: a test suspected of being weaker than it looks.

Picked for three reasons. It is now the thinnest cover of any arithmetic
header here that no night has audited and no open pull request is changing:
351 lines of source to 414 of test, where the ratio elsewhere runs from two to
four. `Groove.h` grew by 264 lines in the feel merge and `Tests/GrooveTest.cpp`
was not touched in that merge at all, so whatever it was missing before, it is
missing over a larger header now. And a swing percentage is a claim about
agreement with every other studio that reports one, which is the shape of
number this project has been wrong about before.

The feel half, `Source/GrooveTemplate.h` and `Tests/GrooveTemplateTest.cpp`,
was mutation tested in its own merge and is not the target. Nothing in
`Source/LoudnessMeter.h`, `Source/TruePeak.h`, `Source/Project.h`,
`Source/Punch.h`, `Source/RecordAlign.h`, `Source/Meter.h`,
`Source/SongLength.h`, `Source/NoteSelection.h`, `Source/LatencyGraph.h`,
`Source/Spectrogram.h`, `Source/Fx/BellMatch.h`, `Source/Envelope.h` or
`Source/Fx/Svf.h` is touched here, because open pull requests are changing all
of them. `Source/Fx/Unit.h` is still the only JUCE-free header in `Source` with
no test, and still nothing includes it, so it is still not worth one.

### The test was weaker than it looked

48 mutations of `Groove.h`, every one built the way `Tests/run.sh` builds
(`-fsanitize=address,undefined -fno-sanitize-recover=undefined`) and judged
against both tests that include the header, `GrooveTest` and
`GrooveTemplateTest`. **28 caught, 20 survived** against the test as it stood
at the start of the night.

Where the survivors were concentrated says more than the count. The swing
positions themselves are watertight: all seven mutations of the shift, all
three of the grid window and all three step lengths were caught, most of them
by two tests independently, which is what a check worked out from the
definition rather than from the code buys. Everything that survived was in
one of three places nothing was asking a question about.

**The humanising draw.** Five of them. The test asked only two things of it:
the same answer twice, and never more than a quarter step. A draw that was
always late, half the size it claims, the same number for every step, the
same number for every note on a step, or a steady ramp rather than a scatter
satisfied both. The first of those is the one worth naming: with the draw made
unipolar the humanise knob becomes a delay of random length, every note in the
pattern late and none early, which against a loop is heard as the part
dragging rather than loosening.

**The velocity half of `shade`.** Five. The off grid window could be deleted
outright and the suite passed, so a part played by hand would have had every
other sixteenth of it softened, which flattens exactly the dynamics somebody
played. The softening constant could be doubled or divided by ten with nothing
noticing, and the ceiling clamp had no case at all.

**The swings the interface offers.** Five. The index clamp in `offeredSwing`
could be removed, which turns those four lines into an out of bounds read; the
shuffle entry could be rounded from a third to 0.66, which lands the offbeat
0.7 ms late at 120 bpm and still passes the round trip through
`nearestOfferedSwing` that was the only check on the table; and the tie rule in
`nearestOfferedSwing` could be relaxed, which decides whether a stored swing
of 0.52 reads as straight and therefore whether the groove can be switched
off.

Also untested: the whole early half of what a project may contain. `ProjectIO`
admits a swing from 0.3 to 0.8 and this file swept 0.5 to 0.75, so a push,
where the offbeat plays ahead of its halfway point rather than behind it, was
never placed at all.

### The fault

**A swing a project file may carry played a pattern's own notes in the wrong
order.**

The feel half bounds its deviation and the humanising draw together, for
exactly this reason, and the swing half did not. The argument written in the
header was that at the shuffle the interface offers, the shift is a third of a
step and the draw fits in what is left, so a pair can meet and not cross. That
argument is about what the interface offers. `ProjectIO` admits a swing from
0.3 to 0.8, and above 0.75 the shift alone leaves the draw nothing to spend:
the crossing is `2 * swing - 1.5` steps.

Measured over a hundred thousand placements at 0.8 with the humanise knob up,
a note landed up to **0.096 of a step** behind the note in front of it, which
at a sixteenth and 120 bpm is 12 ms. The predicted figures and the measured
ones agree across the band: 0.0176 against 0.02 at swing 0.76, 0.0535 against
0.06 at 0.78, 0.0964 against 0.1 at 0.8.

The shift and the draw are now bounded together at three quarters of a step,
which is what the neighbours leave once their own humanising is counted: the
downbeat behind may be drawn a quarter of a step late and the one in front a
quarter early, so a note may travel three quarters of a step and meet one of
them without passing it. The bound binds only above 0.75, so nothing the
controls can ask for is changed by it, and with the humanise knob down the
swing still lands exactly where its number says whatever the file carries,
which the test now asserts to 0.8.

How reachable: not from the interface, which offers nothing above a triplet
shuffle, so this needs a hand edited `.ahp` or a file written by a build whose
offered list reached further. It is in the band `ProjectIO` deliberately
admits, and the previous night recorded the crossing in the backlog as
something a later night should decide about rather than as a fault. It is a
fault: notes playing out of order is not a degree of swing. The backlog entry
saying it is open is now stale, and is left alone rather than tidied because
two open pull requests are changing that file.

Two comments also said the opposite of the code, which is the shape this
project keeps meeting:

- `Groove.h` said a stored swing of 0.6 "can only be shown as Straight". It is
  shown as 0.58, and `GrooveTemplateTest` has asserted that it is not shown as
  Straight since the day it was written, so the comment and the suite
  contradicted each other in the same repository.
- `GrooveTemplateTest` said the guard in front of `llround` is a guard against
  something unspecified rather than against an observable fault. That is true
  of the huge finite positions and not of a NaN, which compares false against
  the on grid test and so goes through: with the guard removed such a note is
  placed at the start of the clip rather than left where it is. `GrooveTest`
  now pins that.

### The audit of the fix, which found seven things around it

The clamp was audited by a reader who had not written it, which is what
`.claude/agents/auditor.md` is for, and the headline is that the bound is
right: exhaustively, at a thirty-second, swing 0.8, amount 1, humanise 1, over
every one of the 128 note numbers on both sides of every join, the worst gap
between a step and the next is `+2.7e-7` of a step. Positive, so nothing
changes places, and essentially zero, so the bound is tight rather than
generous. Removing it reproduces the fault exactly, and the closed form
`2 * swing - 1.5` is confirmed to the digit at 0.76, 0.78 and 0.80. A feel
deviation cannot be added on top of a swing, because `place` branches on
`byFeel`, so the two bounds never compose.

**The bound was sufficient but not self sufficient, which is the same mistake
one field over.** The offbeat's total was held to three quarters of a step.
The downbeat beside it was held to a quarter only because `ProjectIO` clamps
the humanise amount to one: nothing in `Groove.h` said so, and the whole
argument for the clamp is that a file carries numbers the interface will not
offer. At a humanise of 1.2 and a swing of 0.8 the unclamped downbeat put the
crossing back, half of it, 0.05 of a step. Not reachable from a file today, and
not claimed as a live fault: it is the guarantee resting on another file's
bound, which is exactly the shape the fix exists to remove. The downbeat's
quarter is now clamped too, so the pair divides exactly one step whatever a
file carries, and the ordering sweep asks for humanise amounts past the one the
loader admits.

That sweep also had to learn the difference between two promises. Within the
band a file can carry, every note is strictly after the one before it, because
`|jitter| < 1` strictly and neither bound is quite reached. Past that band both
bounds saturate, and since the pair divides exactly one step, saturating both
puts two notes on the same beat. That is not a reordering, and it is what the
feel half's own comment already calls allowed, so what is asked out there is
that the order never reverses. Asking for the strict version everywhere would
be asking the budget to be less than the step it divides.

**How much of the humanising the bound costs was a number nothing asked
about.** A bound of 0.70, 0.65 or 0.60 all passed the whole suite. At 0.60 and
a swing of 0.8 every offbeat's draw is cut off at exactly the swung position,
so more than half of them pile onto one instant and the knob can only pull
early, which is the opposite of humanising. The reach either side is now
pinned at the top of the band: 0.15 of a step late against the full 0.25 early.

**The draw's yardstick claimed more than it had.** The comment said each of its
measurements was pointed at a generator known to fail it first. In fact it had
five terms and four generators, two of which failed on the same term; nothing
exercised the spread at all; and four of the five terms could be deleted
outright with the whole suite still green, so only the correlation test was
load bearing. There is now one generator per term that fails that term and
passes the other four, which is the only arrangement under which deleting a
term is caught, and each is asserted to fail for its own reason rather than
merely to fail. The two lopsided generators take their own mean off, because
reaching one end of the range and not the other is otherwise given away by the
mean first.

Its three resolutions were also printing the identical sequence three times,
since the draw is a fraction of a step and the hash keys on the step index. Two
of the three passes could not fail if the first did not, and a reader comparing
the rows would reasonably have read the agreement as evidence. The invariance
is now asked outright, and a draw keyed on the beat rather than on the step
fails it.

**Three comments said things the code does not do, two of them written the same
night as the fix.** This is the fourth time this file records that shape.

- `Groove.h` said only something within a hundredth of straight reads as
  straight. The entries are a fortieth apart and the tie goes to the straighter,
  so it is two fortieths: anything up to and including 0.52, which the test in
  the same commit asserted. The table is also one sided, so every swing in the
  early half of the band a file may carry reads as straight and is switched off
  when a feel is cleared. That is the intended answer, since the controls cannot
  show a push at all and a groove left in a state no control can reach is the
  worse outcome, but it was nowhere written down.
- `Groove.h` said the humanising had nothing left to spend at a swing of 0.8.
  It has 0.15 of a step late and the whole 0.25 early, with about one offbeat
  in five landing on the bound and an early bias of a hundredth of a step. And
  the 0.096 of a step quoted as the crossing was a hundred thousand draws
  falling short of a bound that has a closed form: it is a tenth of a step.
  A sampling shortfall presented as a bound is the same failure in miniature as
  the true peak meter reading the largest sample.
- `ChannelRackComponent.h` still carried the claim this night set out to
  correct, with the same 0.6 example, directly above the snapping code it
  justifies, so it was the copy the next reader would believe. It also said
  snapping moves a swing by at most a fortieth, which is true inside the range
  the box covers and not outside it: a stored 0.8 snaps to the triplet shuffle,
  0.133 in the number and 0.27 of a step on the offbeat.

Two things the audit raised were deliberately left alone. `Research/BACKLOG.md`
still carries the entry calling the crossing open and offering "clamp
`grooveSwing` to 0.75 on load" as one of two remedies: that one must not now be
done, since it would silently move an existing 0.8 file's offbeats by an eighth
of a step for no remaining reason. The entry is stale and the file is being
changed by an open pull request, so it is recorded here rather than edited
there. And offering a push in the interface, so that the early half of the band
a file may carry becomes representable, is a decision about the interface
rather than about this header.

### Where it stands

**58 mutations, 46 caught, 8 survived**, every one built the way `Tests/run.sh`
builds and judged against both tests that include the header. All 48 test
programs pass.

Three further mutations were discarded rather than counted, and the reason is
worth keeping. Turning a leaf assertion of the test into a tautology
(`othersFailed >= 0`, `draws == draws`, `late >= 0.0`) survives by construction
and measures nothing: a weakened assertion cannot make its own suite fail. What
does show such an assertion is load bearing is breaking the code it judges,
which is where `bound-offbeat-seven-tenths` and
`draw-keyed-on-the-beat-not-the-step` earn their place. Mutating test machinery
is only meaningful where it is shared, as the five `yardstick-term-dropped`
mutations are: dropping a term makes a generator built to fail it be accepted,
and the test says so.

The eight survivors, each with a judgement. All eight were survivors before
this night's work too, and none of them is a gap in a test:

- `jitter-drawn-when-the-knob-is-down`, the draw's guard relaxed from
  `random > 0.0` to `>= 0.0`. **Genuine no-op.** The hash is computed and then
  multiplied by zero. It costs a multiply and two shifts per note of every
  pattern and changes no output.
- `jitter-spent-when-the-knob-is-down`, the same relaxation where the draw is
  spent. **Genuine no-op**, adding exactly 0.0.
- `step-fallthrough-is-an-eighth`, the `return` after the switch in
  `stepBeats` changed. **Genuine no-op.** The switch covers all three
  enumerators and `ProjectIO` clamps the stored base to 0 to 2, so nothing can
  reach it.
- `shade-finite-guard-removed`. **A guard against the unspecified, not a gap.**
  For the huge finite positions the unspecified number `llround` gives back
  then fails the on grid test, which is what the guard does too. For a NaN the
  result depends on whether that unspecified number is odd, and in this build
  it is even, so the velocity comes back untouched either way. A check written
  around that would be pinning the compiler's choice rather than the
  behaviour. `place`'s equivalent guard is observable and is pinned.
- `nearest-starts-from-zero`, the loop in `nearestOfferedSwing` starting at 0
  rather than 1. **Genuine no-op**: it compares entry 0 against itself under a
  strict `<`.
- `nearest-nan-guard-removed`. **Genuine no-op.** Every comparison against a
  NaN is false, so `best` stays at 0, which is what the guard returns. The
  guard says the intent out loud and nothing more.
- `feel-empty-slot-gets-a-feel`, the `filled` test dropped when reading a
  slot's deviation. **Genuine no-op.** An unfilled slot carries a deviation of
  zero by construction, which `GrooveTemplate.h` enforces in one place and
  documents there as defence in depth.
- `place-huge-position-guard-removed`, the `1e15` half of `place`'s guard,
  leaving the `isfinite` half. **A guard against the unspecified, not a gap**,
  and the same judgement as `shade-finite-guard-removed` above for the same
  reason: past that range `llround` gives back an unspecified number, which
  then fails the on grid test, so the note is left alone either way. The NaN
  half of the guard is the observable one and `GrooveTest` pins it.

Nothing else in the header is now unasked. The swing positions are checked
against the definition rather than against the code, in both directions and
across the whole band a file may carry; the draw is measured rather than only
bounded, with the yardstick pointed at four generators built to fail it before
it is believed; `shade` has the same window, the same amount and the same
clamps pinned as `place`; and the table of offered swings is checked for being
straight first, increasing, a real triplet at the top, clamped at both ends and
decided the straighter way on a tie.

---

## 2026-11-11: the time signature, audited the night after it merged

### What was looked at

`Source/Meter.h`, 781 lines added by pull request #74 on 2026-11-11, and
`Tests/MeterTest.cpp`, 1001 lines, plus the wiring that change made into
`AudioEngine`, `MainComponent`, `PlaylistComponent`, `PianoRollComponent`,
`Project`, `ProjectIO`, `MidiFileIO`, `ModulatorPanel` and `SongLength`.

A priority 3 target in the brief's ordering: an audit of recently merged work.
It is the right one for three reasons. It is the most recent thing to merge and
nothing has audited it, where CLAUDE.md says anything touching timing should be
audited before it merges. It is timing, which is the one thing in this studio
that is wrong everywhere at once. And the numerator and denominator are new
state, which is the four-things rule this project has broken before.

Not `Fx/Unit.h`, the one JUCE-free header in `Source` with no test, which the
nights of 2026-10-21, 10-23 and 10-27 all set aside as unreferenced
scaffolding: nothing in `Source` or `Tests` includes it still, and the
`Fx/Plugin.h` its comment describes does not exist yet. Not `NoteSelection.h`,
`LatencyGraph.h`, `Spectrogram.h`, `Fx/BellMatch.h`, `Envelope.h` or `Fx/Svf.h`,
which open pull requests #75, #72, #68, #66, #65 and #55 are changing.

### Mutation testing: 70 breakages, 55 against the code as it merged

`Source/Meter.h` copied into a scratch directory, broken one way at a time,
and `Tests/MeterTest.cpp` compiled against the broken copy with
`-fsanitize=address,undefined -fno-sanitize-recover=undefined`, exactly as
`Tests/run.sh` has them. The breakages were aimed at what would be a real
mistake rather than at syntax: the denominator dropped out of a display beat,
a bar measured in display beats, the bar numbering off by one, a floor turned
into a truncation so the count-in's negative positions land wrong, the accent
moved to the second beat, the snap read as a fraction of a bar, the grid's
divisibility test dropped, the MIDI bytes put back the way JUCE writes them,
the validation removed from every door.

47 were caught, most of them by several checks at once. The eight survivors
are below with the judgement on each. The test is strong: it catches every
breakage of the arithmetic a project or a MIDI file can reach, and every
survivor is either a genuine no-op or input no validated signature can carry.

#### Three genuine no-ops

- **`gridStepQuarters`'s loop stopping one short**, `k < s.numerator` for
  `k <= s.numerator`. The last rung of that loop is a whole bar, and the line
  after the loop is `bar * ceil (want / (bar * zoom))`, whose ceiling is 1
  whenever a single bar is wide enough. So dropping the rung lands on the same
  number by the other route, exactly, for every numerator. Not a gap, and
  worth knowing before anybody simplifies either one: the two overlap by one
  case on purpose.
- **The same loop starting at `k = 1`.** `numerator % 1` is always zero and
  `1 * beat` is the spacing the loop starts from, so the first pass is an
  identity.
- **The three digit cap in `parse` raised to nine.** The cap is there so that
  a field somebody leant on cannot overflow before the range check sees it,
  and nine digits cannot overflow an `int` either. Every number it lets
  through that three digits would not is refused by `isValid` a few lines
  later, so the behaviour is identical. Removing the cap altogether is a
  different breakage and is tested below.

#### Five gaps, all of them now closed

- **`isAccentedClick`'s `std::max (1, s.numerator)`**, removed, and the suite
  stayed green. It is load bearing: with a numerator of zero the modulus is a
  division by zero. This is the thread that led to the fault in the next
  section, because three of its neighbours have no such guard at all.
- **`midiClocksForQuarters` truncating instead of rounding.** Every click
  length a signature can produce is a whole number of clocks (96, 48, 24, 12,
  6 or 3), so the two agree on everything the studio asks. The function is
  exposed separately for the caller that does not exist yet, and for that
  caller the difference is real.
- **The 255 clamp in the same function narrowed to 127.** Nothing asked for a
  click longer than 96 clocks, so the bound was untested, and the comment's own
  worked example of a click that does fit, a dotted whole note in 4/1 at 144
  clocks, was a claim nothing produced.
- **The fall back when `finest` is not a number**, a display beat, changed to
  a whole bar. Nothing passed a NaN, so the guard's answer was untested.
- **A negative snap fraction that is not the sentinel.** `kSnapWholeBar` is
  -1.0 compared with `==`, and the whole safety of comparing a double that way
  rests on nothing else negative meaning anything. Nothing checked that.

#### And then the same breakages again, against the new test

All five gaps were re-run once the checks were written and all five now fail,
including the guard whose removal is a division by zero that the sanitizers do
report once something calls it with a numerator of zero. Fifteen further
breakages were aimed at tonight's own new code, the count-in's click count and
the readout's tick, and fourteen of them fail: a count-in counting quarters
rather than clicks, counting bars, rounding down, rounding to the nearest, off
by one, a tick that truncates, one that does not wrap, one counting hundredths
instead of 96ths, one that does not clamp. The one survivor is a genuine no-op
and is written down in `Meter.h` beside the line that makes it one: the clamp
is written `std::min (1.0, fraction)` rather than the other way round, so a
NaN reads as the top of the beat and the explicit guard above it is belt and
braces. Reversing that clamp is the breakage to watch for, because it casts a
NaN to an `int` and neither sanitizer here says so.

70 distinct breakages in all, 75 runs counting the five re-runs.

### One real fault, and a player would have seen it rather than heard it

**The count-in counted quarter notes while the metronome counted display
beats.** `MainComponent.cpp:2464` showed `ceil (engine.countInBeatsLeft())`,
and `countInBeatsLeft` is `countInEnd - beatPosition`, which is in quarters
like every other position in the project. The change converted the count-in's
length to bars of the signature and the click to one per display beat, and
left the readout counting quarters, so in any signature whose denominator is
not four the number on screen disagreed with the clicks in the player's ears:

- **6/8, a two bar count-in.** Twelve eighth note clicks sound, accented at
  the top of each bar, which is right. The clock reads 6, 5, 4, 3, 2, 1,
  advancing once every second click.
- **7/8, a one bar count-in.** Seven clicks sound. The clock reads 4, 3, 2, 1.
  Four is the number of quarters in the bar, rounded up, and is not the count
  of anything the player can hear.
- **4/1, a one bar count-in.** Four clicks sound and the clock counts down
  from sixteen.
- 4/4 and 3/4 were right, which is why nobody saw it: there a quarter is a
  display beat.

A count-in has one job, which is to tell a player where in the bar they are
before they start playing, so a readout that disagrees with the click is the
whole feature wrong rather than a cosmetic slip. It is also exactly the shape
`RecordAlign.h` exists to remember: the figure was worked out in the window,
where nothing tests it.

The conversion is now `Meter::clicksRemaining`, and `MeterTest` asserts the
property over all 594 accepted signatures and every count-in from one to three
bars: at the moment each click sounds the number shown is the clicks still to
come including that one, counting down to one on the last, and it holds that
number until the next click rather than changing between them. Breaking the
new function the way the window was broken fails the 6/8 literal immediately.

### One latent fault of the kind this file keeps recording

**A numerator of zero made four functions return a number that is not a
number, and one of them undefined behaviour that neither sanitizer reports.**
`barOf`, `barBeatAt`, `barFloorQuarters` and `roundUpToBar` all divide by
`barLengthQuarters`, which was `numerator * beatLengthQuarters` with nothing
to stop the numerator being zero. Compiled exactly as `Tests/run.sh` compiles
it, with address and undefined behaviour sanitizers and
`-fno-sanitize-recover=undefined`:

```
barLengthQuarters {0,4} = 0.000000
barFloorQuarters        = -nan
roundUpToBar            = -nan
barOf                   = -9223372036854775807
barBeatAt               = bar -9223372036854775807 beat 1
exit=0
```

The cast of an infinity to a `long long` is undefined behaviour rather than a
large number, and GCC's `-fsanitize=undefined` does not include
`float-cast-overflow`, so it passes in silence. Worth knowing on its own: this
suite cannot be relied on to catch that particular class of fault, only the
wrong answers around it.

No project and no MIDI file can carry such a signature. `Map::first` is
private, `setFirst` and `AudioEngine::setTimeSignature` both refuse what
`isValid` rejects, `getTimeSignature` re-validates on top of that, `ProjectIO`
loads through `validated`, and `fromMetaEventBytes` returns `validated`. So
this is unreachable today, and it is fixed anyway for the reason the file
itself gives above `barOf`'s own 2^53 guard: a function that can be handed
something has to say what it does with it. Two of these functions,
`isAccentedClick` and `quartersAt`, already read a numerator below one as one;
that reading now lives in `barLengthQuarters`, which the other four inherit
it from, and `beatLengthQuarters` reads a denominator below one the same way.
The test sweeps eight degenerate signatures and asserts the property the four
of them rest on: no `Signature` a caller can build has a length that is zero,
negative, infinite or not a number.

### Two readouts of the same position that had drifted apart

The transport clock and the playlist's position label both draw
bar:beat:tick, from two copies of one line, and the copies were no longer the
same. `MainComponent` had `(int) (at.fraction * 96.0)`; `PlaylistComponent`
had `(int) (at.fraction * 96.0 + 1.0e-6) % 96`. Both halves of the second one
are needed and the first had neither: a position is worked out in floating
point and sits a few parts in 10^16 either side of a tick boundary, which is
exactly where the two print a different tick for the same place in the song,
and a fraction near enough to one multiplies up to 96 itself, which is a tick
past the end of a beat that has 96 of them and three characters into a two
character field.

This predates the time signature, which only moved both copies and added a
comment to one claiming it was the same readout as the other. It is one
function now, `Meter::tickOfFraction`, and the test asserts the property
rather than the expression: a tick starts at or before the position it
describes, the next one starts after it, and the count never goes backwards as
the position moves forward.

### Four claims that were wrong rather than unproven

- **A step in 6/8 is a thirty second note, not a sixteenth.** Said in
  `Meter.h`'s snap section, in `Project.h:1813` and in
  `PianoRollComponent.cpp:661`, and in one of `MeterTest`'s own check labels,
  where the number beside it was right. A step is a quarter of a display beat
  and a display beat in 6/8 is an eighth, so each comment's own "because"
  clause is what disproves it. `Meter.h`'s was wrong twice over: it also said
  a step is "a sixteenth of the bar", which is true only when the numerator is
  four. The harm is the ordinary one: somebody measures 0.125, reads
  "sixteenth", and corrects the code to match the comment, which halves the
  resolution of the quantise fallback and of the default snap.
- **The MIDI import report said the file's opening signature "was used" when
  nothing had been taken from it.** Adopting one needs the project to still be
  in 4/4 and the file not to be, while the sentence about a file that changes
  signature part way through was printed unconditionally. Drop a file that
  opens in 4/4 and changes at bar 9 into a project already in 7/8 and the
  status bar said its opening signature is what was used, sending the producer
  to look for a 4/4 grid they had not been given. The sentence now has a
  second half for the case where the project kept what it had.
- **The release notes said snapping was untouched "if you have snap set to a
  sixteenth you still get sixteenth lines wherever you got them before".** The
  two sentences before it describe the opposite as the deliberate change, and
  the code agrees with them: the piano roll's fallback was a flat 0.25
  quarters at every zoom and is now `gridStepQuartersAt (0.0, ppb, 6.0, ...)`,
  whose snap branch needs `snapSize * ppb >= 6.0`, so between the zoom floor
  of 8 pixels a quarter and 24 a sixteenth grid now draws beats. Where the
  notes land is what is untouched; the lines are what changed.
- **`midiClocksForQuarters`'s own worked example.** Its comment offers a
  dotted whole note click in 4/1 at 144 clocks as the case that fits the byte,
  and nothing produced the number: narrowing the clamp from 255 to 127 passed
  the whole suite.

### One hazard removed rather than fixed

`SongLength::loopEndBeats` took its bar length as a defaulted argument,
`kBeatsPerBar = 4.0`. It was the last place in the studio where a bar is four
beats unless somebody says otherwise, and `Meter.h`'s own design argument is
that an argument which can be left out is a call site that has to be found
again later rather than one that fails to compile. There is one caller and it
passes the signature's bar; the default is now gone, the constant with it, and
`SongLengthTest` names the 4.0 it means at each of its sixteen call sites.

### One thing that is an annoyance rather than a fault

`MainComponent::applyTimeSignature` early returned only when `setFirst`
refused, and `setFirst` accepts any valid signature including the one the
project is already in. So typing 4/4 into a 4/4 project re-pushed the whole
arrangement, rebuilt the modulator panel's menu and marked the project dirty,
and closing it offered to save a project nothing had happened to. It now
returns early for an unchanged signature while still putting the field back,
so "04/4" still normalises to "4/4".

### Checked and found sound

Audited by `auditor` over the wiring, every finding above reproduced here
before it was acted on, and the following reported clean with the reasoning
checked:

- **The signature reaching the audio thread.** `Meter.h`'s claim that the
  device callback "latches one signature from two atomics at the top of each
  block" is accurate: `getTimeSignature()` is called once, before the sample
  loop, and the click path calls only `clickIndexAt` and `isAccentedClick`,
  neither of which allocates, locks, logs or follows a pointer the message
  thread can rewrite. A torn read between the two atomics is harmless and the
  comment's reasoning for that is right: every numerator in 1..99 pairs with
  every accepted denominator, so a half updated pair is still a signature, and
  the worst case is one block clicked with the wrong accent.
- **New state, all four things.** Saved as the two notated numbers, loaded
  through `setFirst (validated (...))` so a hand edited file carrying `4/3`
  or a zero opens as 4/4, reset in `Project::clearAll`, and deliberately
  outside `capture`/`restore` with the tempo, which is how `bpm` and the loop
  range are already handled.
- **Playback against export.** Both paths set the play head's signature from
  the same accessor and report the same quarter position, neither renders the
  click, and `renderOffline` saves and restores `lastClickIndex`. The song end
  and the loop end are not read by the export path at all, so the signature
  cannot move the length of a bounce.
- **The one rule everything follows from.** Every `60.0` in `Source` was
  walked: the only site that combines a meter derived quantity with one is the
  playlist's tempo guess for an imported loop, which is this conversion run
  backwards with the tempo as the answer and is the documented legitimate
  case. `beatsPerSample = bpm / 60 / sampleRate` carries no denominator on
  either path.
- **Every literal 4.0 that meant a bar**, by diffing the pre-change copies of
  all nine wired files and walking each occurrence. The ones that remain are
  the deliberate "four bars" of a new automation lane, the channel rack and
  PanOne's sync table, which the change records as gaps with reproductions,
  and `SongLength`'s default, which is now gone.
- **Every JUCE signature the change uses**, against a sparse 9.0.3 clone
  rather than from memory.

### Left alone deliberately

- **The piano roll's ruler has no label thinning**, where the playlist's has.
  Before the signature a bar was always four quarters, which at the zoom floor
  of 8 pixels a quarter is 32 pixels, so there was nothing to thin. In a 1/32
  project a bar is 0.125 quarters and bar lines are a pixel apart, so the
  ruler draws about one bar number per pixel of its width per repaint, each
  over the last. It is slow and illegible rather than wrong, it is finite, and
  the fix is a drawing change with nothing to test it against, so it is
  recorded here rather than made tonight.
- **`Fx/Unit.h`**, for the fourth night running and for the same reason:
  nothing in `Source` or `Tests` includes it, and the `Fx/Plugin.h` its
  comment describes still does not exist.
- **The channel rack and PanOne's sync table**, which still read a bar as four
  quarters. Both are recorded as gaps with reproductions in the change that
  merged, and both are decisions about what a step and a synced rate should
  mean in an odd meter rather than arithmetic that is wrong.
- **The signature map's second entry**, which is the next night's work. The
  invariants `MeterTest` already asserts for it were left as they are.

---

## 2026-10-29: the loudness meter, which is the one number other people check

### What was looked at

`Source/LoudnessMeter.h`, 409 lines, and `Tests/LoudnessMeterTest.cpp`, which
covers it. A priority 2 target in the brief's ordering: a test suspected of
being weaker than it looks. Nothing had merged since the night of 2026-10-28,
so there was no recently merged work to audit, and the only JUCE-free header in
`Source` still without a test is `Fx/Unit.h`, which two earlier nights set
aside as unreferenced scaffolding and which still has nothing including it.

Picked on the ratio and on the stake. 409 lines of source to 534 of test was
the thinnest cover of any real arithmetic header here. And every other number
this studio reports is checked by the owner's own ears, while a LUFS figure is
checked by Spotify, Apple Music and YouTube, which is the entire reason for
measuring it. A meter half a decibel out is not slightly wrong: it is making a
claim about agreement that it cannot support, and nothing about the number
looks wrong.

Not `Fx/Svf.h` or `Tests/SvfTest.cpp`, which open pull request #55 is changing,
and not `AudioEngine.*`, `InputSource.h`, `MainComponent.*`, `Tuner.h`,
`TunerPanel.h` or `Tests/run.sh`, which open pull request #61 is changing.

### The test was much weaker than it looked, and one thing was wrong

108 mutations of `LoudnessMeter.h` against the test as it stood, every one of
them built the way `Tests/run.sh` builds
(`-fsanitize=address,undefined -fno-sanitize-recover=undefined`). **64 caught,
44 survived.** That is the worst ratio any night here has recorded, and it has
one cause: every single case in the test put the same signal in both channels,
and every case but one measured a steady tone. A steady tone reads the same
through a window of any length, and two identical channels cannot tell a sum of
two channels from one channel counted twice.

The method was the two pass one, fast build first and then the sanitizers on
everything that survived it, and that mattered: `ring-pre-increment` and
`ring-wrap-off-by-one` both write one past the end of the 400 ms window, and
both pass a plain `-O2` build. They are the fourth and fifth breakages on this
project to look like survivors and turn out to be out of bounds accesses, so
the warning in CLAUDE.md and in both agent descriptions is now five for five.

### The fault

**A programme above +29.995 LUFS reported no integrated loudness at all.**

The histogram runs to +30 LUFS, so its top bin is where everything past that is
clamped: a catch all, rather than the hundredth of an LU every other bin is.
The relative gate sits 10 LU under the gated mean, so a programme that loud
puts the gate in that same top bin, and `updateIntegrated`'s rule that decides
the gate's own bin by its centre then discarded the one bin holding every block
there was. `count` fell to zero and the reading fell to the -200 sentinel.

Measured at +45 LUFS: **-200.000 before, +45.007 after.** The fix is one
condition, exempting the top bin from the centre rule, because its centre says
nothing about its contents.

How reachable: it takes about thirty decibels of gain past full scale, so it
takes a mistake upstream, a plugin with a broken output stage or a gain
staging accident. Which is exactly when somebody opens the mix report to find
out what happened. What it told them was the quietest possible number for the
loudest possible signal, which reads as silence. That is the shape this project
keeps meeting, except inverted rather than approximate, which is worse: a
figure 3 dB out invites doubt, and a figure that says silence while the room is
deafening sends the owner looking at their monitors.

Past the top of the histogram the figure degrades rather than being exact, and
the first version of this entry and of the header comment both said exact,
which the auditor caught and which is worth recording as the mistake it was.
The top bin is a catch all, so the relative gate cannot separate the blocks
inside it: everything above +30 is counted whether it belongs above the gate or
below it, and the figure comes out as the ungated mean of all of it. Measured
on 5 s at +60 followed by 50 s at +31, where the gate at +49.5 should drop the
quiet fifty seconds: +49.540 reported against an exact gated figure of +59.875,
so 10.3 LU low. Randomised over four hundred thousand programmes the worst case
is 9.5 LU low. The range collapses to nothing up there for the same reason.

So the fix is better rather than right, which is the honest way to put it, and
it is still the right change: a finite figure that says the master is tens of
decibels past full scale is what somebody needs at that point, and no figure at
all is not a quiet reading but the absence of one. `MixReportPanel` hides the
whole report below -150, so what the owner actually saw was a report that never
appeared and a line inviting them to press play. Whether to raise the ceiling
is a separate decision, written up in `Research/BACKLOG.md` with the
measurement, because any finite histogram has a top and raising it narrows the
band this happens in rather than removing it, at the cost of a longer scan in
the device callback. The test now pins what is true up there rather than what
would be nice: finite, and still above +30.

One other number in the header was wrong in the line this change rewrote. It
said a converter would have clipped forty decibels before +30 LUFS. A 1 kHz
sine at 0 dBFS in both channels reads 0 LUFS, which the test now asserts, so it
is thirty.

### What the survivors asked for, and what was written

Eleven new checks, each one there because a breakage survived everything
already in the file:

- **Both channels, and their sum.** Reading the left channel twice passed every
  compliance case. Now: a tone in the left reads the same as the same tone in
  the right, both channels together read exactly 3.0103 dB above one, a
  different tone in each channel reads the power sum of the two single channel
  readings to five decimal places, and a peak present only in the right
  channel is reported. That last one needed its own case because the peak
  detectors are per channel too.
- **A mono call.** `process` promises to measure at most the first two
  channels, and that promise is the only thing between a mono bus and a read
  past the end of the caller's array. Asserted with an array that has exactly
  one entry in it, so the sanitizers would stop on a second read, and the
  reading has to be 3.0103 dB under the same signal in two channels.
- **The 400 ms window.** A 300 ms one passed, because a steady tone reads the
  same through any window. A tone sounding 100 ms in every 400 ms does not: a
  correct window always holds exactly a quarter of it and reads 6.0206 dB down,
  steadily, at every hop. A 300 ms window holds between none of it and all of
  it depending on where it sits. Measured: -29.014 against the -29.021 the
  duty cycle says, and steady to four decimal places.
- **The 3 s window, from both sides.** Nothing before 3.3 s, which is when the
  thirtieth 400 ms block lands. One second after a 20 dB step the reading is
  still at -28.36, and 3.3 s after it has arrived at -22.99. A shorter window
  fails the first and a longer one the second.
- **Both ends of the histogram.** A -69.5 LUFS programme reads -69.493, a
  -70.5 LUFS one reads nothing at all, and +31 and +45 LUFS programmes read
  themselves. The quiet end also exercises the clamp in `binFor`, which nothing
  did before: the relative gate only falls off the bottom of the histogram
  when the programme is quiet enough for its mean minus 10 LU to sit under -70,
  and the quietest programme anywhere in the old test was -36 dBFS.
- **The curve at every rate a device can open at.** Designing the 38 Hz
  highpass at a fixed 48 kHz passed everything, because the sweep only ever
  visited 48 kHz and the two checks that do visit other rates both use a 1 kHz
  tone, where that filter is flat to a hundredth of a decibel. At 96 kHz its
  corner would sit at 19 Hz instead of 38. Now measured relative to each rate's
  own 1 kHz reading, which is the right way round: the shape is what the
  weighting is, and the absolute calibration is pinned separately because the
  standard's highpass numerator is not normalised, so its passband gain moves
  by two hundredths of a decibel between rates.
- **A peak reading with an upper bound.** The old check only ever asked for
  more than 2.5 dBTP, so measuring the peak after K-weighting passed it
  comfortably: the weighting lifts the 12 kHz signal that case uses by about
  4 dB, so the reading went further up rather than wrong. Everywhere else it
  would read high, which is the direction that tells somebody a master is over
  when it is not. Plain sines at 50, 400 and 1000 Hz now have to read their own
  amplitude within a tenth of a decibel.
- **The loudness range's own gate.** It could be 10 LU instead of 20 and
  nothing noticed, because every passage the old cases gated out was far enough
  down that any threshold between 10 and 30 would have removed it. The gate
  matters in the ordinary direction: a chorus 15 LU above a verse is a dynamic
  record, and a 10 LU gate throws the verse away and reports it as flat. Now a
  passage 15 LU down reads 15.000 LU and one 25 LU down reads 3.450.
- **Reset.** It was not called anywhere in the test, and thirteen separate
  breakages of it survived. It is a live path: the mix report's reset button
  sets a flag the device callback acts on. Now a meter that has measured a loud
  programme, been reset, and measured a staircase reads bit for bit what a new
  meter reads on that staircase, and one second after a reset it reports
  nothing for the three second figure rather than the old programme's.
- **Preparing again.** The owner changing the device's sample rate runs
  `audioDeviceAboutToStart`, which prepares the meter again, and `prepare`
  resizes the 400 ms window. If it did not also reset the position into that
  window, a change from 96 kHz down to 44.1 kHz would leave the position past
  the end of the shorter buffer. Nothing had prepared a meter twice.
- **That none of it allocates.** The header opens by saying everything in it
  runs on the audio thread and the histograms exist for that reason, and
  nothing checked it. The test replaces the global `new` and `delete` and
  requires zero allocations across a second of metering, a reset, and a block
  after it.

A staircase rather than two levels for the reset check, and the reason is worth
keeping: what a reset can get wrong is the relative gate, by carrying the old
programme's block count into the new mean, which moves the gate by a decibel or
two. A programme of two levels does not notice a gate moving if it stays on the
same side of both. A programme spread across the histogram notices at once.
Measured: 0.58 LU of error on the staircase, and none at all on two levels.

Two other things changed. The curve tolerance went from 0.03 dB to 0.00002,
because designing from the prototype reproduces the standard's own 48 kHz table
to **1.6e-07 dB**: the old figure was discarding five orders of magnitude of
resolution and let six different constants be rounded, among them writing `sin`
where `tan` belongs, which costs 0.024 dB. And the header claimed verification
against EBU Tech 3341 cases 1, 2 and 15 to 19. The cases its own test runs are
1, 2, 3 and 9; 15 to 19 are the peak cases and are run against the detector in
`TruePeakTest`. Said accurately now.

### After

109 mutations against the strengthened test, the two that aimed at code since
removed having nothing left to break and one new one aiming at the fix itself.
**94 caught, 15 survived**, against 64 and 44 before. All fifteen are no-ops,
and the judgement on each is below. The shape of them is worth noting: nine of
the fifteen are the histogram's own quantisation, which is the one
approximation the header already says it makes.

- **`binat-no-half`**, a bin's lower edge where its centre belongs: half a bin,
  0.005 LU.
- **`binfor-ceil`** and **`binfor-off-by-one`**, every block one bin up, so
  half a bin of displacement in where the gate falls. No-ops by design rather
  than by luck. The header says the bins hold the
  exact energies rather than their own value, so the only approximation left is
  which side of a gate the one bin containing it falls on. These three are
  that approximation, measured.
- **`integrated-tie-flipped`** and **`lra-tie-flipped`**, the centre rule
  inverted for the gate's own bin: one bin's blocks in or out. Still a no-op,
  but the first version of this entry gave the bin width, 0.01 LU, as though it
  were the error, and it is not. A block crossing the gate moves the reading by
  10*log10((n+1)/n) for the n blocks already counted, which is 1.16 LU on a
  five block programme, and on two equal passages 12.7875 dB apart, where the
  gate lands exactly on the quieter one, measures a **2.75 LU step**. What the
  half bin bounds is the disagreement with another meter, because the standard
  has the same cliff in the same place, and half a bin is a twentieth of the
  tolerance compliance allows. The verdict stands and the reason given for it
  did not.
- **`lra-rank-fraction-total`**, **`lra-rank-no-plus-one`** and
  **`lra-seen-strict`**, each moving a percentile by one rank. Tech 3342 says
  to take the 95th and the 10th percentile and does not say which of the
  several nearest rank conventions to use. libebur128 rounds where this floors,
  which agrees at the 95th and is one rank apart at the 10th, worth a few
  hundredths of an LU on a real distribution. Deliberately not changed:
  swapping one unspecified convention for another is not a fix.
- **`chain-highpass-first`**, the highpass before the shelf: exact. Two linear
  time invariant sections in cascade commute and each carries its own state.
- **`filled-no-clamp`**, `filled` growing without bound: no-op for every
  reading, since it is only ever read as `filled >= blockSamples`. The clamp is
  still load bearing, because `filled` is an `int` stepped once per sample and
  without it a rolling transport overflows it after about twelve and a half
  hours at 48 kHz. Catching that would take a twelve hour test.
- **`hop-off-by-one`**, a hop of 4801 samples rather than 4800: 100.02 ms
  instead of 100. Every figure here is a mean square over a window and a
  hundredth of a per cent of hop moves none of them by anything approaching
  the 0.1 LU the standard allows.
- **`integrated-no-gate-guard`** and **`lra-min-count-gone`**, two early
  returns that never fire: redundant, proven. With nothing gated the mean is
  0.0 over 0, which is a NaN, `loudnessOf` answers -200 to it because NaN
  fails its `> 0.0` test, the gate lands under the histogram, the clamp in
  `binFor` pins the scan to bin 0, nothing is in any bin and the same -200
  comes out of the bottom. Both kept as statements of intent.
- **`lra-no-floor-at-zero`**, the `max (0.0, ...)` on the range: the percentile
  walk is monotonic in its fraction, so the 95th can never come out below the
  10th. Defensive, kept.
- **`reset-keeps-ring`**, `reset` keeping the short term ring's contents and
  its running sum and resetting only the position: a no-op, and a neat one.
  `blocksSeen` is still reset, so nothing is reported until thirty new blocks
  have landed, and by then every stale entry has been subtracted and every new
  one added, so the running sum has arrived at the right value by its own
  bookkeeping. The `fill` and the `blockRingSum = 0.0` are belt and braces.
  Kept, because they cost nothing and the next person should not have to work
  that out.

Two guards were taken back out rather than kept. The fix above needed the top
bin exempting from the centre rule in `updateIntegrated`, and the same rule
appears twice in `updateRange`; exempting it there as well was written, then
mutation tested, then removed, because up there every reading that survives the
gate is in that one bin and no percentile can separate them, so the range is
zero either way. The comment in `updateRange` now says so, to stop the next
reader adding a line that nothing can distinguish from its absence.

### Audited by somebody who did not write it

As CLAUDE.md requires for anything touching audio, and it earned its keep. The
`auditor` agent was given the change and the five things the author was least
sure of. Four held: the fix is sufficient and cannot leave `count` at zero at
either end of the histogram, the bottom bin genuinely needs no exemption, the
two exemptions left out of `updateRange` are no-ops over four hundred thousand
randomised histograms and byte identical output on the whole suite, and the
0.00002 dB tolerance has eight orders of margin rather than one, since nudging
every `std::sin` in the test by an ulp moves the measured error by nothing at
all once it is cast to float.

The fifth did not hold. The claim that the figure stayed exact past the top of
the histogram was false by up to 10 LU, in three places, one of them the
sentence justifying the fix. All three are corrected above. It also found that
the replaced `operator new` leaves AddressSanitizer's heap checking and
LeakSanitizer both intact, proven by planting a bounds error and a leak and
watching each one get reported through the replacement, which is worth knowing
because that check is only worth anything if the hook really does intercept the
meter's own vectors.

And a premise the author had wrong: the suite does not run on three platforms.
`build.yml` runs `Tests/run.sh` in one `ubuntu-latest` job and the platform
matrix never compiles anything under `Tests/`, so Windows and macOS exposure is
a developer running it locally.

### What is now proven that was not

That both channels are measured and that their energies add. The equal weight
itself is pinned by compliance cases 1 and 2 and by the 3.0103 dB check, not by
the power sum case, which takes its expectation from the meter's own single
channel readings and would be satisfied by a meter weighting both channels by a
half. The comment on it says so now, because the other reading of it is
flattering. That a mono call
reads one channel and nothing past it. That the momentary window is 400 ms and
the short term one three seconds, rather than merely some length that a steady
tone cannot tell apart. That the weighting curve is the same curve at 44.1,
88.2, 96 and 192 kHz and not only at the 48 the standard tabulates, to within
0.02 dB. Not below about 32 kHz, where the bilinear warping grows past that:
0.051 dB at 22.05 kHz, still inside what compliance allows, and now said in the
check rather than covered by a claim about every rate. That the curve reproduces the standard's own table to 1.6e-07 dB, so
none of its constants can be rounded. That the peak reading is of the waveform
and not of the weighted signal, from both sides. That the absolute gate is at
-70 LUFS and that the histogram holds whatever it is given at either end. That
the loudness range's relative gate is 20 LU and not 10. That reset leaves the
meter indistinguishable from a new one. That a change of sample rate does not
leave the window indexing past its own end. And that none of it allocates,
which the header has claimed since it was written.

---

## 2026-10-28: the fader law, and the translation of every fader already saved

### What was looked at

Pull request #59 merged at 00:33 UTC today and is the newest thing in the
repository: `Source/FaderLaw.h`, 406 new lines with no JUCE, plus its wiring in
`AudioEngine.{h,cpp}`, `MixerComponent.h`, `ProjectIO.cpp`, `AutomationCurve.h`
and `PlaylistComponent.cpp`. Picked as an audit of recently merged work. The
night of 2026-10-27 set these files aside by name because #59 was open and
changing them, so nothing had read them since they were written.

It is also the highest stake shape of change this project sees. The law being
wrong makes a fader feel odd; the migration being wrong moves every fader in
every project the owner has ever saved, and neither errors, crackles nor looks
wrong on a meter.

### The law and the migration are right, and the test is as strong as it looks

Said plainly because it is the result. 47 mutations of `Source/FaderLaw.h`,
every one built with the sanitizers `Tests/run.sh` uses
(`-fsanitize=address,undefined -fno-sanitize-recover=undefined`). 37 caught,
10 survived, and **every one of the ten is a provable no-op rather than a
gap**, which is unusual and is the reason this entry is short on findings
about the arithmetic.

Caught, among others: every one of the eight segment constants in the forward
law and all four in the inverse, each of the three breakpoints moved, the two
middle segments swapped in both directions, the clamp removed, a corrupt
position reading as unity rather than as the floor, amplitude decibels written
as power decibels in either direction, the ceiling, the floor, the unity point,
the old travel restored, the old law's square dropped, and both of the two
ways to get the migration wrong that the header warns about: routing it
through the fraction of the travel rather than through the gain (caught at
0.640000 against 0.750000) and handing a gain to `dbToPosition` as though it
were a decibel figure.

The ten survivors are three families, and each is a no-op for a structural
reason rather than by luck:

**Six boundary flips, `>=` to `>`, at every breakpoint in both directions.**
The law is continuous at all three breakpoints, so the segment above and the
segment below return the same double there and which one claims the boundary
cannot be observed. Measured at the breakpoints: the two segments differ by
exactly 0.000e+00 at 0.0625, 0.25 and 0.5. The same holds for the inverse's
two end guards: at -90 dB the floor branch gives position 0 and the bottom
segment also gives exactly 0, and at +10 dB the ceiling branch gives 1 and the
top segment also gives exactly 1.

**Three guards whose fall-through reaches the same answer.** Dropping the NaN
check in `gainToPosition` sends a NaN through `log10` into `dbToPosition`,
which rejects a non-finite figure itself and returns the same 0. The header
already says this in as many words, and it is now confirmed by measurement
rather than by reading. `gain <= 0` relaxed to `gain < 0` sends a gain of zero
through `log10` to minus infinity and `dbToPosition` saturates it to the same
0. `legacyPosition <= 0` relaxed to `< 0` reaches `legacyPositionToGain`,
which returns 0 for a position of 0, and `gainToPosition` of 0 is the same 0.
All three guards exist to make the intent readable and to keep a logarithm of
zero off the path, not to change an answer, which is what the header claims
for them.

**One redundant clamp.** Removing `std::min (legacyCurveValue, 1.0)` from
`legacyCurveValueToPosition` changes nothing, because
`legacyPositionToGain` clamps to the old travel itself one call further in. A
curve value of 2.0 gives 0.943820 either way.

### Six claims that nothing produced, one of them load bearing

The arithmetic is sound and the prose around it was not. Every figure below was
checked against the real header rather than reasoned about, and all six are
corrected and now asserted in `FaderLawTest` so they cannot drift again.

**The sentence justifying the one irreversible decision in the change.** The
project file format version is bumped unconditionally at `ProjectIO.cpp:64`, so
a file saved by this build cannot be opened by an earlier one at all. The
paragraph defending that said an older loader would read "+3.5 dB on every
strip at once". It is wrong in size, in sign and in shape. Measured against the
old law preserved in `legacyPositionToGain`:

    stored 1.0000  new law  +10.000 dB   an old build reads  +3.876 dB   -6.124
    stored 0.7500  new law   +0.000 dB   an old build reads  -1.121 dB   -1.121
    stored 0.5000  new law  -10.000 dB   an old build reads  -8.165 dB   +1.835
    stored 0.2500  new law  -30.000 dB   an old build reads -20.206 dB   +9.794
    stored 0.0625  new law  -60.000 dB   an old build reads -44.288 dB  +15.712

A mix left at unity comes back 1.12 dB **quieter**, not 3.5 dB louder, and the
error is a different number at every point on the travel: a spread of 21.84 dB
across it. So the failure is a balance change rather than a level change, which
is the worse of the two and cannot be undone by moving the master. The decision
is right and the gate works. Only the argument for it was wrong, and it was
wrong in the direction that flattered it, which is the second time this project
has found that exact shape in a sentence a decision rests on.

**A warning that argued for the deletion it exists to prevent.** The loader
holds a `jlimit` and, one call further in, `legacyPositionToGain` clamps the old
position to the old travel. The comment at `ProjectIO.cpp:815` tells the next
reader not to delete the inner clamp, and then quotes 0.943820 as what would
happen if they did. 0.943820 is what the code gives **with** the clamp. Without
it a hand edited `volume="9"` reaches a gain of 126.5625 and saturates at the
new ceiling: +10 dB, where the old loader gave +7.75 dB, and the `jlimit`
cannot catch it because 1.0 is inside its own range. A reader who checked that
comment against the code would have concluded the clamp was a no-op and removed
it. This is the latency graph's fault in a new place: a comment claiming the
opposite of what the code does.

**A fade written the wrong way round.** `AutomationCurve.h` explains storing a
position rather than a gain by saying that storing the gain would make a
straight line "fast at the start and slow at the end". For a fade out, linear
in gain is the other way round: it reaches -6 dB only at the halfway point,
-20 dB at nine tenths and -40 dB at ninety-nine hundredths, so nearly all the
audible travel is in the last tenth of the gesture. True for a fade in, and the
direction that matters here is a fade out.

**A scale nothing draws.** `ceilingDb` and `floorDb` were said to be named
constants "because the interface draws the scale and the tests assert it".
Neither appears anywhere in `Source` outside `FaderLaw.h`; the only consumers
are two test files. The mixer strip is a plain vertical slider with a numeric
decibel readout and no printed ticks, so the eleven figures this law is derived
from are asserted and not drawn. The release notes promise the user a Behringer
scale beside the fader. The positions are all correct under the law, and there
is nothing there to look at. Recorded as the honest statement plus a note that
drawing it is worth doing and is not done.

**A counterfactual quoted to one digit where everything else has four.** The
figure for a migration routed through the fraction of the travel instead of
through the gain appears as "-4 dB" in four comments. It is -4.4000. In a header
that quotes 0.943820, 7.11e-15 and 13.600, a round -4 reads as a different kind
of number than it is.

**One claim that was true and unobservable.** The forward law's comment presents
the inclusivity of its segment comparisons as an asymmetry "worth being careful
about", silent "everywhere except at the breakpoint itself". It is silent at the
breakpoint too, because the law is continuous there: the segment above and the
segment below return the same double. That is why six of the ten surviving
mutations survived. Rewritten to say what is actually fragile, which is the
breakpoint value rather than the comparison: moving 0.5 to 0.55 was caught at
once.

### One test that could not fail in the direction it was written for

`Tests/AutomationCurveTest.cpp` asserts that a curve at the top of its range
reaches the top of the fader, in two ways, and its comment credited the wrong
one. `FaderLaw::positionToDb` clamps its argument before it branches, so
comparing it against `ceilingDb` answers exactly +10 dB for a position of 1, of
1.25, of 2 and of a billion alike. It catches an undershoot and is blind to an
overshoot, which is the direction a silent return of the old 1.25 travel comes
from. The comment called that check the strengthening and dismissed the
comparison against `FaderLaw::maxPosition`, which is the line that was actually
doing the work, as "two numbers in the same file agreeing".

Proven rather than reasoned: scaling both directions of
`autoControlValue`/`autoCurveValueFor` by 1.25, which restores the old travel
on both sides and is exactly the regression that would move every drawn fade,
was caught by that one line alone. The overshoot is now asserted on the raw
position where the clamp cannot reach it, and the same mutation is caught by
two checks. The comment says which does what.

### What the wiring looks like, which is clean

Audited independently, with every numeric claim rechecked here against the real
header. No behavioural fault.

- **The version gate cannot misfire in either direction.** `formatVersion = 7`
  is written in one place and read in one, both migrations gate on the same
  `fileVersion < 7`, and `load` is the only entry point and resets the engine
  and project first, so there is no import, append or autosave path that
  re-enters a migration on already migrated state. A v6 file is migrated once,
  a v7 file is read raw, an older build refuses a v7 file outright through the
  newer-than-us check. End to end: stored 0.8, old unity, comes back 0.750000
  exactly; stored 1.25, the old ceiling, comes back 0.943820, which is +7.7528
  dB, the same gain the old loader gave; stored 0 is exact silence; a missing
  attribute is unity under both versions.
- **Playback matches export.** `FaderLaw::positionToGain` is called from
  exactly one place in the engine, inside `processInsert`, which both the device
  callback and `renderOffline` reach, the stem sink included. There is no second
  fader computation anywhere. Send levels are raw linear gains that never went
  through a fader law and correctly needed no migration.
- **The audio thread is clean.** Once per insert per block, seventeen per
  block, not per sample: a finite test, a clamp, up to three comparisons and
  one `std::pow`. No allocation, lock, log or container growth. The engine
  never calls `gainToPosition`, so it never pays the `log10`: its only caller
  is the migration, on the message thread inside the loader. The new code is
  also more robust than the old on this path, because a NaN position now gives
  gain 0 rather than filling the buffer with NaN.
- **New state needs four things, and this change introduces none.** Insert
  volume lives in `AudioEngine::InsertControls`, is saved, restored, and reset
  in `resetEngine`, which both `load` and `newProject` call. It was never in
  the undo snapshot and still is not, which is right: #59 changes the meaning
  of an existing attribute rather than adding state.
- **Every call site of the old travel moved.** `kUnityFaderGain` and
  `kMaxFaderGain` are gone from `Source` entirely and no `1.25` survives
  outside comments. The slider range and double click value, the context menu
  reset, the decibel readout, the automation clamp, the atomic's default, the
  loader default, the automation lane's rest rule and both directions of the
  curve conversion all moved. The places a missed call site could have hidden
  were checked too: no modulator can be aimed at a fader, the master readout is
  a peak meter rather than a fader, and there is no second fader anywhere in
  the mixer.

### A gap worth a night of its own

**Nothing executes the migration's wiring.** The law and the migration are
tested to half a million cases each, and the decisions that call them are all
in `ProjectIO.cpp`, which needs JUCE and so is compiled by neither the test job
nor anything in the sandbox. The suite stays green if somebody drops
`fileVersion < 7` from either migration, migrates `insertPan` curves too, or
drops the curve migration entirely.

The code as merged does none of these and no path to any of them could be
constructed. But what the gate is worth is now pinned in `FaderLawTest` rather
than left to a reader: a v7 file read as legacy a second time moves unity down
1.12 dB, the old ceiling down 4.88 dB and a strip at -60 dB **up** 15.71 dB, so
it is the same balance change as above and it would present as "the mixes I
saved since the update have moved" with nothing in the audio path to blame.

A small harness stubbing the three JUCE calls the volume hunk uses
(`getDoubleAttribute`, `jlimit`, `atomic<float>::store`) would execute the gate
itself. That is the recommended target for a later night, and it is the last
thing about this change that is not proven.


---

## 2026-10-27: the reduction to a word length, which only a file ever sees

### What was looked at

`Source/Dither.h`, 495 lines with no JUCE, and its wiring in
`Source/ExportJob.h`, 246 lines with no test at all. Chosen as an audit of
recently merged work: pull request #54 landed four days before this and is the
newest feature in the repository, and nothing had read it since it was
written. It is also the one place where being wrong is invisible from inside
the studio. Playback hands floats to the driver and reduces nothing, so the
only thing that ever sees a 16 bit code is the file.

Every JUCE-free header in `Source` still has a test except `Fx/Unit.h`, which
remains unreferenced scaffolding and which the night of 2026-10-21 set aside
for that reason. Not `Fx/Svf.h`, which open pull request #55 is changing, and
not `AutomationCurve.h`, `FaderLaw.h`, `AudioEngine.*`, `ProjectIO.cpp`,
`MixerComponent.h`, `PlaylistComponent.cpp`, `RELEASE_NOTES.md` or
`Research/BACKLOG.md`, which open pull request #59 is changing.

### Nothing in it is wrong today

Said plainly because it is the result. The quantiser, the dither's
distribution, the seeding, the integer and float export paths and the
preference translation are all correct, and an independent read by the auditor
found no live fault either. 38 mutations, every one of them built with the
sanitizers `Tests/run.sh` uses.

Specifically checked and sound:

- Two streams in one export can never coincide. The seeds are consecutive
  integers into SplitMix64, one per channel per file, so stream B's state is
  always stream A's plus one and the two state sets can only meet at a lag of
  the additive constant's inverse modulo 2^64, of order 10^19 samples.
  Measured at the export's own seeds over 4194304 draws: a correlation of
  -0.0007 between the master's two channels, inside the sampling spread, and
  not one identical draw at the same index.
- The dither state is continuous for the whole render and cannot restart. The
  quantisers are built once in `open` before `renderOffline` is called and
  live in a `std::map` node whose address is stable, and `renderOffline` fixes
  its block size once, so `codes.resize` happens on the first block only.
- No path writes 16 bit undithered or 24 bit dithered. One `Depth` is in play,
  everything derives from it, and `modeFor` is idempotent and applied twice.
  `describeFormat` reports the mode after the policy, so the status line
  cannot name a dither the file did not get.
- At 32 bit float, `writeFromFloatArrays` really does pass the floats through
  untouched. Read in the 9.0.3 sources: it casts straight to `const int**`
  when the writer is a floating point one, and `Int32::setAsInt32LE` is a
  32 bit copy with a byte swap on a big endian host.
- Every JUCE signature the change uses, against the real 9.0.3 headers, and
  `leftJustified` against the two narrowings it is built to undo.

### One real gap, and it is this project's recurring fault in a new place

Adding a fourth depth would have gone unnoticed, and `Dither.h` expressly
contemplates somebody adding one: its note on stored indices records 8 bit as
a candidate deliberately left out.

Three switches on `Depth` have no `default` and a `return` after the closing
brace, which exists to silence a warning about control reaching the end of a
non-void function. Its side effect is that a new enumerator falls through to
the 24 bit answer rather than failing to compile, and nothing in the project
is built with `-Werror`, so the unhandled case is three warnings in a CI log.

The test could not see it because its property loop ran over a hand written
list of three depths rather than over the depths a stored id reaches. Proven
rather than reasoned: adding `Depth::int8` at the end, with `numDepths`,
`depthAt`, `depthToStored` and `name` updated and only `bitsFor` left alone,
compiles with one warning and prints "all checks passed".

What that export would have been: the 24 bit word length, scale, rails and
shift, with the preferences menu and the export's own status line both saying
"8 bit" over a file that is 24, and `modeFor` answering none, so the one depth
that needs dither more than any other would have been written without it.
Nothing errors.

### Three claims that nothing produced

The header's figures mostly hold up. Rerun tonight, `Tests/DitherProbe.cpp`
gives 36.58 dB against "at least 36.6 dB clear" undithered, 4.06 against "at
most 4.1", and -25.36, -39.45 and -28.55 against "-25.4 at three and a half
steps, -39.5 at four, -28.6 at four and a half". Three did not.

**A swing of 7.2 dB between neighbouring tenths of a step.** The probe sweeps
nothing at tenth step spacing, so the figure cannot be read off anything it
prints. It is real over 1.5 to 8 steps, and it is 14.3 dB over the 1.5 to 64
its own table covers, so the range was the whole number: the amplitudes at
which a sine's peaks land unluckily thin out as it gets louder, so a wider
sweep has further to fall between two of them. Both spacings are swept now and
both ranges are stated. 14.09 dB between half steps over 1.5 to 16, 7.22 dB
between tenths over 1.5 to 8, 14.27 dB between tenths over 1.5 to 64.

**A mean error of -0.4997 LSB, attributed to JUCE's own narrowing.** No
measurement of JUCE's path can live in this repository, because JUCE cannot be
compiled in the sandbox. The probe now reconstructs it from the 9.0.3 sources
it cites, `convertFloatsToInts` and the two `setAsInt32LE` narrowings, and
measures -0.5000 LSB at 16 bit and -0.4981 at 24 against zero for the
quantiser in `Dither.h`. The reconstruction has to be handed a float rather
than a double, as the real one is: near full scale a float's grid is only
twice as fine as a 24 bit code's, and getting that wrong moves the figures by
sixteen points.

**A threshold of 7 dB in `DitherTest`, where the code uses 1.** The sentence
compared 7 dB against 7 dB and so said nothing. It is the one check in the
file that tells summed dither from differenced dither, which makes it the
comment a future reader is most likely to lean on.

### One thing that was a second opinion rather than a fault

`PreferencesWindow::refreshDitherEnablement` computed the dither policy a
second time, as `depth == Dither::Depth::int16`, and drove both the control's
enablement and which of two paragraphs the user reads from it. Its own comment
promises the opposite, that the box agrees with the engine rather than the
other way round, and `Dither.h` says the same from the other end: "a user
interface that merely greyed the control would leave the engine free to
disagree with it." It agreed by copying the predicate. It calls `modeFor` now.

Nothing is wrong in a built file today, because the two answers coincide. The
day the policy moves, and `Dither.h` records that Avid's own documentation
contradicts itself over whether 24 bit wants dither, the window would grey the
dither box and print "nothing to dither at 24 bit" over a file the engine had
dithered.

### Three survivors, all genuine no-ops

- **Two independent draws differenced rather than summed**, `a - b` instead of
  `a + b`. Mathematically the same thing: the same triangular density, the
  same variance, and the same flat spectrum, because the two draws are
  independent. The alternative the header actually warns about is the first
  difference of successive draws, which is a high pass, and that one is caught
  by the spectrum check, reading 1.10 where 3.0 is expected.
- **Removing `depthFromStored`'s range guard.** `depthAt`'s own `default`
  answers with the same depth, so the guard's removal changes nothing. It
  stops being a no-op the moment that default moves, so there is now a check
  that an unrecognised index reaches the default depth through `depthAt`
  itself. Moving that default to 32 bit float fails it.
- **Removing `modeFromStored`'s range guard.** Already recorded as a no-op in
  the test, with the two static assertions that fail on the day a third mode
  or a different default makes the bound observable.

### What is now checked

- The depth property loop runs over `depthAt` for every stored id rather than
  over a hand written list, and no two depths may share a word length or a
  name. That is what catches a new entry falling through `bitsFor` once
  somebody has done everything the compiler forces.
- A `static_assert` on `numDepths` fails to compile and names what to update,
  so the hand written list the reachability check needs cannot quietly become
  a lie. Checked both ways, the way `VoiceTest` handles its list of
  destinations nothing reaches yet: adding a depth without listing it fails to
  compile, and listing one whose word length was forgotten fails the run.
- The generator's own identity, pinned against the reference
  implementation's published output for a seed of zero. Two breakages that
  survived everything else, an even additive constant and a dropped final
  avalanche, are caught by it. Neither moves the density, the moments, the
  spectrum or the independence of two channels by anything a few million
  draws can measure, because what they cost is quality a long way out.
- That an unrecognised stored index reaches `depthAt`'s default, which is what
  makes the surviving no-op above a no-op.
- The old narrowing path, reconstructed and measured in the probe, so the half
  a least significant bit of direct current every export used to carry is a
  number the repository produces rather than one it quotes.

### Left alone deliberately

- **`RELEASE_NOTES.md`**, which says of the new export settings that "the
  default is still 24 bit, and at 24 bit the dither is off, so an export you
  do not reconfigure writes the same file it always did". The last clause is
  not true: the probe measures the old and new paths disagreeing about the
  code on half or more of a uniform spread of samples, always by exactly one
  LSB, which is the same half an LSB of offset the paragraph two above it
  describes being fixed. Nothing about it is audible, at 144 dB down, and the
  intent, that no setting moved under anybody, is right. Not corrected here
  because open pull request #59 is changing that file. Worth a sentence from
  whoever lands next: it is the page somebody checks when two bounces of an
  unchanged project do not compare equal.
- **`Research/BACKLOG.md`**, which carries the 7.2 dB figure as "the real
  figure is 7.2" without its range, for the same reason.
- **The three switches themselves.** Giving them a `default` that throws, or
  building with `-Werror=switch`, would be a better guard than a test, and
  `-Werror` across this project is a decision with consequences for every
  platform build rather than a hardening change. The test now fails both ways,
  which is enough to stop the fault.
- **`ExportJob`'s discarded `write` return.** A disk filling up part way
  through truncates the file and the studio still reports a successful export.
  Identical to the behaviour before #54, so not a regression, and it is one
  `if` away from being reportable. Noted for a night that is fixing rather
  than proving.
- **`getDepth` and `getDither` on `ExportJob`**, which have no callers.

### Mutation testing

38 mutations of `Dither.h`, each compiled with
`-fsanitize=address,undefined -fno-sanitize-recover=undefined` against the
suite's own flags. Against the test as it stood, 30 were caught and 8
survived. Against the test as it stands now, 35 are caught and the 3 above
survive as genuine no-ops.

Aimed at what would be a real mistake rather than at scoring: the quantiser
rounding changed to a floor and to a truncation toward zero, the dither
applied after the rounding instead of before, one draw instead of two and
three instead of two, the draw's width halved and doubled, the draw left
uncentred, the scale and both rails moved by one, the left justifying shift
moved by one, the policy relaxed to dither 24 bit and ignored altogether, the
clamp removed and its bounds swapped, the NaN guard removed, every channel
given the same stream, the generator's additive constant made even, its final
avalanche dropped, its state left unadvanced, two stored indices swapped, a
word length and a name made wrong, `isFixedPoint` inverted, `numDepths` left
one short, both range guards removed, `depthAt`'s default moved, and a fourth
depth added in the two ways somebody would really add one.

Three of the catches are worth naming for what caught them rather than for
being caught. Removing the clamp is caught by the full scale checks; removing
the NaN guard is caught by the sanitizers alone, with the program dying on the
undefined cast rather than failing a check, which is the argument for running
them; and giving every channel the same stream is caught by cancellation,
because two identical sequences subtract to exactly nothing and read as no
dither at all.

---

## 2026-10-23: comping, which is the one edit that is the performance

### What was looked at

`Source/CompModel.h`, 403 lines, no JUCE: which take of a folder is heard
where, and the equal-power crossfade at each join. Chosen because it had never
been audited, because both the playback and the export paths read it, and
because of what a fault in it costs. A comp is not a setting laid over a
performance, it is the performance, so a wrong answer here is a click in a
comped vocal or the wrong pass playing, and both are heard rather than
reported.

A priority 2 target in the brief's ordering rather than priority 1: its test
was not the thin one its line count suggested. 473 lines, 4000 randomised
comps, a unity power check at 600 points across every one of them. Not
`Fx/Svf.h`, which open pull request #55 is changing, and not `Fx/Unit.h`, which
the night of 2026-10-21 set aside for the right reason and which still has
nothing referencing it.

### Nothing in the arithmetic is wrong

Said plainly because it is the result. 52 mutations, and separately four
properties the test did not have were written as probes and run against the
code as it stands before anything was changed:

- A drag puts the take asked for across the stretch asked for and moves
  nothing outside it: 200000 randomised drags onto comps already being worked
  on, clean.
- Normalising twice is normalising once: 200000 randomised lists of rubbish,
  clean. The project relies on this, since it normalises on every edit and on
  load.
- `compTakeAt` and `buildCompSpans` never disagree about which take plays,
  being two copies of one decision: clean.
- A join is never wider than the crossfade asked for, and is exactly that wide
  wherever the spans either side can hold it: clean.

The segment cap is exact rather than off by one, and for a reason worth
keeping: the implicit boundary inserted at zero copies the take of the one it
displaces, so the merge of neighbours naming the same take always drops the
old front, and 4096 stays 4096 even when the list that arrived started late.

### What the test could not see

**46 of 52 mutations are now caught. 36 were caught before.** The ten that got
through fall into one group: the randomised comps checked *structure* and never
*meaning*. They asked whether the result was normalised, whether the spans
tiled the folder, whether the joins summed to unity power. They never once
asked whether the take dragged for is the take heard.

The sharpest demonstration is one line of the header. `setCompRegion` reads
what plays at the far edge of the drag *before* erasing the boundaries inside
it, and the comment above that line says why. Read it afterwards instead and
every structural check in the file still passes: the result is normalised, it
tiles, it sums to unity. What it does is hand the stretch after the drag to
whatever was playing before it, so comping over the end of pass three deletes
the whole of pass four's stretch. A line of the vocal is gone and the
arrangement looks exactly right. The one hand written case of that shape, the
nested region, happens to put no existing boundary strictly inside the new
drag, which is the only arrangement where the two readings agree.

The others:

- **A join's width was never measured.** Every identity in the file is scale
  free: doubling every crossfade leaves the equal-power sum at unity, the
  windows disjoint and the reads in range. A folder asking for ten
  milliseconds could have been given twenty at every join with nothing to say
  so.
- **`compTakeAt` was never checked against the spans**, though they are two
  copies of one decision and the engine reads one while the playlist draws
  from the other.
- **A read range was never checked for running forwards.** It can only run
  backwards where a take's audio misses its span entirely, which the
  randomised cases produce often, and nothing downstream is written expecting
  a length below zero.
- **A crossfade that is not a number was never fed in.** Unreachable through
  the project, where both the loader and the setter clamp to nought to 250 ms,
  but the guards in `buildCompSpans` are real and a negative half width pulls
  every read range inward from its own boundary rather than past it: a short
  silence at every join, in the one calculation whose entire purpose is that
  there are none.
- **A boundary sitting on the folder's own end was never fed in.** Only a file
  written by something else can produce one, which is exactly the case the
  guard is for, and kept it asks for a final span of no length.
- **The later of two edits on one spot was checked on three segments.** The
  rule is implemented by sorting stably and letting each duplicate overwrite
  the one before it, and on a short list an unstable sort is stable anyway:
  libstdc++ insertion sorts anything up to sixteen elements. `std::sort` in
  place of `std::stable_sort` passed, and would give a different comp on a
  different standard library. The same fault `PanOneBreed.h` carries its own
  generator to avoid, arriving by another route: a project that opens
  differently depending on who built the studio. It is now checked on sixty
  four doubled boundaries.

### One comment was claiming a reason that does not apply

Not a fault in the arithmetic, and recorded because this file keeps meeting
the shape. The removal of non-finite boundaries in `normaliseCompSegments`
said it was there to keep a NaN out of the sort comparator. The floor on every
position runs before the sort, and `std::max (0.0, x)` returns its first
argument when the comparison is false, so a NaN reaches the comparator as
nought either way. The stated reason does not apply.

The real one runs rather than being undefined, which makes it worse. A
boundary with no position lands exactly on the folder's start carrying
whatever take it named, and takes over the opening of the performance; an
infinity below zero does the same. The comment now says that, and the test
checks the list that comes back rather than only its invariants, because a
boundary at zero naming a take that exists satisfies every invariant a
normalised list has.

### Three survivors that reasoning had wrong

Worth recording as a method note. Nine mutations survived the strengthened
test, and all nine had been reasoned through and written down as genuine
no-ops. Diffing each mutant's whole output against the original's over a
deterministic sweep of 30000 comps found that three of them changed it.

- **The NaN removal**, above.
- **The clamp of a drag into the folder** and **the floor on a drag's width**,
  both of which looked redundant and are not. An untouched comp is an empty
  list, meaning "the first take, all the way through", and normalising an
  empty list spells that out as one segment at zero. The two are the same
  performance, so no check on which take is heard can tell them apart. What
  tells them apart is `TakeFolder::operator==`, which decides whether the
  project is dirty and whether an edit reaches the undo stack: without those
  guards a click that misses, or a drag off the end of the folder, pushes an
  undo step for an edit that did not happen, against the rule that undo is one
  step per finished edit rather than one per mouse movement. Every other test
  in the file drags on a comp that has already been normalised, where both
  spellings have collapsed to the same one, which is why the case was invisible.

Reasoning about a no-op is not the same as measuring one. The diff is cheap
and it should be the step, not the argument.

### The six genuine no-ops

Each measured byte for byte identical over the same sweep, not merely
unobserved.

| Mutation | Why it changes nothing |
|---|---|
| The folder's end is allowed a fade out | `boundary()` saturates at the folder length, so the span past the last boundary has zero width and the half width is zero regardless. Two independent mechanisms prevent a fade there |
| The take index is not clamped before indexing the takes | `normaliseCompSegments` has already clamped every index below the take count, and does so against `min (numTakes, kMaxCompTakes)`, which stays in range even for a list longer than the cap |
| The closing boundary is pushed even at the folder's end | Normalising erases any boundary at or past the end, so pushing it unconditionally is the same as not pushing it |
| A boundary exactly at the far edge of the drag survives the erase | What plays after the drag is read before the erase, so the boundary pushed at that edge carries the same take, and the later-wins rule collapses the pair |
| The renumbering uses `>=` rather than `>` | The preceding branch has already consumed the equal case, so the two conditions are the same condition |
| The orphaned stretch's fallback take is not clamped | `compTakeRemoved` normalises before returning, which clamps it to exactly what the explicit clamp would have given |

All six are defence in depth rather than dead code, and three of them are the
second of two guards on the same thing. They stay.

### What is now checked

`Tests/CompModelTest.cpp`, 473 lines to 861, still 5 seconds under the
sanitizers. The failure messages in the randomised loops are built only when
something is wrong: four million eager concatenations cost six times the rest
of the file put together.

- **What a drag means**, over 20000 randomised drags onto comps already being
  worked on: the take asked for is heard across the stretch asked for, and
  everything outside it reads exactly what it read before.
- **A drag that does nothing leaves an uncomped folder uncomped**, for five
  shapes of nothing: off each end, a click, a drag narrower than the tenth of
  a millisecond that is the floor, and one starting exactly at the end.
- **A join is the width it was asked for**, never wider, and exactly right
  where both spans either side can hold it.
- **`compTakeAt` and the spans agree**, on every span of every randomised comp
  and after every take deletion.
- **No read range runs backwards.**
- **A crossfade of NaN, of either infinity, and of two negative widths** gives
  no join at all rather than a hole at every join, with unity power checked at
  4000 points across the folder for each.
- **A boundary on or a hair before the folder's end is dropped**, for five
  positions around it.
- **A boundary whose position is not a number is dropped rather than moved to
  zero**, checked against the list itself.
- **The later of two edits on one spot wins** on sixty four doubled
  boundaries, which is long enough that an unstable sort reorders them.

---

## 2026-10-21: the one pole section

### What was looked at

`Source/Fx/OnePole.h`, 203 lines, no JUCE. It was chosen for the oldest reason
in this file: the header claimed at line 44 to be "Verified in `OnePoleTest`",
and no `OnePoleTest.cpp` existed. What covered it was three functions inside
`Tests/PassFilterTest.cpp`, which is a test of the cascade built on top of it.

What sits on it is the reason it was worth a night. `Fx/PassFilter.h` uses it
for every odd order, so a six decibel per octave high pass, which its own
header calls the single most used filter in a mix, is this section and nothing
else. The header names the phaser's first order allpass and the gentle shelves
as the other two jobs only it can do.

### One real fault, and it is a blast of noise

**A corner set at one sample rate and then read at a lower one puts the pole
outside the unit circle, and the section runs away to infinity.**

The corner was clamped against Nyquist once, in `set`, using the sample rate as
it was at that moment. The rate outlives that call. Handed a corner near the
top of a 192 kHz band and then told the rate is now 48 kHz, the section kept a
corner past the new Nyquist, and the tangent of a frequency past Nyquist is
negative: `c` came out negative with it and the pole landed at 1 - 2c, outside
the circle.

Measured, every one of the five responses reaches a non-finite output inside
400000 samples, at every pair of rates tried: from 96 or 192 kHz down to 8,
22.05, 44.1 or 48. It is not a drift. It is a few seconds of doubling, and
then the output is whatever infinity sounds like through a converter.

Nothing reports it, which is the shape this file keeps recording. The driver
change that caused it was minutes earlier, and the symptom is in the mixer.

Not reachable today. The only thing using `OnePole` is `PassFilter`, which
re-sets its sections from the frequency it was asked for whenever the rate
moves, so the stale corner never survives. It is reachable by anything that
holds a section and is told the rate has changed, which is exactly what the
header says the phaser and the shelves are going to do.

**Fixed** by clamping on the way to the coefficient, in `update()`, rather than
once in `set`. `frequency` now keeps what was asked for and the ceiling is
applied against whatever the rate is by then. That also fixed an ordering
fault that was sitting next to it: the one hertz floor and the ceiling were
applied as one expression, so below about two hertz of sample rate the floor
was itself above the ceiling. The floor is applied first now and the ceiling
last.

**`Svf.h` has the identical shape**: the same clamp, in the same place, with
the same `setSampleRate` that calls `update()` without re-reading it. It is
not reachable there either, because `LowPassGate` and `Voice` both re-set the
cutoff on every block, but it is the same latent fault in a file that far more
of the studio runs through. It wants its own night rather than being dragged
into this one.

### One more fault, smaller and of the same family

**An unconfigured section gave two different wrong answers.** `c` started at
zero, so `process` returned silence for ever while `magnitudeAt` took its
degenerate branch and reported unity. The members said a one kilohertz low
pass at 44.1 kHz and neither answer was that, and the two did not agree with
each other.

**Fixed** by building the coefficients in a constructor. The useful
consequence is that `c` is now strictly between nought and one at every
setting of all three arguments, which makes the degenerate branch in
`magnitudeAt` genuinely unreachable rather than nearly so. See the survivors
below.

### What the old coverage was missing

It caught more than it looked like it would: every breakage of the recursion
in `process` is caught, through the order one path in
`runningItMatchesTheCurve`, and the coefficient algebra is caught by the
magnitude checks. Three things were not covered at all.

**The direction of the phase.** The existing check said in its own comment
that "the direction is asserted rather than the amount", and then asserted
`std::fabs (all.phaseAt (...))` against pi, pi/2 and zero. Taking the modulus
is precisely the direction being thrown away. Negating the whole of `phaseAt`
passed, and the header says the other sign "is also an allpass and it puts the
notches somewhere else".

**`phaseAt` against anything that runs.** `magnitudeAt` carries a comment
about a curve drawn from a second copy of the algebra being a second copy that
can disagree, and `magnitudeAt` was checked against the running filter.
`phaseAt` was a second copy that nothing had ever compared against a sample.
The sharpest demonstration: building the high pass inverted, `m0 = -1` and
`m1 = 1`, leaves every magnitude in the file identical to the last bit and
turns the phase by half a cycle. It passes the old coverage completely. In a
mix that is a six decibel per octave high pass that flips the polarity of
whatever goes through it, which cancels against any parallel path.

**Every clamp and guard in the header.** All seven could be removed without a
single check noticing, because none of them is reachable through `PassFilter`,
which clamps before it, and nothing else drove the section directly.

**The complementary check was a tautology.** It computed
`1/(1+s) + s/(1+s)` and compared it against one. That is an identity in `s`
and is true however either section behaves; neither filter appeared in it.

### What is now checked

`Tests/OnePoleTest.cpp`, 1100 lines. Every check drives the running section
and reads the complex gain back out of its output, which is the only way to
say anything about `phaseAt` at all.

- **All five responses against the specification each one is named by**, in
  phase as well as magnitude, over 240 randomised settings at four sample
  rates: 2880 readings, worst off by 2.9e-14 of its own size and 2.2e-14
  radians. The closed forms are written from the specification rather than
  from `update()`: a one pole shelf is `(A + jw)/(1 + jw)` with its half gain
  point at the corner, which is what fixes the prewarping, both output
  coefficients and the recursion together.
- **Both drawn curves against the same measurement**: 2.5e-14 dB and 1.2e-14
  radians.
- **The allpass turns the phase positive and falling**, measured off the
  output: half a cycle at the bottom, a quarter at the corner, nothing at the
  top, with the direction asserted rather than its modulus.
- **The two pole prewarping has a signature.** Dividing by the fourth root of
  the gain rather than the square root is the obvious thing to write, because
  it is what every two pole shelf in the project does, and it leaves the
  shelf a shelf with the right two ends. All that moves is the corner, which
  is the number on the control: at eighteen decibels of boost it reads
  12.371 dB where it should read 9.
- **The pair adds back up to the input on the running sections**, to 1.1e-16.
- **Sweeping the corner under a steady signal does not move the output**, by
  1.8e-15 of its own level across the whole band in both directions. That is
  the whole of the topology preserving claim: the state of a trapezoidal
  integrator is the integrator's own output and does not depend on the
  coefficient, so with the input held still the corner can be put anywhere
  without a click.
- **Every setting is stable**, read as the envelope of an impulse response
  shrinking from one window of 20000 samples to the next. A ratio rather than
  a floor at some sample number, because a corner of one hertz at 192 kHz is
  perfectly stable and still a thirtieth of its peak after a third of a
  million samples, while a corner left at Nyquist rings at exactly constant
  amplitude for ever and only a ratio sees that. Includes the rate change that
  found the fault above.
- **The corner is three decibels down where it was asked for**, from one hertz
  to 0.489 of the rate, within 4.3e-8 dB, and clamped rather than honoured
  past the ceiling.
- **An unconfigured section is the filter its own defaults describe**, both
  drawn and run, to zero.
- **Nonsense in the rate, the corner and the gain at every type** stays
  finite and bounded, the corner stays three decibels down, the curve does not
  turn back on itself, and an allpass stays flat.

It runs in 2.3 seconds with the sanitizers on.

### Mutation testing

Forty eight deliberate breakages of `Source/Fx/OnePole.h`, each compiled with
`-fsanitize=address,undefined -fno-sanitize-recover=undefined` exactly as
`Tests/run.sh` has them. **Forty five were caught.** All three survivors are
genuine no-ops rather than gaps, and all three are now written down in the
header.

- **The degenerate guard at the top of `magnitudeAt` removed.** It is a
  backstop that nothing reaches. With the corner floored at one hertz and then
  held under 0.49 of the rate, the tangent is strictly positive and finite and
  `c` is strictly between nought and one at every setting, so the branch never
  fires and removing it changes no measurement. That is an argument, so the
  test turns it into a reading: it asserts the corner is three decibels down
  whatever nonsense it was given, at every type and every rate, and three
  decibels down is not the flat unity this branch returns. The branch was
  reachable before this night, by an unconfigured section, and the constructor
  closed that.
- **A negative frequency no longer folded to DC, in `magnitudeAt`**, and
  **the same in `phaseAt`**. A negative frequency is not a request either can
  answer: a magnitude is even in it and a phase is odd, so folding to DC and
  reflecting are both defensible and neither is what a curve is for. Nothing
  asserts which happens, deliberately. What the test does assert is that the
  answer stays finite and the magnitude stays positive.

### Checked and found sound

- **The recursion itself**, which the old coverage already proved and which
  nine further breakages confirmed: the integrator, the state update, the two
  output coefficients and the normalisation of `c`.
- **The shelf prewarping in both directions**, by the square root of the full
  gain, against the half gain point of `(A + jw)/(1 + jw)` worked out from the
  specification. The header's arithmetic about it is correct, including the
  claim that a two pole shelf uses the fourth root.
- **Smith's AP1 is the sign the header says it is**, and the high pass minus
  twice the low pass really is it.
- **`reset` is exact** and nothing else moves the state.

### Also corrected

`Tests/PassFilterTest.cpp` kept the check that lied about asserting the
direction of the phase, and the tautology. The modulus is gone, so those three
assertions now say what their comment says, and the tautology is gone with a
note saying where the question is actually asked. Its header now points at the
section's own file.

### Left alone deliberately

- **`Svf.h`'s identical clamp**, as above. Its own night.
- **Both negative frequency folds**, as above.
- **`Fx/Unit.h`**, 234 lines with no JUCE and no test, which looked like a
  target until it turned out that nothing in `Source` or `Tests` references it
  at all: it describes itself as the shape every effect has, alongside an
  `Fx/Plugin.h` that does not exist yet. It is scaffolding for work in
  progress rather than code anything runs, so a test over it tonight would
  have been a test of a decision somebody else is still making.

---

## 2026-10-14: the oversampler, at every sample rate a device can open at

### What was looked at

Every JUCE-free header in `Source` already has a test, so the choice was the
test that looked weakest rather than the header that had none.
`Fx/Oversampler.h` had the lowest ratio of test to source of any DSP header in
the project, 398 lines against 424, and everything nonlinear in the studio
sits on top of it: the wavefolder, the saturator and the instrument's whole
oversampled section. Its own header says a poor filter here "leaks the
aliasing straight back in, and the oversampling then costs four times the
arithmetic for nothing", which makes it the one place where being wrong is
both invisible and expensive.

It was weaker than it looked in one specific way, and it is the reason both
faults below went unseen: **it measured at 48 kHz only**. The filter
specification is derived from the base rate, so one rate proves one rate.

### Two real faults, both silent

**1. At any sample rate of 40 kHz or below there was no antialiasing filter at
all.**

Each stage's stopband has to start at its own output rate minus the passband
edge, because content just above that is what folds to just below 20 kHz. With
a fixed 20 kHz edge that specification inverts as the rate comes down: at
40 kHz the stopband would start at 20 kHz, which is where the passband ends,
and below that it would start below the passband. `design` hit its own
`! (stopband > passband)` guard and returned an empty tap vector, and
`Fir::process` returns its input unchanged when it has no taps. So the
outermost stage became a wire in both directions: `upsample` zero-stuffed
without interpolating and `downsample` threw away every other sample without
filtering.

Measured, at a 32 kHz base rate and four times oversampling, a tone injected
into the oversampled stream at 19.25 kHz came back into the audible band at
**0.00 dB**, which is to say entirely. 22.05 and 16 kHz read the same. At
16 kHz both stages collapsed and `latencySamples` reported **minus three
quarters of a sample**, because the length of an absent filter is zero and the
arithmetic takes one off it, which the studio's delay compensation would have
taken at its word.

This is the shape `CLAUDE.md` calls a guard that defeats the feature it
guards, exactly as `playable(0.0)` did. The guard was correct about the
specification being impossible and wrong about what to do next.

Reachable: the sample rate is whatever the device hands over. JUCE's device
selector offers every rate the driver reports, and a laptop's own converter or
a shared mode WASAPI endpoint configured for a headset will offer 32 kHz or
lower without being asked. Nothing in the studio refuses one.

**Fixed** by deriving the passband edge from the rate instead of fixing it.
`passbandEdgeHz` inverts Kaiser's tap estimate against `mostTaps` and
`stopbandDb`, which between them fix the narrowest transition that can be
turned over at the depth this design claims, and takes the edge as high as
that allows. Above about 42 kHz it never binds, so the edge is 20 kHz exactly
and **nothing about 44.1 kHz or above changes at all**. Below it the edge comes
down with the rate: 15.2 kHz at a 32 kHz rate, 10.5 kHz at 22.05 kHz. A low
rate gives up a little off the top of its own band, which it can afford,
rather than giving up the thing that makes oversampling worth doing. The test
now asserts the edge is 20 kHz for every rate at or above 44.1 kHz, so a later
change that narrows the passband at the rates people actually use is a failure
rather than a surprise.

**2. The inner stages reached 82 dB where the design claims a hundred.**

`fewestTaps` was 16. Kaiser's tap estimate is asymptotic and the inner stages
have an enormous transition to make, so the estimate asked them for seventeen
taps, which is where it stops delivering what it promises. Measured at the
stop edge, which is the one frequency that matters and also the one where the
estimate is least accurate, the worst fold into the audible band was
**-82.2 dB at 88.2 kHz by four times** and the same at 44.1 kHz by eight. That
is below the test's own -90 dB bar, so this was not a claim that needed
reinterpreting: it was a failure the test could not reach.

**Fixed** by raising `fewestTaps` to 24, which is where the measurement says
the estimate becomes trustworthy. Every rate from 22.05 to 192 kHz and every
factor from two to eight now measures **-91.9 dB or better**, worst at 48 kHz
by a tone at 28 kHz. It cost eight taps on the cheap stages and nothing on the
expensive one, which never reaches the floor.

### One claim corrected rather than made true

`stopbandDb` said a hundred decibels, described as a figure that measures. It
does not: it is the figure Kaiser's window parameter and tap estimate are both
taken from, and the real worst case at the stop edge is 91.9 dB. Designing for
110 instead was measured too and brings the worst case to 97.8 dB for about
twelve per cent more taps. It was not taken: six decibels at one frequency, a
hundred below the signal, is not worth that where the oversampler is already
the largest single cost in the instrument. The header now says which number is
the design figure and which is measured, and the test prints the measured one
on every run.

The comment above `passbandHz` also claimed the turnover happens between
20 and 24 kHz, which is the Nyquist of a 48 kHz rate rather than where the
stopband actually starts, 28 kHz. Corrected.

### Two gaps in the test that no fault had found yet

**The per-phase normalisation of the interpolating filter was invisible.**
`CLAUDE.md` records it as a real past bug worth five parts in a million on a
constant, and nothing checked it. It cannot be seen in the round trip, because
the ripple it produces sits at half the oversampled rate, exactly where the
decimation filter is designed to stop. It is visible only in the oversampled
stream, which is also the only place it matters, since that stream is what the
nonlinearity reads. There is now a check that a constant 1.0 comes out of the
interpolator as a constant: it measures 8.9e-16, pure rounding, and the
documented bug reintroduced measures 1e-6.

**The reported delay was held to one sample where the code is exact to a
tenth of a picosecond.** A cascade of linear phase filters puts the centre of
energy of an impulse exactly on its group delay, and the agreement measures
1.1e-13 samples. A tolerance of one sample let three separate half-sample
mistakes through. It is now 1e-4.

### Mutation testing

Thirty five deliberate breakages of `Fx/Oversampler.h`, each compiled with
`-fsanitize=address,undefined -fno-sanitize-recover=undefined` exactly as
`Tests/run.sh` has them. **Thirty three were caught.** Both survivors are
genuine no-ops rather than gaps, and both are now written down in the header
so nobody goes looking for the test that should have caught them:

- **Letting the odd-tap step walk past `mostTaps`.** The clamp to the ceiling
  is followed by a step up to an odd count, which can land one past the
  ceiling, and coming back down by two is a backstop on a path nothing takes:
  with the passband edge now derived from `mostTaps`, the estimate never
  reaches the ceiling at any rate. Unreachable, so unfailable.
- **Aiming every stage's stopband at Nyquist rather than at the rate minus the
  edge.** The header records this as having measured -34 dB, and that figure
  is for a fixed number of taps. The taps here are not fixed, so asking for a
  stopband that starts lower and letting the estimate pay for it is not worse,
  it is twice the price: 154 taps at 48 kHz rather than 77, for a filter that
  stops 4 kHz lower than anything needs. A performance regression and nothing
  else, which no measurement of quality can fail.

### Checked and found sound

- **Every caller guards a refused `upsample`.** `downsample` has no size check
  of its own and does not need one: `Saturator::process`, `WaveFolder::process`
  and `Voice::throughTheNonlinearSection` all return on a null return from
  `upsample` before reaching it.
- **The buffer swap in `upsample`.** The data the caller modifies is in the
  vector `scratch` names after an odd or an even number of swaps alike, and
  `downsample` reads that one. Both buffers are the same size, so swapping
  them cannot leave either short.
- **`latencySamples` against the rate each stage runs at.** Measured against
  an impulse at eight rate and factor combinations and exact at all of them.

### Left alone deliberately

- **The CPU cost at a low rate.** The outermost filter at a 32 kHz rate is 255
  taps rather than 77, so the oversampler costs roughly twice there. Correct
  and slower beats wrong and fast, and the rate is an unusual one. If it ever
  matters, the lever is the passband edge rather than the stopband depth.
- **Designing for 110 dB**, as above.
- **The polyphase form.** `CLAUDE.md` names it as the obvious next step: the
  interpolating filter multiplies by a zero every other tap and the decimating
  one computes an output that is thrown away, so each is exactly twice the
  work it needs to be. That is a performance change, not a hardening one, and
  it would want its own night and its own before and after measurement.

## 2026-11-18: the tuner's load bearing numbers, which nothing reproduced

Picked from `Research/BACKLOG.md`'s own list of what was left undone, where it
is stated plainly:

> **The reading cost table and the tear rate figures are still not
> reproducible from anything checked in.** `CLAUDE.md` names `*Probe.cpp` as
> the mechanism for exactly this and there is no `TunerProbe.cpp`. These
> figures are load bearing: they set the duty cycle, which sets the reading
> rate, which decides the whole vibrato result.

This is category 4 of the hardening brief: a claim stated as measured, with no
measurement in the tree that still produces it.

What is claimed and by whom:

- `Tuner.h`, above `Pacing`: a four row table of what one reading costs, 9 ms
  at 44.1 kHz, 11 at 48, 48 at 96 and 197 at 192, said to be a release build
  measurement, and the statement that the cost goes as the square of the
  sample rate.
- The same comment, derived from that table: reading rates of 8.5 a second at
  44.1 and 48 kHz, 4.5 at 96 and 1.1 at 192; mean hops of 118 ms at 44.1 and
  221 ms at 96; a quarter of a core as what `dutyMultiple = 3` holds the
  analysis thread under.
- `Tuner.h`, above `InputRing`: tear rates measured with two real threads, 38
  per cent of accepted snapshots torn at a capacity of the snapshot plus 64
  with 512 sample blocks, 29 out of 147572 at the snapshot plus 512, and none
  out of 412710 at four times the snapshot.
- `Tests/TunerTest.cpp:2249` hard codes the four cost figures, and
  `sweepVibrato` is handed 0.009 and 0.048 out of the same table, so the
  vibrato conclusions, 4.9 cents over 14 readings and 18.5 cents at 192 kHz,
  rest on numbers nothing checks.

### What is being done

A `Tests/TunerProbe.cpp` that measures all of it, and a check in the suite for
the parts that are arithmetic over a cost rather than a property of a machine.
The absolute milliseconds belong to whatever processor runs the probe, so the
machine independent claim, that the cost goes as the square of the rate, is
what the probe holds to a bound, and the derived rates are checked against
`Pacing` itself.

Then mutation testing of whatever is added.

### The fault

**`InputRing`'s tear check was blind to one audio block at every ring size, and
the header called the thing that was supposed to close that a correctness
requirement.** A torn snapshot reaching the estimator is a discontinuity in the
middle of the buffer, which YIN reads as a perfectly plausible and completely
wrong period: the tuner shows a confident note that is not the one being
played, with nothing on screen to say so.

The arithmetic. The reader takes `before`, copies `[first, first + want)` where
`first = before - want`, then takes `after`. Call the writer's true position,
including the block it is partway through, T. The counter is published after a
block rather than during it, so `after <= T <= after + block`. The copy survived
only if the writer never came back round onto `first`, which is
`T - first <= capacity`. Comparing `after - first` against the capacity, which
is what it did, therefore accepts everything up to `T - first <= capacity +
block`: a window one block wide, at **every** capacity.

The header instead carried

    capacity >= snapshot + 2 * largest block the callback will deliver

and called it a correctness requirement, with tear rates quoted beside it as
though the requirement were what the rates demonstrated. No capacity could have
closed a window whose width does not depend on the capacity.

Measured by `Tests/TunerProbe.cpp`, with the detection validated first against
a ring nobody was writing to (20000 accepted, 0 torn):

| capacity | accepted | torn | torn share |
|---|---|---|---|
| snapshot + 64 | 43965 | 27987 | 63.66% |
| snapshot + 1 block | 45524 | 29 | 0.06% |
| snapshot + 2 blocks, **the stated requirement** | 43129 | 6 | 0.01% |
| snapshot + 3 blocks | 59990 | 3 | 0.01% |
| snapshot + 4 blocks | 69697 | 4 | 0.01% |
| snapshot x 4 | 200000 | 0 | 0.00% |

**A rate that stops falling as the ring grows is the signature of a fixed blind
window rather than of a ring that is too small, and reading it as the latter is
how this survived two audits.** The three capacities the header quoted were two
below the requirement and one nearly four times it, so between them they said
only that a small ring tears and a large one does not, which was never in
doubt. Nothing had ever walked across the boundary the requirement names.

### The fix

Compare against `capacity - block` instead. The same algebra then gives
`T - first <= capacity`, which is the condition itself, so the check is sound at
any capacity and does not lean on the ring being generous. The ring has to be
told the largest block that can land during a copy, so `setSize` takes it and
has **no default**: the engine passes `largestStudioBlockSamples`, the same
constant the capacity is derived from, and a single threaded caller passes zero,
which is a statement about its writer and not a way of switching the check off.
The span is clamped at zero rather than allowed to go negative in int arithmetic
and wrap to the largest possible span.

The `snapshot + 2 * block` figure is kept and is still required, for the reason
it actually serves rather than the one it was given: a copy is accepted only if
the writer advanced at most `capacity - block - snapshot` during it, and the
writer advances in whole blocks, so below that a reader overtaken by a single
block is refused every time. That is the right way round. A ring too small now
reads as a needle that does not move instead of one that lies.

With the honest bound, over the same capacities, the same writer and the same
run: **zero torn at all six**, and acceptance healthy at the requirement and
above (43255 accepted at the requirement, 200000 at four times the snapshot).

**Nobody will have heard it.** The shipped ring is `studioRingCapacity()`, four
times the snapshot, where the probe found no torn snapshot in 200000 even with
the old check. It was a fault in waiting that the capacity margin was carrying,
which is why the margin is now documented as buying a needle that moves rather
than as what makes a snapshot trustworthy.

### What the probe does and does not settle

`Tests/TunerProbe.cpp` reproduces the fault through the shipped ring rather than
through a copy of it, by passing a block bound of zero, which is the old check
exactly. A probe that demonstrates a bug against its own reimplementation of the
code demonstrates nothing.

- **The window table is exact and reproduces to the sample**: 5734, 6239, 12473
  and 24939 at 44.1, 48, 96 and 192 kHz, 130 ms at every rate.
- **The reading cost table is corroborated and is machine dependent.** This
  sandbox measured 4.5, 5.4, 25.6 and 81.6 ms against the header's 9, 11, 48 and
  197. That is a uniform factor of about two at the first three rates and 2.4 at
  the top, which is one machine being faster than another rather than a figure
  being wrong. The claim a processor cannot change, that the cost goes as the
  square of the sample rate, is what the probe holds to a bound: measured 4.77x
  and 3.19x across the two doublings, against 4.
- **Every figure the comment derives from that table is right.** Checked as
  assertions in the suite now rather than printed: 8.45 and 8.48 readings a
  second at 44.1 and 48 kHz against the stated 8.5, 4.53 at 96 against 4.5, 1.10
  at 192 against 1.1, and mean hops of 118.3 and 220.9 ms against the stated 118
  and 221. The quarter of a core that `dutyMultiple = 3` is said to hold is
  21.7% wherever the duty cycle binds.
- **`studioRingCapacity` reproduces**: 99756 samples, 0.52 s at 192 kHz and
  2.26 s at 44.1 kHz, against a requirement of 41323.
- **The tear percentages themselves are a race and are not reproducible as
  numbers.** 63.66% here against the header's 38% at the snapshot plus 64, on
  two cores against however many the original had. What reproduces is the
  ordering and the zero, which is what the decision rested on. The header now
  quotes the probe's figures and says they are a race.

### Mutation testing

Seventeen mutations, compiled with the sanitizers exactly as `Tests/run.sh` has
them. Fourteen caught, three survivors, of which two were real gaps in the first
draft of the new test and are closed, and one is a provable no-op.

| # | mutation | result |
|---|---|---|
| 1 | the subtraction removed, which is the original fault | caught, including by the racing check |
| 2 | one sample too generous, `cap - maxBlock + 1` | caught |
| 3 | the clamp on the span removed | **survived**, gap, closed |
| 4 | two blocks subtracted instead of one | caught |
| 5 | `maxBlock` never stored | caught |
| 6 | `<=` becomes `<` in the comparison | caught |
| 7 | tear check becomes a did-anything-arrive check | caught |
| 8 | the check removed entirely, `return true` | caught |
| 9 | the writer publishes before it copies | caught, only by the new racing check |
| 10 | `first` one sample late | caught |
| 11 | `setSize` leaves the counter behind | **survived**, gap, closed |
| 12 | an overfilled write keeps the oldest samples | caught |
| 13 | the negative clamp on `maxBlock` removed | **survived**, provable no-op |
| 14 | `maxBlock` not updated on a resize | **survived**, gap, closed |
| 15 | `jitter` halved to 0.2 | caught by the new rate assertions |
| 16 | `dutyMultiple` 3 becomes 2 | caught |
| 17 | the nominal interval 100 ms becomes 120 | caught |

**The two gaps, and why they are worth recording as shapes.**

Mutation 3 was checked at a capacity **equal** to the block, where the
subtraction is zero whether it clamps or not, so removing the clamp passed. It
needs a capacity **below** the block, where int arithmetic goes negative and the
cast wraps to the largest possible span and accepts everything. A check that
pushes a guard to its boundary is testing the one value most likely not to
exercise it.

Mutation 14 was checked by resizing with the **same** bound twice, so a bound
carried over from the first call was invisible. It resizes with a larger one
now. Same shape: a reset is only observable against a different value.

**The no-op, mutation 13.** Clamping a negative block bound at zero looks like it
must be observable, because the span is the capacity less the block and a
negative block would add headroom. It cannot: `readLatest` refuses `want > cap`
before the span is computed, and `want` is the only thing extra headroom could
ever admit. A check asserting that a negative bound refuses the whole ring was
written, failed against correct code, and is recorded in the test as a no-op
rather than bent until it passed.

**One breakage the suite cannot reach, named so nobody hunts for the test.**
Passing a bound of zero at the engine's own call site, where a device callback
is writing, reintroduces the fault exactly. `AudioEngine.cpp` cannot be compiled
without JUCE, so no test here can see it. That is precisely why `setSize` has no
default parameter: the bound has to be said out loud at every call site, and the
one call site that matters says `Tuner::largestStudioBlockSamples`, the same
constant the capacity is derived from, so the two cannot drift apart the way the
capacity and the requirement once did.
