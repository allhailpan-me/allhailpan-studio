# Research backlog

## Standing note: the instrument half of the timing offset is proved on all three platforms, and no release is cut for it

Pull request #137, squashed to `main` as `56798a1`, with the release note on
`619e0a0` under a heading of its own, `Since v0.16.0`, because v0.16.0 shipped
the audio half of this slider and this comes after that release rather than
beside it in the file.

**The evidence, on the shipping tree rather than on a cousin of it.** The tree
that was squashed is `3465a58`, and run **52277036704** on that exact commit is
`completed/success` on all four jobs: `tests`, `ubuntu-latest`,
`windows-latest` and `macos-latest`, the last on a real runner rather than
cancelled in allocation. It was merged on three of the four, which is what the
rule allows, and macOS came in twenty five minutes later rather than never. The
earlier commit `dba6400`, which carried the whole feature before the audit
fixes, is `completed/success` on all four as well, so both the feature and the
fixes compiled everywhere.

**No release.** One user visible change, merged the same day v0.16.0 published
three of them, and this project's own precedent is to let them accumulate: the
12-24 entry calls five features one minor bump, and 12-27 merged without cutting
anything. Nothing in here is a fix to something shipped and broken, so there is
nobody waiting on it. The condition for the next release is the usual one, which
is enough user visible work to be worth somebody downloading three zips for, and
whoever cuts it should run the `release-manager` agent over the whole span
rather than over this change.

**What is worth a look before it ships to anybody.** The retrigger. Moving the
slider while the transport rolls releases a note the part no longer holds at the
new position, which is the right side to err on and is still a sound somebody
will meet without expecting it. It cannot be measured here: nothing in `Tests/`
hears anything, and the model of `scheduleMidi` that proves no note hangs proves
nothing about how the retrigger sounds under a hand on the control. The release
note says so plainly and says to set the figure with the transport stopped.

## Standing note: v0.16.0 is out, and it is the first release whose notes are whole

Published from run **52211790609** on `a65bf6b`, with **completed/success on all
four jobs**: `tests`, `ubuntu-latest`, `windows-latest` and `macos-latest`, the
last on a real runner rather than cancelled in allocation. All three platform
zips are attached, and the body is **25 464 characters**, which is what the dry
run against the file predicted to the character, ending on the link to the
history rather than mid sentence.

Three user visible changes went in it: duplicating an effect (#134), the timing
offset on each strip (#132) and the switch on each send (#130). A minor bump on
the 12-24 precedent, where five features was one.

One thing worth knowing for next time. The dispatch sat `pending` for twenty
minutes behind the push run for the same commit, because both are non pull
request events on `refs/heads/main` and the concurrency group only cancels in
progress for pull requests. The push run had finished tests, Windows and Linux
and was holding a queued macOS job, so it was a duplicate of work the release
run would redo. Cancelling it let the release through at once. The rule the
concurrency comment is protecting is about cancelling a RELEASE halfway, which
would leave a tag with some of its platforms attached; cancelling a plain build
of the same commit costs nothing. A release dispatched straight after a merge
will always queue behind that merge's own build.

## How it was fixed: the truncated release body

The reason the 12-26 and 12-27 notes below give for cutting no release is
closed. The release body was the whole of `RELEASE_NOTES.md`, which passed
GitHub's undocumented 125 000 character body limit a while ago, so v0.12.0
through v0.15.0 were every one of them published with a body that stops mid
sentence. v0.15.0's is exactly 124 999 characters and ends "which is why the lit
button in the transport".

It went unnoticed through four releases for the reason these faults always do.
Nothing failed and nothing warned, the notes a reader actually wanted were the
newest ones and those are at the top of the file, so what was lost was the
oldest history, which nobody was reading anyway. Present, plausible and wrong,
in the record rather than in the signal.

**The body is now this version's notes rather than all of them**: the preamble,
which is the downloads and the warnings and the known limitations, plus the
newest `## Since` section, with the older sections linked rather than pasted.
That is 25 464 characters for v0.16.0 and it grows by one version at a time
instead of by all of them.

**And the length is checked rather than hoped for.** The release step fails if
the body is over the limit, and fails if the file has no `## Since` section at
all, which would publish a release whose notes are only the preamble. Same
reasoning as the ASIO configure line: a silent truncation is worse than a red
build, because a red build tells somebody.


## Standing note: the duplicate is proved on all three platforms, no release is cut for it, and the merge commit's own title is wrong

The tree merged as #134 finished **completed/success on all four jobs**:
`tests`, `ubuntu-latest`, `windows-latest` and `macos-latest`, the last on a
real runner rather than cancelled in allocation, so the platform evidence is
direct rather than argued from an earlier commit.

**Deliberately not released**, on the 12-26 note's own arithmetic below. There
are now two user visible changes since v0.15.0 rather than one, the timing
offset and this, and the 12-24 entry's precedent is that five features was a
minor bump. The other reason is unchanged and is still open: the release body is
silently truncated at 124 999 characters and `RELEASE_NOTES.md` is past that by
a wide margin, so cutting tonight would publish a fifth body that stops mid
sentence.

**And the squash merge title on `main` says "with its settings and its
automation", which is false.** It is the draft pull request's title, written
before the automation decision changed, and a merged commit message cannot be
edited. Recorded here rather than left, because it is the same fault the audit
found in this file and in `FxMove.h`: a record that disagrees with the code
sends the next person to change the code. The pull request body, the backlog
entry below, `Source/FxMove.h` and `RELEASE_NOTES.md` all say the true thing,
which is that a duplicate carries its settings and not its automation.

## Standing note: the timing offset tree is proved on all three platforms, and no release is cut for it

Run **51933132413**, the pull request run for `9c8e3bd`, which is the tree
merged as #132, finished **completed/success on all four jobs**: `tests`,
`ubuntu-latest`, `windows-latest` and `macos-latest`, the last on a real runner
rather than cancelled in allocation. So the platform evidence for this change is
direct rather than argued from an earlier commit.

**Deliberately not released.** v0.15.0 was cut on 12-24 and this is one user
visible change since, plus #131's hardening, which has nothing audible in it.
The 12-24 entry's own arithmetic is the precedent: five features was a minor
bump. One is not. The other reason to wait is still open and is recorded below:
the release body is silently truncated at 124 999 characters and
`RELEASE_NOTES.md` is now past that by a wide margin, so every release cut
before that is split publishes a body that stops mid sentence. Cutting a
release tonight would make a fifth.

## Standing question: ANSWERED on 2026-12-24 by dispatching, publishing and verifying v0.15.0, whose one fault is in the release body rather than in the build

**The two entries below are superseded as to their conclusion and sound as to
their evidence.** The dispatch that they record as refused twice was made today
and was not refused: the call went through first time, from a session that was
asked for it and allowed it. There is now a `v0.15.0` tag at `dad503f`, a
published release with all three archives on it, and `releases/latest` pointing
at it.

**The decision, made from the evidence rather than from the entries below.**
`git rev-list --count v0.14.0..HEAD` gave **23**, not the ten the 12-22 entry
counted, because thirteen more commits have landed in two days. **Five of the 23
are things the owner would notice**, and all five are the mixer: `d99eb8a`
(#122) the four VCA masters, `9273a58` (#123) a strip's fader and its VCA
assignment written as one change, `be97ac5` (#124) the stereo width, `5912be3`
(#126) the per slot mix, and `ae1a0a4` (#128) the per send panner. The rest are
hardening with nothing audible in it (#121 the wavefolder, #125 the gain ramp,
#127 the slot mix engine) and prose. Five features is a minor bump, so v0.15.0.

**The CI evidence is direct on `main` this time, which no previous entry here
could say.** Run **51580944612**, the push run for `ae1a0a4`, finished
**completed/success on all four jobs**: `tests`, `ubuntu-latest`,
`windows-latest` and `macos-latest`, the last on a real runner with all fifteen
steps. The tree that shipped, `dad503f`, differs from `ae1a0a4` only in
`RELEASE_NOTES.md`, this file, and the deletion of `resE.txt`. None of those
three compiles and CMake does not glob, so the shipped code is byte for byte
what that run built green. The 12-22 entry had to argue macOS from a byte
identical earlier commit; this did not.

**One inaccuracy was found in the notes and fixed before dispatching**
(`dad503f`). The summary paragraph at the top of `RELEASE_NOTES.md` still
opened on the stereo width, which was the newest thing when it was last
rewritten on 12-22, and neither the slot mix nor the send panner appeared in it
anywhere. The release body would therefore have introduced v0.15.0 by its third
newest feature. It now leads with the send pan, then the slot mix, then the
width and the masters. The same paragraph said "A project saved with either"
and named two settings where there are four, 16 through 19, so it now names
what each of the four would sound like coming back off an older build. The
"Since v0.14.0" section itself was checked claim by claim against `SendPan.h`,
`SlotMix.h`, `MixerComponent.h` and `ProjectIO.cpp` and needed nothing: the
link and own button, the slider reading the strip while linked, the pre fader
asymmetry, the position kept across a switch, the linear law holding level on a
correlated pair and costing 3 dB on an uncorrelated one, the 375 Hz first null
from 64 samples and a notch every 750 Hz above it, and the dry leg delayed to
the plugin's reported latency are all exactly what the headers say.

**macOS timed out in allocation twice in this one run before a third attempt
got a runner.** Cancelled, empty `runner_name`, zero steps, which is the
signature this span keeps meeting. The remedy stayed a re-run of that one job
through `POST /actions/jobs/{id}/rerun`, never a second dispatch of the same
tag. Worth carrying forward: between the first timeout and the success, the
release sat published with Windows and Linux on it and `releases/latest`
already moved, so the website's macOS link resolved to `v0.15.0` and returned
**404** for about forty minutes, where before the dispatch it resolved to
v0.14.0 and worked. A partly attached release is worse for the platform that is
missing than no release at all, because the redirect moves on the first
attachment rather than on the last.

**The verification, each item.**

- Three archives attached: `ALLHAILPAN-Studio-Windows.zip` (6 463 580 bytes),
  `-macOS.zip` (11 121 899) and `-Linux.zip` (8 380 736). All three fetched
  through `releases/latest` to a final 200 and all three carry `PK\x03\x04`.
- ASIO, read out of the release run's own Windows log rather than off a green
  tick. Job 159449782726, 12:56:05Z: `-- ASIO support enabled from
  D:/a/allhailpan-studio/allhailpan-studio/asiosdk/ASIOSDK`.
- `releases/latest` resolves to `v0.15.0` for all three names, and
  `releases/latest` itself reports `v0.15.0`.
- The release is `draft=false`, `prerelease=false`, at `target_commitish`
  `dad503f`, and `refs/tags/v0.15.0` on the remote is that same commit.

**THE ONE REAL FAULT, and it is not this release's: the release body is
silently truncated, and has been for four releases.** GitHub caps a release
body at 125 000 characters. `RELEASE_NOTES.md` is now 165 175, so the published
body is **124 999 characters and stops mid sentence**, inside the v0.8.0 era
paragraph about a soloed vocal keeping its reverb: 41 930 characters of the
oldest history are not on the release page at all. Checked back through the
releases, the body length is exactly 124 999 for **v0.12.0, v0.13.0, v0.14.0
and v0.15.0**, and 118 407 for v0.11.0, which is the last complete one. So the
notes outgrew the limit between v0.11.0 and v0.12.0 and three releases have
published a truncated body since without anybody noticing.

Nothing about v0.15.0 is lost: the summary, the downloads table, the warnings,
the known limitations and the whole "Since v0.14.0" section are at the top of
the file and are published in full, and the cut lands seven versions back. So
this is not a reason to pull v0.15.0 and v0.15.0 is no worse off than the three
before it. It is a reason to stop writing one file that is both the full
history and the release body, because the failure is exactly the shape this
repository keeps meeting: present, plausible, and quietly wrong at the end
where nobody scrolls. The obvious fix, to be decided rather than assumed, is to
move everything older than the last two or three versions into a `CHANGELOG.md`
that the body links to, and to have the workflow fail rather than truncate if
`body_path` is over the cap, since a limit that is enforced by silent
truncation is not enforced at all.

---

## Standing question: v0.15.0 is decided and NOT dispatched, because the dispatch itself was refused

**Correcting the entry below before anybody reads it as a release.** The
decision recorded there stands in full: the evidence, the three user visible
changes, the macOS reasoning and the two notes fixes are all as written, and
the notes are merged. What did not happen is the dispatch. The call

    gh api -X POST repos/allhailpan-me/allhailpan-studio/actions/workflows/build.yml/dispatches \
      -f ref=main -f 'inputs[release_tag]=v0.15.0'

was **refused by this session's permission system**, not by GitHub and not by
anything in the repository. So there is no `v0.15.0` tag, no `v0.15.0` release,
no release run, and nothing half published: the state is exactly what it was
before, except that `RELEASE_NOTES.md` now leads with the right two features
and is honest about what a master coming off an automated fader does.

**Nothing was attempted a second way.** A dispatch is the one step in this
workflow that cannot be quietly undone, and a session that has just been
refused it is the last thing that should be looking for another route to the
same button.

**What is left to do is one command**, with everything it depends on already
true:

- `main` is at the commit carrying the decision entry below, and the body the
  release would publish is the `RELEASE_NOTES.md` at that commit.
- The suite, Windows and Linux are green on `main` at `3c4a82a`, which is that
  tree's code exactly, and macOS is green at `c103ca1`, whose tree is byte for
  byte `be97ac5`'s. The run numbers and times are in the entry below.
- No `v0.15.0` tag and no `v0.15.0` release exist, checked with
  `git ls-remote --tags origin` and the releases list.

**Updated again on 2026-12-23: the release was not attempted, and the reason is
the same kind of refusal as last time rather than anything about the code.**
Launching the `release-manager` agent to make the call and run the verification
was refused by this session's auto mode classifier before the agent started, so
no judgement on whether to ship was reached and no dispatch was made. Nothing
was tried a second way: creating or pushing a tag by hand, or reaching the same
workflow through another path, is the same irreversible step wearing a
different hat, and a session that has just been refused it is the last one that
should be looking for another route to it.

So the state is unchanged except for what is written here and in the notes:
still no `v0.15.0` tag, still no release, and `main` now carries four user
visible changes waiting on one command. The owner has to either run the
dispatch himself or approve it in a session that asks him for it.

**Updated on 2026-12-23: the tree has moved and the body has changed.** A
fourth user visible change has merged since, the per slot mix (#126), and
`RELEASE_NOTES.md` now carries it at the top of the "Since v0.14.0" section
ahead of the width. So a dispatch of `v0.15.0` from `main` today publishes four
features rather than the three the decision below enumerates, and the body to
compare against is the `RELEASE_NOTES.md` at `main`'s head rather than at the
commit named above. Everything else in the decision stands and no dispatch was
attempted today: a step that cannot be quietly undone, already refused once, is
not something to go back to from a session the refusal was not lifted for.

Also worth carrying forward for whoever does dispatch it: the mix is the third
setting in a row, after the VCA masters and the width, that an older build
drops silently rather than refuses, which is what the file version bumps are
for. The notes say so for all three.

**Updated on 2026-12-24: a fifth user visible change has merged, and macOS is
green on the shipping tree rather than inferred.** The per send panner (#128) is
on `main`, and `RELEASE_NOTES.md` now leads the "Since v0.14.0" section with it.
Its own run had all four jobs green, `macos-latest` included, on a real runner
with all fifteen steps, after one re-run of the job that had timed out in
allocation: so the macOS evidence for this tree is direct rather than taken from
a byte identical earlier commit, which is what the 12-22 entry had to settle
for. The file version is now 19, and the pan is the fourth setting in a row that
an older build would drop; the notes say so.

**So the condition for whoever picks this up is: dispatch it, then verify what
came out.** The verification is not optional and none of it is done here,
because there is nothing yet to verify. Count the three archives, fetch each
one through `releases/latest`, read the Windows job's own ASIO line out of the
release run rather than off a green tick, and compare the published body
against the file rather than only checking that it is the notes. If the macOS
job is cancelled with an empty `runner_name` and zero steps, that is the
allocation timeout this span has now hit twice in an hour, and the remedy is a
re-run of that one job rather than a second dispatch of the same tag.

---

## Standing question: answered on 2026-12-22 by deciding to cut v0.15.0, with macOS proved on the shipping tree rather than on a run on main

Written before the dispatch, as the discipline here says to, and the dispatch
was then refused: see the entry above this one. Everything below is the
decision and its evidence, which stand. "Going out" in the next sentence was
true of the decision and is not true of a published release.

**v0.15.0 is going out.** The last tag is **v0.14.0**, cut on 2026-12-18 from
`3cc2847`, and `main` has reached **ten** commits past it over four days,
counted with `git rev-list --count v0.14.0..HEAD` rather than from what this
session remembered merging, which is the discipline the 12-08 entry added.

**Three of the ten are things the owner would notice**, and all three are the
mixer:

- `d99eb8a` (#122), four VCA masters: one fader over several strips, as a
  second gain stage after the faders rather than a remote control for them, so
  the balance inside a group survives a move on it.
- `9273a58` (#123), a strip's fader and its VCA assignment written as one
  change. Unassigning applied the master twice for a block or more, and both
  call sites had a window wide enough to make it certain rather than possible.
- `be97ac5` (#124), a stereo width on every strip, which is the first control
  in this studio that can act on what the control room's mono button has been
  able to show since v0.9.0.

The rest are `2bafc2f`, a wavefolder hardening with nothing audible in it (the
fold stayed bit identical; what was wrong was the advice about which notes are
clean), and prose.

**The evidence, and the one place it is not the usual shape.**

- `tests`: green on `main` at **`be97ac5`** (11:24:54Z) and again at
  **`3c4a82a`** (11:40:04Z).
- `windows-latest` and `ubuntu-latest`: green on `main` at both of those
  commits. The Windows job printed `-- ASIO support enabled from
  D:/a/allhailpan-studio/allhailpan-studio/asiosdk/ASIOSDK` at 11:28:00Z in run
  **51043516702**, read out of that run's log rather than assumed from a green
  tick.
- `macos-latest` on `main`: **cancelled twice, having never got a runner.**
  Both job records carry an empty `runner_name` and zero steps, 11:24:54Z to
  11:39:56Z and 11:52:16Z to 12:07:18Z. Fifteen minutes each to the second,
  which is an allocation timeout rather than a build, and is exactly the mode
  the v0.14.0 verification entry measured and named.
- `macos-latest` green, with a real runner and all fifteen steps, in run
  **51038255515** at **`c103ca1`**, 11:00:54Z to 11:16:56Z. That is the head of
  the pull request that became `be97ac5`, and
  `git rev-parse c103ca1^{tree}` and `git rev-parse be97ac5^{tree}` are both
  **`20d0adc0`**: the squash merge changed nothing, so this is a green macOS
  build of the shipping code exactly rather than of something like it.
- From `be97ac5` to the tree that ships, the only files that differ are
  `RELEASE_NOTES.md` and this one. Neither is compiled by a platform build and
  neither is read by `Tests/run.sh`, which compiles `Tests/*Test.cpp` against
  `Source` and nothing else.
- The sanitized suite was run on the shipping tree, **69 of 69** programs,
  against the 67 v0.14.0 shipped with.

**Why this is a cut rather than a fourth deferral on the same runner.** The
12-18 entry says it in as many words: a cancelled job is not a failed job and
not a slow one, and deferring on a runner that never arrived is deferring on
nothing. The one thing a deferral would buy is a green macOS job on a commit on
`main`, and what that job would compile is a tree whose code is byte for byte
the tree already proved green on macOS an hour earlier. Against that, this span
has already cost three deferrals and a week once, for this same runner, and the
release run builds all three platforms itself, which is the check that the
shipping tree stands up.

**The known risk this takes, stated before it happens rather than after.** If
the release run's macOS job also fails to get a runner, the failing mode of
this workflow is a **partial release**: each platform job attaches its own
archive to the same tag, so the page goes live complete except for the missing
platform and nothing announces it. The remedy is a re-run of that one job,
never a second dispatch of the same tag. Counting the archives and fetching
each through `releases/latest` is the check, and it is in the verification
entry below rather than taken on trust.

**The deferral above this one is answered too.** It deferred on two sessions
pushing this repository within the hour, not on the change, and set the
condition: if no release has been cut and no other session is pushing, cut
v0.15.0. Checked rather than assumed: the releases list carries `v0.14.0` and
older and no `v0.15.0`; `git ls-remote origin refs/heads/main` has stood at
`b59bc4a` since 11:19Z, which is that session's own last commit; and no run or
push has appeared on the repository since.

**Two faults were found in the notes and fixed before dispatching, neither of
them in the code.**

The summary paragraph still led with v0.13.0's readouts, so neither of the two
features this release is about appeared anywhere in the first thing a reader
meets. It leads with the width and the VCA masters now, which is the same fault
`e5c1496` fixed at v0.14.0 and the second release running it has been found on:
the summary is the one part of this file that has to be rewritten rather than
appended to, and so it is the one part that gets missed.

And the VCA note claimed that taking a master away keeps the level you were
hearing, with the one exception of a strip above +10 dB. This file's own open
question at the top of it records a second exception: a strip whose own fader
is automated has its baked figure written back by the curve within a block, so
the level jumps by whatever the master was doing, in the mix and in a bounce
alike. The notes say that now, in the release the behaviour ships in, rather
than leaving the honest account of it in a backlog the owner does not read.

**The body is still truncated**, by **32,028** characters: `RELEASE_NOTES.md` is
157,028 characters against a 125,000 cap, and tonight's two additions to it
added 2,956 of that: 2,098 for the summary lead and 858 for the honest account
of the automated fader. Measured on the file before dispatch and against the published
body afterwards, because the two are not the same count. The cut lands inside
`## Since v0.6.1` and takes `## Since v0.6.0` and everything older. All old
history, and `## Downloads`, `## Before you run it` and `## Known limitations`
are above the version history where no truncation can reach them. **The length
check still does not exist in CI**, and this is the fifth release it has
shipped on.

**Knowingly shipping with these**, named here and, where the owner would meet
them, in the notes:

- **Unassigning a VCA master on a strip whose fader is automated does not hold
  the level.** Open question at the top of this file, with the three candidate
  answers and why none is obviously right. Now in the notes as well.
- **A hand typed `nan` in a project file silences a strip**, because `jlimit`
  is a pair of comparisons and every one of them is false against a NaN. The
  width is guarded; `pan`, `volume`, `trim` and the tempo are not. Reachable
  only by hand editing the file, which is why it is recorded rather than held
  for.
- **The folder's symmetry leaves a DC offset** where the saturator beside it
  deliberately removes one, which two shipped presets set. Changing it changes
  the sound of those presets, so it is the instrument's decision and not a
  hardening fix.
- **The release body is cut at 125,000 characters**, as above.
- The three metering figures from v0.13.0 are still fixed rather than settable,
  and no metering position still reads the point an instrument take is recorded
  from.

**The tag points at the commit carrying this entry**, which is `main`'s head
when the build is dispatched, and the entry goes in first because a dispatch
with no record of why would leave the next run guessing. It carries `[skip ci]`
for the reason the 12-11 entry gives: it touches one markdown file, the code at
this tree is already green on the runs above, and the release run is about to
build it again. A dispatch is never skipped by a commit message, so the release
itself is unaffected.

---

## Standing question: deferred on 2026-12-22, with the condition met and the reason for not acting on it

Whether to cut v0.15.0. **The gate is open rather than shut, which is why this
is a deferral with a reason rather than the usual "not yet".** Two user visible
features have merged since v0.14.0 went out on 2026-12-18, the VCA masters with
the fader and assignment change behind them, and the stereo width, and the width
built green on all three platforms as well as the suite.

Deferred anyway, on one ground only: **two sessions were working this repository
within the same hour tonight.** The width was carried from a draft to a merge by
one of them while another was resuming on the same branch, and the release note
was written twice, a minute apart, with the second copy discarded. A release is
a tag, three platform builds and a published artefact, and dispatching one twice
is the one action in this whole workflow that cannot be quietly undone. Nothing
about the change argues against shipping it; the collision argues against an
unattended session being the one to decide it in those circumstances.

So the condition for the next run is narrow and does not need restating from
scratch: **if no release has been cut and no other session is pushing, cut
v0.15.0.** Both merged features are user visible, both are in `RELEASE_NOTES.md`
under the v0.14.0 heading already, and the three platform builds are green on
each. It is in tonight's summary to the owner as something he can simply say
yes to.

## Open question: the release body is silently truncated, and one file is being asked to be two things

Recorded here as well as inside the v0.15.0 release entry above, because that
entry is where it was found and this is where a night looking for work will see
it. The figures and the evidence are up there; what is open is the decision.

GitHub caps a release body at 125 000 characters, `RELEASE_NOTES.md` is 165 175,
and `softprops/action-gh-release` truncates rather than refusing. So v0.12.0,
v0.13.0, v0.14.0 and v0.15.0 all published a body of exactly 124 999 characters
that stops mid sentence seven versions back, and v0.11.0 is the last complete
one. Nothing recent is lost, because the file is newest first.

What is not decided, and should not be decided by whoever is mid release:
whether to split the history into a `CHANGELOG.md` the body links to, how many
versions the body should carry, and whether the workflow should fail rather than
truncate when `body_path` is over the cap. The last of those is the part that
makes this stop being a thing somebody has to remember: a limit enforced by
silent truncation is not enforced at all, and `fail_on_unmatched_files: true`
already guards the archives while nothing guards the body.

Whoever takes it should also decide whether to reissue the v0.12.0 to v0.14.0
bodies once the file is split, which is a `PATCH` to each release rather than a
rebuild of anything.

## Open question: a missing plugin's bypass is written away on a round trip

`ProjectIO` writes the `FX` element for a plugin that is not installed on this
computer, keeping its state in `project.missingFx` so the effect comes back
when the plugin does, and it writes the `bypass` attribute from the live
control. The loader sets that control only in the branch where the plugin
loaded. So a bypassed effect, opened on a machine without it and saved again,
comes back switched on.

Found by the audit of the slot mix, which had the same fault and now reads the
attribute in both branches. The bypass is left as it is because changing what a
bypass does to a missing plugin is a change to behaviour this project has
already shipped, rather than a gap in something being added, and because it
wants the same look at whether anything else in that element is in the same
position.

## Open question: a graph recompute clears every delay line in the mixer, and now the slot blends too

`LatencyDelay::prepare` resets its ring on every call and `AudioEngine::updateLatency`
calls it on every align it owns, so any recompute of the compensation graph,
which a bypass, a send change, an arm or a monitoring override all cause,
clears every compensated path in the mixer. Each of those paths then restarts
from silence over its own delay, which on a strip lined up behind a 4096 sample
lookahead plugin is 85 ms at 48 kHz.

This predates the slot mix by a long way and is not that change's doing. It is
recorded now because the slot mix joined the same list: a slot blended at a
third behind a latent plugin has its unprocessed leg cleared by somebody
clicking a bypass on another strip.

Worth saying what is and is not known. The clearing is deliberate where the
delay itself moved, which is what `setDelay`'s own comment is about: replaying
samples from the wrong offset would be worse. What is not deliberate is the
clearing where nothing about that path moved at all, which is the common case,
because `prepare` resets unconditionally and is called unconditionally.

The fix is not a line in one place. A guard on `prepare` would have to know
whether the ring is already wide enough for both the delay and the current
block, and `LatencyDelay` exposes neither, so it is a change to that header and
a test over the device sizes as well as the delays. It belongs to every align
at once rather than to the newest one, which is why it is written down here
instead of being done tonight.

## Open question: a hand typed `nan` in a project file silences a strip, and the width is the only attribute guarded against it

Found on 2026-12-22 while verifying the width before merging it, and it is the
other half of the audit finding recorded under that date rather than a new
subject.

That finding established what JUCE actually does: `getDoubleAttribute` returns
the caller's default only when the attribute is **absent**, and
`String::getDoubleValue` returns a quiet NaN only for text beginning literally
`nan` and 0.0 for everything else. The fix, `ProjectIO::numericAttribute`, was
applied to the width alone, and the reasoning for stopping there is sound and is
written down: zero is a null value for a pan or a volume and a real setting for
a width, so a garbled `pan` attribute arrives as centre and a garbled `width`
arrived as mono.

**What that reasoning does not cover is the `nan` text itself.** It is the one
input that reaches the NaN branch, and the branch is worse for a pan than it
ever was for a width. `ProjectIO.cpp:1418` still reads

    ctl.pan.store ((float) juce::jlimit (-1.0, 1.0, e->getDoubleAttribute ("pan", 0.0)));

and `jlimit` is a pair of comparisons, every one of which is false against a
NaN, so it hands the NaN straight back. That is exactly the hazard
`Preferences.h` sets out for a settings file, in this project's own words, and
the clamp that looks like a guard is the thing that does not guard. A NaN pan
reaches `PanLaw::gains`, and a NaN gain multiplied into a buffer silences that
insert and everything summed into it with nothing anywhere to say where it came
from. The same line exists for `volume`, for `trim` and for the tempo.

Not fixed on 2026-12-22, and the reasons for leaving it are worth as much as
the finding. It is reachable only by somebody hand typing those three letters,
which is why the audit characterised it as it did and why it is not urgent. And
the honest fix is not to sprinkle `numericAttribute` over that loop: it is to
decide whether this file reads a number through one function that cannot return
a NaN, which is a change across the whole loader and belongs to a night that
takes the loader as its subject rather than to a night that happened to add an
attribute next to it. Recorded so the next such night starts from the finding
rather than rediscovering it.

## Open question: unassigning a VCA does not preserve the level on an automated strip

Found while auditing `Source/VcaGroup.h` and the mixer wiring on 2026-12-19.
**Not fixed**, because every way of fixing it is a decision about what
automation means rather than a repair, and the references do not settle it.
Recorded with the figures so that whoever takes it starts from here.

Taking a VCA master away bakes what it was contributing into the strip's own
fader, so that what you hear does not change. `Vca::bakeIn` does the
arithmetic, `AudioEngine::setInsertVolumeAndVca` applies it, and the test
covers it over forty thousand cases.

**It does not hold on a strip whose own fader is being automated**, and it
cannot be made to hold from the mixer. An insert's fader position is an
automation target: `AudioEngine::applyCurve`, the `insertVolume` case, writes
the same atomic once a block from the audio thread, and the lane is offered in
the playlist's automation menu under the mixer submenu. So with a volume clip
whose span contains the play head, and the transport running:

```
strip at unity (0 dB) under a master at -6 dB, heard at -6 dB
  bake in writes the fader to -6 dB
  within one block, the lane writes it back to 0 dB
  the strip is now 6 dB louder than it was
```

The fader even shows the baked figure until the next refresh, so the right
answer flashes past. It is the same in a bounce, because `renderOffline` runs
`applyAutomation` too, and the save reads the same atomic, so the bake in is
gone from the project as well.

The three answers, none of which is obviously right:

- **Offset the whole lane** by what the master was contributing. Preserves what
  you hear exactly, and rewrites a curve somebody drew, which is the one thing
  a VCA was chosen over a route group to avoid. It also cannot be done where
  the curve reaches the end of the travel, which is the clamping problem that
  sank the route group in the first place: see the 2026-12-19 entry in
  `HARDENING.md` and `Tests/VcaProbe.cpp`.
- **Refuse the bake in and say so**, leaving the lane in charge and telling the
  reader the level will jump. Honest, does nothing somebody did not ask for,
  and makes the menu item mean two different things depending on a lane the
  strip does not show.
- **Let the lane win silently**, which is what happens today. Consistent with
  every other control in this studio, including the fader itself when dragged,
  and the one that leaves a capitalised promise in the code only mostly true.
  The comment at the call site now says so plainly rather than implying the
  promise is general.

What is NOT in doubt: an automated fader following its lane rather than a
control somebody just moved is correct and established. The question is only
what unassigning a master should mean on such a strip, and whether the menu
should say.

## Open question: the folder's symmetry leaves a large DC offset, and the saturator beside it deliberately does not

Found while auditing `Source/Fx/WaveFolder.h` on 2026-12-18. **Not fixed**,
because fixing it changes the sound of shipped presets, which is a decision
about the instrument rather than a hardening fix. It is recorded with the
measurement and the argument on both sides so that whoever takes it has both.

`WaveFolder::foldSample` puts the symmetry on the signal:

```
const double x = input * drive + symmetry;
```

`Fx/Saturator.h`, next door, deliberately puts its bias on the curve instead,
`g(u) = f(u + bias) - f(bias)`, and its class comment says why in terms that
apply word for word to the folder: "A DC offset into a filter wastes its
headroom and into a gate it is a thump at every note."

Measured on the folder at a drive of three, silence going in, reading the
steady output:

| symmetry | output at silence |
|---|---|
| 0.10 | 0.1564 |
| 0.20 | 0.3090 |
| 0.25 | 0.3827 |
| -0.35 | -0.5225 |
| 0.50 | 0.7071 |
| 0.80 | 0.9511 |

0.25 and -0.35 are not hypothetical: they are what two shipped presets in
`PanOneParams.h` set. And `Synth/Voice.h` puts the folder **before** the gate on
purpose, so this offset goes into exactly the place the saturator's comment
names.

**The case for changing it.** Subtracting `foldOnce (symmetry)` would remove the
constant and change no harmonic at all, because DC is not a harmonic: the even
harmonics the control exists to bring in are untouched by it. The folder would
then pass through the origin at every symmetry, the way the saturator does, and
the two sibling headers would stop disagreeing about the same question.

**The case for leaving it.** A wavefolder is a memoryless nonlinearity and an
offset into one really does produce an offset out of it, which is what the
hardware does; analogue modules are AC coupled downstream and this studio is
not. The header claims only "an offset added before folding", which is exactly
what it does, so nothing here is a comment disagreeing with its code.

**What would decide it.** Whether a note with a nonzero symmetry has an audible
thump at its attack and release, which is the saturator's stated reason and is
measurable on a rendered note rather than arguable. Note that the voice's
amplitude envelope scales the offset along with everything else, so the offset
does not appear as steady DC in a bounce: it appears as the envelope's own shape
at the output, which is the thump.

It is deliberately not given a test that pins the present behaviour. A test that
pins a number nobody has decided about turns an open question into a settled
one, and this one is not settled.

## Standing question: what verifying v0.14.0 found, including a macOS runner that never arrived

**v0.14.0 is published and every check it is meant to pass, it passes**, but it
did not on the first attempt and the fault is worth writing down because it will
happen again.

Run **50291338228**, dispatched on `main` at `3cc2847e`:

- The tag `v0.14.0` points at **`3cc2847e`**, which is `main`'s head carrying the
  decision entry, and the release is neither a draft nor a pre-release. There is
  exactly one `v0.14.0` release and exactly one dispatch today, checked before
  dispatching and after.
- All three archives are attached and all three are real: Windows 6,444,807
  bytes holding `ALLHAILPAN Studio.exe`, Linux 8,383,522 holding
  `ALLHAILPAN Studio`, macOS 11,081,788 holding an `.app` whose executable is a
  fat binary with both an x86_64 and an arm64 slice, which is what the Downloads
  table claims. Each was fetched and opened rather than read off the release
  page.
- `releases/latest` has moved: all three fetch **200** through the redirect and
  it resolves to `v0.14.0`, so the website's download links reach this version.
- The Windows job is green and printed
  `-- ASIO support enabled from .../asiosdk/ASIOSDK` **in this run**, at
  12:21:42Z, rather than in an earlier one.
- The body is an exact prefix of `RELEASE_NOTES.md`, so it is the notes rather
  than an empty string or a commit list, and `## Since v0.13.0` is whole inside
  it.

**The macOS job was cancelled on the first attempt, and the release was live for
49 minutes with a download link that returned 404.** That is the part that would
have been missed by reading the run's own summary, which says only "cancelled".
The job record names the fault: `runner_name` empty, `steps` an empty list,
started 12:19:18Z and cancelled 12:34:20Z without ever beginning step one. It
never got a macOS runner. Nothing was wrong with the code, which the same commit
had already proved green on macOS twice, and re-running the failed job got a
runner at 12:53:59Z and finished green at 13:23:49Z. Measured directly, the
macOS download through `releases/latest` returned **404** at 12:43Z and 200 at
13:24Z.

Three things follow from it.

**A cancelled job is not a failed job and not a slow one, and the three are told
apart by the job record rather than by the word.** An empty `runner_name` with
zero steps is a runner that never arrived. A real build failure has steps with a
red one among them, and that is `build-doctor`'s work; this is a re-run.

**The failing mode of this workflow is a partial release rather than no
release.** Each platform job attaches its own archive to the same tag, so the
tag, the release and the body are created by whichever job finishes first and
the page goes live complete except for the missing platform. A release with a
platform missing is worse than no release, and this one was exactly that for
49 minutes. Nothing announced it: the run's conclusion was `failure` while the
release page looked finished to anybody who did not count the archives.
**Count the archives, and fetch each one through the redirect.**

**And re-running the failed job is the right remedy rather than a second
dispatch.** It builds the same commit, attaches the one missing archive, and
leaves the tag and the body alone. A second dispatch of the same tag would
rebuild all three and race the existing release.

**The body is still truncated, now by 23,756 characters**, which is the defect
the 12-11 entry found and measured at 10,312. `RELEASE_NOTES.md` is 148,755
characters and the cap is 125,000. What `e5c1496` changed is what the cut
reaches: `## Downloads`, `## Before you run it` and `## Known limitations` are
above the version history now and are all three present in the published body,
where at v0.13.0 they were gone. The cut lands mid sentence inside
`## Since v0.4.0` and takes the tail of it, `## Since v0.3.1`, `## Since v0.3.0`,
`## Since v0.2.0`, `## Fixed in this release` and `## Before this release`. All
old history, nothing this release is about, and nothing a new reader needs.

One detail for whoever measures this next, because it moved between the two
attaches and could be read as the cap moving. The first attach stored the body
with CRLF line endings and 124,999 characters of them, which is 123,154
characters of the file, so 1,845 fewer than the cap suggests got through. The
re-attach stored LF and 124,999 characters of the file. So the budget is
125,000 characters of whatever GitHub decides to store, and measuring the
published body against the file is the only honest check: counting the file
alone would have been wrong by the number of lines in it.

**The length check still does not exist in CI**, and it has now shipped four
releases running. It is one comparison of the file's length against the
published body's, and every verification so far has checked that the body is
the notes without checking how much of them arrived.

---

## Standing question: answered on 2026-12-18 by cutting v0.14.0, as three deferrals running said it had to be

**v0.14.0 is going out.** The last tag is **v0.13.0**, cut on 2026-12-11, and
`main` has reached **twenty one** commits past it over **seven days**, counted
with `git rev-list --count v0.13.0..HEAD` rather than from what this session
remembered merging, which is the discipline the 12-08 entry added. That is the
longest span since v0.8.0, and the entry above this one is the third deferral
of it.

**Five of the twenty one are things the owner would notice**, and three of them
are the mixer:

- `fad9101`, moving and reordering an effect in a rack.
- `b3c1dc2`, noticing a plugin that changes its own latency.
- `ca8996a`, a send's level in decibels on the fader's law.
- `97ce943`, every SMPTE timed MIDI file read at the wrong frame rate.
- `7aff1d1`, a readout on the fader, the pan and the trim that can be read and
  typed into, where the pan had no figure anywhere at all.

The rest are five hardening pull requests and prose.

**The condition is met by the letter, not by an argument about it.** The entry
above narrowed it to "a run on `main` at `360f7cc` or later green on all four
jobs, read off the run". Run **50275569542**, on `main` at **`360f7cc`**, is
green on `tests`, `windows-latest`, `ubuntu-latest` and `macos-latest`, the
macOS job finishing at 11:59:52Z. The named commit itself, not an ancestor of
it and not a branch with the same tree.

**What was verified rather than assumed, before anything was dispatched.**

Two independent green runs cover tonight's content. Run **50275526836** on
`main` at `7aff1d1` is green on all four, finishing macOS at 11:21Z, and run
**50271607028** on the branch that became it is green on all four, finishing
macOS at 10:42:12Z. That branch commit, `2fafe40b`, has tree `a7ed0bd1`, which
is byte for byte the tree of `7aff1d1` on `main`: the squash merge changed
nothing, and it can be checked with `git rev-parse 7aff1d1^{tree}` rather than
believed.

From `7aff1d1` to the tree that ships, the only files that differ are
`RELEASE_NOTES.md` and this one. Neither is compiled by a platform build and
neither is read by `Tests/run.sh`, which compiles `Tests/*Test.cpp` against
`Source` and nothing else. So the green runs above are green runs on the
shipping code exactly. The release run builds the shipping tree itself and is
the check that this stays true.

The sanitized suite was also run locally on the shipping tree, **67 of 67**
programs, against the 63 the 12-11 release ran.

**The third deferral was written seven minutes too early, and that is the thing
worth keeping from tonight.** The entry above was committed at 10:35:16Z saying
macOS was in progress after about forty minutes with no green run anywhere
containing tonight's content. The branch's macOS job went green at 10:42:12Z,
seven minutes later, and `main`'s own at 11:21Z. Nothing about the evidence
changed except that somebody waited for it. Three deferrals in a row each had a
good local reason and the aggregate was a week without shipping a fix that
silently mangles every film timed MIDI file the studio opens. The macOS build
step takes 26 to 31 minutes and that is not a fault to triage, it is a number
to plan a session around: a run started on `main` is worth about forty five
minutes end to end, and the honest move is to wait for it rather than to record
that it had not reported.

**Two faults were found in the notes and fixed in `e5c1496` before dispatching,
neither of them in the code.**

The summary paragraph at the top of `RELEASE_NOTES.md` still led with v0.13.0's
meters, so none of the five changes above appeared anywhere in the first thing a
reader meets. It leads with them now.

And the release body is truncated, which the 12-11 verification found and
measured. GitHub caps a release body at 125,000 characters and `body_path`
points at the whole of `RELEASE_NOTES.md`, which was 135,311 characters at
v0.13.0 and is **148,755** now, so **23,755 characters** are cut from the end
of the published page. What the cut reached was `## Downloads`,
`## Before you run it` and `## Known limitations`: the three sections a new
reader most needs, sitting at the bottom of a newest first file, so they were
the first casualties of the cap every time and would be at every release from
here. They are above the version history now, where no future truncation can
reach them, which is the part the 12-11 entry named as worth doing whichever
way the larger decision goes. The cut now lands inside `## Since v0.5.0` and
takes old history only.

**The larger decision is still the owner's and is not made here.** Either
`RELEASE_NOTES.md` stops being the body and everything older than the last few
versions moves into a history file the body links to, or `body_path` points at
a generated extract of the newest sections. Whichever way it goes, the check
that catches it is a comparison of the file's length against the published
body's, and nothing in CI does it: it has now shipped three releases running
because every verification checked that the body was the notes rather than
measuring how much of them arrived.

**The tag points at the commit carrying this entry**, which is `main`'s head
when the build is dispatched, and the entry goes in first because a dispatch
with no record of why would leave the next run guessing. It carries `[skip ci]`
for the reason the 12-11 entry gives: it touches one markdown file, the code at
this tree is green on two runs already, and the release run is about to build it
a third time. A dispatch is never skipped by a commit message, so the release
itself is unaffected.

**Knowingly shipping with these**, named here and, where the owner would meet
them, in the notes:

- **Moving an effect is not an undo step and automation curves are.** So a
  Ctrl+Z straight after a move takes a curve's aim back while the effects stay
  put, and a curve can land on the wrong effect. The notes say so plainly. The
  fix is changing how a project remembers which effect a curve is aimed at.
- **A bare unsigned figure typed into a pan reads as half right**, which is
  Steinberg's documented reading, while Ardour reads the same string as dead
  centre. The notes tell anybody coming from there to put a letter or a sign on
  it. Refusing a bare figure outright is the other defensible answer and is an
  open option in this file.
- **The release body is cut at 125,000 characters**, as above. Everything this
  release is about is intact, because the file is newest first and the cut is at
  the oldest end, which is the only reason this is a defect to fix rather than a
  release to hold.
- The three metering figures from v0.13.0 are still fixed rather than settable,
  and no metering position still reads the point an instrument take is recorded
  from.

---

## Standing question: deferred on 2026-12-18, for the third time, with the evidence and the condition restated

**v0.14.0 is overdue and is still not cut.** The last tag is **v0.13.0**, cut on
2026-12-11. `main` has reached **eighteen** commits past it over **seven days**,
counted with `git rev-list --count v0.13.0..HEAD` rather than from what this
session remembered merging, which is the discipline the 12-08 entry added. This
is the longest span since v0.8.0 and the third deferral running, which is one
more than the 12-09 entry said should ever happen.

**Five of the eighteen are things the owner would notice**, and three of them
are the mixer:

- `fad9101`, moving and reordering an effect in a rack.
- `b3c1dc2`, noticing a plugin that changes its own latency.
- `ca8996a`, a send's level in decibels on the fader's law, with a readout that
  takes a typed figure and a ceiling of +10 dB.
- `97ce943`, every SMPTE timed MIDI file read at the wrong frame rate, which is
  a fifth of the length of a film scored part.
- `7aff1d1` tonight, a readout on the fader, the pan and the trim that can be
  read and typed into, where the pan had no figure anywhere at all.

The rest are hardening pull requests and prose.

**Why it is deferred rather than cut, which is the same reason as the last two
and is not getting better.** The condition is all four jobs green on the tree
that would ship. What is known at the time of writing:

- `main` at **`97ce943`** is green on **all four**, read off the run rather than
  inferred. That satisfies the 12-16 entry's condition as that entry worded it,
  which was "`ca8996a` or later".
- The tree that would actually ship is two commits later, `360f7cc`. Its run is
  **queued** behind `7aff1d1`'s, which is at `tests in_progress`. The push
  concurrency group does not cancel in progress runs, so they go one after the
  other.
- The branch that became `7aff1d1`, on an identical tree, is green on `tests`,
  `windows-latest` and `ubuntu-latest`, with `macos-latest` **in progress after
  about forty minutes**. That is the merge bar and it is why the merge went in.

So two platforms and the suite are proved on tonight's content and macOS is not,
on any commit that contains it. This entry is not going to claim the shape of a
green run it has not seen, which is the whole of the reason, twice over now.

**The condition for the next run, stated so it is not a judgement call, and
narrowed because the last wording was satisfiable by a commit that is no longer
the tip.** Cut v0.14.0 when a run on `main` at **`360f7cc` or later** is green
on all four jobs. Read it off the run. If `macos-latest` is red rather than
slow, that is a build failure on the tree that would ship and it is the thing to
fix before anything else is built: `build-doctor` exists for telling one from
the other.

**And a note for whoever reads this third deferral.** Three runs have now each
had a good local reason and the aggregate is a studio that has not shipped a
user visible fix in a week, including one that silently mangles every film timed
MIDI file it opens. If the next run finds macOS still unreported rather than
red, the honest move is probably to cut it on the three platforms that are
proved and say so in the release, rather than to defer a fourth time on the
slowest runner in the matrix.

---

## Standing question: deferred on 2026-12-16, with the span named and the condition stated

**v0.14.0 is due and is not cut tonight.** The last tag is **v0.13.0**, cut on
2026-12-11, and `main` has reached **eleven** commits past it, counted with
`git rev-list --count v0.13.0..HEAD` rather than from what this session
remembered merging, which is the discipline the 12-08 entry added.

**Three of the eleven are things the owner would notice**, and two of them are
the mixer:

- `fad9101`, moving and reordering an effect in a rack.
- `b3c1dc2`, noticing a plugin that changes its own latency.
- `ca8996a` tonight, a send's level in decibels on the fader's law, with a
  readout that takes a typed figure and a ceiling of +10 dB.

The rest are two hardening pull requests and six commits of prose.

**Why it is deferred rather than cut.** The condition the 12-09 and 12-11
entries both set is all three platforms green on the tree that would ship, and
at the time of writing `main` at `ca8996a` has `tests` green with
`windows-latest`, `ubuntu-latest` and `macos-latest` still in progress. The
branch that became it was green on `tests`, Windows and Linux, on the identical
tree, and its macOS job had not reported when the merge went in. So the
evidence for two platforms exists and the evidence for the third does not yet,
and this entry is not going to claim the shape of a green run it has not seen.
That is the whole of the reason: there is nothing in tonight's change that
argues against shipping it.

**Updated before the run ended**, so the next session has the evidence rather
than this paragraph's first draft: `main` at `ca8996a` finished `tests`,
`windows-latest` and `ubuntu-latest` green, with `macos-latest` still in
progress. So the merged tree itself is proved to compile on two platforms and
to pass the suite, which is the merge bar, and the only thing outstanding for a
release is the macOS job on that same commit.

**The condition for the next run, stated so it is not a judgement call.**
Cut v0.14.0 when a run on `main` at `ca8996a` or later is green on all four
jobs, which can be read off the run rather than inferred. The 12-09 entry
deferred twice before saying plainly that the next run should not treat it as
optional, and this is the second deferral of this span.

---

## Standing question: answered on 2026-12-11 by cutting v0.13.0, as the 12-09 entry said it had to be

**v0.13.0 is going out.** The last tag is **v0.12.0**, cut on 2026-12-08 from
`05d82d8`, and `main` has reached **ten** commits past it over **three days**.
The span was counted with `git rev-list --count v0.12.0..HEAD` rather than from
what this session remembered merging, which is the discipline the 12-08 entry
added after describing ten commits as eight.

**Two of the ten are things the owner would notice**, and they are the same
corner of the studio twice:

- `9dfecfb` on the 9th, a metering point per mixer strip. Every strip's meter
  read one place, the end of the strip after the fader and the pan, so a guitar
  coming in on a strip with its fader at minus ten metered ten decibels under
  the take being written, with nothing on screen to say so. A strip's meter
  follows its input on its own while the strip is armed now, and the position
  can also be set by hand per strip.
- `5cc4fdb` tonight, the meter's ballistics. The fall was a constant factor per
  audio block, so the fall rate was a function of the buffer size: 686 dB/s at
  64 samples against 43 at 1024, and the fast one was the one you had while
  setting a record level. It is a rate in decibels per second now, 13.3, which
  is Ardour's shipped default. The meter also gained a three second peak hold
  drawn as a line and a latched over mark, cleared by clicking the meter or alt
  clicking to clear every strip. The transport bar's "In" meter had the same
  fault with a worse constant and was fixed with it.

The other eight are three hardening pull requests, `e15aec0`, `0a6919f` and
`aef8024`, and five commits of prose: the release notes for both features, two
corrections to this file, and the v0.12.0 record.

**This is the third run over essentially this span and the first two deferred
it.** The 12-09 entry deferred on the standing question's own first condition,
all three platforms green on the tree that would ship, and said plainly that
the next run should not treat cutting v0.13.0 as optional. The condition it set
was all three platforms green on `main` at `ae4c2ad` or later. That is met at
`5cc4fdb`, four commits later.

**What was verified rather than assumed, before anything was dispatched.**

Run **48758096096** on `5cc4fdb` is green on all four jobs, `tests`,
`windows-latest`, `ubuntu-latest` and `macos-latest`, finishing at 10:37Z. That
is the whole matrix on the code that ships rather than two platforms and a
pending macOS, which is where the last three attempts at this span stopped.

The shipping tree is `5cc4fdb`, plus `8542e58`, plus the commit carrying this
entry, and the only files those two commits touch are `RELEASE_NOTES.md` and
this one. Neither is compiled by a platform build and neither is read by
`Tests/run.sh`, which compiles `Tests/*Test.cpp` against `Source` and nothing
else. So the green run above is a green run on the shipping code exactly, not
on an ancestor of it. The release run builds the shipping tree itself and is
the check that this stays true.

The sanitized suite was also run locally on the shipping tree, 63 of 63
programs, which is three more than the 60 the 12-08 release ran.

**The tag points at the commit carrying this entry**, which is `main`'s head
when the build is dispatched. The entry goes in first because a dispatch with
no record of why would leave the next run guessing, and this lane has already
been cut off by a usage limit once tonight.

**The concurrency group serialises every run on `main`, which is worth knowing
before dispatching one.** `build.yml` groups on the workflow and the ref and
only cancels in progress runs for a pull request, and a dispatch with
`ref=main` carries the same ref as a push to it. The evidence is in the clock
rather than in the configuration: run **48758285363** on `8542e58` was created
at 09:52Z and its first job started at 10:37:12Z, two seconds after the run on
`5cc4fdb` finished. So a release dispatch queues behind whatever is already
running on `main`, and three runs of identical code would be three macOS builds
in a line on the resource this workflow's own comment calls the scarce one.

That is why the commit carrying this entry is marked `[skip ci]`, which nothing
in this repository's history has used before. It suppresses one build of a
markdown only change whose code is already green at `5cc4fdb` and is about to
be built again by the release run. A dispatch is never skipped by a commit
message, so the release itself is unaffected. The run on `8542e58` was left
alone rather than cancelled: it proves nothing the release run will not prove
better, but cancelling a run this session did not start is not this agent's
call.

**Knowingly shipping with these**, named here and, where the owner would meet
them, in the notes:

- The three figures the new ballistics use, the 13.3 dB/s fall, the three
  second hold and the full scale threshold, are fixed rather than settable. The
  notes say so and say a page for them is next in this corner.
- No metering position reads the point an instrument take is recorded from, so
  PAN One and hosted plugins have no over indication and no input metering. The
  notes say so rather than letting a mark be trusted where it cannot see.
- `meterPointLive` is not reset by `ProjectIO::resetEngine`, from the 12-09
  entry's own list of three things left alone. It self heals on the next block
  that takes the graph lock, so the whole of it is a fader tooltip naming the
  previous project's live position while the device is idle.
- `monitorViewFor`'s comment still says one resolve per insert per block and
  there are now three callers.
- The monitoring control on the toolbar still reads off, armed and on, with
  nothing up there saying a strip can override it. Owed since v0.12.0 and held
  by `MainComponent.cpp`, which an open pull request owns.
- Nine `harden/` pull requests are open and are not a reason to hold, on the
  11-17 entry's own argument: they strengthen tests over code already merged,
  so they change what the next release is confident about rather than what this
  one contains. None of them was touched.

**The summary paragraph was read against the 11-26 entry's check and left as it
stands.** It leads with the hold, the over mark and the fall rate before it
reaches the metering point and then "Below that, from v0.12.0", so the fault
that entry found, a summary that fails to mention the thing the release is most
about, does not recur. It is also careful in the one place it has to be: it
says nothing has clipped when the mark lights, because the mixer works in
floating point, and that what the mark means is that the signal will clip if it
reaches an interface or a 16 or 24 bit export at that level. The two figures it
quotes, 13.3 dB/s and sixteen times, were checked against the constants in
`MeterBallistics.h` and against the 686 and 43 in the section below it.

### What the verification of the release found

**v0.13.0 is published**, as run **48767706447**, dispatched on `main` at
11:51Z and finished at 12:04Z. The tag points at `be139ce`, the commit carrying
this entry, confirmed from the git ref and from the release's own target rather
than from what was intended.

**All four jobs came green inside the release run itself**, which is the
standard the 12-08 entry set: `tests` 11:28 to 11:39Z, `windows-latest` to
11:45Z, `ubuntu-latest` to 11:45Z, `macos-latest` to 12:03Z. The release is not
a draft and not a pre-release.

**The Windows build has ASIO, and the artifact says so as well as the log.**
The configure step printed its own line in this run rather than an earlier one:

```
-- ASIO support enabled from D:/a/allhailpan-studio/allhailpan-studio/asiosdk/ASIOSDK
```

And the shipped `ALLHAILPAN Studio.exe` carries the driver names JUCE's ASIO
backend blacklists, "ASIO DirectX Full Duplex", "ASIO Multimedia Driver",
"asio4all" and "denon dj asio", which are in `juce_ASIO_windows.cpp` and are
compiled only when `JUCE_ASIO` is defined. That is the binary saying it rather
than the build saying it, which is worth having because a silently ASIO-less
Windows build is a studio that cannot reach an interface's driver at all.

**All three archives are attached and were fetched through the
`releases/latest` redirect** rather than inspected in the API, so the redirect
the website's download links go through is proved to have moved: each of
`ALLHAILPAN-Studio-Windows.zip`, `-macOS.zip` and `-Linux.zip` answers 302 to
`.../releases/download/v0.13.0/...`.

Each is a real archive: `unzip -t` reports no errors on all three. Windows
carries one PE32+ x86-64 GUI executable, Linux one 64 bit x86-64 ELF pie
executable, and **the macOS one is a Mach-O universal binary with both
architectures in it**, x86_64 and arm64, which is the claim the workflow makes.

**The archives are this run's and not an earlier run's artifacts.** Each
asset's upload time sits within seconds of the end of its own job: Windows
11:44:54Z against a job ending 11:45:00Z, Linux 11:45:57Z against 11:45:59Z,
macOS 12:03:46Z against 12:03:56Z. The timestamps inside the zips read seven
hours behind that, which is the Linux and macOS runners' own time zone rather
than a stale file, and the Windows zip, written by `Compress-Archive`, reads
11:44 in UTC.

**One real fault found, and it is not a reason to pull the release: the release
body is truncated at 125,000 characters.**

`RELEASE_NOTES.md` is 135,311 characters and GitHub caps a release body at
125,000, so the published body is a prefix of the file cut in the middle of a
sentence inside `## Since v0.2.0`, with 10,312 characters missing. What is gone
entirely is the tail of the file: `## Fixed in this release`,
`## Before this release`, `## Downloads`, `## Before you run it` and
`## Known limitations`. Everything this release is about is intact, because the
file is newest first and the cut is at the oldest end, which is the only reason
this is a defect to fix rather than a release to pull.

**It started at v0.12.0 and the 12-08 verification did not see it**, because it
checked that the body was the notes rather than an empty string or a commit
list and did not compare lengths. Measured: v0.10.0's file was 113,598
characters against a body of 113,596 and v0.11.0's 118,409 against 118,407,
both whole; v0.12.0's was 125,968 against 124,999, so v0.12.0 quietly lost
about 970 characters off its own tail. The file grows by roughly nine thousand
characters a release, so v0.14.0 would lose about twenty thousand, and the loss
eats upward through the history toward the part anybody reads.

The remedy is the owner's call rather than this run's, because it is a decision
about what the release page is for, but the shape of it is not in doubt. Either
`RELEASE_NOTES.md` keeps being the body and everything older than the last few
versions moves into a history file the body links to, or `body_path` points at
a generated extract of the newest sections. Two things are worth doing whichever
way it goes. The check that catches this is a comparison of the file's length
against the published body's, and nothing does it today, which is why it
shipped twice. And `## Downloads`, `## Before you run it` and
`## Known limitations` are the three sections a new reader most needs and they
sit at the bottom of a newest first file, so they are the first casualties of
the cap every time: they belong at the top, where no future truncation can
reach them.

**The rest of the release page is right.** The title is
"ALLHAILPAN Studio v0.13.0", and the body begins with the summary paragraph's
first sentence about the hold and the over mark rather than with an empty string
or a commit list. No open pull request was touched.


## Standing question: answered on 2026-12-08 by cutting v0.12.0, after two deferrals

**v0.12.0 is out**, cut from `05d82d8`. The last tag was **v0.11.0** on
2026-12-03, and `main` had reached **ten** commits past it over **five days**.
Two of those are things the owner would notice within a minute of opening the
studio: the per insert monitor override from `b44438a`, which is how you hear a
microphone without arming it to record and how you keep a strip out of the room
altogether, and the per insert arrangement gate from `b9a18f8`, so punching in
no longer means hearing the previous take and your guitar at once. The rest is
the hardening lane and two prose corrections.

The 12-02 entry named the two conditions that would make it the night and both
were met, so this is the deferral the standing question above says should not
happen a third time. The reason was specific rather than general: two separate
things a musician touches daily were sitting behind a build, both had been green
on the merged tree for hours, and nothing in the span was unfinished or red.

**What was checked rather than assumed.** All four CI jobs were green on
`05d82d8` itself, which is the tree that shipped, before anything was
dispatched, and all four came green again inside the release run. Nothing was in
flight and `origin/main` had not moved, which matters because this file twice
warns that two sessions dispatching over the same span would be worse than
neither. The Windows configure step printed its proof in the release run rather
than an earlier one:

```
-- ASIO support enabled from D:/a/allhailpan-studio/allhailpan-studio/asiosdk/ASIOSDK
```

All three archives attached, and they were downloaded through the
`releases/latest` redirect rather than inspected in the API: the redirect moved
to v0.12.0 for all three, each is a real zip, and the macOS one is a universal
binary with both architectures in it, which is the claim the workflow makes and
nothing had been checking. The release body is the notes and not an empty string
or a commit list. The sanitized suite was also run locally on the shipping tree,
60 of 60 programs.

**The summary paragraph needed no rewrite this time**, which is the check the
11-26 entry added after it did. It already leads with both of this release's
changes before it reaches "Below that, from v0.11.0", so the fault that entry
found, a summary that failed to mention the thing the release was most about,
does not recur here.

**Two things worth having in the record.**

The span is ten commits, not the eight it was described as. Counting from the
tag rather than from what a session remembers merging is the only way to get
that right, and it does not change the decision.

And `f746f2a` corrected a figure in `RELEASE_NOTES.md` after v0.11.0 was
published, so v0.11.0's own body still tells the owner the polarity flip
crosses over in ten milliseconds at every trim setting, which is true only at
the detent. The whole file is the release body, so v0.12.0 republishes the
corrected version. A correction to the notes only reaches anybody at the next
release, which is an argument for releasing sooner rather than a reason to
hold.

**Not a reason to hold, on the 11-17 entry's own argument:** nine `harden/`
pull requests are open. They strengthen tests over code already merged, so they
change what the next release is confident about rather than what this one
contains.

**Owed rather than forgotten**, and named in the notes instead of left to be
found: the monitoring control on the toolbar still reads off, armed, on, and
nothing up there says a strip can override it. That is held by
`MainComponent.cpp`, which an open pull request owns.

## Standing question: deferred on 2026-12-02, with the reason, and the span named

**No release cut tonight, and the reason is specific rather than the general
one this section warns about.** The last tag is **v0.9.0**, cut on 2026-11-26,
and `main` is **eighteen commits** past it over **six days**. Three of those are
things the owner would notice: the spectrum analyser on the master, the
bandlimited read for every audio clip, and tonight's noise shaped dither.

Three things held it, and only the first is decisive.

**macOS had not finished building the merged tree.** It was still in progress
forty minutes after the merge, which this file already records as routine for
that runner. The rule for merging is two of three platforms plus the tests; the
rule for releasing is all three. The 11-26 entry insisted the Windows ASIO line
be read in the release run itself rather than taken on trust, and the same
discipline applies here: a release dispatched before the third platform has
answered is a release nobody has checked.

**Two runs of this task were live on the same work tonight**, which the entry
below describes. Two sessions dispatching a release build over the same span
would be worse than neither doing it.

**And the span is thin against what v0.9.0 contained.** That release carried
five things a musician touches daily, over eight days. Six days and three is a
real span rather than a trivial one, but "the span has grown" is exactly the
reason this section says is equally good on every occasion and therefore no
reason at all.

**What would make it the night, named so the next run does not have to
rediscover it.** The bandlimited clip read is the strongest candidate in the
pile and it is the kind of reason this section asks for: it changes how every
audio clip in every project sounds, it has been merged since 11-28, and nobody
can hear it until a build carries it. The spectrum analyser and the shaped
dither both sit behind the same build. So the next run that finds macOS green
on a merged tree, and no other run of this task in flight, should launch the
`release-manager` agent over the whole span of three rather than over whatever
it built that night. That is what the agent is for, and this file has four
entries regretting that nobody did it.

## Standing question: answered again, on 2026-11-26, by cutting v0.9.0

**v0.9.0 is out.** The last tag was **v0.8.0**, cut on 2026-11-18, and `main`
had reached **twenty one commits** past it over **eight days**. Five of those
are things the owner would notice within a minute of opening the studio: a
recorded MIDI note landing where it was played rather than a few milliseconds
late, the hold pedal modelled so the note that hung no longer hangs, a pre
fader tap per send, monitoring that knows what the transport is doing, and the
control room section. The rest is the hardening lane, which strengthens tests
over code already merged and would not have justified a release on its own.

Three things were checked rather than assumed. The notes under
`## Since v0.8.0` describe all five changes and not only the newest two, which
is what makes them the release body rather than a draft. All four CI jobs came
green on the merged tree, both on the merge of #94 and on the head of `main`,
and the Windows configure step printed its "ASIO support enabled from" line in
the release run itself. And the summary paragraph at the top of
`RELEASE_NOTES.md` did not mention the control room at all, which is the one
thing this release is most about, so it was rewritten to lead with it before
the build was dispatched.

Two gaps shipped knowingly, both named in the notes rather than left for
somebody to find: the dim amount is relearned on every launch, and the main
window has no light saying the speakers are not carrying the mix, only the
mixer panel does. Both are held by `MainComponent.cpp`, which an open pull
request owns. They were not a reason to hold. The latches are not persisted,
so the hazard cannot outlive a session, and holding four features on a file
hold with no known end date is exactly the reason this section already warns
about. The nine open `harden/` pull requests were not a reason either, on the
2026-11-17 entry's own argument: they change what the next release is
confident about rather than what this one contains.

**The reason to release tonight was specific rather than general**, which is
the test this section sets. It was not "the span has grown" and not "there has
not been a release in a while": both of those would have been equally true
last night and will be true again. It was that five separate things a musician
touches daily were sitting behind a build, and nothing in the span was
unfinished or red.

## Standing question: answered, on 2026-11-17, after four deferrals

**The call was made rather than deferred a fifth time.** The last tag was
**v0.7.1**, cut on 2026-10-13, and `main` had reached **forty five commits**
past it over **thirty five days**. The `release-manager` agent was launched to
settle the span, which is the thing every previous entry said this needed and
none of them did.

What finally decided it was noticing that the reason for deferring had not
changed in four entries while the thing being deferred had grown every time.
Each night's reasoning was sound on its own: a release spans several nights by
several sessions, settling the span is the `release-manager` agent's job over
the whole of it rather than part of building one improvement, and there were
open hardening pull requests. All true, and all still true. But a reason that
is equally good on every occasion is not a reason to wait for a better
occasion, and the pile it was protecting had come to include a time signature
without which nobody can write in 3/4, a tuner, punch recording, the feel
lifted off a performance, and the loopback measurement this night added. None
of that reaches the person it is for until a build carries it.

The open hardening pull requests were considered and are not a reason to hold
a release: they strengthen tests over code that is already merged, so they
change what the next release is confident about rather than what this one
contains.

Recorded this way deliberately. The useful part for a later night is not that
a release was cut, it is that a standing question can be deferred indefinitely
by a reason that never stops being true, and that the repetition itself is the
signal to act rather than the justification for waiting again.

What was written on 2026-11-12, when the loopback measurement was the newest
thing in the pile and this was still open:

The night that merged the time signature did not cut the release, and the
reason is the one written below rather than an oversight: a release spans
several nights by several sessions, six hardening pull requests were open as
this was written, and settling the span is the `release-manager` agent's job
over the whole of it rather than part of building one improvement. So it is
deferred again, with the reason, for the third entry running, and that
repetition is itself the argument for somebody making the call.

What was written when the tuner was the newest thing in the pile:

Since the figure below was
written, quantise, multiple note selection and the tuner have all merged, and
the tuner is the first of them somebody would notice the absence of: it is on a
keyboard shortcut and in a menu, and a musician who records guitar has no
reason to know it exists until a build carries it.

So the question has a sharper edge than it had. Everything still applies:
the notes are written and staged rather than missing, a release spans several
nights' work by several sessions, and whoever cuts it should run the
`release-manager` agent over the whole span rather than over one change.

What was written when the count was nineteen:

The last tag is **v0.7.1**, cut on 2026-10-13, and `main` is nineteen commits
past it. Everything since has gone into the `## Since v0.7.0` section of
`RELEASE_NOTES.md`, which is the section v0.7.1 itself was cut from, so the
notes are written and staged rather than missing.

What is sitting there unreleased: the pan law and the mono panner, clip fades
and the de-click fade at every edge, the oversampler's filters at every rate,
the delay line, the equaliser's bell, solo with its send and isolate
behaviour, the playlist looping at the end of the bar, PAN One's forty five
new presets and its Grow breeding, and now the export bit depth and dither.

Nobody has been deciding not to release; each night has just not been the
night to decide it. Recorded here so it is a decision rather than a drift. A
release spans several nights' work by several sessions, so whoever cuts it
should run the `release-manager` agent over the whole span rather than over
one change, which is what that agent is for.

---

A running record of what each night looked at, what it built, what it rejected,
and why. Rejected ideas stay listed so a later night does not revisit them
blindly. Newest first.
## 2026-12-29: the recompute that empties every delay line in the mixer

### Status: decided, research done, building

### What was looked at

| Candidate | Verdict |
|---|---|
| **The unconditional reset in `LatencyDelay::prepare`** | **Chosen.** It is the "Open question: a graph recompute clears every delay line in the mixer" this file has carried since 12-23, and it is the only candidate tonight that is both audible on every mix and entirely in free files. Clicking a bypass on one strip empties every compensated path in the whole mixer: each then restarts from silence over its own delay, which behind a 4096 sample lookahead plugin is 85 ms at 48 kHz. The studio has already measured the damage in `SlotMixDryLegTest` and worked around one caller of it in `setSend`, which is the shape of a defect being paid for rather than fixed. |
| A compressor, still the single largest gap in the studio | **Rejected on the lane rule for the sixth night.** `Source/Fx` is being built by hand and #55 and #66 hold two of its headers. |
| More than two sends per insert | **Rejected on the file hold for the seventh night.** `kNumSends` is `Project.h:25`, held by #77 and #79. |
| Routing a strip's output to another insert, which is what a real bus is | **Rejected on the file hold.** Needs `LatencyGraph.h`, held by #72. |
| Clip gain, a tempo map, timeline markers, per step probability, automation write modes | **Rejected on the file hold, unchanged since 12-20.** Each needs `Project.h`, `PlaylistComponent.cpp` or `MainComponent.cpp`. |
| A MIDI loopback probe, the unlock for `RecordAlign::Figures::midiInputLatency` | **Rejected on merit for tonight, and it is still the honest remaining gap in the alignment.** It is a night of its own, as the 11-19 entry says. It loses to the flush on who it reaches: the flush is on every bypass click of every mix, and a MIDI loopback calibration needs a DIN cable looped on an interface, for a player whose daily work is a guitar and a vocal. |
| Loudness normalisation on export, and a time range to render | **Rejected on the file hold.** `ExportJob` is constructed in `MainComponent.cpp:3204`, held by #77, so neither can be reached from a free file. |
| Checked in the code before being believed | `prepare` calls `reset()` outside every guard (`LatencyDelay.h:29`). Every align in `updateLatency` is prepared on every recompute (`AudioEngine.cpp:582,676,686,695,702`), and `updateLatency` has fifteen callers. The engine already clears these lines explicitly where it must, at a locate (`AudioEngine.cpp:3334`), at an export start (`6638`) and on a send destination change (`6044`), so the reset inside `prepare` is redundant exactly where the clearing is wanted and harmful everywhere else. |

### What is being built

`prepare` stops being a reset. It becomes what its own documentation always
said it was, which is "makes room": it does nothing at all when the room it is
asked for is room it already has, and when the ring really does have to grow it
carries the audio in flight across to the new allocation rather than throwing it
away. The two callers for which the clearing was load bearing get an explicit
clear of their own, because a device opening at a new sample rate and the end of
an offline render both genuinely do hold audio that must not be played on.

### Where the behaviour came from

Researched before anything was written, by the `dsp-researcher` agent, from
reference implementations and specifications rather than from memory. The full
report is in tonight's pull request. The short version:

- **No manufacturer documents the case this defect is in**, and that is stated
  plainly here rather than dressed in an authority that does not exist. Apple,
  Steinberg, Cockos, PreSonus and Ableton all document their delay compensation
  and none of them says anything about what happens to audio in flight when the
  compensation is recomputed without changing. From outside, correct behaviour
  there is indistinguishable from nothing happening, so there is nothing for a
  manual to describe. Avid could not be reached from this sandbox on an Avid
  hosted URL and is recorded as unverified rather than guessed at.
- **Every implementation that can be read refuses to touch a line whose figure
  did not move, and there is no counter-example.** Ardour returns `false` out of
  `DelayLine::set_delay` on a no change call before it clears, reallocates or
  even stores anything (`libs/ardour/delayline.cc:306-311`), and runs a whole dry
  pass over the graph first so that a recompute changing nothing never takes the
  process lock at all (`session.cc:7678-7679`, `route.cc:4907-4916`). JUCE
  compares a `RenderSequenceSignature` and does not rebuild when it matches
  (`juce_AudioProcessorGraph.cpp:1985-1992`). `juce::dsp::DelayLine::setDelay`
  does not reset even when the delay does change.
- **Ardour preserves ring contents across a resize, and the method is worth
  copying** (`delayline.cc:363-399`). The write pointer does not move and the
  whole of the growth is inserted into the dead region between the write pointer
  and the read pointer, so the distance between them, which is the delay, is the
  same at the new size. Ardour asserts that distance on every processed block
  (`delayline.cc:188`) and that invariant is what this change is built on.
  Dropping the contents instead was Ardour's own bug, fixed in 2019 by commit
  `cd5f70e69` ("Previously buffers were dropped, and data was not copied to
  newly allocated buffers"), with a follow up `ec2628f2c` for getting the read
  pointer adjustment wrong. Both are kept as named mutations in tonight's
  testing rather than as invented ones.
- **An audible event on the path whose latency actually changed is documented
  and expected.** VST 3 says so in the interface header itself: a plugin raising
  its latency "could lead to audio playback interruption because the host has to
  recompute its internal mixer delay compensation"
  (`vst/ivstaudioprocessor.h:317-326`), and the specified host response is to
  deactivate and reactivate that plugin (`ivsteditcontroller.h:136-141`). CLAP
  goes further and forbids the latency changing while active at all. What neither
  licenses, and what nothing in any source licenses, is an audible event on the
  paths whose latency did not change.

### The decision that is this project's own, stated as a decision

A delay that really does change still clears, as it always has. Ardour does
better than that: it fades out over at most 128 samples, inserts exactly the
difference as silence and fades the incoming block back in, and crossfades the
other way when the delay shrinks. That is a second change, to `setDelay` rather
than to `prepare`, with its own measurement of the step it bounds, and bundling
it in here would mean shipping two behaviours under one test run. It is named in
"still to do" rather than quietly skipped. What is fixed tonight is the clearing
that nothing asked for.

---

## 2026-12-28: the instrument half of the time offset, and a splice that can hang a note

### Status: decided, research done, building

### What was looked at

| Candidate | Verdict |
|---|---|
| **The instrument half of the per insert time offset** | **Chosen.** It is not a new feature so much as the unfinished half of last night but one, and `Source/TrackOffset.h` names it in its own words: "A strip carrying a VST instrument therefore shows a control that does nothing to it." A control that is drawn, accepts a figure, saves it to the project and moves nothing is the exact shape of fault this project keeps writing entries about. The 12-27 entry parked it in the 12-26 entry's "still to do" for the next night to find, which is tonight. Every file it needs is clear of the nine open hardening pull requests, and the one mechanism it needs, a shifted read of the arrangement, is already the mechanism the audio half uses. |
| A compressor, still the single largest gap in the studio | **Rejected on the lane rule for the fifth night.** `Source/Fx` is being built by hand and #55 and #66 hold two of its headers. |
| More than two sends per insert | **Rejected on the file hold for the sixth night.** `kNumSends` is `Project.h:25`, held by #77 and #79. |
| Routing a strip's output to another insert, which is what a real bus is | **Rejected on the file hold.** Needs `LatencyGraph.h`, held by #72. |
| Clip gain, a tempo map, timeline markers, per step probability, automation write modes | **Rejected on the file hold, unchanged since 12-20.** Each needs `Project.h`, `PlaylistComponent.cpp` or `MainComponent.cpp`. Clip gain is still the one worth naming: for somebody who records vocals it is the most used edit in mixing. |
| Exporting a time range, and extending a render's end by the forward window | **Rejected on the file hold, and the second one is this feature's own leftover.** The dialog is in `MainComponent.cpp`, held by #77. |
| Checked in the code before being believed | `grep -n "timeOffset\|TrackOffset" Source/AudioEngine.cpp` reaches `renderAudioClips` and `renderOffline` and nothing else. `scheduleMidi`, the one function that turns arrangement notes into events, does not mention it. The gap is real and is where the header says it is. |

### What is being built

The offset on a mixer strip applied to the notes of the instrument channels
heard on that strip, by reading the part at a shifted position, which is the
same mechanism `renderAudioClips` already uses for playlist audio and is what
Apple documents for software instrument tracks. Plus the thing no manufacturer
documents and this studio has to decide: what happens to a note that is already
sounding when the offset moves.

### Where the behaviour came from

Researched before anything was written, from the manufacturers' own manuals,
with the full report in tonight's pull request. `TrackOffset.h` already carries
the research behind the audio half and none of it was redone. The new ground:

- **A shifted read of the part is the established mechanism, and Apple is the
  one who says so.** Logic Pro User Guide for Mac, "Work with plug-in
  latencies": "Logic Pro automatically shifts the regions on the individual
  tracks in real time", for the mode to choose "If only audio or software
  instrument channel strips contain latency-causing plug-ins". Against the other
  mode, for auxes and outputs, which have no regions to move: "Logic Pro delays
  the audio streams of each channel strip individually to keep them all
  synchronized." The Logic Pro 9.1.6 manual puts it plainer: "Logic Pro
  automatically shifts these tracks forward in time" against "Logic Pro delays
  all other audio streams by an appropriate amount." So the manufacturer groups
  software instrument tracks with audio tracks as the ones whose material is
  moved, and names delaying everything else as the fallback where there is
  nothing to move. That is the choice `TrackOffset.h` already framed as "shift
  the MIDI read" against "pad every other path, which is the Pro Tools model",
  and Apple documents the first.

- **The control exists on instrument and MIDI tracks in three of the four hosts
  that have it at all.** Logic lists Delay under software instrument track
  parameters and not under audio track parameters, and says it is "applied to
  regions on the track". Cubase Pro 13 and Cubase Pro 15 carry the same one
  sentence on the MIDI track and the instrument track that they carry on the
  audio track, "Allows you to adjust the playback timing of the track", with no
  unit, no sign and no range, exactly as `TrackOffset.h` already records.
  REAPER's User Guide 7.26 gives a VST instrument as the reason the feature
  exists: "Playback time offset: This can be used to enable REAPER to compensate
  for any latency that might be created (for example) by a third party VST
  instrument."

- **Negative is earlier, in Avid's own words, for the MIDI case.** Pro Tools
  Reference Guide, chapter 22 "MIDI Editing", "Offsetting MIDI Tracks": "A
  negative value causes the MIDI tracks to play back earlier than the audio
  tracks." No source gives a different sign convention for the instrument case
  than for the audio case, so the one this studio already uses, positive for
  later, stands unchanged for both halves.

- **Pro Tools has three overlapping timing offsets and they do not share a
  unit, which is a trap worth writing down.** Delay Compensation with its User
  Offset, in samples or milliseconds by preference, which is the one
  `TrackOffset.h` was modelled on; the Global and per track MIDI Playback
  Offsets in the MIDI Track Offsets window, in samples, signed; and MIDI
  Real-Time Properties Delay, which is not signed at all but a magnitude with a
  direction selector, "Select '+' from the Delay pop-up menu to delay MIDI data,
  or select '-' to advance MIDI data", in ticks or milliseconds and "limited to
  a maximum of value of 2000 ms or 999 ticks". So "Pro Tools' MIDI offset is in
  samples" is true of one of the three and false of another, and citing it
  without saying which would be the kind of sentence this file keeps correcting.

- **A live stream cannot be shifted, and Apple says that too.** Logic Pro 9.1.6:
  a live stream "cannot be shifted forward in time", and "Delaying a live
  stream, in order to synchronize it with other delayed audio channels is not
  possible". That is the published justification for the rule this studio
  already has, that a live input is never shifted, and it now covers live MIDI
  for the same reason and by the same author.

- **Nobody documents what happens to a sounding note when the offset moves.**
  Checked in Apple, Avid, Steinberg and Cockos. Named as a vacuum rather than
  filled in, and it is the one that matters most here, because a shifted read of
  note data can orphan a note off in a way a shifted read of audio cannot.

- **Nobody documents a multi output instrument split across strips with
  different offsets either.** In Logic the question cannot even be asked: a
  multi output instrument's extra buses land on aux channel strips, and an aux
  has no Delay parameter and is compensated by delaying everything else. In
  REAPER the offset is a track property, so one instrument has one of them. So
  this is this project's own choice, declared below and asserted in a test,
  because nothing outside can tell a reader it is right.

### The decisions that are this project's own, stated as decisions

- **Only the user's offset shifts the note read, never the compensation.** The
  audio half reads back by compensation plus offset, because playlist audio has
  no delay line in front of it. An instrument channel has one, `ChannelSlot::align`,
  and it is what the compensation graph already uses to hold that instrument
  back. Folding the compensation into the note read as well would delay the
  channel twice, which is why `TrackOffset::readShift` is deliberately not the
  function this path calls.
- **The offset that governs a channel's notes is the one on the insert its
  first output bus is heard on**, resolved exactly the way `mixChannelOutput`
  resolves it, which means the channel's own insert unless a split bus names
  another. One note stream cannot be read at two positions at once: that would
  be two instruments. The consequence is stated rather than hidden, because it
  is surprising: offsetting the strip a split drum machine's kick lands on moves
  the whole kit, and offsetting one of its other strips moves nothing of that
  instrument, though it still moves any playlist audio on that strip. The rule
  is picked so that splitting a channel's buses with the default routing cannot
  silently change its timing, which the alternative rules all could.
- **A change to a live note read is a splice, and a splice releases what is
  sounding.** The existing paragraph says a change is a splice and nothing can
  ramp it, which for audio is a click. For notes it is worse: move the read and
  the note off that would have ended a sounding note is in a stretch of the part
  nothing will visit again, so the note hangs until the next stop. The notes
  sounding on an affected channel are therefore released when its shift moves,
  through the mechanism an edit already uses, so the cost of moving the control
  during playback is a retrigger rather than a drone.
- **A recorded take is not un-shifted.** Recording is unaffected and playback of
  what was recorded carries the offset, which is both what the audio half
  already does and what Avid says of its own: "The offset affects playback only".
  **And it compounds**, which this bullet did not say until an audit asked: an
  instrument's output printed from an offset strip is written down at the
  transport's own position and then played back shifted again, so a print
  dropped on a track routed back to the same strip is moved twice.
- **A LANE INSIDE A CLIP MOVES WITH THE CLIP'S NOTES AND A CURVE DRAWN AGAINST
  THE TIMELINE DOES NOT.** This entry did not record this decision at all until
  an audit named the omission, and the omission is the 12-27 failure one step
  earlier: that night's entry recorded the opposite automation decision from the
  one the code implemented, and the finding called it the worst of the five
  because a record that disagrees with the code sends the next person to fix the
  code. A record that is silent leaves one comment in a six thousand line file as
  the only statement of a decision, and nothing in `Tests/` reaches it.

  The decision: `applyAutomation` reads a lane held inside a MIDI clip at the
  same shifted position `scheduleMidi` reads that clip's notes at, latched by
  the same line, because a part moved ten milliseconds late with its bend left
  where it was is a bend that drifts against its own note and sounds like an
  instrument out of tune rather than like a timing control. The standalone
  curves in `snapshot.automation` are not shifted. The line between them is
  Apple's, whose Delay is "applied to regions on the track", so what is inside a
  region moves with it and what is drawn against the timeline stays where it was
  drawn.

  Two consequences of that line, both found by the audit and neither obvious:
  a standalone curve may target a channel parameter, so the unshifted set is not
  only mixer curves but everything drawn against the arrangement; and the
  standalone curves are applied after the in-clip lanes and deliberately win
  where both aim at one parameter, so a standalone curve on a parameter a clip
  lane also drives is heard unshifted and the lane's shifted reading is
  overwritten. Both follow from the rule rather than breaking it.

### What the audit found

The arithmetic and the signal flow survived it, and the four claims with the
largest blast radius were each checked against the engine rather than against the
comments that assert them. That the note read takes only the user's offset and
never the compensation was verified out of `LatencyGraph.h` itself: an instrument
arrives `inLat[main]` late through its own latency plus `align`, playlist audio
on the same insert arrives `inLat[i]` late through `clipDelay`, the two already
match, and folding the compensation into the note read would have doubled it.
`notesInsert` was brute forced against a transcription of `mixChannelOutput`'s
own bus resolution over every input in range, with no disagreement. A bounce
carries exactly what was heard, including that the panic bracketing a render
makes the splice release across each transition a no-op. And no offset is bit
identical to no feature, including that the new cheap span test is strictly more
permissive than the comparison it replaced and so cannot refuse a clip the per
event test would have read.

What it found was nine things, seven of them in prose, which is the category this
project keeps being bitten by. All nine are fixed:

1. **The slider's tooltip contradicted itself inside one paragraph.** It opened
   with "It moves this strip and nothing else", which was true before this change
   and which the same tooltip then denied four lines later by saying a split
   instrument's other strips move with it. It also gave the wrong reason, that a
   part "cannot be played at two speeds", where a shift is a position and not a
   speed. Rewritten, and it now says what a figure on one of a split
   instrument's other strips does, which is move that strip's audio clips and
   none of the instrument.
2. **A comment claimed to have closed a race it has not closed.** Collapsing the
   two tempo reads in `scheduleMidi` into one is a real improvement and is not
   the whole of it: the block's beat grid is built from a third read in the
   device callback and `renderAudioClips` takes a fourth, so a tempo change at
   the wrong microsecond still spaces one block's beats at one tempo while the
   shift was converted at another. Both older reads pre-date this change. The
   comment now says "one fewer read" and points here; the open question below
   carries the fix.
3. **This entry recorded no automation decision**, above.
4. **`notesInsert` could not see whether the first bus is heard at all.**
   `mixChannelOutput` and `LatencyGraph::compute` both skip a bus with no
   channels in it, and this did not, so a plugin whose first bus is declared and
   disabled was read at the offset of a bus that goes nowhere while every strip
   it is actually heard on showed a figure that moved nothing. The engine now
   passes the first bus that is heard, and the rule is handed what it says it is
   about.
5. **A guard was presented as load bearing and was a proven no-op.** The second
   clamp in `notesInsert` was mutated out and the suite passed: inside that
   branch the destination is already at least one, so clamping up to one does
   nothing. The paragraph above it credited that clamp with the rack-of-one fix,
   and the fix is the absence of it. Simplified to one clamp, with the
   measurement written down.
6. **Two attributions were choices wearing a source.** Apple's "cannot be shifted
   forward in time" is said of a live audio stream under latency compensation, so
   extending it to a live note is an argument by analogy and not the same
   authority. And the headline quotation about shifting regions is from Logic's
   automatic plug-in latency compensation rather than from its Delay parameter,
   which is the control this is: the quotation that carries the claim is the
   second one, that Delay is "applied to regions on the track". Both corrected in
   the header and above.
7. **The release sweep's own gate was built from the function under test.**
   Whether a trial had spliced at all was read from `readMoved`, so mutating
   `readMoved` to false made the section skip every trial and pass, and the
   check that would have caught it printed nothing. The gate is read off the
   offset schedule now, and the mutation is caught by the assertion whose message
   describes it: "a note was left sounding after the offset moved".
8. **A guard was passing for the wrong reason.** The negative tempo case was
   satisfied by the sign of `eventBeat - readStart` rather than by the tempo
   guard it names, which an audit established by weakening the guard and watching
   the file pass. There is now a case with the event before the span start, where
   the quotient comes out positive and only the tempo guard refuses it.
9. **A harness verdict of CAUGHT was really a timeout**, which is the worse
   direction for a harness to lie in. Mutating `readMoved` to always true adds a
   per block scan to a model that was stepping through twelve seconds of timeline
   at a sixteen sample block, and the test ran past the harness's 240 second
   limit. With the timelines cut to what the travel actually needs the mutation
   survives, as predicted, and the harness records why.

### Mutation testing

Fifty mutations of `Source/TrackOffset.h` and the text layer under it, compiled
with the sanitizers and exactly the flags `Tests/run.sh` uses. Seventeen of them
are new tonight and cover the three new functions. Forty seven caught, three
expected survivors, each recorded in
`Research/track-offset-mutations.py` with the reason, which the harness checks
against its own verdicts so that a survivor becoming catchable is reported as
loudly as a catch becoming a survivor. The auditor ran eighteen more of its own
and reached the same place.

### Still to do

- **One tempo reading per block, passed down rather than loaded again.** Finding
  2 above. `audioDeviceIOCallbackWithContext` reads `bpm` to build the beat grid,
  `scheduleMidi` reads it again to convert the shift and place the events, and
  `renderAudioClips` reads it a third time to convert its own. Any two of those
  disagreeing is one block read at the wrong distance, and between the last two
  it is the playlist audio and the instrument on one offset insert disagreeing
  with each other, which is the one thing `TrackOffset.h` exists to prevent. The
  cure is one figure computed where the grid is built and handed to both. Not
  done tonight because two of the three reads pre-date this change and the cure
  touches the shipped audio path on a night when CI is the only compiler.
- Extending a render's end by the forward window, which is this feature's
  leftover in the export rather than in the mixer, and now matters for a
  generated part in a second way: an instrument is stateful, so a note whose
  release falls past the end of the render has a tail that an audio clip does
  not.
- REAPER User Guide section 10.9, "Playback Time Offset with Routing", page
  193, which is an honest unknown rather than an absence: every Cockos host is
  refused from this sandbox and the fetch tool's text extraction stops short of
  that page in all three editions tried.

## 2026-12-27: duplicating an effect, and whether its automation is a fork or a relocation

### Status: decided, research done, building

### What was looked at

| Candidate | Verdict |
|---|---|
| **Duplicating an effect, with its settings, into another slot or another insert** | **Chosen.** The absence is named in this codebase rather than guessed at: `Source/FxMove.h:45` gives it as the reason a drop does not follow Pro Tools' replace rule, "with no way to duplicate a plugin instance in this build a mouse slip would destroy a plugin and its automation outright". Every studio read has it, Avid documents the gesture and the automation question explicitly, and the move arithmetic it needs already exists and is tested. Every file it needs is clear of the nine open hardening pull requests. |
| More than two sends per insert | **Rejected on the file hold for the fifth night.** Still the clearest "weaker than the norm" left in the mixer. `kNumSends` is `Project.h:25` and #77 and #79 hold that file. |
| A compressor, which is still the single largest gap in the whole studio | **Rejected on the lane rule for the fourth night.** `Source/Fx` is being built by hand and #55 and #66 hold two of its headers. |
| Routing a strip's output to another insert, which is what a real bus is | **Rejected on the file hold.** Needs `LatencyGraph.h`, held by #72. |
| A tempo map, timeline markers, clip gain, per step probability, automating a send or a mute | **Rejected on the file hold, unchanged from 12-26, 12-25, 12-24, 12-23 and 12-20.** Each needs `Project.h`, `PlaylistComponent.cpp` or `MainComponent.cpp`, held by #77 and #79. Clip gain is the one of these worth naming again: for somebody who records vocals it is the most used edit in mixing, and it is a field on `Clip`. |
| Automation write modes: read, touch, latch, write, trim | **Rejected on the file hold, and it is a real gap worth a later night.** Pro Tools defined these and every reference has them; this studio draws curves and cannot record a fader ride. The per strip mode is project state, so `Project.h`. |
| Splitting `RELEASE_NOTES.md` so the release body stops being truncated | **Rejected on the file hold for the third night, and it is still a real defect.** Held by #77. |
| Finishing the instrument half of the 12-26 time offset | **Considered seriously and not taken.** It is a named gap and its files are clear, but it is last night's feature rather than tonight's improvement, and the duplicate is both larger in daily value and better sourced. Left in the 12-26 entry's "still to do" where the next night can find it. |
| Duplicating an effect, checked in the code first | **Confirmed absent before being believed**, which is CLAUDE.md's rule. `grep -rni "duplicat\|clone\|copyFx\|copyEffect" Source/AudioEngine.{h,cpp} Source/MixerComponent.h Source/FxMove.h` returns only the Avid quote about moved or duplicated inserts, the recording guard that borrows its wording, `Clip::deepCopy` for clips, and `FxMove.h`'s own sentence naming the absence. No code path instantiates a second copy of a loaded effect. |

### What is being built

A duplicate of a loaded effect, carrying its settings, its bypass and its
blend, into any slot of any insert, refused when the destination rack has no
room and refused while recording. It carries no automation, which is a
departure from the best sourced answer and is the correction below. The rack arithmetic goes in `FxMove.h` beside the
move, which is where the shift rule and the address remap already live.

### Where the behaviour came from

Researched before anything was written, from the manufacturers' own manuals and
from Ardour's source, with the full report in tonight's pull request. The six
questions that decide the design, and what the sources say:

- **The gesture, and that one gesture serves both destinations.** Avid, Pro
  Tools First Help 12.0, "Plug-In Inserts : Moving and Duplicating Plug-In
  Inserts": "You can move or duplicate an insert by dragging it to a different
  position on the same track or a different track", and "Option-drag (Mac) or
  Alt-drag (Windows) the insert to a new insert location". Steinberg says the
  same in the Nuendo and Cubase Operation Manual, "Copying Insert Effects":
  "Hold down Alt/Opt, and drag the insert effect on an insert slot". So a
  duplicate is a drop with a modifier, its destination may be any slot in any
  rack, and there is no need for a separate "duplicate here" concept.

- **A copy onto an occupied slot shifts, exactly as a move does.** Steinberg,
  same page, v12: "If the destination slot already contains an insert effect,
  the existing effect is moved down one slot." That is the only positional rack
  host that documents the occupied case for a copy, and its answer agrees with
  the move rule `FxMove.h` already implements, so one rule covers both
  gestures.

  **Steinberg changed this between versions and the older sentence is a trap.**
  The v8 copying page says "If the destination slot already contains an insert
  effect, it is replaced", while the v8 rearranging page on the same site says a
  move shifts. Quoting v8 would document a replace and contradict the move. The
  current manuals, v11 and v12, shift for both.

- **A duplicate's automation is duplicated, not relocated. THAT SENTENCE WAS
  WRITTEN BEFORE THE CODE AND IS NOT WHAT SHIPPED.** It is kept rather than
  edited away, the way this file keeps the spectrum analyser's wrong window
  constant with its correction, because an audit found it hours later and the
  failure it invites is the exact one the feature is built to prevent: a reader
  who believes it sees that `FxMove::remap` does not fork a curve, concludes
  the remap is the bug, and deletes the `kind == Kind::move` test, which sends
  every lane on the original onto the duplicate. That is mutation 0 in
  `Research/fx-copy-mutations.py`.

  **What is true of the sources is unchanged.** Avid, same page, inside the "To
  duplicate an insert:" procedure and not shared with the move: "Duplicated
  plug-in inserts retain their original settings and automation." Ardour
  reaches the same end state in code: `gtk2_ardour/processor_box.cc` copies the
  plugin's full state, automation lists and their breakpoints included, while
  `PBD::Stateful::ForceIDRegeneration` mints fresh controllable and automation
  ids, so the copy arrives with the original's curves as its own lanes and
  shares nothing with it.

  **Cockos dissents, deliberately, and Cockos is what shipped.** REAPER User
  Guide v7.26, section 2.12: a Ctrl drag copies the effect to another track,
  and "To copy automation envelopes with the FX, use Shift Ctrl drag". So in
  Reaper the curves stay behind unless a second modifier asks for them.

  **Why the decision changed once the code was being written.** Automation here
  is not a property of a plugin. A curve is an `AutoCurve` held by a clip
  (`Project.h`, `std::shared_ptr<AutoCurve> curve`), with a target naming the
  parameter, so forking a curve means creating clips in the arrangement, at a
  position and on a track nobody chose, every time somebody duplicates an
  effect to try a variant of it. That is a change to the song, and no manual
  in any of the ten studios describes a duplicate that writes to the
  arrangement. Avid's rule is right for Avid's architecture, where an
  automation playlist belongs to a track and a plugin rather than to a clip.

  So the duplicate arrives with no automation, the original keeps its own, and
  everything the duplicate displaced takes its lanes with it.
  `Source/FxMove.h` is the authority on this and says the same.

- **Steinberg, Apple, PreSonus, Image-Line, Bitwig and Ardour's own manual are
  silent on the automation question**, named as such rather than filled in.

- **Nobody documents a copy into a full rack.** Checked for specifically across
  ten hosts. Apple is the nearest thing to an answer, documenting the copy only
  as landing on "an unused slot" in both the Logic Pro User Guide and the Logic
  Pro 9.1.6 manual. Refused here, which is this project's own decision and
  consistent with the move rule and with its stated reason: displacing a plugin
  out of a full rack would destroy an instance and its automation on a mouse
  slip.

- **Not while recording.** Avid, same page: "Plug-ins cannot be moved or
  duplicated during recording." Already honoured for moves at
  `AudioEngine.cpp:2333`, and the duplicate is a separate entry point that
  needs the same guard and its own test.

### The decisions that are this project's own, stated as decisions

- **Refusing a copy into a full rack**, above. Unsourced, consistent with the
  move.
- **The menu names a destination slot rather than picking one.** No manual in
  any of the ten hosts describes a duplicate that chooses its own slot: every
  documented duplicate lands where it is dropped. The existing move menu already
  offers "to slot" and "to insert" submenus, so the duplicate follows it and
  nothing has to invent a placement rule. Live's Edit menu duplicate is the only
  menu-item duplicate found anywhere and its manual does not say where the
  result lands.
- **The copy is a genuinely independent instance.** No manual states it; it is
  everywhere assumed. Ardour's source is the one place it is demonstrable.

### What was found while reading Ardour, and is a hazard rather than a rule

Ardour strips a duplicated plugin's side-chain state rather than copying it,
and its own comment calls that inadequate: "strip side-chain state (processor
inside processor must be a side-chain) otherwise we'll end up with duplicate
ports-names. (this needs a better solution which retains connections)". Nothing
in this studio gives an effect a side-chain today, so there is nothing to strip,
but this is where to look the day one appears.

### What the audit found

The arithmetic survived it: `copyTo` is `across` shaped whichever rack it lands
in, the slot being copied from is never borrowed as room, a refused copy moves
no address, the duplicate is in the bounce because it is an ordinary plugin in
an ordinary slot, and nothing is instantiated or allocated under the graph
lock. The auditor swept the whole pipeline, including the disagreement nothing
in `Tests/` can see, between the mixer's wide view of a rack and the engine's
narrower one: 7596 applied and 1152 refused per direction with no slot ever
holding a plugin in the engine and a missing entry in the project at once.

What it found instead was five things, four of them in prose rather than in
code, which is the category this project keeps being bitten by:

1. **This entry recorded the opposite automation decision from the one the code
   implements.** Corrected above rather than deleted. The worst of the five,
   because a record that disagrees with the code sends the next person to
   "fix" the code.
2. **`FxMove::Plan`'s own documentation still described three steps with the
   lift first**, for a struct that now also carries copy plans, where a lift is
   the original deleted. The shipped appliers both do the right thing; the
   authority they were meant to read did not say so. Now documents both orders
   and says which `kind` each belongs to.
3. **A comment claimed the original "moves one slot later in the chain"** when a
   duplicate lands on its own slot. Measured, it can move one slot earlier: a
   rack with no gap below slides its run upward, which is the same choice no
   manual reaches that the move already records. The paragraph now carries the
   measurement and the wrong claim with it.
4. **The copy section opened by describing a modifier drag this studio does not
   have**, for the copy or for the move, and concluded that nothing had to
   invent a placement rule while "Duplicate to insert" was inventing one four
   hundred lines away. Both corrected.
5. **The edit listener was attached before the state was restored**, so a
   duplicate that was then refused left the project marked dirty for an edit
   that did not happen. Every other state load in the studio runs inside
   `ignoreEditsForAWhile` for this reason and there is no reaching that from
   the mixer, so the listener is attached after the restore instead.

Two more things it raised that were taken rather than argued with:

- **The blocking `createPluginInstance` was the wrong overload**, and JUCE says
  so in the header rather than in anybody's opinion: an AudioUnit v3 plugin must
  not be instantiated that way on the message thread, and this studio registers
  AudioUnit on macOS. Now asynchronous, like `MainComponent::loadFx`, which
  moved the plan to after the wait: the message thread is live while a plugin
  starts, so planning before it and applying after it is how the project and
  the engine come to disagree.
- **Three ways a duplicate can fail said nothing at all.** A plugin that will
  not start, a rack that filled up while it was starting, and a take that began
  in the same window are exactly the cases the menu cannot predict, and the menu
  comment two screens up says that an item offered, chosen and then silently
  doing nothing is a studio that looks broken. Each now says which it was.

### Still to do

- **A drag.** The manuals document this gesture as a modifier drag and the rack
  has no drag at all, for the move either. The menu is what exists.
- **Carrying the automation, as a second operation**, which is Reaper's answer
  rather than a compromise: "Duplicate with automation" would have to create
  the clips the curves live on, and where those clips go is the design question
  that stopped it tonight.
- **A side-chain**, if one is ever added to an effect here. Ardour strips a
  duplicate's side-chain state rather than copying it, and its own comment calls
  that inadequate.

## 2026-12-26: a time offset on each strip, and the four references that agree on nothing

### Status: decided, research done, building

### What was looked at

| Candidate | Verdict |
|---|---|
| **A per insert time offset, applied to the arrangement audio on that insert** | **Chosen.** Standard in three of the five references and documented by two of them in detail. It is the ordinary cure for the two things this owner does most, a doubled guitar and a close microphone against a direct signal, and the engine already has the exact mechanism it needs: `renderAudioClips` shifts playlist audio per insert by reading further back, so an offset is the same read with the sign allowed to go the other way. Every file it needs is clear of the nine open hardening pull requests. |
| More than two sends per insert | **Rejected on the file hold for the fourth night.** Still the clearest "weaker than the norm" left in the mixer. `kNumSends` is `Project.h:25` and #77 and #79 hold that file. |
| A compressor, which is the single largest gap in the whole studio | **Rejected on the lane rule, and it should not be forgotten.** A studio that records vocals and guitar and ships no dynamics processor is missing the most used tool in mixing. `Source/Fx` is being built by hand at the moment and #55 and #66 hold two of its headers, so it is somebody else's work tonight and not available to take. |
| Routing a strip's output to another insert, which is what a real bus is | **Rejected on the file hold, and it is the largest structural gap after the sends.** Sends are additive and cannot replace the direct path, so there is no way to put three guitars under one fader here. It lengthens a compensation chain, so it needs `LatencyGraph.h`, held by #72. |
| Exporting a time range rather than the whole song | **Rejected on the file hold.** `AudioEngine::renderOffline` already takes `fromBeat`, so the engine can do it today and only the export is wired to start at zero. The dialog is in `MainComponent.cpp`, held by #77. |
| Per step probability in the channel rack | **Rejected on the file hold.** Steps are ordinary notes in ordinary MIDI clips, by design, so a per step property is a per note property and the note lives in `Project.h`. |
| AFL and PFL listening | **Already rejected on 2026-10-21, on the research, and not revisited blindly.** It needs a second output path and a monitor section, which is a monitor feature rather than a solo one. The control room built on 11-26 moves the premise but not far enough to reopen it tonight. |
| Splitting `RELEASE_NOTES.md` so the release body stops being truncated | **Rejected on the file hold for the second night, and it is still a real defect.** Four releases have published a body cut at 124 999 characters. `RELEASE_NOTES.md` is held by #77. |
| A per insert time offset, checked in the code first | **Confirmed absent before being believed**, which is CLAUDE.md's rule. Nothing in `Source` carries a user settable offset: `grep -rn "userDelay\|trackDelay\|insertDelayMs\|offsetSamples" Source/` returns only `Recorder::setCaptureOffset` and `RecordAlign`, which are the take alignment and not this. |

### What is being built

A time offset on each mixer insert, in milliseconds, positive or negative, that
shifts the arrangement audio played back on that insert without moving anything
else in the project and without touching the compensation graph.

### Where the behaviour came from, and the honest answer about it

**There is no standard here.** This is a product convention and the references
disagree with each other on the unit, on the sign, on whether musical time
exists at all, and on how a negative offset is realised. So this entry records
what each reference actually does and where the choice is this project's own.

- **Pro Tools is the best documented, and it is signed and in absolute time.**
  The control is the "User Offset (+/-) Field" in the Mix window's delay
  compensation view. Avid: "This field lets you adjust track delays manually
  while Delay Compensation is enabled", "The User Offset is added to or
  subtracted from the amount of delay applied by Track Compensation", a
  negative number with the minus modifier gives "a negative delay (earlier in
  time)", and "Delay values can be specified in either samples or
  milliseconds" as chosen by a preference. Pro Tools Reference Guide, Part 9
  Mixing, Delay Compensation, on Avid's own host.
- **Logic is the only one that offers musical time, and it offers it as a
  second stored value rather than as a second display unit.** Apple: "Click
  Delay to choose whether to display the delay value in ticks or in
  milliseconds", "The Delay values for each format are independent", "You can
  set different values for delay in ticks and in milliseconds". The sign
  convention is documented on the region level control: "Positive values shift
  regions ahead in time... negative values shift regions back in time for a
  pre-delay". Apple's own Logic Pro user guide.
- **Reaper stores it in seconds, with samples as an alternate reading, and
  calls it a media playback offset.** The ReaScript API reference is the
  authoritative statement: `D_PLAY_OFFSET` is the offset and
  `I_PLAY_OFFSET_FLAG` is "&1=bypassed, &2=offset value is measured in samples
  (otherwise measured in seconds)". The user guide's section on it describes
  making tracks play media "earlier or later". Cockos's own host; note that
  `www.reaper.fm` and `dlz.reaper.fm` refuse this proxy and the SDK page does
  not.
- **Cubase documents one sentence and no unit at all, so it is not cited for
  anything here.** Steinberg's entire documentation of the track Delay
  parameter, identical across five of their own documents from Cubase 9 to
  Cubase Pro 15, is "Allows you to adjust the playback timing of the track."
  No unit, no range, no sign. It is widely repeated that it is in
  milliseconds and signed and it is probably true, and repeating it as though
  Steinberg had said it would be exactly the failure CLAUDE.md's research
  section is about.
- **Ardour does not have this feature at all**, which is a datum rather than a
  gap in the research. Read from source at `060b6c53`: no GUI label, no route
  property, no menu entry. The three things that look like it are not it.
  `Processor::set_playback_offset` (`processor.h:96-97`) is latency machinery
  fed from the route's own computed latency at `route.cc:4891`.
  `Latent::set_user_latency` (`latent.h:69-72`) is a per processor latency
  override reached from the plugin latency dialog, which is Pro Tools' other
  stated use for its user offset but is attached to a plugin and feeds the
  compensation graph rather than shifting material. The Alignment menu
  (`route_time_axis.cc:751-815`) chooses where a new take is written down,
  which is this project's `RecordAlign.h` problem. The most rigorous open
  source host about compensation deliberately solves the microphone alignment
  case by moving the region instead.

### The decisions that are this project's own, stated as decisions

- **Absolute time, stored in milliseconds, and not musical time.** Two of the
  three references that publish a unit at all offer only absolute time, and the
  third offers musical time as well rather than instead. That count was first
  written as "three of the four that have the feature", which an audit caught:
  it leans on Cubase's unit by arithmetic, one paragraph after refusing to
  assert it, and the true statement is just as strong. The physical uses,
  a close microphone against a direct signal and a Haas double, are facts
  about air and about hearing and must not move when somebody changes the
  tempo. Stored in milliseconds rather than in samples, following Reaper's
  native seconds, so that a project written at 48 kHz means the same thing
  opened at 96 kHz. A sample count in the file would halve every offset in a
  project reopened at twice the rate, with nothing on screen to say so.
- **Quantised to whole samples on the way to the audio thread**, because the
  per insert shift it folds into is a whole sample figure. One sample at
  48 kHz is 0.021 ms, which is seven millimetres of air, and the header says
  so rather than implying a continuous control.
- **The range is plus or minus 500 ms**, which no reference publishes. It
  covers a microphone array at a few tenths of a millisecond, a Haas double at
  ten to thirty, and a feel nudge at one to twenty, with room left over.
- **It does not reach a live input, and that falls out of the mechanism rather
  than being special cased.** The shift is applied where the arrangement is
  read, so a monitored input never passes through it. Pro Tools reaches the
  same place by a different route: on a record armed track "the track's Delay
  Compensation is automatically suspended (and the Track Compensation
  indicator displays 0)", and the user offset is a term in that same sum, so
  it goes to nothing with it. Nothing in any reference delays a live input,
  and a send out of a monitored insert has to agree with the dry path or the
  moving slap back CLAUDE.md describes comes back by another route. Here it
  agrees by construction, because the send is a copy of material that was
  already shifted at the read.
- **It reaches the bounce, and no reference says so in a sentence.** Avid
  never closes the loop and Steinberg and Cockos do not mention rendering.
  The argument is CLAUDE.md's own, the one `exportingFullyCompensated`,
  `mixChannelOutput` and `routeSends` already make: an offset is a mix
  decision and not a monitoring one, so a bounce that left it out would sound
  different from what was heard. It comes free here because `renderOffline`
  calls the same `renderAudioClips`. Ardour's export latency preroll
  (`session_export.cc:208`, `:345`, `:371-395`) is the closest published
  precedent for a host going out of its way to make a render match what was
  heard.
- **Arrangement audio only, and the instrument channels are the deferred
  half, named rather than quietly missing.** An instrument channel is
  generated rather than read, so it cannot be pre read, and its notes are
  scheduled per channel while this control is per insert. Reaper's own name
  for the feature is a media playback offset, so media only has a precedent,
  but a strip carrying a VST instrument will show a control that does nothing
  to it, and that is a half that has to be finished. The two ways to finish it
  are to shift the MIDI read for the channels that fold into that insert, or
  to pad every other path, which is the Pro Tools model and needs
  `LatencyGraph.h`.

### Why this needs no change to the compensation graph, and the test that keeps it that way

A positive offset reads further back in the arrangement and a negative one
reads further forward, which is the mechanism `renderAudioClips` already uses
for compensation, at no cost. Nothing else in the project has to move, so the
graph never learns about it.

`TrackOffsetTest` runs the real `LatencyGraph::compute` over randomised mixers
either side of every offset this control can produce and requires every figure
it produces back bit identical. **What that proves and what it does not is
worth stating exactly, because the first version of this entry and three
comments in the code claimed the stronger thing and no such test existed at
all.** It proves the graph is a pure function of its own `Setup`, so an offset
cannot reach it through anything shared, and it proves the compensation term
comes back out of the sum unaltered. It cannot prove that a later version could
not put an offset into that `Setup`: no test in C++ can assert the absence of
an input, so if somebody reimplements this as a delay line in the insert, or
adds an offset to `LatencyGraph::Insert`, that test goes on passing.

**That gap belongs to the session that owns the graph**, which held
`LatencyGraph.h` while this was written. The check that would close it is a
cross test: one file where `LatencyGraph` and `TrackOffset` meet and the
compensation figure is asserted to be a function of plugin latency and routing
only. There is no such file today, and `LatencyGraphTest` knows nothing about
`TrackOffset` while `TrackOffsetTest` can only ask the graph questions from
outside.

Writing that section also found a hole in itself, which is worth keeping. It
first compared `insertDelay`, `masterIn` and `widest`, and a probe that fed an
offset into the master's own effects passed it: insert 0's `fxLatency` reaches
only `totalLatency`, because the forward pass starts at insert 1. A check with
a hole in it exactly where the master is would have been this file's own
version of the fault it exists to catch. It compares every figure in the
`Result` now.

Reaper appears to realise its negative offset the same way, by pre reading
media. The evidence is circumstantial and is labelled as such: its playback
preferences carry a maximum MIDI playback speed "when negative offset is
applied", which only makes sense if the event stream is being consumed ahead of
the play cursor.

### The audible figures behind the range, from the literature rather than from a blog

- Comb filtering between two microphones on one source is arithmetic, not
  literature: summing a signal with a copy delayed by `t` puts the first null
  at `1/(2t)`, nulls every `1/t` and peaks every `1/t`. One millisecond puts
  the first null at 500 Hz, a tenth of a millisecond puts it at 5 kHz.
- Echo thresholds for music are far shorter than the 30 to 50 ms figure the
  studio world quotes, which is about speech and about a clearly separate
  echo. Brown, Stecker and Tollin, "The Precedence Effect in Sound
  Localization", JARO 16(1):1-28, 2015, collects them: 7 to 8 ms for 500 ms
  piano tones (Hafter et al. 2001), 4 to 7 ms for short noise bursts, and a
  stimulus dependent range of "2 to 100 ms or more" overall. Summing
  localization, where two sources fuse into one image, is under 1 ms and
  especially under 0.5 ms, which is the region a microphone alignment lives
  in.
- Haas 1972 (JAES 20(2):146-159, the English translation) and Olive and Toole
  1989 (JAES 37(7/8):539-553) are the canonical references and both are
  paywalled, so their figures are quoted here only at second hand through the
  reviews above.

### What the audit found, and it was not in the arithmetic

The `auditor` agent was given the diff and asked to prove it wrong. It could
not fault the audio arithmetic: it proved the search window sufficient rather
than reading the claim, proved the read cannot go out of bounds, traced the
monitoring and send claims to the code, and confirmed the four things the state
needs and the format version. What it found instead was four claims about
measurements, one real load path fault, and one behaviour nothing in the change
acknowledged.

- **A test was cited in four places and did not exist.** Three comments and
  this entry said the suite asserted that the compensation graph is untouched.
  Nothing in `TrackOffsetTest` mentioned `LatencyGraph`. The underlying claim
  was true, and the auditor verified it by reading `compute`, but a citation of
  a measurement that does not exist is the thing CLAUDE.md asks for a check
  against. There is a real section now, and it says what it cannot reach.
- **`offsetMs="inf"` opened a strip at half a second of shift.** The loader
  read the attribute with `getDoubleAttribute` on the argument that zero is the
  default here, so unparseable text lands where an absent attribute lands. The
  premise is false: `String::getDoubleValue` returns an INFINITY for text
  beginning `inf`, which `TrackOffset::clampMs` then deliberately clamps to the
  end of the travel. So a file carrying `inf`, which is what a tool writing
  `Infinity` or a hand edit leaves behind, opened that strip at +500 ms with
  its control reading `+500.00` as though somebody had typed it. It reads
  through `numericAttribute` now, which refuses anything carrying a letter.
  **The wrong premise was inherited rather than invented**: the comment on
  `numericAttribute` itself said `getDoubleValue` returns a NaN for `nan` and
  0.0 for everything else, which is also wrong about `inf`, and that comment
  had already been through an audit. It is corrected, with the line of JUCE it
  was checked against.
- **Dragging the control while the transport rolled was a buzz, not a click.**
  A gain can be ramped and a read position cannot: moving it smoothly is
  varispeeding the track. Every intermediate value of a drag is a splice, which
  at 256 samples a block is about 190 a second for the length of the gesture.
  The engine is written on the gesture's end now, which is CLAUDE.md's own rule
  about an edit against a mouse movement reached from the other direction, and
  a typed figure still applies at once. The same control was also not latched
  for a render, where the pan law is, so a slider moved during an export would
  have written the jump into the file. It is latched now.
- **The mutation harness did not pass as first committed.** One of the thirty
  three anchors had four spaces where the header has eight, so it was never
  applied to anything and the script returned 1. The auditor ran it, fixed the
  anchor in a scratch copy, and measured that the mutation is a genuine no-op
  for every string either printer can emit. It is recorded as an expected
  survivor with that reason.
- **And the reason recorded for the other expected survivor was false.** It
  said removing the empty string guard in `oneSpellingOfZero` changes nothing
  for a non-empty string. The auditor measured it: a sign-only string is
  non-empty and loses its sign. The verdict was right and the argument was not,
  which is the shape CLAUDE.md records at the tuner's ring, and it is how a
  fault survives the next reader.
- **Cubase was cited for a unit by arithmetic.** See the correction above.
- **A strip offset late loses that much off the end of a bounce.**
  `renderAudioClips` runs only while the render is inside the song, so the last
  `offset` of a late strip is read by nothing. Pre-existing for compensation,
  and live playback loses the same material because the transport wraps at the
  end of the song, so it is not a playback against export divergence. But a
  plugin's few milliseconds have become a control that goes to half a second,
  so the header states it now. The fix is to extend the render's end by the
  window, which is in the export rather than in the mixer, and
  `MainComponent.cpp` is held by #77.

### Still to do, and deliberately not done here

- **The instrument half**, which is in the header as a named gap: a strip
  carrying a VST instrument shows a control that does nothing to it.
- **The cross test between the graph and the offset**, above.
- **Extending a render's end by the forward window**, above.

## 2026-12-25: switching one send off, and the gain it has to be folded into

### Status: built, audited, and one audible fault found by the audit and fixed

### What was looked at

| Candidate | Verdict |
|---|---|
| **A per send on/off** | **Chosen.** The 12-24 entry named it "the next send job" and the reasons hold: three of the four references ship it, Ardour's own source calls the absence of a controllable for it a defect, and it is the fifth and last of the controls a send needs (destination, level, tap, pan, and now whether it is delivering at all). Every **source** file it needs is clear of the nine open hardening pull requests; `Research/BACKLOG.md` is not, being in #72's list, but both append in different places. |
| More than two sends per insert | **Rejected on the file hold for the third night.** Still the clearest "weaker than the norm" left in the mixer: Reaper and Studio One have as many as you like, Cubase eight, Pro Tools ten, this studio two. `kNumSends` is `Project.h:25` and #77 and #79 hold that file. |
| A compressor, a tempo map, timeline markers, automating a send or a mute, copying an effect | **Rejected on the lane rule and the file hold, unchanged from 12-24, 12-23 and 12-20.** `Fx/Svf.h` and `Fx/BellMatch.h` are held by #55 and #66, and the other four need `Project.h`, `PlaylistComponent.cpp` or `MainComponent.cpp`. |
| Splitting `RELEASE_NOTES.md` so the release body stops being truncated | **Rejected tonight on the lane and on the file hold, and it should not be forgotten.** The 12-24 entry found four releases published with a body cut at 124 999 characters. It is a real defect, it is not audio, and `RELEASE_NOTES.md` is held by #77. |
| Count-in, pre-roll, stem export, solo safe, polarity invert, input trim | **Confirmed already present before anything was proposed**, which is CLAUDE.md's rule about not implementing from memory. `AudioEngine::startWithCountIn`, `Recorder::Take::preRollFrames`, `ExportJob`'s stem list, `SoloGraph::Settings` and `isolated`, and `StripInput.h` are each already there. |
| A per send on/off, checked in the code first | **Confirmed absent before being believed.** `AudioEngine::ChannelCtl` carries `sendTo`, `sendLevel`, `sendTap`, `sendPan` and `sendPanOwn` per send and nothing else. |

### What is being built

A switch on each of the two sends of each of the sixteen inserts that stops it
delivering without disturbing its level, its tap, its destination or its
position, and that is click free in both directions.

### Where the behaviour came from

Ardour was read from source at `060b6c53`, and its manual from the manual
repository at `e307e467` rather than from `manual.ardour.org`, which refuses
this egress proxy. Those two are first hand and exact. Cubase and Logic came
from Steinberg's and Apple's own hosts but from older versions of each manual
than ships today, and Pro Tools from Avid's own host but from the cut down
"Pro Tools | First" help: those three are marked below where they are used.
**Reaper and Studio One could not be read at all**, `www.reaper.fm` and
`dlz.reaper.fm` being refused by the proxy with a 403 and no PreSonus hosted
document being reachable, so neither appears in the reasoning. Nothing here is
from memory.

- **It is an enable, not a mute, in three of the four, and the audio semantic
  is a gain of zero rather than a route removal.** Ardour has no "send mute"
  anywhere: the control is the ordinary processor LED, `Processor::enable`
  (`processor.h:115-119`), and what it reaches is
  `Delivery::target_gain` (`delivery.cc:672-679`), whose first line is
  `if (!_pending_active) { return GAIN_COEFF_ZERO; }`. The manual says it in
  words (`include/aux-sends.html:107-113`): "When disabled, only silence will
  be delivered to the aux bus by this track." Cubase's vocabulary is activate
  and bypass, Logic's is bypass, and Pro Tools is the one reference that says
  mute ("Send level, send mute, and send pan ... are fully automatable",
  Pro Tools | First Help 12.0, reported from Avid's host at the First tier).
  **This studio says off, and it is a gain.**
- **It ships on.** Ardour activates a new send
  (`route.cc:949-951` under `add_processor`, with `activation_allowed`
  defaulting true and `_bypass_all_loaded_plugins` false), and the parameter
  descriptor for the enable itself carries `normal = 1.f`
  (`parameter_descriptor.cc:69-73`). Cubase is the other way and makes you
  activate a slot by hand, which its own users ask about. On is also the only
  reading that leaves every saved project sounding identical, which decides it
  here.
- **The enable is the outermost term and beats solo.** The zero return in
  `target_gain` is tested before any mute point, any solo and any isolate, so a
  disabled send is silent on a soloed strip. There is no per send solo safe
  anywhere in Ardour; the only per send exemption from a strip's cut is the
  pre fader against post fader mute point, which this studio already models as
  `SoloGraph::Settings::muteAffectsPreFaderSends`.
- **Ardour folds the enable and the mute into ONE gain and ramps that one
  value.** `internal_send.cc:226-227`, comment and all: `/* main gain control:
  * mute & bypass/enable */ const gain_t tgain = target_gain ();`. The send
  level is a separate `Amp` afterwards.
- **It is click free on an aux send, and the classes are shaped around that.**
  `Send::run` and `Delivery::run` both refuse `check_active()` with the same
  comment, "we need to continue running until the gain has gone to zero"
  (`send.cc:245-253`, `delivery.cc:325-332`), and `Send::deactivate` carries
  `DO NOT CALL Delivery::deactivate (); ... InternalSend still runs and uses
  _amp until fade out has converged` (`send.cc:139-149`). This studio already
  quotes the first of those in `routeSends`, which is why the ramp and the
  flush this feature needs are already written.
- **The `XXX` the 12-24 entry went looking for is real, and it is about the
  controllable rather than the LED.** `route.cc:6423-6432`:
  `/* although Ardour sends have enable/disable as part of the Processor API,
  it is not exposed as a controllable. XXX: we should fix this (make it
  click-free, automatable enable-control) */`. The one send enable Ardour does
  expose as a control, `SurroundSend`, is indeed the one that clicks: its
  `target_gain` has no zero term and its `run` uses `check_active`
  (`surround_send.cc:89-102`), which is a hard cut on the next block.
- **Saved per send, and Ardour saves the asked for state rather than the faded
  one.** `Processor::state` writes `active` from `_pending_active`
  (`processor.cc:133-139`, `processor.h:76`), and the restore refuses a node
  with no such property rather than guessing (`processor.cc:242-258`).

### The one thing the references do not settle for this engine, and the decision

**Whether switching a send off should change the delay compensation.** It does
in Ardour: `Send::signal_latency` returns 0 when the send is not active
(`send.cc:151-161`), an inactive processor is left out of the route's latency
sum (`route.cc:4849-4852`, with Ardour's own `// XXX` sitting on that very
line), and `ActiveChanged` is wired straight to
`Session::queue_latency_recompute` (`route.cc:3612`).

What it does **not** do is move the destination, and the reason is structural
rather than lucky: a bus hands each feeding send its own alignment,
`_signal_latency + _output_latency`, through
`InternalReturn::set_playback_offset` (`internal_return.cc:72-80`), so the
figure does not depend on how many sends feed the bus or on whether they are
enabled. What moves in Ardour is the **sending** route's dry path, by the
`_thru_delay` the send was holding, and it moves abruptly: `Send::run` returns
early at `send.cc:249-253` before the only `_thru_delay->run` call at
`send.cc:278`, so the dry signal jumps in time once the fade has converged.
That last point is read off the control flow and is not measured and not
documented by Ardour, and it is recorded here as such.

**This studio does the opposite, deliberately: a send that is switched off is
still in the graph, at the delay it had.** Three reasons, and the first is the
one that decides it.

- The switch is a gain. Making it a topology change as well buys nothing audible
  and costs a realignment of the sending insert's dry path every time somebody
  clicks the button, which is the thing CLAUDE.md says is maddening to diagnose
  from a bug report. Ardour pays that cost and marks the line `// XXX`.
- `LatencyGraph.h` is held by pull request #72, so the right answer and the
  only answer available tonight are the same answer, which is worth saying
  plainly rather than presenting a constraint as a conviction.
- It is therefore a property to assert rather than a convention to trust: the
  engine must not call `updateLatency` from the switch, and must not let the
  switch reach `sendTo`, which is the only thing the graph reads.

### Where the gain goes, which is the whole of the implementation risk

`routeSends` already reduces a send to **one** ramped gain,
`SendTap::levelTarget (tap, level, preFaderCut)`, which folds the strip's cut
into the pre fader branch and deliberately not into the post fader one. So the
switch folds into that same single figure, exactly as `Delivery::target_gain`
does, and there is no second ramp to multiply by. That matters here for a
reason this repository has already met once, in `SendTap::fadeSample`: two
gains moving at once are not monotone, and the product of two independent
ramps is not either trajectory.

Folding it in also means the switch inherits, for nothing, every piece of
declick machinery the send path already has: the ramp, the `quiet` test that
keeps a send being mixed until its gain has actually reached zero, and the
flush that pushes the tail of the fade out through the alignment line. The new
header is therefore small on purpose. Its job is the composition and the
precedence, not a second fade.

The composition lives in one function called from both places that latch or
read a send's target, `routeSends` and `latchGainRamps`. The second of those is
the export path, and a switch honoured in one and not the other is exactly the
playback against export divergence CLAUDE.md puts first: a bounce would start
with a switched off send at full level and ramp it down across the front of
the file.

### What the audit found, which was the thing none of the reasoning above had asked

**The switch was invisible to the solo closure, and that was audible.** The
header said the switch "sits outside" solo, and in the gain direction that is
true and the test proves it. Solo reads a send in the OTHER direction, to work
out what has to stay audible, and nothing in the first version told it about the
switch.

`SoloGraph::sendCarriesAudio` counts a send as a route while its amount is above
nothing, and its own comment gives the reason in these words: "the amount at
nothing is how somebody switches it off". That sentence was true when it was
written and this feature made it half true. Measured by the auditor on the real
`SoloGraph::compute`, and reproduced in the test since: a vocal on insert 3
sending to a reverb on insert 9, switched off at the new button, then insert 9
soloed, left insert 3 at a gain of **1.0** and `soloedByOthers`, so soloing the
reverb played the full level dry vocal and the vocal's own strip lit its solo
indicator to explain why. Dragging the amount to nothing instead gave **0.0**
and silence. Two ways to switch a send off, behaving oppositely under solo, with
nothing anywhere saying so.

The fix is `SendEnable::deliveredLevel`, in one function rather than by
teaching every asker about the switch: `updateSolo` gathers the amount a send is
**delivering** at rather than the amount on its knob, so the two ways are
indistinguishable to anything that asks, and the next thing to ask gets the
right answer out of the field it was already reading. `setSendEnabled`
recomputes the closure, `updateSolo` alone and not `updateLatency`, because
nothing here changes a path and a delay recompute would flush all 136 slot dry
legs on a button press.

Worth keeping for the shape of it. The fault was **behind a sentence**. The
heading claimed the switch sat outside solo, the narrow version of that claim
twelve lines further down was exactly true, and the general version was what
stopped anybody asking the other direction. The test written from the header
inherited the blind spot: it swept 9.4 million configurations composing
`SoloGraph` with the switch, and every one of them asked what the cut does to
the switch rather than what the switch does to the cut.

**Two more faults in the same area, both pre-existing and both fixed here.**

- `SoloGraph.h` claimed `AudioEngine::setSend` "recomputes on every move of
  either the destination or the amount". Wrong in both halves: only the
  destination recomputed, and dragging an amount through zero left the closure
  stale until something else moved. `setSend` now recomputes on a crossing of
  `sendCarriesAudio`'s own answer, asked through that function rather than by
  comparing against zero, so there is one definition of what counts as a route.
- The engine's skip condition was a line in `routeSends` and the test asserted a
  hand written replica of it, which would have gone on passing after the line
  moved. It is `SendEnable::finished` now, which both call, the way
  `SendTap::preFaderCopyWantedWhileRouting` and `SendPan::prePanCopyWanted`
  already were for the copies next door.

**And three overclaims in the prose, each corrected rather than quietly
removed.** The switch's tooltip stated a flat five milliseconds for what is a
slew rate, so it is true at unity and nowhere else: 15.8 ms from the top of a
send's travel, 1.3 ms at an ordinary -12 dB. The unreadable attribute's
justification borrowed `safeSoloMuteGain`'s argument that silence is the safe
reading, which does not transfer, because this change says twice that a send
delivering nothing is the one state of a mixer that looks entirely correct; the
argument that does hold is that the state is visible on the button and one click
undoes it. And `SendEnable::finished` claimed all three of its terms were
equally load bearing, where in fact the settled term is redundant behind any
alignment line at all and is load bearing only on a destination with no
compensation, which the test measured and the header now says.

### What the audit checked and found sound

Recorded so the next reader does not redo it: click freedom on every path out of
`routeSends`, playback against export through all three shared sites, the
storage inversion in all seven places, the four places new state needs, the
format version, the audio thread rules, the UI consistency, the layout claim,
and every one of the seventeen Ardour citations, which were checked file and
line against a clone at `060b6c53` and were all exact. The one citation that
could not be checked is the manual quote: `Ardour/ardour-manual` is not
reachable from this session's GitHub access, which is worth adding if a later
night wants to verify it.

### Shipped, and what the next release has to pick up

Merged as `08e0f06` on `tests`, `ubuntu-latest` and `windows-latest` green with
`macos-latest` still queued, and **the merge commit's own push run, 51776535458,
then finished completed/success on all four jobs including `macos-latest` on a
real runner with all fifteen steps**. So `main` is proved on all three platforms
for this change, which is the strongest form this answer comes in and is not
what the last two nights could say.

One thing worth carrying forward about the pull request run, 51773967092 on
`b852ab8`, because its conclusion reads `failure` and it is not one.
`macos-latest` there was **cancelled with an empty `runner_name` and zero
steps**, which is the allocation timeout signature this span keeps meeting and
which the 12-24 entry describes, and a run with one cancelled job reports
`failure` overall. `tests`, `ubuntu-latest` and `windows-latest` were all
success on that exact tree. A session reading the run conclusion alone would
conclude this change broke macOS and it compiled there twenty minutes later
without a line changing: **read the jobs, not the run**.

**No release was cut tonight and the reason is the standing question above it.**
`RELEASE_NOTES.md` is 165 175 characters against GitHub's 125 000 cap, so four
releases running have published a body silently cut off mid sentence seven
versions back. Cutting a fifth before that is addressed adds nothing and the
change is one feature, where the last four releases carried three to five. The
note is written and sitting under a new `Since v0.15.0` heading ready for
whenever the release is cut.

**Two things for whoever cuts it.** The summary paragraph at the top of
`RELEASE_NOTES.md` is the release body's opening and still leads on the send
pan and the slot mix, so it needs the switch adding, the way 12-24 had to add
the slot mix and the send pan before dispatching. And the format version is 20
now, so the "will not open in an older build" sentence in that paragraph covers
five settings rather than four.

### Verification

- `./Tests/run.sh`: all 73 test programs pass with the sanitizers on.
- Mutation testing of `Source/SendEnable.h`, compiled with exactly `run.sh`'s
  flags: **37 of 38 caught**. The survivor is the level's range guard moved
  ahead of the switch test, which is a proven no-op: the guard duplicates
  `SendTap::levelTarget`'s own first guard and both branches return the same
  literal zero, so all four cases return the identical double. It is a second
  copy of the ceiling bound and a maintenance hazard, not a behavioural one.
- Separately, six mutations of `GainRamp.h` to calibrate the fade checks, five
  caught. The survivor is an epsilon of 1e-6 in `settled`, which no sample rate
  a device can run at could land inside, since the level step is 4.5e-3 at
  44.1 kHz down to 1.0e-3 at 192 kHz.

### What is still not tested, said plainly

Nothing in `Tests/` compiles JUCE, so the five engine and project file call
sites have **no compiled check behind them**: the storage inversion at each of
them, `latchGainRamps` sharing the composition with `routeSends`, `updateSolo`
gathering the delivered level, and the attribute round tripping in the sense the
strip shows. The arithmetic and both predicates are pinned; the wiring is
reviewed and not tested. That is the honest position and it is worth a standing
note: an `AudioEngineTest` of any kind would be the single largest addition to
this repository's coverage, and every mixer feature since the fader law has
shipped with this same gap.


---

## 2026-12-24: a panner on each send, and the link that every reference spells differently

### Status: being built

### What was looked at

| Candidate | Verdict |
|---|---|
| **A panner on each aux send** | **Chosen.** `SendTap.h` already names it as a separate feature and names its established default, every file it needs is free of the nine open hardening pull requests, and it is the one thing standing between this mixer and a reverb that is not nailed to wherever the guitar is panned. |
| A send mute | **Rejected tonight on scope, and it is the next send job.** Three of the four references ship it (Avid: a send window carries "send level, pan, automation, and mute controls"; Reaper's send right click menu has Mute send; Cubase has a per send on/off plus Bypass Sends), and Ardour's own source calls its absence a defect in a comment on `Route::send_enable_controllable`, including that its send enable is not click free. It is separable from the panner: it touches no pan arithmetic, and it needs the level ramp this studio already has. |
| More than two sends per insert | **Rejected on the file hold, and it is the clearest "weaker than the norm" left in the mixer.** Reaper and Studio One have as many as you like, Cubase eight, Pro Tools ten, and this studio has two. `kNumSends` is declared in `Project.h:25`, which #77 and #79 hold. |
| A compressor | **Rejected on the lane rule for the fifth night.** `Fx/Svf.h` and `Fx/BellMatch.h` are held by #55 and #66 and `Fx/Plugin.h` still does not exist, so the directory is mid construction by hand exactly as the lane says. |
| A tempo map, timeline markers, automating a send or a mute, copying an effect | **Rejected on the file hold, unchanged from 12-23 and 12-20.** All four need `Project.h`, `PlaylistComponent.cpp` or `MainComponent.cpp`, and the nine hardening pull requests have held all three since 2026-11-13. |
| Host level plugin presets as `.vstpreset` | **Rejected on a risk the 12-23 entry did not name.** JUCE's VST3 instance does not hand back a VST3 component state: `getStateInformation` returns JUCE's own wrapper format, so writing a file with a `.vstpreset` extension out of it would produce something no other host can read while looking like the published format. A format that is almost right is this project's named failure mode. |
| A per send pan, checked in the code first | **Confirmed absent before being believed**, which is CLAUDE.md's rule: `AudioEngine::ChannelCtl` carries `sendTo`, `sendLevel` and `sendTap` per send and nothing else. |

### What is being built

A pan control on each of the two sends of each of the sixteen inserts, with a
link to the strip's own pan that ships on, so that nothing any saved project
does moves until somebody unlinks a send.

### Where the behaviour came from

Ardour was read from source, at `master` `1d4d45a0`, which is the only one of
the references this sandbox could read first hand. Every documentation host
for Avid, Steinberg, Reaper and Apple refuses this egress proxy, so those were
read through a fetch tool that reports a manual's wording rather than
transcribing it. **That is recorded here as a limit on those four citations:
the wordings below are reported rather than verified character by character,
and anything quoted from them should be re-read by somebody who can open the
page.** Ardour's are from the file and line given and are exact.

- **Ardour ships the link on.** `libs/ardour/ardour/rc_configuration_vars.inc.h:152`:
  `CONFIG_VARIABLE (bool, link_send_and_route_panner, "link-send-and-route-panner", true)`.
  The preference's own label, `gtk2_ardour/rc_option_editor.cc:4813`, is "Link
  panners of Aux and External Sends with main panner by default", and the
  "by default" is load bearing: the global is read once, in the `PannerShell`
  constructor, and the state is per send and saved per send thereafter
  (`panner_shell.cc:68-88`, `get_state` writes `linked-to-route`).
- **What Ardour links is the control object, not the panner and not the
  output.** A send role `PannerShell` holds two `Pannable`s and returns one of
  them: `_panlinked ? _pannable_route : _pannable_internal`
  (`panner_shell.h:71`). The route's own `Pannable` is handed in at
  construction (`route.cc:3655` for an aux send), so a linked send computes its
  own gains from the same `pan_azimuth_control` the strip's main outs panner
  reads. There is one position and two panners, not one panner.
- **Ardour's link is therefore bidirectional, and it is alone in that.** The
  send's widget stays live and is only recoloured: `stereo_panner.cc:298` and
  `mono_panner.cc:151` consult `is_linked_to_route()` to pick a fill colour and
  nothing else. Avid's is a one way follow that disables the send's own
  controls: Pro Tools First Help 12.0 on the FMP button says it "determines
  whether or not panning for the send follows the panning settings of the
  track", and that when it is enabled "the Panning controls in the Send window
  become unavailable". Logic's is a one way follow too, and it ships a separate
  "Copy Pan to Send" command for when a snapshot rather than a link is wanted.
  Cubase's wording is "the send panners follow the channel's pan".
- **Granularity differs three ways.** Per send in Ardour, Pro Tools and Logic;
  per channel in Cubase, whose Link Panners covers every send on the channel at
  once and whose preference is "Activate 'Link Panners' for New Tracks".
- **Reaper has no link at all.** A send carries volume and pan faders
  (User Guide section 2.24), the send modes are Post-Fader (Post Pan),
  Pre-Fader (Post FX) and Pre FX with Post-Fader the default (section 2.24,
  5.12), and nothing in the routing or grouping chapters relates a send's pan
  to the track's. So an unconditionally independent send pan is a shipped
  behaviour in a major studio rather than an omission, which is worth knowing
  before treating the link as mandatory.
- **A stereo send is a balance control, not a constant power panner, in every
  reference that can be read on it.** Ardour selects a panner by the path's own
  channel counts and takes the highest priority exact match
  (`panner_manager.cc:169-203`): for 2 in and 2 out that is "Stereo Balance" at
  priority 25, ahead of "Equal Power Stereo" at 20
  (`panner_balance.cc:59-66`, `panner_2in2out.cc:61-68`), and the pre 6.0
  compatibility branch that used to force the equal power one does not fire on
  a current session. Its arithmetic, `panner_balance.cc:121-140`, is linear
  attenuation of the opposite leg with no boost and no centre compensation, and
  each input leg reaches only its own output. Cubase documents its Stereo
  Balance Panner as "activated by default", and Reaper's default pan mode is
  "Stereo balance/mono pan". Constant power is the mono to stereo case only.
- **A panner has no latency and must not reach the compensation graph.** Nothing
  in `libs/panners` or `panner_shell.cc` mentions latency at all, and
  `Send::signal_latency` depends only on the send's own delay line figures.
  Confirmed negatively from the source, which is the strongest form this answer
  comes in. One subtlety worth copying if a send pan is ever automated:
  `InternalSend::run` reads the panner's automation at `start_sample + latency`,
  where the latency is the send's thru delay, so the gains are instantaneous
  and the position they are computed from is not.

### The one thing no reference settles, because this engine is not shaped like any of them

In Ardour, Pro Tools, Cubase and Reaper the strip's own pan lives at the end of
the strip and a send is tapped **before** it, so a send's panner is the only
panner in its path. In Ardour that is structural: the route's pan is inside the
`_main_outs` `Delivery`, which `route.cc:876` keeps at the end of the processor
list.

This engine is the other way round. `processInsert` applies solo, the fader and
the pan as one pair of gains per sample and `routeSends` copies out of the
result, which is why `SendTap.h` can say the post fader send here is Reaper's
"Post-Fader (Post Pan)" in its exact sense. So a panner applied on top of that
copy would apply a law **twice**, and for a balance control that is
`(1 + 2p_strip)` times `(1 + 2p_send)` per leg, which is not what any of the
four products does.

**The decision, and it is this project's rather than the literature's:**

**Corrected after the audit, which found this entry describing a design that was
considered and not the one built.** The two bullets here first read "linked means
the send carries the strip's panned output" and "unlinked means the send is taken
before the pan", which would have been two code paths and a source buffer that
changed under a link toggle, and a link toggle is a thing somebody does while
listening. What was built is uniform, and the third bullet is why.

- **The pan is a stage of the send's own, always.** Every send is taken before
  the pan: out of the pre fader copy at the pre fader tap and out of a new post
  fader, pre pan copy at the post fader tap, with the stage applying a pair of
  gains to it.
- **Following the strip means the stage reproduces what that tap carried before
  it existed**, which is the strip's own pair at the post fader tap and exactly
  unity at the pre fader one. That is why no saved project moves. Not "centre",
  which is unity only under some of the laws: see `SendPan.h`.
- **Which is why it is uniform rather than two paths.** Switching the source
  buffer on a link toggle would be a step in the middle of whatever is playing
  that no ramp can cover, and the one thing a new control in this studio must
  not do is click when it is used. One buffer and one ramped pair makes a link
  toggle a pan move like any other.
- **Its own position means the send's position**, under the same law and the
  same mode the strip's pan control is set to. Only the position is independent,
  which is Logic's "pan type and position" link read the one way that does not
  invent a second mode setting: the send is a copy of the same source material,
  so what that source is, a mono signal to place or a stereo recording to
  balance, cannot differ between them.
- **The direction is one way, following Pro Tools, Logic and Cubase rather than
  Ardour.** A send's knob that silently moves the strip's pan is a surprise, and
  three of the four references disable or merely follow rather than share.

**What it costs, stated rather than left to be found.** A send's own samples are
no longer bit identical to the release before this: the pan is now associated as
`(source * level) * pan` where it was `source * (level * pan)`, which differs in
the last bit on about a third of samples, plus a rounding of the level that
depends on which of the two gain branches a block took. About one part in ten
million, below every meter in the studio and below the dither on any export, and
it is the price of the pan being a stage rather than something a buffer carries.
The strip's own output is unchanged bit for bit, and the audit established that
by reading the multiply rather than by trusting this sentence.

The property that whole design rests on, and that the test asserts: **an
unlinked send whose position equals the strip's must come out bit identical to
a linked one.** That is what proves the law is applied once rather than twice,
and it is the check a double application cannot pass.

### Deliberately not taken

- **Ardour's reset to centre on the first unlink.** `PannerShell::set_linked_to_route`
  copies no position in either direction: it flips the flag and rebuilds the
  panner over the other `Pannable`, and because a fresh internal one has no
  state every panner constructor resets it to centre
  (`panner_balance.cc:78`). So Ardour's first unlink jumps to centre and its
  second returns to wherever the send was left. That is a side effect of
  `_has_state` rather than a designed behaviour, and this studio keeps the
  send's own position across every link and unlink, saved even while linked, so
  that unlinking cannot throw away a position the file was holding.
- **Ardour's equal power quadratic**, and the reason is a convention trap worth
  recording. `panner_2in2out.cc` computes `g(p) = p (s p + 1 - s)` with
  `s = 2 - 4 * 10^(-3/20)`, which puts each leg at exactly -3.000 dB at centre
  rather than at `1/sqrt(2)`, so its summed power is +0.0103 dB at centre and
  the law departs from constant power by up to 0.0897 dB at p = 0.8584. Reaper's
  manual says of its own -3 dB setting that it "corresponds exactly to equal
  power". Those two cannot both be true to better than a tenth of a decibel.
  This studio's `PanLaw.h` is reused unchanged and says which convention it
  holds; nothing here adopts a second one.
- **A width control on the send**, which Ardour's 2 in 2 out panner carries and
  its stereo balance panner does not. The strip has a width of its own and the
  send is taken after it.

### What the audit found, which was the transient behaviour and not the steady state

The auditor could not fault the steady state. It traced the strip's own output
and confirmed it is bit identical to `main`, confirmed a linked pre fader send is
exactly unity and skipped, and enumerated the two copy guards by hand over every
tap transition and both destination arms to establish that `routeSends` can never
read a copy `processInsert` declined. It also checked the JUCE assumptions
against the real 9.0.3 headers rather than against memory, which is what this
project asks: `getBoolAttribute` returns the caller's default only for an absent
attribute, `getDoubleAttribute` the same, `readDoubleValue` does return a quiet
NaN for text beginning `nan`, and `pan-own` is a legal identifier.

What it found was in the transients, and two of them were audible.

**One. The pan was applied on top of the tap crossfade, so a linked send changing
tap was no longer a convex combination of two steady states.** The identity the
first version rested on is true of the arithmetic and false of the premise:
multiplying a convex sum by one gain per channel is exact, and the gain it
multiplied the DEPARTING side by was the pan belonging to the tap being arrived
at. For a send following the strip the pan is part of each side's resolved state
and it differs between the two taps, unity at one and the strip's pair at the
other. Measured, with the strip in pan mode under a compensated law and the fader
down: 1.90, 2.59 and 3.01 dB above the louder of the two steady states at -3,
-4.5 and -6 dB compensated, bounded by the law's own reciprocal centre gain. In
balance mode, which is the default, there is no overshoot and the departing leg
instead collapses over the pan's millisecond and a half rather than the
crossfade's five, which is not the trajectory the crossfade exists to guarantee.
Fixed by holding the departing tap's pan and latching the arriving one, exactly
as the level beside it is held and latched, so each side is a resolved steady
state again.

**Two. The send's pan ramps were not latched on any of the four paths that latch
the level ramp and leave.** The header claimed a linked send follows the strip
sample for sample because "both ramps start from the same pair, chase the same
target and move by the same amount". The second and third clauses are true and
the first was the one nothing was keeping: the strip's pan ramps advance in
`processInsert` on every block and the send's advance only on a block that
reaches the pan stage. So a strip whose pan was moved while a send sat with no
destination held a pan from before the move, and pointing that send somewhere
faded it in on the wrong side and swung it across over the next millisecond and a
half, arriving through `sendAlign` up to 85 ms after the click that caused it.
Fixed with a `settlePan` called on every path out of that loop that feeds
nothing, which is the treatment the level ramp already had.

**Three. `isTransparent` had no test and no mutation entry**, and it is the guard
that decides whether the pan multiply happens at all. The auditor mutated it two
ways, inverted and given a tolerance, compiled with the sanitizers as
`Tests/run.sh` has them, and both SURVIVED the whole suite. Neither is a no-op in
the engine: inverted, a linked post fader send on an off centre strip reports
itself transparent with its ramps settled, the stage is skipped, and the send
carries no pan at all, which is precisely the regression this feature undoes. The
test now asserts the exactness from both sides and three mutations are in the
script.

**Four, and it is the one worth the most as a habit.** The paragraph above
`isTransparent` justified the skip by saying it was "the common case by a long
way: every send in every project saved before this existed follows the strip, and
at the pre fader tap following the strip is exactly unity". The first clause is
true, and the second cites the tap that is NOT the default, so the sentence
reasoned correctly about the pre fader tap and concluded about every send. The
skip is in fact every send whose strip is centred, plus every pre fader one. That
is the same shape as the sentence this file already keeps from the spectrum
research, which reasoned correctly about a bin and concluded about a band.

**Five. This entry described the design that was rejected on the way**, which is
corrected above with the correction left visible.

**Six. The post fader, pre pan copy was taken by every insert on every block of
every project**, sends wired or not, because the post fader tap is the default and
the predicate asked nothing else. About 1.4 million float copies a second at
48 kHz, paid by somebody who has never touched a send. Narrowed on the
destination, which the pre fader copy deliberately is not, with the asymmetry and
its reason written at both.

**Seven. `SendTap.h` was left substantially stale by this change**, including
`carriesPan`, which the audit was asked to suspect and which deserved it. That
header said the engine "applies the fader, the pan and the cut in one multiply"
and that there is therefore "no tap here that carries the fader without the pan",
and predicted that "the day a per send panner arrives it is `carriesPan` that
stops being the same question as `carriesFader`". The day arrived on this branch
and nothing in the header moved. It now says which of its two functions is a
claim about a buffer and which is a claim about what a send ends up carrying.

**Eight. `GainRamp::nextSplit` carried a reason that is not true**, that the level
has to be advanced before the pan because "a ramp advanced in a different order
would give a different sample". The auditor moved the pan advances ahead of the
level and watched every test pass: four independent ramps, each reading only its
own value, so the order is immaterial and the COUNT is the thing that matters. A
reader who believed that sentence would have gone looking for a sequencing hazard
that is not there.

**Nine. The linked send's pan slider was a readout of the strip's pan that nothing
updated when the strip's pan moved**, so moving a strip's pan left the slider
under it showing the old position while its own tooltip said it was showing the
strip's. Fixed at the strip's own handler.

Also found and fixed: `latchGainRamps` cleared the pre fader copy's ready flag and
not the pre pan one, defending one of two buffers in the same position for no
stated reason; `ctl.panMode` was read twice per insert per block, so a mode change
landing between the two reads would have mixed one block with the strip under one
mode and an unlinked send under the other, which is the two opinions about one
atomic that every latch in `processInsert` exists to refuse; `prepare`'s unity
latch of the pan ramps was described as preventing a send being "silent for ever"
when `latchGainRamps` relatches them at the end of the same function, so it is
silent for no blocks at all; and the claim that the two gain branches produce the
same copy bit for bit, which they do not.

### What could not be sourced, named as such

- The shipped default of Pro Tools' "Sends (Pans) Default to Follow Main Pan",
  and of Cubase's "Activate 'Link Panners' for New Tracks". Neither is stated on
  any page that could be reached. **Ardour's `true` is the only sourced
  default**, and it is also the only one that moves no saved project here.
- Whether Pro Tools' FMP re-applies the law or inherits an already panned
  output, which is the question this engine had to answer for itself above.
- Whether a Reaper send pan obeys the project pan law: section 2.5 does not say
  what the law applies to, and chapter 11 was past the fetch limit.
- Logic's documented default, and whether its link is live or a copy. The
  existence of "Copy Pan to Send" implies live, which is an inference and is
  recorded as one.
- The Ardour manual's own account of any of this: that page returned a
  provenance refusal. Everything above is from the source.

## 2026-12-23: a mix control on every effect slot, and the dry leg nobody documents

### What was looked at

| Candidate | Verdict |
|---|---|
| **A wet/dry mix on every insert effect slot** | **Chosen.** Missing here, present in REAPER and FL Studio on every hosted plugin, and the one way to get parallel compression or a blended saturator out of a third party plugin that has no mix control of its own. Free on files: `AudioEngine.{h,cpp}`, `MixerComponent.h`, `ProjectIO.cpp` and a new header, and not one of those is held by an open pull request. |
| A compressor | **Rejected on the lane rule for the fourth night, and still the biggest single gap in the studio.** `Fx/Svf.h` and `Fx/BellMatch.h` are held by #55 and #66, and `Fx/Unit.h` says the wrapper it describes, `Fx/Plugin.h`, does not exist yet, so the directory is mid-construction by hand exactly as the lane says. Tonight's choice is the next best thing for the same need: a slot mix is what makes somebody else's compressor usable in parallel. |
| Automating a send level, a mute or the new width | **Rejected on the file hold, and worth keeping listed as the next automation job.** Volume, pan and effect parameters are automatable and nothing else is, which is weak against every reference: a reverb throw is the classic automation move. `AutomationCurve.h` is free, but a new `AutoTargetKind` has to be named in `Project.h`'s target description and in `PlaylistComponent.cpp`'s target menu, and #77 and #79 hold the first, #77 the second. Both switches are exhaustive, so it cannot even be done half way. |
| A per send panner | **Rejected for tonight, not on merit.** `SendTap.h` already names it and names its established default (Ardour ships `link-send-and-route-panner` true), and every file it needs is free. It loses to the slot mix on how often it is reached: two sends, both post fader and so already carrying the strip's pan. |
| A tempo map | **Rejected on the file hold, and it is the largest structural gap left after the effects suite.** The project has one tempo (`defaultBpm`), and `MidiFileIO` already has a `hasTempoChanges` flag whose only use is to warn that an imported file's tempo changes were dropped, which is the studio admitting the gap in its own words. Needs new state in `Project.h`, a lane in `PlaylistComponent.cpp` and a ruler in `MainComponent.cpp`: all three held. |
| Copying an effect rather than moving it | **Rejected again, and the 12-12 reason still holds exactly.** Creating a second instance from a plugin description happens only in `MainComponent.cpp`, at the three `createPluginInstance` call sites, and that file is held by #77. |
| Host level plugin presets, saved as `.vstpreset` | **Listed rather than rejected, and free on files.** `PluginWindow.h` and `PluginManager.{h,cpp}` are clear and there is no host level preset mechanism at all, so a setting dialled into a hosted plugin cannot leave the project it is in. The format is published by Steinberg, which is the kind of specification this project likes. It loses tonight because most plugins carry their own preset browser, so the gap is narrower than it looks. |
| Relative sample paths, "collect and save", browser auditioning, a correlation meter, per step velocity, a count in, stem export | **Not gaps.** Every one of them was checked in the code before being believed, and every one is already there. Recorded because `CLAUDE.md`'s rule keeps earning its place: check the code before trusting an absence, not just before trusting a deferral. |

### What is being built

A Mix control on each of the eight effect slots of each of the sixteen
inserts. 100 per cent is the whole of the processed signal, which is what every
slot does today, so no saved project moves and nothing changes until the
control is touched.

The research is in full below. The two decisions that carry it:

**The blend is linear**, `wet * m + dry * (1 - m)`, and the argument is
arithmetic rather than taste. Blending `a*x + b*y` gives a mean square of
`a^2<x^2> + b^2<y^2> + 2ab<xy>`, and the cross term decides which law is right.
On an insert slot the wet signal is a processed copy of the dry one, so for the
plugins anybody reaches for a mix knob for, a compressor, a saturator, an EQ,
the two are strongly correlated and that term sits near its maximum: linear is
then exactly unity at every position, and an equal power law would lift the
middle of the travel by 3.0103 dB. For a fully decorrelated wet, a reverb or a
pitch shifter, the two swap: equal power is flat and linear dips by the same
3.0103 dB. Both failures are real and they do not present alike. A +3 dB lift
on an EQ reads as "the mix knob sounds better", which is the present, plausible
and wrong failure this project keeps meeting; a reverb that got quieter is a
reverb that got quieter, and the user turns it up. Linear is also what every
readable implementation does and what Ableton's own default is.

**The dry leg is delayed by the plugin's reported latency, inside the slot.**
This is the part that cannot announce itself. Summing `x[n]` with `x[n-N]` at
equal gain nulls completely at `(2k+1) * fs / (2N)`, so a plugin reporting 64
samples at 48 kHz puts the first null at 375 Hz and a notch every 750 Hz above
it, and a linear phase EQ reporting 4096 samples puts two thousand notches
below 20 kHz. The symptom is "the mix knob sounds thin on this plugin and fine
on that one", which is unattributable from the outside. It is also the only
option this engine can represent: `LatencyGraph::Insert::fxLatency` is one
integer, "the sum of its unbypassed effects", and an uncompensated slot has two
arrival times on one output, which that graph has no way to say. Compensating
inside the slot leaves `fxLatency` exactly as it is, needs no change to
`LatencyGraph.h`, which is held anyway, and means the bounce gets it for free
because `renderOffline` calls the same function.

### The research, and what it found

**Who has one.** REAPER has it on every hosted plugin: the User Guide 7.26's
section is headed "FX Wet/Dry mix and FX bypass" (p. 113) and says "The default
is 100% wet", and the REAPER Effects Guide (p. 6) adds "at 0%, only the dry
signal is heard: this creates the same sound as setting the plug-in to bypass"
and "At 50%, the wet and dry signals are mixed together in equal proportions".
It is one control, not two. Image-Line document an "Effect mix level" per mixer
effect slot, with the note "Normally leave this at 100% and control the Wet/Dry
mix from within the plugin". Bitwig and Ableton have a Mix or Dry/Wet on their
own devices but do not give one to hosted plugins, and Bitwig's manual states
no default and no range. Cubase, Logic, Pro Tools and Studio One have none: the
first three list every control the host puts around a plugin and a mix is not
among them, and PreSonus document the Splitter inside an FX Chain as the route
to parallel processing instead. Ardour and Mixbus have none either, and that
one is provable rather than inferred: "wet" does not appear anywhere in
`libs/ardour` or `gtk2_ardour`.

**The law.** Ableton is the only manufacturer who documents one at all, and
only for Delay and Echo, as a context menu option: "Dry/Wet - Equal-Loudness
switches between linear and equal-loudness behavior for the output". Because it
is opt in, linear is Live's default. Cycling '74's reference for the same DSP
names the two modes `0 = 'Linear'` and `1 = 'Equal-loudness'`. Of the readable
implementations, Carla is linear
(`CarlaPluginVST3.cpp:3261`, `out * dryWet + in * (1 - dryWet)`), LMMS is linear
(`Effect.h:101-109`, `VstEffect.cpp:94-100`), Tracktion Engine uses two
independent gains defaulting to wet 1.0 and dry 0.0, and JUCE's
`dsp::DryWetMixer` enumerates seven rules and defaults to `linear`
(`juce_DryWetMixer.h:131`), with a 50 ms smoothing ramp
(`juce_DryWetMixer.h:134`).

**The dry leg.** No manufacturer documents whether it is delay compensated.
That is stated plainly rather than papered over: the REAPER User Guide's PDC
section (6.15, pp. 116-117), Ableton's Delay Compensation FAQ, Bitwig's device
chapters, the Studio One manual and FL Studio's mixer pages all describe PDC as
aligning tracks with each other and say nothing about the dry side of a mix
control. The only REAPER evidence either way is a feature request thread whose
title ends "(DONE)" and a v5.16 changelog line, "JSFX: fix PDC glitches on
playback start/latency changes/wet-dry change", which only makes sense if the
mix is wired into the PDC machinery. The thread body could not be read: the
Cockos forum is behind a browser check.

What is established is what the readable implementations do, and they divide
cleanly:

- JUCE's `dsp::DryWetMixer` exists for this case and says so: "where the wet
  signal may have additional latency". It carries `setWetLatency` and delays the
  dry through a delay line (`juce_DryWetMixer.cpp:74-77`).
- Tracktion Engine inserts a `LatencyNode` on the dry branch sized to the
  difference and reports the blend's own latency as the maximum of the two
  (`tracktion_RackReturnNode.cpp:44`, `55-75`).
- Ardour has no mix control but delays its un-processed thru path around a
  plugin by `plugin_latency()`, so the principle is settled practice there too
  (`plugin_insert.cc:899-914`, `1078-1086`), and it zeroes that latency and
  flushes the buffers when the insert is inactive.
- Carla does not compensate: its dry is `inBuffer[c][k+timeOffset]`, the current
  block, while the plugin's latency is tracked separately and never applied.
- LMMS does not compensate and has no PDC at all.

Two traps in JUCE's class, noted so they are not copied. A default constructed
`DryWetMixer` has a maximum wet latency of zero, so `setWetLatency` on it is
silently a no-op. And its dry delay line is a Thiran allpass, which is a
fractional delay: a plugin's reported latency is a whole number of samples, so
an integer tap is exact and the allpass only adds a settling transient every
time the figure changes. This one uses `LatencyDelay.h`, which is integer and
already tested.

**Marked as this project's own decisions, because nothing establishes them.**
That the dry leg is compensated at all. The law, beyond Ableton's default. That
a mix of zero does not stop the plugin being called, which is chosen so that a
reverb tail or a compressor's envelope does not jump when the mix comes back,
and so that the slot's latency never depends on its mix value. That the control
is smoothed, and over how long. What happens at a channel count mismatch. And
that the mix travels with the plugin when `FxMove` relocates a slot, which
follows from `CLAUDE.md`'s four things rule rather than from anybody else's
practice.

### What the audit found

Eleven findings, one of them a behaviour bug and two of them comments whose
reasoning was measurably false, one in the exculpatory direction. Every one is
fixed in the branch. The three worth keeping here:

**`setFx` cleared the bypass and not the blend.** `applyFxMove` carries the
blend with the plugin and says twice that it belongs to the effect and not to
the slot. `setFx` is the other place an effect leaves a slot and it did
neither: removing a saturator blended to a fifth and loading an equaliser into
the same slot ran the equaliser at a fifth from its first block, with the
control having read 100 per cent for as long as the slot was empty. The reset
in `ProjectIO` covered the same leak between projects and could not cover it
inside one session. The ramp was left behind too.

**The reason given for sizing the dry line to the plugin's own figure named the
wrong configuration.** It said a mixer whose inserts all report the same
latency leaves `graph.widest` at zero. The audit measured it: every
`insertDelay` is indeed zero there, and `widest` is 4096, because it is the
greater of `masterIn` and the slowest instrument and `masterIn` is the largest
`outLat` over the inserts. The configuration where `widest` really is zero with
a latent plugin loaded is a plugin on **insert 0**, since the forward pass
starts at insert 1 and `outLat[0]` is never written. The decision was right and
its stated reason was wrong, which is the dangerous combination: the next
person checks the claim, finds 4096, and reverts to `widest`, which breaks the
master bus compressor the control was written for.

**The claim that this change joined a cost already paid was not true.** The
header said every compensated path in the mixer is already cleared by a graph
recompute, so a slot blend joining them costs nothing new. In the master bus
case every align in the mixer sits at a delay of zero, where
`LatencyDelay::process` returns at once and flushing is inaudible, and the new
line does not. So a mastering limiter reporting 4096 samples in a master slot
at half blend drops the whole mix to half level for 85 ms when somebody clicks
a bypass on another strip, on an action that was silent before. The class of
problem is older than this change, which is the open question recorded above;
the sentence excusing this change was the part that was wrong.

Three things the audit cleared that are worth not re-checking. `LatencyDelay`
is safe with a block wider than the ring it was prepared for, measured rather
than reasoned, because the read position runs ahead of the write position in
ring order, so correctness needs only `size > delay`: the `maxBlockSamples`
term in `prepare` is headroom and not a requirement, and that holds for every
align in the mixer and not only this one. Undo is consistent: `Project::capture`
carries no mixer state at all, so the blend sitting outside it is the same
answer the width, the VCA and the bypass already have. And the locate path
deliberately not flushing the dry line is correct rather than an omission,
because a hosted plugin's own pipeline is not flushed either and flushing one
side of a blend would put a dip on the front of every locate. That now says so
in the code.

Also found and fixed: a blend on a missing plugin was written on save from a
control the loader never set, so a 30 per cent blend opened on a machine
without the plugin and saved again was gone. The bypass beside it has the same
fault and is left alone deliberately, as a change to shipped behaviour rather
than a gap in what is being added, and is recorded below.

### Mutation testing

Sixteen breakages of `SlotMix.h`, compiled with the sanitizers exactly as
`Tests/run.sh` has them, because a harness weaker than the real run reports
gaps that are not there. Twelve by the audit against the first version of the
test, four of which survived, and sixteen against the strengthened one, all
caught. The four that got through are each worth knowing, because each is a
gap of a different kind:

- **The ramp advanced once per channel instead of once per sample pair**, which
  is the exact fault `GainRamp.h` records as found by mutation testing the
  engine: the left channel takes the first half of every move and the right the
  second, which is a pan on every gain change. It survived because every check
  that moved the ramp ran one channel and every check that ran two held the
  ramp still. There is a two channel moving blend now.
- **The blend ignoring the ramp entirely.** It survived the check that the same
  move gives the same samples at 32 and at 2048, because a blend that jumps to
  its target gives identical output at both. The check now reads the first
  sample of a move through the blend, where barely moved and jumped are a full
  scale apart.
- **The blend taking a hundred times as long.** The duration check derived its
  sample count from the figure it was checking, so it passed for any value at
  any rate. It is pinned to 240 samples at 48 kHz now, written out so a change
  to the figure fails and is read.
- **The blend not clamping its own target.** The nonsense figure went in
  through a helper that clamps on the way in, so the clamp was never handed
  anything to clamp. It is asked of the blend directly now, which is a guard
  behind a guard and is tested because the way a guard behind a guard
  disappears is somebody establishing that nothing exercises it.

One more gap the strengthening found on its own: the ceiling on the dry line is
a figure only the engine uses, so a reduction of it to eight samples survived.
What is pinned now is the two things the constant promises rather than its
effect, at both ends: above any real lookahead, and far enough below the top of
an int that sizing a line cannot overflow.

## 2026-12-22: finishing the width, and four sentences in it that were not true

The night of 12-20 was cut off after the header, the engine, the file and the
knob had been committed and before any of it had been checked. This is the rest
of it: the test, the mutation run, the audit and the merge. The code needed no
change. **The comments around it needed four, and one of them was the exact
failure this project keeps meeting.**

### What the test found, which was three claims of exactness

`Tests/StereoWidthTest.cpp` asserts eleven properties the header claims rather
than its arithmetic. Three of the claims are not true as written, all in the
same direction, and the measurement that found them is worth more than the
corrections:

**The generator had to be fixed before it measured anything at all.** Scaling a
53 bit fraction by a span that is a power of two leaves the low mantissa bits
clear, and a width whose low bits are clear makes `1 + width` exact. Drawn from
`[-2, 2]` the plain scaling rounds `1 + w` in **0 per cent** of draws, so every
exactness claim in the header came back true and the first pass concluded they
all held. With a perturbation filling those bits it rounds in 37 per cent of
draws, and three of them fail. A measurement with its own floor under it,
again, and this time the floor was in the random numbers.

So, with the figures:

- The mono fold's invariance is **exact on the coefficients**, `same + cross`
  equal to 1.0 bit for bit for every `|w| <= 1` over three million draws, and
  **not bit exact over signals**: 37751 of 200000 pairs differ, worst four units
  in the last place, because `apply` rounds two products before summing them.
- A mono source is a no-op, but in double it is out by up to four units in the
  last place rather than bit for bit as the header said in bold. **It is bit
  exact at the float the engine stores**, 0 of 200000, because the last bit of a
  double sits twenty nine bits below the last bit of the float it came from. So
  the claim is true where it matters and the header now says where that is.
- `bound` is exactly 1 for every `|w| <= 1`, which is the half that says
  narrowing cannot overflow, and `|w|` to within two units in the last place
  beyond it rather than exactly.

None of that is reachable by ear. It is recorded because the header said
"exactly" and "not to within a tolerance" in bold, and a later reader taking
that literally writes a bit equality check, watches it fail, and goes looking
for a bug in the matrix.

### And one comment that claimed the opposite of what the code does

`maximum`'s own doc comment read: "Side only. The mid is gone and the two legs
are the difference signal with opposite polarity, which is what Logic's Spread
says it gives at 2."

**This matrix has a mid gain of exactly one at every width**, which is the
property two paragraphs of the same header are built around. So the mid cannot
be gone at any setting: at two the output is `M + 2S` and `M - 2S`, a mono
source passes through unchanged rather than being silenced, and the legs are
not each other's inverse. The sentence contradicted the header's own mono
source property, and only one of the two could hold.

A `dsp-researcher` run settled where it came from, and the answer is sharper
than a slip. **The quote is verbatim Apple and it is about a different input
mode of a different kind of control.** Logic's Direction Mixer documents Spread
twice, once per setting of its Input button: with LR input, which is what a
mixer strip width control is, Apple says only that 0 "produces a summed mono
signal" and that above one the stereo base is "extended out to an imaginary
point beyond the spatial limits of the speakers". With **MS input**, where the
two input channels already are the mid and the side and the plugin is a
decoder, it says "Values of 1 or higher increase the level of the side signal"
and "At a value of 2, you hear only the side signal". The sentence was taken
from the decoder case and reattached to the width case, where it describes a
different curve entirely: side gain one with a mid gain of `2 - w`.

The conflation with Logic's **Stereo Spread** plugin, which was the other
candidate, is ruled out: that one distributes frequency bands between the
channels, has no parameter named Spread and no 0 to 2 range.

### Three more, from the same run

- **Nobody publishes the mechanism.** "Live, Logic and Studio One scale the
  side signal on a mid side matrix, with no compensation" is published by none
  of them about any of them. PreSonus names the class and stops, Binaural Pan
  "employs mid/side processing to manipulate the perceived width of stereo
  signals", with no equation and no gains. Apple names middle and side only for
  the MS input mode. Ableton names mid/side only for Utility's **separate**
  Mid/Side control, whose own top end, "At 100S, only the side signal will be
  heard", is the same shape of endpoint as Logic's MS case and equally not a
  statement about Width. The clause "with no compensation" is worse than
  unsourced: the absence of a sentence about compensation is not a statement
  that there is none. Ardour is the only reference whose mechanism is known,
  and that is because Ardour alone ships the source.
- **One reference publishes the range, not three.** PreSonus: "Variable from 0
  (mono) to 200% (double stereo width)". Ableton publishes the endpoints with no
  limit on them, and Apple publishes no bounds for Spread at all, naming 0, 1
  and 2 only as reference values. The 12-20 entry already admitted the Ableton
  half sixty lines below where it asserted the whole, so it contradicted itself
  as well as the sources.
- **Live's "has no function" is about its Channel Mode**, set to Left or Right,
  which is the device told to copy one input channel to both outputs. It is not
  a statement about a mono source on a stereo channel, which is what this strip
  disables the control for. Right quote, wrong trigger.

### What the corrections did not change

**The code.** Side doubled with the mid untouched is not contradicted by any
manufacturer's published wording, and it is positively corroborated at its top
endpoint by the one phrase that bears on it: PreSonus' "double stereo width",
four words which the 12-20 entry quoted with that half cut off. The curve the
false sentence described, side only at the top, is supported by nobody **as a
width control**. So the research error flattered a reading of the range that
the code never implemented, and the code was right throughout.

The honest statement, which is now the header's: every manufacturer researched
publishes mono at the bottom, unchanged in the middle and wider than unity at
the top, none of the three publishes the law in between, and the matrix here is
this project's own choice made for `ControlRoom.h`'s reason.

**The test now carries the discriminator.** `StereoWidthTest` asserts that the
mid gain at `maximum` is exactly one and the side gain exactly two, which is
the measurement that tells the implemented curve from the "side only" one, and
pins that general material is not antisymmetric there. That is the test that
stops the sentence coming back.

### What the audit found, which was ten things and two of them were live

The `auditor` agent was given the whole diff and told that none of it had been
reviewed, since the night that wrote it was cut off before verifying any of it.
It found the arithmetic sound, the audio thread clean, the export path genuinely
shared and the strip layout arithmetic correct to the pixel, and then ten
faults. Two of them were reachable by a user:

**The mono disable was cosmetic, and it produced a dead knob that was doing
something.** The strip greyed the width control out whenever the pan was set to
a mono panner, on the argument that a mono source has no difference signal for
the control to scale, and the engine's width block never looked at the pan mode
at all. The argument is true of a mono SOURCE and false of this STRIP: **there
are no mono channels here**, every insert buffer is stereo, the pan mode is a
declaration by the user about what feeds the strip, and nothing folds a pan mode
insert's buffer to mono. A stereo chorus on a mono guitar DI, which is the
ordinary way a DI becomes stereo, puts a real difference signal on an insert the
control had been switched off on, and a width left at 0 % went on folding it
with nobody able to reach the knob. Fixed by deleting the disable: the control
is live on every strip. The references that disable it (Ardour's mono to stereo
panner has no width parameter, Studio One prints "MONO CHANNEL", Cubase offers
its panner only on stereo in and out) are all about a channel that is mono the
whole way through, which this studio does not have, so that rule is not being
departed from so much as never reached.

**A non numeric width attribute read back as mono, not as a NaN.** Three
comments, in `StereoWidth.h`, `AudioEngine.cpp` and `ProjectIO.cpp`, asserted
that an attribute that is not a number "reads back as zero or as a NaN
depending on which way it is not a number", and `resolve`'s NaN test was built
as the defence. The auditor read the real JUCE 9.0.3 source:
`XmlElement::getDoubleAttribute` returns the caller's default **only when the
attribute is absent**, and `String::getDoubleValue` returns a quiet NaN only
for text beginning literally `nan` and 0.0 for everything else. So the NaN
branch is reachable only by somebody hand typing `nan`, and `width="wide"`,
`width=""` or any garbled bytes arrive as a perfectly ordinary **mono**: a file
that round tripped through an editor which blanked an attribute would open with
that strip's image collapsed, the knob reading 0 %, nothing erroring, and no
way to tell it from a width somebody chose. Fixed with `numericAttribute` in
`ProjectIO`, which is the only place that can tell absent from present and
unreadable, and all three comments now say what JUCE actually returns. Worth
remembering beyond this feature: **zero is a null value for a pan or a volume
and a real setting for a width**, so this is the first attribute in that loop
that could not use the ordinary reader.

The other eight, all fixed in this change except the last:

- **The withdrawn "side only" sentence was still in `AudioEngine.h`**, on the
  declaration of the atomic itself, where a reader of the engine meets it before
  ever opening `StereoWidth.h`. The correction commit touched three files and
  the sentence lived in a fourth. The failure mode is concrete: somebody reads
  the engine header, believes a width of two gives `+2S` and `-2S` with no mid,
  and "fixes" `coefficients` to match, which breaks the mono fold invariance the
  whole design rests on.
- **The strip reset did not reset the width**, in a menu handler carrying five
  consecutive paragraphs making exactly that argument, including "Leaving it out
  to save an argument is how the four above came to be missing one at a time".
  The width is the sixth, and this is the second time an audit has quoted that
  paragraph back at this function.
- **Three mutations of `isUnity` survived the whole sanitized suite.** The
  predicate `processInsert` skips the matrix on was swept over 100000
  continuous draws and eight hand picked neighbours of unity, so **no named
  width was ever asked of it**, and `width == unity || width == minimum`
  passed. That is the `playable (0.0)` failure in CLAUDE.md exactly: a
  plausible fast path for the degenerate setting leaves a strip set to 0 % fully
  wide, the knob reads 0 %, the project saves 0, the bounce agrees with
  playback, and the feature is dead at the one setting it exists for. The
  shipped code was correct, so it was a test gap rather than a bug, and it was
  the only gap found in the one function whose wrong answer silently removes
  the feature.
- **The mutation harness was not in the tree**, against a precedent set two
  commits earlier by `Research/vca-mutations.py` and
  `Research/vca-audit-mutations.py`. "25 of 25 caught" was unreproducible, and
  the auditor then wrote three mutations that survived it, which is the whole
  argument for shipping the script. It is now
  `Research/stereo-width-mutations.py`, 33 mutations, and it runs each one
  twice, once with the header's `static_assert` and once without, because a
  compile refusal is the strongest possible catch and says nothing whatever
  about the test. The assert turns out **not** to be load bearing: everything it
  refuses at compile time is caught at runtime by the tie to
  `ControlRoom::foldPerLeg` once it is gone.
- **Three more unsourced attributions to other studios**, which is the same
  defect as the four corrected earlier the same night and shows how hard that
  habit is to clear out. The one per cent step was credited to Ardour, Live and
  Studio One, a property none of them is recorded as publishing. "Ardour's own
  ORTF figure of 350 microseconds" is nobody's figure: the Ardour text quoted in
  the same paragraph contains no number, and 350 microseconds is not even the
  configuration's own, since 17 cm of capsule spacing is 496 microseconds at
  343 m/s. And "Live, Logic and Studio One all manage without" a negative width
  is a claim about an absence in two products that publish no range at all.
- **"It agrees with Ardour, which puts every send ahead of its panner"
  refuted its own first half.** Ardour's width IS its panner, so if every
  Ardour send is ahead of the panner then no Ardour send carries width, and
  this studio's post fader send does. The pre fader half agrees and the post
  fader half is a departure, which is now said plainly.
- **Two surviving claims of exactness** in the two files the earlier correction
  did not touch, plus "sixteen strips" where `kNumInserts` is 17 and the width
  deliberately runs on all of them.
- **The over indicator does not see a width overflow on every strip.** The
  tooltip said to watch it. `scanMeterOver` runs at whichever of the three
  moments the strip's metering point names, and on `Point::preFader`, which is
  a per strip choice saved in the project, that is now **before** the width
  block. So a strip set to meter pre fader with the width at 200 % on
  anticorrelated material puts both legs at 2.0 and the over never lights. The
  tooltip now says which metering point it is true of. Moving the over scan, or
  giving the strip a true peak of its own, is left as a candidate: there is no
  per strip true peak in this tree at all, `TruePeak.h` feeds `MixReportPanel`
  for the mix.

### Not fixed, named here rather than left to be discovered

**The width is a fourth stage in `processInsert` and `MeterTap::Stage` still
lists three.** The header carries a `static_assert` whose stated purpose is that
"a Moment IS the number of stages applied by then", and `numStages` was not
bumped when the width landed, so the invariant it exists to protect has lapsed
silently, which is precisely the failure its own comment describes.

Nothing reads at the wrong instant today: `readAt` still maps input to 0,
preFader to 2 and output to 3, the engine still calls `takeReading` at exactly
those three moments, and the width sits between moments 2 and 3, so every
position reads where it always did. The cost is to the next change.

It is not fixed tonight because the fix is a change to the metering rather than
to the width. Every consumer of that enumeration models a stage as a gain per
channel: `MeterTapTest`'s `stageGain` returns one double for one channel and
multiplies along the chain, which is what lets it check a reading against the
product of the stages it carries. **A width is a matrix across the pair and
couples the two channels**, so it is not a gain per channel and cannot be
modelled that way. Adding the stage honestly means reshaping that model to carry
a pair, and modelling it as an identity instead would be a stage in the list
that no mutation of its position could catch, which is worse than an admitted
gap. `MeterTap.h` now names the gap, with the reason and what it costs, at the
head of the `Stage` list and again in `stagesCarried`.

**And Gerzon's crosstalk table is not in the test**, though the 12-20 plan
promised it and called it the best check in the list. The four numbers are not
in these notes and the paper was not re-read tonight, so asserting a table from
memory is exactly the thing the research section of CLAUDE.md forbids. Recorded
as dropped rather than quietly absent. A later night that re-reads the paper
should add it: the crosstalk ratio of this matrix is `(1 - w) / (1 + w)`, which
is 1 at mono, 0 at unity and -1/3 at the top of the range, and a published
table of it would be four numbers from forty years ago with no connection to
this code.

### Blocked, and named rather than worked around

The Logic Pro 9.1.6 **Effects** manual, which is where Logic 9 documented
Direction Mixer and where a published "0 to 2" range would most plausibly live,
is unreachable from here: the PDF returns a client error and the effects book
is refused by the network policy. The 9.1.6 user manual's table of contents is
reachable and confirms Direction Mixer is not in it, effects being a separate
book. So **"Logic's range is 0 to 2" is unverified from any Apple document
reachable from this sandbox**, and is now stated as unsourced rather than as a
citation. PreSonus does not publish its reference manual on the open web
either; the Binaural Pan text is PreSonus' own, from the Studio One 5 user
manual at page 288, read from a dealer hosted copy, and is cited that way.

## 2026-12-20: a width control, which is the cure for the one fault this studio can already show you and not fix

### What was looked at

The nine hardening pull requests are still open and still hold `Project.h`,
`MainComponent.cpp`, `PlaylistComponent.cpp`, `PianoRollComponent.cpp`,
`Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`, `Punch.h`,
`NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`, `Fx/Svf.h`
and `Fx/BellMatch.h`. Nothing has moved on them since 2026-11-13. The 12-19
entry put the cost of that hold to the owner and it is in tonight's summary
again, because it decided tonight's choice as well.

**Three candidates were killed by checking the code rather than the backlog,
which is the discipline the 11-?? entry asked for after the stem export
embarrassment.** Worth recording so a later night does not spend the time
again:

| Looked at | What the code said |
|---|---|
| Safe save and project backups | **Not a gap.** `ProjectIO::save` already writes through a `juce::TemporaryFile` and calls `overwriteTargetFileWithTemporary`, so a crash mid-write cannot destroy the previous file. Autosave and crash recovery are already in `MainComponent` and `Preferences`. This was going to be tonight's feature until the save function was read. |
| Export at a sample rate other than the device's | **A real gap, and blocked.** Every studio researched offers it and this one writes at the device rate only. The resampler it would need is already here and already verified: `ClipResampler.h` is a Kaiser windowed sinc from Smith's CCRMA derivation. The block is one line: `ExportJob` takes its depth and dither as constructor arguments written in `MainComponent.cpp`, which is the same single file hold that has deferred loudness normalisation ten nights. **This is now the strongest reachable-tomorrow candidate in the project**, because the hard half is built. |
| A per strip delay to time align two microphones | Deferred, eleventh night, still `LatencyGraph.h`, still #72. Still the one on the list that would matter most to this owner's own tracking. |
| A channel equaliser | Out of lane. `Source/Fx` is built by hand and two of its headers are in open pull requests. Said plainly because it is the largest single thing this mixer is missing against every other mixer, and no night in this lane can take it. |

### What was chosen, and the argument for it

**A stereo width control on each mixer strip.** The case is not that it is a
nice knob. It is that this studio can already *diagnose* a mix that collapses
in mono and can do nothing whatever about it.

`ControlRoom.h` folds the monitor path to mono, inverts a leg, and solos the
side signal, all verified against the C|24, SSL and ATSC sources, and it is
deliberately out of the bounce. So somebody can hear that their stereo
material disappears when it is summed. And then: there is no built in effect in
this studio other than its own instrument, so there is no utility, no imager,
no mid/side plugin, no width knob and nothing in the strip that can narrow a
source. In Live it is Utility, in Logic the Direction Mixer, in Studio One
Binaural Pan, in Cubase the combined panner, in Ardour the stereo panner, in
REAPER the second pan control. Here it is nothing at all. A studio that shows
you a fault and offers no control that touches it is worse than one that does
neither, and this is the same shape as the 12-03 entry, "the input stage of a
mixer strip, which the studio diagnoses and cannot fix", which became the trim
and the polarity invert.

It is also reachable in full: `AudioEngine`, `MixerComponent.h`,
`ProjectIO.cpp`, a new header and a new test, which is exactly the VCA's
footprint and touches no file an open pull request holds.

### What the research found

`dsp-researcher` read the Ardour source at tag 9.9
(`f438102f6d77109281ccdfb5ec4a5361ebd740e8`, the file byte identical at HEAD)
with Ardour's own manual repository, Ableton's Live 12 manual, Apple's Direction
Mixer page, Steinberg's Cubase manual, PreSonus' Studio One 5 reference, the
REAPER user guide, EBU Tech 3343, and Michael Gerzon, "Stereo Shuffling: New
Approach, Old Technique", Studio Sound, July 1986, read in full from the Gerzon
archive scan.

**There is no standards body specification for a width control.** Said plainly
rather than implied: what exists is one published theoretical treatment
(Gerzon), one readable reference implementation (Ardour), and a set of manuals
that agree on the endpoints and disagree on everything else.

**The finding that decided the design: the references split into two mechanisms
that are not equivalent, and the difference is exactly 3.0206 dB of mid gain.**

- **Ardour and Cubase build width out of two pan positions.** Ardour's
  `Panner2in2out` derives two positions from a centre and a width and pans each
  input leg through a quadratic constant power law
  (`panner_2in2out.cc:167-208`, `scale = -0.831783138`, which is exactly
  `2 - 4*10^(-3/20)`). The agent reduced that matrix to mid and side terms and
  the result is exact rather than approximate: the side gain is the width, and
  the mid gain is `1.415891569 - 0.415891569 * width^2`. So **Ardour's panner is
  the plain matrix plus a mid boost rising to +3.0206 dB at mono**, and Cubase
  says the same thing in words in its own manual: summing two channels to one
  position "increases the volume of the signal".
- **[Corrected on 2026-12-22. See the entry of that date: this sentence is wrong.]** **Live, Logic and Studio One's Binaural Pan scale the side
  signal on a mid side matrix**, which leaves correlated content exactly alone
  and loses up to 3.0103 dB on decorrelated content. The same 3 dB, moved from one kind of
  material to the other. That is the whole choice.

**This takes the plain matrix, `S *= w`, and the reason is already written down
in this tree.** `ControlRoom.h` chose `M = (L + R) / 2` and `S = (L - R) / 2`
over the orthonormal convention, and refused BS.775's 0.7071 downmix row,
because it "puts a correlated full scale mix 3.01 dB into clipping, which is a
control room button that distorts the thing it is there to let you judge".
Ardour's mechanism is that same 3 dB on the strip instead of the monitor path.
Three consequences follow and each is worth more than the choice itself:

- **A width of 0 gives, per leg, exactly what the control room's mono button
  gives**, coefficient for coefficient, so the strip control and the monitor
  button cannot drift apart. The test asserts it against
  `ControlRoom::foldPerLeg` rather than against a written 0.5.
- **The mono fold is invariant in width**: `0.5 * (outL + outR)` equals
  `0.5 * (L + R)` for every width, exactly. Ardour's panner fails that by its
  mid term, so the one property is simultaneously the correctness check and the
  discriminator between the two mechanisms.
- **A mono source is an exact no-op at every width**, including 0 and including
  negative, because its side signal is identically zero. Not within a
  tolerance: bit for bit.

### The decisions, and the three the references would not make for us

**Range 0 to 2, unity at 1.** **[Corrected on 2026-12-22. See the entry of that date: this sentence is wrong.]** Live ("0% yields a mono signal
whereas values above 100% create a widened stereo panorama"), Logic (0 to 2,
"at a value of 2 you hear only the side signal") and Studio One ("0 (mono) to
200%") all publish that range. Ardour clamps width to 1 and **cannot widen at all**, which is the
single largest divergence in the whole survey, and widening is most of the
point of the control.

**The overflow bound goes above 1 with the width, and that is stated rather
than hidden**, because `ControlRoom.h` treats "cannot overflow" as load bearing
and this is the honest comparison. The per leg bound is `|1+w|/2 + |1-w|/2`,
which is exactly 1 for every `|w| <= 1`, so narrowing cannot overflow for the
same structural reason the mono fold cannot. Above 1 the bound is exactly `w`,
and the worst case is a full scale anticorrelated pair, `L = +1, R = -1`, which
at `w = 2` gives +6.0206 dB over full scale with both inputs inside one. That is
not a pathological signal: it is what a wide pad or a Haas doubled guitar looks
like at its peaks. The bound is in the header with that worst case named, and
the test pins the figure so it cannot drift from the code.

**Offered on the master too.** `PanLaw.h`'s reason for making insert 0 always a
balance control does not transfer: width on a master is not placing a source, it
is adjusting the summed image, which is a standard mastering move and which
every plugin based reference allows. The overflow argument is the one that does
transfer, and the answer to it is that the strip already has a trim that can
overflow and a fader with a +10 dB ceiling, the true peak meter and the over
indicator are already built, and the alternative is withholding the one control
that fixes what the mono button on that same bus reveals.

**Before the pan, not after it, and the order is audible.** The agent's worked
example is the one that settles it: anticorrelated content balanced half right
and then narrowed to mono survives the collapse at -12.04 dB, while narrowing
first and then balancing gives silence, because a balance control has already
broken the symmetry that made the cancellation exact. If width is the cure for
what the mono button reveals, it has to sit where the eventual fold will see it
the same way. So the strip reads trim, inserts, fader, **width**, pan, sends,
meter. Ardour and Cubase fuse width and pan into one operation and therefore do
neither; that departure is recorded in the header rather than glossed.

**Turned off on a strip whose pan is in panner mode**, which is this studio's
spelling of "the source is mono", and greyed rather than hidden because hiding
the row would give a mono strip a fader 52 pixels longer than the strip beside
it. The arithmetic is an exact no-op there, and every reference researched
hides or disables the control on a mono source:
Ardour has no width parameter in its mono to stereo panner at all, Studio One
prints "MONO CHANNEL", Cubase offers the panner only on stereo in and out
channels, and Live states the control "has no function" in the degenerate case.
A live knob that does nothing is the thing this project likes least. That it
follows the pan mode is a choice and the header says so.

**Negative width is not offered, and that is a choice against a reference.**
Ardour allows -100% and it is exactly a channel swap at unity with no polarity
change: with the mid untouched, `M - S = R` and `M + S = L`. So "invert the
side" and "swap the legs" are not two behaviours to choose between, they are
one operation, which is worth knowing. It is left out because no reference
publishes a purpose for it, Live, Logic and Studio One all get along without
it, and a swap is a wiring fault belonging to the input stage rather than to an
image control. Recorded as the cheapest thing to add if a reversed stereo file
ever turns up, since the arithmetic already handles it.

### What width cannot fix, which belongs in the header rather than in a sales line

Ardour's manual is the only reference that publishes the limit, and it is worth
quoting at length because a user reaching for this control to fix what the mono
button revealed will sometimes be reaching for the wrong tool. The stereo panner
"assumes that the signals to distribute are either uncorrelated, or that they
contain a stereo image which is mono-compatible, such as a co-incident
microphone recording, or a sound stage that has been created with pan pots", and
on material with a time difference between the channels, "such as A/B, ORTF or
NOS microphone recordings, or delay-panned mixes", reducing the width sums two
highly correlated signals with a delay between them "which will cause comb
filtering". With the perceptual argument: "our hearing system is very good at
eliminating comb filters in the real world, where their component signals are
spatially separated. But once they are combined inside a signal chain, this
spatial separation is lost and the brain will no longer be able to sort out the
timbral mess."

So: **width reduction fixes amplitude difference stereo and does not fix time
difference stereo; on the latter it trades a cancellation for a comb filter.**
The test demonstrates that case rather than only the cases that work, using
Ardour's own ORTF figure of 350 microseconds, which is about 15 samples at
44.1 kHz.

**And mono compatibility has no standardised metric.** Checked and reported as
absent rather than unfound: EBU Tech 3343 discusses downmix at length and gives
no criterion, and there is nothing in ITU-R BS.775-4 or BS.1770 either. What
exists is the correlation coefficient, whose reference implementation is
Ardour's `DSP::StereoCorrelation`. Not built tonight. The quantity worth
metering next to a mono button is not the correlation but the mono fold loss,
`10*log10((1 + r)/2)` dB, because it answers how much of the mix disappears
rather than how correlated it is. Recorded for the night that adds a meter.

### What is being built

- `Source/StereoWidth.h`, with no JUCE in it: the convention, the matrix, the
  range, the overflow bound with its worst case, and the resolution of a stored
  value that need not be a number at all.
- Applied in `AudioEngine::processInsert`, before the strip's own gains and
  through a ramp, because a width move is a gain move on the side component and
  a step in it is a broadband click on up to sixteen strips. `processInsert` is
  called by the device callback and by `renderOffline` alike, so playback and a
  bounce get it from one line, which is the rule CLAUDE.md states about the two
  code paths.
- Saved and loaded in `ProjectIO.cpp` behind a format version bump.
- A width control per strip in `MixerComponent.h`, shown in balance mode.
- `Tests/StereoWidthTest.cpp`, asserting the eleven properties the research
  derived, including Gerzon's 1986 crosstalk table, which is the best check in
  the list: four numbers published forty years ago by somebody with no
  connection to this code, exact, and symmetric in a way that catches a sign
  error or a reciprocal. **[The test built on 12-22 has eleven sections and
  this is not one of them. See that entry: the count matched and the content
  did not, which is how it went unnoticed.]**

### Blocked sources, named rather than worked around

The Waves S1 manual redirects to `assets.wavescdn.com`, which this session's
network policy refuses, so S1's controls are **unverified and not reported**.
REAPER's section 11.9, which is where its width control is actually described,
could not be read: all three reaper.fm hosts are refused for download and the
one readable path truncates its text extraction around chapter 7, so **REAPER is
an unanswered reference here rather than one that agrees with anybody**. Apple
publishes Spread's three endpoint behaviours and no equation. Ableton publishes
no upper limit for Utility's Width and none has been asserted. Gerzon's 1994
JAES paper is paywalled; the 1986 Studio Sound article carries the equations and
was read in full.

## 2026-12-19: a VCA master, which is the one grouping model with no undefined edge

### What was looked at

Nine pull requests are open, every one of them the hardening lane's, and not one
has been touched since 2026-11-13 while `main` has reached #121 with that lane's
newer work merged under different numbers. Between them they still hold
`RELEASE_NOTES.md`, `Project.h`, `MainComponent.cpp`, `PlaylistComponent.cpp`,
`PianoRollComponent.cpp`, `Meter.h`, `SongLength.h`, `LoudnessMeter.h`,
`TruePeak.h`, `Punch.h`, `NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`,
`Spectrogram.h`, `Fx/Svf.h` and `Fx/BellMatch.h`. `Source/Synth` and `Source/Fx`
are built by hand and out of bounds whatever the pull requests say.

**That hold is now the single biggest thing standing in this lane's way, and it
is worth stating plainly rather than recording for a seventh night.** The two
files it costs most are `Project.h` and `MainComponent.cpp`, which between them
are where every new piece of saved state and every piece of menu wiring has to
go. Five weeks of nights have each picked the best thing reachable without them.
Automation recording has been named "the strongest candidate in the whole
project" by three separate nights and deferred by all three on those two files.
Loudness normalisation on export has now been deferred nine nights on one
constructor call in `MainComponent.cpp`. This is a decision for the owner and
not for this lane: closing nine abandoned pull requests is the hardening lane's
work, and overriding a stated rule on its own initiative is not something an
unattended session should do. It is in tonight's summary to him.

| Candidate | Verdict |
|---|---|
| **A VCA master, with Pro Tools' and REAPER's dB summing** | **Chosen.** Named free on files and "real on merit" by the 12-10 entry and left listed rather than rejected ever since. The research then reversed what was going to be built: a grouping model was going to be a route group, and it is a VCA instead, for the reasons below. It needs `AudioEngine`, `MixerComponent.h`, `ProjectIO.cpp` and a new header, and every one of those is free. |
| A route group with relative gain linking | **Researched in full and rejected tonight on the strength of what the research found.** This is the thing that was going to be built. No manufacturer documents what happens when a group move pushes a member past the end of its travel, and Ardour, the only readable reference implementation, destroys the members' offsets permanently when it happens and cannot restore them by moving back down. Building it would have meant inventing the load bearing rule and shipping it as though it were established. The detail is below, because a rejection this specific is worth keeping. |
| Automation recording, with Pro Tools' Touch and Latch modes | **Still the strongest candidate in the project, blocked twice over for a sixth night.** `AutoLane` is `Project.h`, the commit discipline is `MainComponent::changeListenerCallback`. |
| Loudness normalisation on export | **Deferred, tenth night, on the same single file hold.** `ExportJob` still takes its depth and dither as constructor arguments written in `MainComponent.cpp`. The meter it would need is already built and verified. |
| A per strip delay to time align two microphones | **Deferred, tenth night.** Still `LatencyGraph.h`, still held by #72. Worth saying that this is the one on the list that would matter most to this owner's own tracking, since he mics a cab and takes a DI. |
| Markers and a tempo map | Still `Project.h`, and still bigger than one night each. |
| A compressor | Still the largest single missing effect, still out of lane while `Fx` is built by hand. |
| More than two sends per insert | Still `Project.h`: `kNumSends` reaches the project file and the undo capture. |
| A per send panner | Deferred, fourth night. A send's state is `Project.h`. |

### What the research found, and why it reversed the plan

`dsp-researcher` read the Ardour source at tag 9.11, commit
`4f6d47efb69fe3f3a9508084530af16869fd7c98`, with Ardour's own manual from its
`manual` repository, Avid's Pro Tools Reference Guide, PreSonus' Studio One
manual, Cockos' REAPER User Guide 7.26c, Steinberg's Cubase help, Apple's Logic
Pro guide and Lawo's mc²56 console documentation.

**Three findings, and the second one is the one that changed the design.**

**Relative linking means a constant offset in decibels, and nothing works in
fader travel.** This is unanimous and it is the one part of the whole subject
with no disagreement in it. Ardour converts travel to gain in the GUI before the
group arithmetic ever sees it, and says so in its own type system:
`ParameterDescriptor::is_linear()` returns false for `GainAutomation`, so
`compute_delta` returns a ratio rather than a difference. REAPER states it in
words, "VCA follow tracks will have their volume dBs added to that of the VCA
lead track". Studio One states it in words, "maintaining the correct dB value
relationships among the faders". Ardour's manual states it in numbers: two
tracks at -3 and -1 dB, move the first to -6 and the second goes to -4. This
studio's fader has unity at three quarters of its travel and a +10 dB ceiling,
so equal travel is emphatically not equal decibels, and an implementation
written in travel would be this project's favourite shape of fault: everything
would move together, every number would look plausible, and the relationships
somebody had set up would drift a little every time they touched the control.

**Nobody documents what happens at the ends of the travel, and the one readable
implementation gets it wrong.** Avid, Steinberg, PreSonus, Apple, Harrison and
Lawo are all silent on it. Ardour's `GainControlGroup::set_group_value` in
`libs/ardour/control_group.cc` clamps the followers to the group's remaining
headroom and then passes the dragged control the full unclamped request anyway,
two lines apart: line 361 sets the primary to `val`, line 373 moves the rest by
the clamped `factor`. The agent reproduced the algorithm numerically. Three
members at 0, +3 and +5 dB, drag the first to +4, and they land on +4.000,
+4.021 and +6.021, so offsets of 0, +3 and +5 have become 0, +0.02 and +2.02.
Dragging back to 0 gives 0.000, +0.021 and +2.021. **The offsets are gone for
good, and the invariant Ardour's own manual states in words is the exact thing
its code does not hold.** There is a second, separate behaviour for a member
already sitting on the rail, where the whole move including the dragged fader is
refused outright, so the model is not even internally consistent. And
`GainControl::inc_gain` resurrects a member sitting at silence to -120 dB, under
a comment its own author wrote as `// really?! what's the idea here?`.

**A VCA cannot have that fault, because it never writes a member's gain.** It is
a second gain stage that multiplies what the member's own fader is already
doing, so every member's own value stays exactly where its owner left it, and
there is no rail to hit and no offset to lose. Avid: "they do not have inputs,
outputs, inserts or sends". Ardour's `VCA` class returns null for every one of
them. **So a VCA adds nothing to the signal graph**: no node in the mixer pass,
no routing, nothing for `updateLatency` to recompute, and no interaction at all
with the rule that a send may only feed a higher numbered insert. In a studio
whose own notes say the compensation graph is the calculation least able to
announce that it is wrong, a feature that cannot touch it is worth a great deal.

So the rejection is the finding. A route group is a user interface gesture over
the same gains and can be added later on top of a VCA. Built first, it would
have required this project to invent the rule that decides what its load bearing
case does, and to ship it with no authority behind it.

### Where the references disagree, which is kept rather than resolved

- **Whether a VCA's position applies on assignment or only its movement after
  it.** REAPER and Pro Tools add the VCA's decibels, so a VCA sitting at -6 dB
  pulls a newly assigned track down by 6 dB at once. Ardour instead snapshots
  the master's value at the moment of assignment, `_val_master` in
  `add_master`, and contributes only the ratio by which it has moved since, so
  assigning any Ardour VCA, wherever it sits, is inaudible. **This takes
  REAPER's and Avid's reading**, because Ardour's makes the meaning of the
  control depend on when each member happened to join, which is a thing a
  project file would have to store per member and a thing nobody could read off
  the front panel. A VCA here starts at unity, where the two models agree.
- **Whether the member faders move.** REAPER says explicitly that they do not.
  Avid says explicitly that they do, "to show the composite level", and
  Ardour's widget agrees with Avid while its stored value agrees with REAPER.
  The model is identical in all three; only the drawing differs.
- **Whether unassigning preserves what you hear.** Ardour bakes the master's
  contribution into the member's own gain and clamps the result to the fader
  ceiling, so anything above it is quietly lost. Avid states that coalesced
  tracks "play back exactly as they did", which cannot be true if a composite
  ever exceeded the ceiling, and does not say how it is resolved. **This bakes
  in, clamps, and reports when the clamp lost something** rather than losing it
  silently, which is the one thing neither reference does.
- **Whether a group links pan.** Ardour does not link pan at all and has no
  property for it; Pro Tools and Studio One make it an opt-in attribute. Not
  reached tonight, since a VCA is a gain stage, but recorded for the night that
  adds a route group.

### What is being built

- `Source/VcaGroup.h`, with no JUCE in it: the assignment table, the rule about
  which inserts may be assigned, the composite gain, and the bake in that
  unassigning performs along with whether it was exact.
- The composite is applied in `AudioEngine::insertTargets`, which is the one
  place the fader, the pan and solo already meet, and whose own comment says
  that both the mixer and a bounce read it "so the mixer and a bounce cannot
  disagree about where a gain is going". That is the whole of the engine
  change: playback and export get it from one line, and it travels through the
  existing gain ramp, so a VCA move cannot step.
- Saved and loaded in `ProjectIO.cpp` behind a format version bump.
- Four VCA faders and a per strip assignment menu in `MixerComponent.h`.
- `Tests/VcaGroupTest.cpp`.

### What the audit found, which was a fault of exactly this project's shape

The `auditor` agent was given the diff and `CLAUDE.md`. It compiled and ran the
test, mutation tested the header fifteen ways under the real sanitizer flags,
read both mixing loops end to end, and cloned Ardour at the pinned commit to
check every citation. Four findings, and the first is the one worth keeping.

**`Vca::bakeIn` had no caller.** It was written, documented at forty lines and
swept over forty thousand randomised cases, and nothing in the studio reached
it. So unassigning a strip did the exact thing the header says was rejected: a
strip under a master 6 dB down jumped 6 dB louder the moment the menu closed,
slewed over the gain ramp so it did not even click to announce itself, and a
strip under a master at the bottom of its travel went from silent to full
level. Three comments, this backlog entry and the longest section of the test
all described the behaviour that was missing.

**That is worse in a test than in a comment, and it is worth being precise
about why.** The test passed and was right to pass: the property it asserts is
true of the function. The function was reachable from nothing. So the suite
reported `bake in: 30829 exact, 2205 clamped at the ceiling, 4805 silent` and a
reader concluded the studio did what the header said. A property that holds of
a function nothing calls is the strongest available form of a test that would
still pass if the code were wrong, and **it cannot be seen from inside the test
at all**: no amount of strengthening the assertions would have found it. What
finds it is asking who calls the thing, which is what a reader who has not
spent the last hour convincing themselves it is right does first. The mutation
harness reported every breakage of `bakeIn` caught while it was wired to
nothing, which is the clearest demonstration yet that a mutation harness over a
header says nothing about whether the header is connected. `vca-mutations.py`
now says so in its own preamble.

**An unreadable assignment landed on the first master.** `getIntAttribute` is
`String::getIntValue`, which gives 0 for text that is not a number, and 0 was a
valid VCA, so a file carrying `vca="drums"` opened with that strip under VCA 1
while the comment above the line claimed it prevented exactly that. This is the
rule CLAUDE.md already records costing this project a month in
`PanOne::setStateInformation`, where the remedy is to order every choice list
so its first entry is the safe fallback. That remedy was unavailable, because
`none` is deliberately -1 so an assignment is one atomic with no flag beside
it, so the file's numbering is shifted instead: `Vca::toStored` and
`fromStored` make the file one based, and zero, which is where a parse failure
lands, is none.

**The VCA column made eight strips unreachable.** It takes 196 pixels off the
strip grid, and the mixer window's minimum was still 700. At that width the
grid is left 82 pixels while its own layout floors at two 66 pixel columns, and
the viewport shows no horizontal scrollbar, so half the inserts were a ten
pixel sliver nothing could click. The minimum is 756 now. The justification
written into the width constant, that the grid simply scrolls sooner, holds
everywhere except at that floor, which is exactly where the minimum sat.

**"A factor of twelve" was a factor of four**, in the test's own comment, while
the test's own output had been printing 0.01875 against 0.07500 all along. A
number that is present, plausible and wrong, in the direction that flattered
the check beside it.

The audit also confirmed, so a later night does not redo it: `positionToGain`
is called in exactly three places in `Source` outside its own header, the
engine's only reader of a strip's fader position is `insertTargets`, and its
only readers are `processInsert` and `latchGainRamps`, both of which the export
path goes through, so there is no playback against export divergence. A pre
fader send does not follow a VCA and a post fader one does, at both taps and in
both paths. Nothing allocates, locks or logs on the audio thread, and `ctl.vca`
is gated by `isVca` before it indexes, so a torn pair cannot go out of range.
And it verified every Ardour citation against the pinned commit, including the
reproduction, to the digit.

### The probe, which the audit asked for by its absence

The rejection of a route group rests on a claim about somebody else's code, and
there was nothing in the tree that rechecked it. `Tests/VcaProbe.cpp`
reimplements `GainControlGroup::set_group_value` from the pinned Ardour commit
and measures it. It reproduces the figures quoted above exactly: 0, +3 and
+5 dB dragged to +4 land on 4.000, 4.021 and 6.021, and dragged back to 0 give
0.000, 0.021 and 2.021, so the offsets are gone for good. It then runs the same
three strips under this studio's VCA and shows the offsets held at 0, +3 and
+5 at every master position, including the one whose composite is +15 dB, which
is five decibels past anything a fader here can reach. And it shows the second,
inconsistent behaviour: a group with one member already on the rail refuses the
whole move, dragged fader included.

### Mutation testing

`Research/vca-mutations.py`, eighteen mutations, **18 caught, 0 survived**,
compiled with the sanitizers exactly as `Tests/run.sh` has them. The load
bearing one is the first: the arithmetic done in fader travel rather than in
decibels, which is the version somebody would most likely write and which
passes every "they all moved together" check. It fails four separate checks in
the test, so that claim is verified rather than asserted.

### How it came out

Merged as #122. CI green on the suite, `windows-latest` and `ubuntu-latest`,
both on the pull request head and on `main` after the squash. `macos-latest`
was still `in_progress` more than an hour after it started, on both commits,
which is the same runner behaviour the 12-18 verification entry recorded.

The local suite ran in full: **68 test programs, all passed**, which is what
says the new header did not break anything already here.

**No release cut**, and the reason is the macOS runner rather than the change.
v0.14.0 shipped on 2026-12-18, so this would be the first user visible change
since it, and the rule is not to publish unless all three platforms built. Two
did. The condition for a later night: if the macOS runner is producing builds
again, this is worth shipping on its own, because it is a mixing feature
somebody notices the first time they pull a group down.

### What is deliberately not in it

- **No clamp on the composite.** A track at +6 dB under a VCA at +6 dB really is
  at +12 dB, because a VCA is a second gain stage and not a remote control for
  the first one. Ardour does not clamp its running composite either.
- **No pre fader send involvement.** The composite multiplies at the fader, and
  this engine copies the pre fader scratch before that multiply, so a pre fader
  send is untouched by a VCA and a post fader send follows it. That is what
  Apple documents for Logic, and here it falls out of where the multiply
  already is rather than needing a rule.
- **No VCA on insert 0.** The master is what every other insert is summed into,
  which is the same argument this studio already made for the monitoring
  exemption and for the pan law. Ardour refuses the master bus from a group in
  `RouteGroup::add` for the same reason.
- **No nesting.** Ardour multiplies several masters together; one VCA per
  insert is what Avid documents and is enough to be worth having.

## 2026-12-17: reading a pan, and typing a figure into a fader

### What was looked at

Nine pull requests are open, all of them the hardening lane's, and between them
they hold `Project.h`, `MainComponent.cpp`, `PlaylistComponent.cpp`,
`PianoRollComponent.cpp`, `Meter.h`, `SongLength.h`, `LatencyGraph.h`,
`Envelope.h`, `Punch.h`, `NoteSelection.h`, `TruePeak.h`, `LoudnessMeter.h`,
`Spectrogram.h`, `Fx/Svf.h` and `Fx/BellMatch.h`. Same constraint as the last
three nights: `Project.h` held rules out stored state, `MainComponent.cpp` held
rules out a menu item or a dialog, and `Source/Fx` not being clear rules out the
compressor for the third night.

| Candidate | Verdict |
|---|---|
| **Typing an exact figure into the fader, the pan and the trim, and being able to read a pan at all** | **Chosen.** Named as the next night in this corner by the 12-16 entry and by `SendLevel.h` itself, which says the fader's `-0.0` "is left for the night that gives the fader, the pan and the trim a typed readout of their own". |
| A compressor | **Rejected on the lane rule for the third night, and still the biggest single gap in the studio.** `Fx/Svf.h` and `Fx/BellMatch.h` are held by #55 and #66. |
| Loudness normalisation on export | **Deferred, ninth night, on the same file hold.** Still the export dialog in `MainComponent.cpp`. |
| Export of the loop range | **Deferred, second night, on the same hold.** The range is chosen in the export dialog. |
| More than two sends per insert | **Deferred on the file hold.** `kNumSends` reaches the project file and the undo capture. |
| A per strip delay to time align two microphones | **Deferred, ninth night.** Still `LatencyGraph.h`, still held by #72. |
| A per send panner | **Deferred, third night.** A send's state is `Project.h`. |

### What was chosen, and why

**Three of the four controls on a mixer strip cannot be read and none of them
can be typed into.** The fader, the pan and the trim are all built with
`NoTextBox`, which the send stopped being last night.

- **The pan knob shows nothing at all.** Not a figure anywhere, not even in its
  tooltip, which names the mode and the law and not the position. So there is
  no way to tell where a strip is panned except by looking at the angle of a 30
  pixel knob, no way to match two strips, and no way to write a position down.
- **The fader prints a figure and will not take one.** It is drawn in `paint`
  with `juce::String (db, 1)`, which has no negative zero guard, so a fader a
  few hundredths under unity prints `-0.0` where the send next to it prints
  `0.0`. `SendLevel.h` cites a consistency this mixer does not have, and says
  so itself, because an audit caught it claiming otherwise.
- **The trim prints its figure in its tooltip only**, with its own `%.1f` and
  its own " dB", which is a third printer in one mixer.

The thing that stops somebody mixing is the first. The other two are the same
fault the send had: a level that cannot be set to a figure cannot be matched
against another strip.

### What the research found, and where the references disagree

`dsp-researcher` read the Ardour source at tag 9.11, with every cited file
verified byte identical between HEAD and the tag, plus the vendors' own
manuals. The useful finding is that **the references do not agree about pan
text on any axis**, and the disagreement is the thing worth recording.

| Reference | Hard left | Centre | Half left | Form |
|---|---|---|---|---|
| **Ardour** (source) | `L100R0` | `L50R50` | `L75R25` | two numbers summing to 100, side in letters |
| **Pro Tools** (Avid help) | `<100` | not sourced | not sourced | one unsigned number, side in an outward chevron |
| **Reaper** (typed input only) | not sourced | not sourced | not sourced | one unsigned number, trailing letter: `25R` |
| **Steinberg** (Dorico) | `-100` | `0` | `-50` | one signed number, no letter |
| **Logic** | not sourced | `0` | not sourced | centre is 0, nothing else sourced |

**The sharp end is what a bare unsigned number means, and there is no agreement
at all.** Under Steinberg's documented `-100 to 100`, `50` is half right. In
both of Ardour's pan dialogs it is **dead centre**:
`MonoPannerEditor::left_changed` is `v = 1 - _left.get_value () / 100`
(`gtk2_ardour/mono_panner_editor.cc:100`) over a range of 0 .. 100, so 100 is
hard left and 50 the middle, and `StereoPannerEditor::position_changed` is
`v = _position.get_value() / 100` (`stereo_panner_editor.cc:106`), so 50 is the
middle there too.

**This entry had that wrong when it was written**, and the correction is worth
more than the sentence. It said Ardour's "Left" box read `50` as half left and
that Ardour's two dialogs disagreed with each other. They agree exactly and
differ only in which end they count from, which an audit found and a sparse
clone of Ardour at tag 9.11 confirmed line by line. The consequence is worse
than what was described: the two documented readings of a bare `50` are not two
sides of the mix, they are "half right" and "do not move this at all", so a
field that guesses does not put a track on the wrong side, it moves a track
that was meant to stay put. That is the same fault `L50R50` is refused for,
which makes the choice below a closer call than this entry first made it look.

**So it stays an open option**, with the argument written down so that a later
night does not do the reading again:

> **Refusing a bare unsigned figure in `parsePan`.** It was kept as "the right"
> because Steinberg documents a bare figure for a pan position and Ardour does
> not: Ardour's two boxes are labelled "Left" and "Right" with a per cent sign
> beside each and neither is a position field, and the knob's own tooltip names
> the forms. Against that: this header's rule for a string with two readings on
> different sides of the mix is to refuse it, and one of these two readings is
> no movement at all. Requiring a letter, a chevron or a sign on anything
> non-zero would cost one character and close it. Not taken on 2026-12-18,
> because the correction arrived on a pull request another session had already
> audited and marked ready, and a silent behaviour change at that point is
> worth less than a correct comment.

**Three findings are citable absences, which are stronger than gaps:**

- **No reference prints a different pan text for a balance control than for a
  panner.** Ardour ships a separate panner per source type and
  `Pannerbalance::value_as_string` (`libs/panners/stereobalance/panner_balance.cc:274`)
  is byte for byte identical to `Panner1in2out::value_as_string`
  (`libs/panners/1in2out/panner_1in2out.cc:341`), comment included, and
  `PannerUI` builds the same `MonoPanner` widget for both
  (`gtk2_ardour/panner_ui.cc:278`). It distinguishes the law and the name, not
  the readout. This studio has the same distinction in `PanLaw.h`, so the
  formatter deliberately takes no mode.
- **No reference prints a leading `+` on any readout.** Ardour prints none in
  either of its two printers.
- **Ardour has no single field typed entry for pan at all.** `string_as_value`
  matches no branch for `PanAzimuthAutomation` and falls through to
  `legal = false` (`libs/ardour/ardour/value_as_string.h:172`), and its only
  caller does nothing when that is false. Its pan entry is two linked spin
  boxes in a dialog off a context menu (`gtk2_ardour/mono_panner_editor.cc:45`).

So **there is no readable reference implementation of a single field pan text**,
and copying Ardour's pair form into one box with a parser Ardour does not have
would look sourced and would not be. Ardour's own comment gives explicit leave
to depart: "Dedicated panner GUIs can do their own version of this if they need
something less compact."

**What was confirmed for the fader**, with corrected line numbers for the
citations `SendLevel.h` already carries: `-inf` at `gtk2_ardour/gain_meter.cc:578`
and `"%.1f"` at `:580`, in `GainMeterBase::show_gain`, and it is the channel
fader rather than only a send, because `MixerStrip` owns one `GainMeter` and
points it at `_route->gain_control()` at `gtk2_ardour/mixer_strip.cc:1717` and
at a send at `:1695`. One widget, both jobs, which is now checked rather than
inferred. Two corrections went into `SendLevel.h` with this change: the clamp at
`:542` is an upper clamp only, and Ardour tests `-inf` on the slider position
rather than on the gain, which makes this studio's choice a departure rather
than a match.

**And for the trim, the mapping differs from the fader's and the text does
not.** `TrimAutomation` takes a plain linear in decibels mapping
(`libs/ardour/parameter_descriptor.cc:441`) where `GainAutomation` takes the
fader taper (`:439`), which this project already cites, but `value_as_string.h:57`
puts gain, send level and trim in **one** branch printing `"%.2f dB"`, and
`string_as_value` parses all three through one `sscanf`. Ardour's trim shows no
number except on hover, as "Trim: -3.00 dB"
(`gtk2_ardour/mixer_strip.cc:306`, `libs/widgets/ardour_ctrl_base.cc:332`).
Studio One, read from Fender's current manual for the renamed product, is the
only sourced trim range anywhere: "-24.0 dB to +24.0 dB in increments of
0.1 dB".

**What could not be sourced, recorded so a later night does not pick it up from
this file as though it were a citation:** what Pro Tools shows at pan centre
(the `<0>` that circulates is in nothing Avid hosts); Logic's pan range, where
the famous plus or minus 64 is in nothing Apple publishes; Reaper's, Cubase's
and FL Studio's pan display formats; and any vendor printing `-oo`, an empty
field at the bottom of a fader, or a leading `+`. Cockos's own host refused
every request from this sandbox, so the Reaper quotes come from a copy of
Cockos's user guide v5.70d on a university host, and no PreSonus hosted Studio
One manual could be found.

### What is being built

`Source/ControlText.h`, with no JUCE in it: the one printer and the one parser
this mixer prints and reads every level with, plus the pan convention.
`SendLevel.h` delegates to it rather than keeping a second copy, so last
night's `SendLevelTest.cpp` becomes a test of the shared code and the two
cannot drift apart.

**The pan convention chosen, and the two parts of it that are this studio's
choice rather than a citation:**

- **Display `C`, `L<n>`, `R<n>`**, with `n` the integer per cent off centre.
  One number rather than Ardour's two, because the second carries no
  information when they always sum to 100 and the field is forty pixels wide,
  which is the constraint `SendLevel.h` already cites for dropping " dB". The
  `L` and `R` are the best sourced part: they carry the side in Ardour's
  compact string, in its tooltip, on its widget faces and in Reaper's
  documented `25R`.
- **`C` at centre is not sourced from any vendor.** No reference prints it.
  It is chosen because `L0` and `R0` would be two spellings of one position,
  which is the round trip break `SendLevel.h` documents for `-0.0`. The
  sourced alternative is `0`, which Logic and Steinberg both label centre.
- **A bare unsigned number reads as the right**, following Steinberg's
  documented `-100 to 100`, which is the only convention any vendor documents
  for a bare number and the only one that makes `0` mean centre. This is the
  one place where a convention is being chosen over a conflict rather than a
  consensus reported, so the header names the conflict.
- **Entry accepts every form the references document**: `L50`, `50L`, `R50`,
  `50R`, `-50`, `+50`, `50`, `<50`, `50>`, `C`, `0`, with an optional `%`, and
  clamps out of range rather than refusing, the way Ardour's gain entry does.
  Ardour's pair form `L50R50` is **refused**, written down here because it is a
  trap rather than an oversight: it begins with `L50`, so a parser that ignored
  a tail would read hard centre as half left.

**The trim prints a signed figure**, `+6.0`, `0.0`, `-6.0`, to one decimal.
The sign is not sourced and is named as a choice: Ardour prints none, and
Studio One's manual writes `+24.0 dB` about a range rather than about a
readout. The argument for it is `SendLevel.h`'s own reason for declining one
read the other way round, that "the shape of what somebody is reading is a
fader scale rather than an offset", and a trim is an offset, symmetric about
zero, which Ardour itself draws with `ArcToZero`. One decimal rather than
Ardour's two, because there is no sense in one mixer printing a level two ways.

### What was built, and what the audit found

Built as described. `Source/ControlText.h` (no JUCE), `Tests/ControlTextTest.cpp`
in 21 sections, the three controls wired in `MixerComponent.h`, and
`SendLevel.h` reduced to a delegation.

**59 mutations, 59 caught**, under the sanitizers, each run against all three
test programs that reach the header.

**The `auditor` agent found five faults, all real.** The two worth carrying
forward:

- **A JUCE slider quantises a typed value AFTER the parser has returned it, and
  then reprints the quantised figure.** The fader kept the 0.001 step it
  carried while it had no text box at all, so 351 of the 1001 figures its
  readout can print came back as a different figure, by up to 0.24 dB: typing
  -72.0 showed -71.8 and typing -89.9 showed -inf. The law is piecewise linear
  in decibels and 0.001 of travel is 0.48 dB in the bottom segment. The send
  ten lines above in the same file already names this fault in the same words
  and already has no step. **The general rule, which is now a named constant
  per control and an asserted property rather than a number beside a slider: a
  control's step must not be finer than the quantum of the figure it prints.**
  Anything that gives a control a readout from here on has to check it, and the
  test can only check it because the steps moved into the header.
- **A rule documented in both directions and implemented in one.** `parsePan`
  said a sign together with a side letter is refused and tested the parsed
  value, `parsed < 0.0`, so `L-50` was refused and `L+50` was accepted as half
  left while a bare `+50` is half right. A negative zero slipped the same test,
  so `l-0` read as centre. A mutant making the code match its own comment
  survived the whole test file: documented, half implemented, entirely
  unpinned. The usual shape, in a new place.

The other three: the per cent sign was stripped in front of a side letter but
not behind it while the comment claimed both; the gain between the bottom of
the travel and silence was called a third of a least significant bit of a 16
bit file when it is 1.036 of one, **which is a number `FaderLaw.h` already
records having had wrong once and this change copied from the old version of
the sentence**; and two scope claims were broader than the truth.

### One mutation survivor, resolved the opposite way from last night's three

Worth recording next to the three dead lines removed on 2026-12-16, because the
two cases look identical from the harness and are not.

Removing the outer trailing space trim from `parsePan` changed nothing any test
could see. The reordering that let the per cent sign be taken off either side of
a side letter is what made it look dead, because the second strip behind the
marker covers for it on every string the table held, all of which had a marker.

Measured rather than argued, by running every string up to five characters over
the alphabet that can matter through the parser with each of the two trailing
strips disabled in turn: **1652 strings change without the outer one and 2068
without the inner one.** `50% ` needs the outer, `50 %` needs the inner. So the
gap was in the test, not in the header.

**The lesson, which generalises past this parser:** a line that does nothing is
a line somebody later trusts and should go, but a line that looks like it does
nothing because another line covers for it on every case the test happens to
hold is a test that needs another case. The only way to tell the two apart is
to measure, which is what was done both times.

---

## 2026-12-16: what a send's level means, which was a linear amplitude on a linear slider

### What was looked at

Nine pull requests are open, all of them the hardening lane's, and between
them they hold `Project.h`, `MainComponent.cpp`, `PlaylistComponent.cpp`,
`PianoRollComponent.cpp`, `Meter.h`, `SongLength.h`, `LatencyGraph.h`,
`Envelope.h`, `Punch.h`, `NoteSelection.h`, `TruePeak.h`, `LoudnessMeter.h`,
`Spectrogram.h`, `Fx/Svf.h` and `Fx/BellMatch.h`. That is the same constraint
as the last two nights: `Project.h` held rules out anything that adds stored
state, `MainComponent.cpp` held rules out anything that needs a menu item or a
dialog, and `Source/Fx` not being clear rules out the compressor again.

What is left as a user visible surface is the mixer, the channel rack, the
browser, the mix report and the preference windows. So the search was deliberately
narrowed to the mixer, and to the second of the three categories the brief
prefers: something present but notably weaker than the industry norm.

| Candidate | Verdict |
|---|---|
| **A send's level, which is a raw linear amplitude 0 to 1 on a plain linear slider with no readout** | **Chosen.** No documented product ships this. See below. |
| A compressor, which the effects suite does not have at all | **Rejected on the lane rule for the second night running, and it is still the biggest single gap in the studio.** `Fx/Svf.h` and `Fx/BellMatch.h` are held by #55 and #66. |
| Typing an exact decibel value into a fader, pan or trim | **Deferred, fourth night, and tonight it moves.** Every slider in `MixerComponent.h` is `NoTextBox`. The send's new readout is a JUCE text box, which accepts a typed value, so a send gets this tonight as a consequence rather than as a separate feature. The fader, the pan and the trim still do not have it and that is now the obvious next night in this corner: the parse and format side will already be written and tested. |
| More than two sends per insert | **Rejected on the file hold, not on merit.** Two is weak against every reference. `kNumSends` sizes arrays in `AudioEngine.h`, which is free, but the count also reaches the project file and the undo capture, which is `Project.h`. |
| Export of the loop range rather than the whole song | **Rejected for tonight, and worth keeping listed.** A real gap: every reference exports a time selection. `renderOffline` and `ExportJob` are both free, but the range is chosen in the export dialog, which is `MainComponent.cpp`. |
| A per send panner | **Deferred, second night.** `SendTap.h` is free, a send's state is not. |
| A per strip delay to time align two microphones | **Deferred, eighth night.** Still `LatencyGraph.h`, still held by #72. |
| Loudness normalisation on export | **Deferred, eighth night.** Still the export dialog. |

### What was chosen, and why

**A send's level is stored, pushed and dragged as a raw linear amplitude.**
`MixerComponent.h:92` builds the amount slider with `setRange (0.0, 1.0, 0.001)`,
`pushSend` hands that number straight to `AudioEngine::setSend`, which clamps it
with `juce::jlimit (0.0f, 1.0f, level)` at `AudioEngine.cpp:793`, and
`refreshSends` reads it straight back. There is no readout anywhere: the slider
is `NoTextBox` and the row has no label, so the only way to know what a send is
set to is to remember where you left it.

Three things are wrong with that, and they are separable.

**The taper**, and the first thing to say about it is that this entry had it
wrong when it was written. It claimed the -30 to -10 dB band a reverb send lives
in was "the leftmost tenth of a 90 pixel slider, about nine pixels". Measured by
the test, that band gets **28.5 per cent** of a linear control's travel against
**25.0 per cent** under the fader law: the linear control is slightly *better*
there, and the claim was a present, plausible and wrong number of exactly the
kind this file keeps recording. It was caught by the check that was written to
assert it, before the pull request left draft, and the correction is kept here
rather than quietly edited away.

What is true, measured the same way: a linear amplitude control spends **49.9
per cent of its travel on the top 6 dB** (15.0 under the law) and leaves **1.0
per cent for everything below -40 dB** (18.8 under the law). So half the slider
does almost nothing audible, and a send at -45 dB, a whisper of plate on a drum
bus, sits one pixel off the bottom of a ninety pixel control. The law gives 40
decibels per unit of travel at the top and 80, 160 and 480 below, so the whole
scale moves at a comparable rate rather than one end carrying everything.

**The ceiling.** It stops at unity. A post fader send on a track pulled 10 dB
down has 10 dB less reverb than it did, and nothing can put it back.

**The readout.** There is none, so a send cannot be set to a figure, matched
against another strip's send, or written down.

The first two make the control hard to set; the third makes it impossible to
know what it is set to, which is the one that stops somebody mixing.

### What the research found, and where it disagreed with what this night assumed

`dsp-researcher` was given the question and read the Ardour source tree at
commit `2bc002fd6aa57359b237d73250e69802fdb7dd3c` plus the manufacturers' own
manuals. Two findings are worth more than the specification itself.

**The figure this night went in believing is not sourced.** The brief for the
research said, as a prior belief to verify or correct, that Reaper allows a send
up to +12 dB and Pro Tools the same. Neither could be sourced from Cockos or
Avid. Cockos's own user guide states no send range at all, and the +12 dB for
Pro Tools appears only on Avid's user forum. They are recorded here as
unverified so that a later night does not pick them up from this file as though
they were citations.

**What is sourced, from three vendors:**

- **Ardour: -inf to +6.0206 dB**, and the same law as the channel fader. A send's
  control is built as `Evoral::Parameter (BusSendLevel)`
  (`libs/ardour/send.cc:100-104`) and a route's as `GainAutomation`
  (`libs/ardour/route.cc:173`), and in `ParameterDescriptor`'s constructor
  (`libs/ardour/parameter_descriptor.cc:59-68`) `BusSendLevel` **falls through
  into `GainAutomation`**, so the two differ in one field that puts a mini fader
  in the processor box and in nothing else. The upper bound is
  `Config->get_max_gain()`, which ships at 2.0
  (`libs/ardour/ardour/rc_configuration_vars.inc.h:230`). `to_interface` and
  `from_interface` send both types through `gain_to_slider_position_with_max`,
  while `TrimAutomation` and `MainOutVolume` a few lines below use a plain
  linear in decibels mapping instead: Ardour has two gain laws and a send is on
  the fader's one. The GUI closes it: `MixerStrip::show_send`
  (`gtk2_ardour/mixer_strip.cc:1695`) hands the send's gain control to the same
  `GainMeter` widget the track fader uses.
- **Studio One: -inf to +10 dB**, verbatim in PreSonus's own reference manual:
  "Click-and-drag on the horizontal Level fader to adjust the send level between
  -inf and +10 dB."
- **Mackie 1604-VLZ Pro, the hardware convention: +15 dB** on a channel aux send
  and +10 dB on the aux master, off fully down, unity at a centre detent.

**On a linear amplitude control.** FL Studio does express levels as a linear
amplitude percentage, and Image-Line's manual is explicit that 55 per cent is
-5.2 dB and that +6 dB is 200 per cent, so a 0 to 1 amplitude number with 1.0
at unity is a real convention. But Image-Line documents no send knob taper, and
**no vendor documents a linear taper on a send control, and none has a ceiling
at unity.** Image-Line's own clip gain goes 36 dB above unity. So what is here
is not a different convention: it is the one shape with no precedent anywhere.

**The default for a new send is where the references disagree**, and the
disagreement is the interesting part. Ardour starts an aux send at -inf
(`libs/ardour/internal_send.cc:139-149`, where only a monitor send starts at
unity) and Pro Tools does the same with a preference to change it ("When you
create a new send, its output level is automatically set to -inf", *Pro Tools
Reference Guide 5.3*; the preference is now "Sends Default to -inf" per the
*S6 Guide 3.7*). Studio One, Mixbus and Logic start at 0 dB, and Mixbus pairs
that with an explicit per send on/off switch so a unity default cannot dump
signal until the send is enabled. Cubase makes it a preference and publishes no
factory value.

**Checked rather than assumed**, which is this file's own standing lesson: this
studio already starts a new send at silence. The slider's value begins at zero
and `refreshSends` loads a stored level that begins at zero, so picking a
destination does not open a send. That is Ardour's and Avid's behaviour and it
is already here. Nothing about it is being changed and nothing in the notes will
claim it as new. It does need a test, because it is currently a property of two
defaults agreeing rather than of anything that says so.

**The one place all four vendors agree** is the gesture: double click or option
click a send level resets it to unity. Ardour `set_default_value`, Avid "reset
the Send to 0/unity", Apple "resets the send level to 0 dB", Harrison "restore
it to the default 0dB position".

### What is being built

**The send goes on this project's own fader law, not Ardour's.** `FaderLaw.h`
already fixes unity at three quarters of the travel and the ceiling at +10 dB,
with an exact inverse and a floor of true silence at the bottom of the travel.
Ardour's law puts unity at 0.7818 and its ceiling at +6.02, and importing
198/192/8 would mean two gain laws in one mixer, which is the thing Ardour
itself deliberately does not do. The ceiling that follows, +10 dB, coincides
with PreSonus's documented send maximum and with Mackie's aux master, and that
is a coincidence worth naming rather than a citation.

So:

- `Source/SendLevel.h`, no JUCE: the send's level as a gain coefficient, the
  conversion to and from fader travel through `FaderLaw`, the ceiling, the
  exact silence at the bottom, and the text a send's readout shows and accepts.
- The engine's clamp moves from unity to the law's ceiling.
- The mixer's amount slider carries a position rather than an amplitude, with a
  decibel readout in a text box that takes a typed value, and a double click
  back to unity.
- Nothing changes in the project file. A send is stored as a gain coefficient
  today and still is, so every saved project opens at exactly the level it was
  saved at, drawn in a different place on the travel. That is the property the
  test pins.

### What is deliberately not being done

- **No automation of a send level.** It is standard in every reference and it is
  stored state, which is `Project.h`. Listed for a later night, with the
  convention to match recorded here while it is in hand: Ardour interpolates a
  gain automation in **fader position**, not in gain and not in decibels
  (`interpolate_gain`, `libs/pbd/pbd/control_math.h`).
- **No typed entry on the fader, the pan or the trim**, which is the next night
  in this corner.
- **No second decimal place.** Ardour disagrees with itself here: the generic
  value display prints two decimals and " dB"
  (`libs/ardour/ardour/value_as_string.h`) while the fader's own readout prints
  one and the literal `-inf` (`gtk2_ardour/gain_meter.cc:568-589`), and a send
  goes through both. One decimal is chosen, because that is what the reference a
  user actually reads on a fader shows, and because this studio's strip readout
  is already one decimal.

### What the audit found, and the one that was shipping-breaking

Mutation testing came back 27 of 27 caught with no survivors, which is the
number that should have been suspicious rather than reassuring: every one of
those mutations was inside `SendLevel.h`, and `SendLevelTest` tests
`SendLevel.h` and nothing else.

**The `auditor` agent, which did not write any of this, found that the whole
above unity half of the change was a mute.** `SendTap::levelTarget` is what
every send's ramp target goes through, on playback and in a bounce, and it
opened with

```cpp
if (! (sendLevel >= 0.0 && sendLevel <= 1.0))
    return 0.0;
```

so every level above unity was read as a number the function could not make
sense of and returned as silence. Walked through with the real headers:
position 0.76 reads 0.4 dB, stores 1.047, and arrives at the bus as 0.0.
Position 1.00 reads 10.0 dB and arrives as 0.0. The readout went on printing
the figure, nothing errored, nothing clicked, and the destination's meter read
nothing. Saved and reopened, the project is still silent.

It is the exact case the header, this entry, the pull request and the new
tooltip were all written around: a post fader send on a track pulled 10 dB down
has lost 10 dB of reverb, and pushing the send up to put it back would have
removed the reverb entirely.

**The shape of it is this project's own, and worse than the fault.** Two test
programs in this repository asserted opposite answers to the same question and
both passed. `SendTapTest` asserted that "a level above unity reads as silence,
not as unity" and `SendLevelTest` asserted that "a send can no longer be pushed
above unity, which was the fault". Nobody reconciled them, because each file
tested its own header and the question lived between them.

Two further things in it worth keeping:

- **A float ceiling is not the ceiling.** The fix's first form compared against
  `SendLevel::maxGain()`, and an insert's send level is an
  `std::atomic<float>`: the nearest float to the ceiling is 3.1622776985168457
  against the ceiling's 3.1622776601683795, so a send pushed to the very top of
  its travel stores as a number larger than the ceiling and would have been
  refused and silenced at the one position the control makes easiest to reach.
  The bound is `SendLevel::storedCeiling` now, a literal pinned to
  `(double) (float) maxGain()` by an exact check, and it is a literal because
  the audio thread compares against it and `maxGain()` is a `pow`.
- **The slider having no step made it worse.** A readout of `0.0` covers dB in
  [-0.05, 0.05], and the upper half of that window is a gain above one, so
  dragging until the readout said `0.0` was close to a coin flip between unity
  and silence. Only the double click, which lands on exactly 0.75 where the law
  gives exactly 1.0, was reliably audible.

The solo closure's `sendCarriesAudio` tests `level > 0.0f`, which the audit
flagged as a secondary symptom: it believed a send above unity was live while
it carried nothing. With the level passing through it is consistent again and
needs no change, which is worth recording so a later reader does not go looking
for a fix that should not exist.

**Four prose faults, three of them in this file or the pull request.** This
project counts a wrong figure in a comment as a fault, so they are listed:

- The pull request body still carried the "about nine pixels" claim this entry
  had already corrected. Recomputed independently by the audit: 25.6 pixels of
  90, not nine.
- `MixerComponent.h`'s comment said `-inf` was the one figure the readout
  prints that does not come back. It is the one that does, exactly. The figure
  that does not is `-90.0`, and `SendLevel.h` says so at length a few lines
  away, so the comment pointed a reader at a header that contradicted it.
- The layout comment's "a mixer at any ordinary width leaves 70 or more of
  track" holds only above a window of about 1190 pixels, which it did not say.
  Between roughly 1000 and 1190 the track is 30 to 69.
- `SendLevel.h` argued for normalising a printed `-0.0` partly on there being
  "no sense in one mixer printing a level two ways", and the strip's own fader
  readout prints `-0.0` with a plain `%.1f`. The header names the gap now and
  leaves it to the night that gives the fader a typed readout, rather than
  reaching into the fader's printing from a change about sends.

**And the parser accepted three forms the header claimed it refused**, because
`strtod` reads more than the header accounted for: `0x10` as hexadecimal, and
`+ 6` with a space inside the figure, both now refused by hand, while `1e2` and
`infinity` are left alone as figures somebody could mean and pinned as such.

The audit also checked, and confirmed, the things it was asked to doubt: the
two conversion call sites in the mixer are the right way round and round trip
bit exactly through a `float`; nothing was added to the audio thread; no new
state reaches the project file; playback and export share `routeSends` and
`latchGainRamps`; and every other reader and writer of `sendLevel` was
enumerated, with `SendTap.h` the only one that assumed 0 to 1.

The regression check is in `SendLevelTest` rather than in `SendTapTest`,
deliberately: it asserts that a level the engine's clamp allows survives
`SendTap::levelTarget`, at both ends and through a float, so the file that
knows what the control can reach is the file that checks the rest of the mixer
accepts it. `send-level-mutations.py` runs both test programs against every
mutation now, for the same reason.

## 2026-12-15: a plugin that changes its own latency, which nothing here was listening for

### What was looked at

Ten pull requests are open, all of them the hardening lane's, and between them
they hold `Project.h`, `MainComponent.cpp`, `PlaylistComponent.cpp`,
`PianoRollComponent.cpp`, `Meter.h`, `SongLength.h`, `LatencyGraph.h`,
`Envelope.h`, `Punch.h`, `NoteSelection.h`, `TruePeak.h`, `LoudnessMeter.h`,
`Spectrogram.h`, `Fx/Svf.h` and `Fx/BellMatch.h`, with #115 opened against
`ClipResampler.h`. `Project.h` and `MainComponent.cpp` held is the same
constraint the 12-12 entry worked under, and it rules out every candidate that
adds stored state or a menu item.

| Candidate | Verdict |
|---|---|
| **A plugin that changes its own reported latency while it is loaded** | **Chosen.** Nothing in `Source` subscribes to a latency change notification, so the compensation goes stale and stays stale. See below. |
| A compressor, which the effects suite does not have at all | **Rejected on the lane rule rather than on merit, and it is the biggest single gap in the studio.** `Fx/Svf.h` and `Fx/BellMatch.h` are held by #55 and #66, so `Source/Fx` is not clear. It wants its own night, from the published ratio and knee definitions, the moment that directory is free. |
| Loudness normalisation on export | **Deferred, seventh night, on the same hold.** `ExportJob` takes its depth and dither as constructor arguments at `MainComponent.cpp:3204`. |
| A per strip delay to time align two microphones | **Deferred, seventh night.** Still `LatencyGraph.h`, still held by #72. |
| A subgroup, an insert feeding another insert | **Deferred.** The routing is stored state, which is `Project.h`. |
| A per send panner | **Deferred.** `SendTap.h` is free, a send's state is not. |
| Typing an exact decibel value into a fader, which every studio allows | **Listed rather than rejected, and it is free on files.** Every slider in `MixerComponent.h` is `NoTextBox`, so a level can only be dragged, and `FaderLaw.h` already has the position to decibel mapping a text box would need to invert. It loses tonight on consequence: it is a convenience, and tonight's is a correctness fault that cannot announce itself. |
| Export to FLAC or MP3 | **Rejected for tonight.** `ExportJob` writes WAV only and this is a real gap for somebody sending a mix to somebody else, but the format choice is raised in the export dialog, which is `MainComponent.cpp`. MP3 also wants a third party encoder, which the lane rules out. |

### What was chosen, and why

**A plugin can change its own latency while it is loaded, and this studio never
finds out.** `AudioEngine::updateLatency` reads `getLatencySamples()` at
`AudioEngine.cpp:453`, and it is called only when somebody loads, removes,
replaces or bypasses a plugin, moves a channel, changes a send or splits a
channel's buses. Nothing in `Source` implements `AudioProcessorListener` for
this: `grep -rn audioProcessorChanged Source/` finds two handlers in
`MainComponent.h`, `ParamRecorder` and `EditWatcher`, and both have an empty
body for it.

So the sequence that breaks it is ordinary use. Switch on oversampling in an
equaliser, turn up the lookahead on a limiter, put a linear phase filter into
linear phase mode, change a preset on a plugin that happens to report a
different latency, and that insert now holds its audio back by a number of
samples the compensation does not know about. The graph is still computed from
the old figure, so that track plays late against every other track, and it
stays late until somebody happens to bypass something, which recomputes it by
accident.

**That is the exact fault class `CLAUDE.md` names as the one least able to
announce that it is wrong.** Nothing errors, nothing crackles, nothing on
screen changes: tracks just sit a few milliseconds apart, and the number of
milliseconds depends on which plugin setting was touched, which is maddening to
diagnose from a bug report. It is also the fault the Latency section of that
file was written about, and the one remaining way into it that the file does
not cover, because every path it does enumerate is a path the studio itself
takes.

**It matters to this owner specifically.** A guitar and a vocal through two
inserts, with any modern equaliser or limiter on either, is the whole setup,
and the oversampling switch on such a plugin is a thing somebody reaches for
while mixing rather than a corner case.

### Where the behaviour came from

Researched by the `dsp-researcher` agent from the SDK headers and from a
shipping host's source, not from memory. The full report with the quotes is in
the pull request. The findings that decided the design:

- **VST3 defines the notification and sanctions the interruption.**
  `kLatencyChanged = 1 << 3` in `pluginterfaces/vst/ivsteditcontroller.h`, and
  `IAudioProcessor::getLatencySamples`'s own comment says that if the latency
  changes during use "the plug-in has to inform the host by using
  IComponentHandler::restartComponent (kLatencyChanged), this could lead to
  audio playback interruption because the host has to recompute its internal
  mixer delay compensation". So a glitch at the moment of the change is in the
  standard rather than a defect, and a host that recomputes is doing the
  specified thing. The portal's hosting FAQ lists `kLatencyChanged` among the
  four flags it "highly recommends" a host implement; not implementing it is
  conforming, and is what this studio has today by accident rather than by
  choice.

- **The specification's remedy is not the one the industry uses, and following
  the specification here would be a mistake.** `kLatencyChanged`'s own comment
  says "The host has to deactivate and reactivate the plug-in, then afterwards
  the host could ask for the current latency". Ardour implemented exactly that
  and reverted it six weeks ago, in `b358f40`, 18 November 2026: "This follows
  JUCE lead, and not the official VST3 standard which requires re-activating
  the plugin when its latency changes. As it turns out, many plugins, incl. all
  rust programmed nih_plug cause crashes, since they, incorrectly call
  restartComponent from a custom thread (not the GUI message thread), and
  recurse. Furthermore every call to setActive() results in another call to
  restartComponent." JUCE's VST3 client does not deactivate either: it calls
  `setLatencySamples (processor->getLatencySamples())` on a live plugin
  (`juce_VST3PluginFormatImpl.h:3552`). This studio re-queries and does not
  reactivate, which is a deliberate departure from the written standard, for
  the reason above, and the comment says so with the commit hash in it so that
  a future reader does not read it as an oversight and fix it.

- **The notification may arrive on the audio thread.** JUCE's own header is
  explicit, `juce_AudioProcessorListener.h:152`: "IMPORTANT NOTE: This will be
  called synchronously, and many audio processors will call it during their
  audio callback. This means that not only has your handler code got to be
  completely thread-safe, but it's also got to be VERY fast, and avoid
  blocking. If you need to handle this event on your message thread, use this
  callback to trigger an AsyncUpdater." Ardour hit this in practice and fixed
  it in `423a921`: BlendEQ calls `restartComponent (kLatencyChanged)` from
  inside its own `process`, which deadlocked Ardour's process lock. So the
  handler here stores and defers, and takes no lock at all.

- **The flag lies in both directions, and the one that matters is the false
  positive.** `AudioProcessor::updateHostDisplay()` defaults to
  `ChangeDetails::getDefaultFlags()`, which sets `latencyChanged = true`
  unconditionally, so any plugin that calls it after a preset load or a
  parameter rescan claims a latency change that did not happen. The flag is a
  reason to go and look, never an assertion that the value moved.

- **Hosts coalesce and defer rather than recomputing inline.** JUCE coalesces
  at the VST3 layer by OR-ing flags into an atomic and hopping to the message
  thread (`ComponentRestarter`, `juce_VST3Common.h:1624`, commented "Ensures
  that a 'restart' call only ever happens on the main thread"). Ardour
  coalesces again at the session layer: `Session::queue_latency_recompute`
  increments a counter and wakes a background thread, which drains it with
  `fetch_and (0)` and sleeps a millisecond if more arrive while it works.

- **Ardour skips the recompute entirely while recording**, and the stated
  reason is that it moves the capture offset. This studio reached the same
  conclusion independently: `RecordAlign.h` latches its figure once when
  recording starts, the way Ardour refuses an alignment change while a
  `DiskWriter` is running, because a figure that moved partway through a
  capture would put a join in the middle of a performance. That is the
  strongest corroboration in the report, and the deferral it implies is built
  rather than noted.

- **Apple's position is the opposite of Steinberg's**, and is recorded here so
  that nobody reconciles them later: `AUAudioUnit.latency` says "a latency that
  varies with parameter settings, including bypass, is generally not useful to
  hosts... If an algorithm has a variable latency, it should be adjusted
  upwards to some fixed latency within the audio unit." VST3 governs here,
  because this studio hosts VST3.

### The finding that changed the design, which was in this codebase rather than in the research

**Every recompute clears every delay line, so comparing before recomputing is a
correctness requirement and not an optimisation.** `LatencyDelay::prepare`
calls `reset()` unconditionally, on every call, whether or not it resized
anything, and `updateLatency` calls `prepare` on every channel align, every bus
align, every insert align and every send align each time it runs. `reset()`
clears the ring and zeroes the write position, so a recompute punches a hole of
up to the delay's length in every compensated path in the mixer.

That is tolerable today because `updateLatency` only runs when the user has
just done something that interrupts the audio anyway. It is not tolerable
behind a notification that a plugin can raise whenever it likes, and raises
spuriously: a plugin calling bare `updateHostDisplay()` once a preset change
would otherwise drop a block out of the whole mix for no reason at all.

So the watch keeps the latency figure it last fed into the graph, per slot, and
a report that does not move any of those figures does nothing whatsoever. The
comparison is what makes it safe to listen at all.

### What it merged as, and why no release follows

Merged as #116 at 10:46Z with all four CI jobs green on the commit that
shipped: `tests`, `windows-latest`, `ubuntu-latest` and `macos-latest`. The
local sanitized suite is 65 of 65 programs.

Green on `main` rather than on an ancestor of it, which was checked rather
than assumed: the squash commit `b3c1dc2` has a byte identical tree to
`f146cdf`, `d4a127b`, so the green run above is a green run on exactly what is
on `main`. The prose commit after it differs only in `RELEASE_NOTES.md` and
this file, neither of which any platform build compiles or `Tests/run.sh`
reads, which is the same argument the v0.13.0 entry makes.

**One process slip, recorded so the next run does not repeat it.** That prose
commit went out without `[skip ci]`, which the two prose commits before it both
carry, so it queued a full three platform build for two Markdown files and left
two redundant runs sitting on `main` behind the merge. Nothing is wrong with
the tree; the convention is just there to not spend twenty minutes of runner
time on prose, and the commit carrying this paragraph uses it.

**No release tonight, and the reason is the span rather than the change.**
`git rev-list --count v0.13.0..HEAD` is six, over four days, and v0.13.0 went
out on 2026-12-11. Two of those six are things the owner would notice, the
effect move on the 12th and this one. That is not the shape of span the
standing question at the top of this file is about: that question exists
because work was sitting unreleased for weeks, and it was answered four days
ago by cutting v0.13.0. The release note is written and merged, so whoever
does cut the next one finds it waiting rather than having to reconstruct it.

### The audit, which found no fault in the code and four in what the code said

Worth recording because the pattern is now three for three in this corner of
the engine. The `auditor` agent could not break the watch logic, the index
mapping, the listener lifetime, the memory ordering or the agreement between
the gather and `updateLatency`. What it found was four comments claiming more
than the code delivered, which is exactly what `CLAUDE.md` says has shipped
from here twice before.

The worst was load bearing. The note above the recompute said "nothing in here
allocates while the lock is held". The gather genuinely cannot, and the scratch
is sized in the constructor, but `updateLatency` is called eleven lines down
and `LatencyDelay::prepare` reallocates its ring whenever the widest delay in
the graph grows. A plugin raising its reported latency is precisely the input
that makes it grow, so **the feature's own motivating case is the allocating
one**: a limiter switching on 4096 samples of lookahead reallocates every align
in the mixer with the graph lock held. The allocation is not new and this
change does not make it worse, and `CLAUDE.md` already accepts it as "a chance
of a dropped block every time somebody clicks a bypass button". The fault was
that the one note somebody reads before adding anything else to that critical
section said the expensive part was not there.

The second was the same shape. Both the watch and the engine said only the
message thread ever touches the watch. The export thread writes all 152 entries
twice per bounce, through `updateLatency`, and what makes that safe is the
graph lock rather than confinement. The true invariant is two sentences and is
now written as two, because the shorter one invites exactly the fault the
header is about: somebody reads a figure out for a diagnostic display without
the lock and gets a torn read with no symptom.

The third claimed a proof it does not have. Losing the race against
`renderOffline` needs this thread descheduled for longer than that function's
own 60 ms sleep, which is unlikely and not impossible, so the guard narrows the
exposure without closing it. It also said a waiting message thread burns a
core, and `juce::SpinLock::enter` yields after twenty spins.

Two behaviour changes came out of it. **A take now means a MIDI take as well as
an audio one.** Nobody could show harm, because a MIDI take's timing comes from
the transport rather than from the delay lines, but `applyFxMove` refuses a
move during either and cites the same paragraph of `RecordAlign.h` to say why.
Two places making one argument should reach one answer. **And the index
arithmetic moved into `PluginLatencyWatch.h`**, where the test reaches it at
every size from 1 to 20 inserts: it was sitting in a header no test can compile,
and a collision there would make two plugins share one figure, so one could
change its latency and be compared against the other's. That is the fault
`Synth/ModMatrix.h` exists to prevent, and it had been left in the one place
nothing could check it.

The research's own citation of `juce_VST3PluginFormatImpl.h:3528` was also
wrong by 24 lines and is corrected above. Everything else quoted from JUCE,
VST3 and Ardour was verified against the real headers and repositories.

### Mutation testing

39 mutations, 39 caught, no survivors, every broken copy compiled with the
sanitizers exactly as `Tests/run.sh` has them. Six die as a heap overflow or a
checked subscript rather than as a wrong number, which is the harness strength
point `CLAUDE.md` makes: a plain `-O2` harness would have called those
survivors.

Three of the 39, the layout faults, fail to build because the `static_assert`s
refuse them before the program runs. **That was checked rather than assumed to
be a catch**: the mutated header was compiled against a copy of the test with
only the `static_assert`s removed, and the randomised layout sweep reports 5970
failures on its own. The assertions are not carrying them.

### What is deliberately not built, named rather than left to be found

- **The delay change is not de-clicked.** Ardour's `DelayLine` fades out over
  128 samples, inserts silence and fades in when the delay grows, and
  crossfades over 128 when it shrinks (`libs/ardour/delayline.cc`,
  `#define FADE_LEN (128)`). This studio clears the line instead, which is what
  it already did for every other recompute, and what VST3's own comment says to
  expect. Not built tonight because it belongs in `LatencyDelay.h` as its own
  change with its own measurement of what "no click" means, and because
  shipping the notification without it still turns a silent misalignment into
  an audible one at the moment the user caused it, which is the right way
  round. **Named as the next thing in this corner.** The 128 is Ardour's choice
  and not a standard, so whoever builds it should say that in the comment
  rather than implying a source.
- **Nothing polls.** Ardour does not trust the notification alone: it re-reads
  on `activate()` because plugins exist that change latency without notifying
  (`b8b232c`), and `PluginInsert::connect_and_run` compares the latency at the
  end of every process block. A poll is strictly more robust and it is a read
  of a plugin's state from the audio thread, which this studio does not do. The
  notification plus the existing recompute on load, replace and bypass covers
  every plugin that conforms, and a plugin that changes latency silently is
  left to the next change in this corner rather than papered over with a poll
  nobody tested.
- **No reactivation**, for the reason above.

## 2026-12-12: reordering an effect, and the automation that addresses it by slot number

### What was looked at

Nine pull requests are open, all of them the hardening lane's, and between them
they hold `RELEASE_NOTES.md`, `Project.h`, `MainComponent.cpp`,
`PlaylistComponent.cpp`, `PianoRollComponent.cpp`, `Meter.h`, `SongLength.h`,
`LatencyGraph.h`, `Envelope.h`, `Punch.h`, `NoteSelection.h`, `TruePeak.h`,
`LoudnessMeter.h`, `Spectrogram.h`, `Fx/Svf.h` and `Fx/BellMatch.h`. `Project.h`
and `MainComponent.cpp` being held is what shaped tonight: almost every feature
that adds state or a menu item needs one of them.

| Candidate | Verdict |
|---|---|
| **Moving and reordering an effect inside a mixer insert's rack, and moving one to another insert** | **Chosen.** There is no way to reorder an effect at all. The only operations a slot offers are add, open, replace and remove, so putting a compressor in front of a reverb that is already loaded means removing the reverb and loading it again, which throws away every setting it had. Reordering is a drag in all eight studios researched. It needs no new project state and no menu in the window, because `MixerComponent` already holds the engine and the project and already calls the engine directly for bypass. |
| Loudness normalisation on export | **Deferred, sixth night, on the same hold.** `ExportJob` takes its depth and dither as constructor arguments at `MainComponent.cpp:3204`, and a target would be a third. Still the best candidate the moment that file is free. |
| A per strip delay to time align two microphones | **Deferred, sixth night.** Still `LatencyGraph.h`, still held by #72. |
| A per send panner | **Deferred.** `SendTap.h` is free but a send's state lives in `Project.h`. |
| Speaker set switching, A/B/Alt | **Deferred.** Needs a stored calibration, and the one route from a stored preference to the engine is `preferenceActions()` in `MainComponent.cpp`. |
| A tail length on the bounce, settable the way Reaper's is | **Rejected as a gap: the backlog would have been wrong again.** `ExportJob` already passes four seconds of tail to `renderOffline`, so a reverb is not cut off. Making the four seconds settable is a preference, which is the held file again. Recorded because the 11-18 entry's lesson keeps earning its place: check the code before trusting a deferral, and check it before trusting an absence. |
| Copying an effect rather than moving it, which is Alt-drag everywhere | **Rejected for tonight, with the reason being a fact about this codebase rather than a preference.** A copy needs a second instance created from the plugin description and its state copied into it, and plugin creation lives in `MainComponent`/`PluginManager`, not in the mixer. Move needs no creation at all: the instance itself changes hands, so its settings, its editor window and its parameter pointers all survive for free. |

### What was chosen, and why

**The studio cannot reorder an effect, and the reason it is worse than it
sounds is that the only way to do it loses the plugin's settings.** Order is
most of what an effect chain is: a saturator in front of a filter and a filter
in front of a saturator are different sounds, which is the whole reason
`Fx/Saturator.h` and `Fx/Svf.h` are separate units. Somebody mixing reaches for
this several times an hour, and here it is remove, re-add, and dial the plugin
in again from nothing.

**And the thing that makes it a correctness job rather than a convenience: an
automation curve and a modulator routing address an effect parameter by
`(insert, fxSlot, paramIndex)`.** So a plugin that changes slot leaves every
lane aimed at it pointing at whatever now sits in the old slot. That is the
fault `Synth/ModMatrix.h` exists to prevent, in its own words: losing a routing
is a patch that is less than it was, redirecting it is a patch that is wrong,
and the second is much worse because nothing about it looks broken. A move that
did not carry the lanes with it would silently put the filter envelope on the
reverb mix.

### Where the behaviour came from

Researched from the manufacturers' own manuals. The per host table and the
quotes are in the pull request; the decisions they settle are here.

- **The drop on an occupied slot is an insert and shift, not a swap and not a
  replace.** Seven of eight references describe a drop as landing between
  items with the rest shifting. Steinberg is the one that states it for a rack
  shaped like this one, positional and numbered with gaps allowed, in the
  Nuendo and Cubase Operation Manual under "Rearranging Insert Effects": "The
  insert effect is removed from the source slot and placed on the destination
  slot", and "If the destination slot already contains an insert effect, this
  effect is moved to the next insert slot". Apple says the same for the within
  strip case in the Logic Pro 9.1.6 manual: "The effects below the drop
  position (new slot) are shifted down by one".
- **Swap has no documentary support anywhere.** The only manual sentence
  containing the word is Logic 9's, about a move to an **unused** slot, and the
  same manual rules it out for its other case: "replaced, not swapped". Worth
  recording because a swap is the obvious thing to write for a positional rack
  and it is what nobody does.
- **Replace is Pro Tools' rule and only Pro Tools'**, documented in the Plug-In
  Inserts help as "Dragging an insert on top of an existing insert will replace
  it and any automation". Not followed here: with no instance duplication in
  this build and no undo of the gesture, a mouse slip would destroy a plugin
  and its automation.
- **An empty slot drop is a plain move and the rack does not close the gap.**
  Steinberg's sentence above says only that the effect is removed from the one
  and placed in the other. Image-Line's FL Studio manual confirms gaps are the
  user's to manage, with separate menu commands "Insert slot..." ("Inserts an
  empty slot above the current slot") and "Delete slot...".
- **Automation follows the plugin.** The only host that documents it documents
  it plainly, in Avid's Plug-In Inserts help: "Inserts that are moved or
  duplicated retain their original settings and automation", for a move "to a
  different position on the same track or a different track". Apple agrees for
  the one shift case it describes, where inserting a Channel EQ pushes
  everything down and Logic will "redirect their automation data accordingly".
  Cubase, Studio One, Live, Ardour and FL Studio say nothing at all about it.
- **A move to another insert is standard**, in six of the eight, and in five of
  those the target is the other strip's slot rather than its header.
- **The menu wording comes from the only host that documents a menu.**
  Image-Line's manual names them "Move Up" ("Moves the effect one slot up") and
  "Move Down", one slot per invocation.
- **Nothing in any manual says whether a reorder is undoable, whether latency
  compensation is recomputed, or what a cascade does when it reaches the last
  slot of a fixed size rack.** Said plainly rather than filled in. The last of
  those is decided below and marked as a choice.

### What was decided where the references do not reach

- **Room is made by sliding the run of occupied slots between the destination
  and the first free slot in the direction of the slot being vacated.** Cubase's
  sentence is a single step downward, and it is silent about which way to push
  when the drag goes down the rack, about a cascade that meets a second occupied
  slot, and about a rack with no room below at all, which an eight slot rack
  meets far sooner than its sixteen.

  Sliding toward the slot the plugin is leaving agrees with Cubase for every
  upward drag, agrees with the five list shaped studios for both directions, and
  can never fail inside one rack, because that slot is itself the room.

  **It is also the only one of the candidate rules that makes a downward drag
  do anything.** The first version of the header looked for the nearest free
  slot in either direction instead, with ties going downward, on the argument
  that moving the fewest plugins means remapping the fewest automation lanes.
  Dropping A, in slot 1, onto slot 2 where B sat then pushed B down to slot 3
  and left A at 2, so the rack came out as A then B: A was in the slot it was
  dropped on, every count and conservation property held, and the order, which
  is the entire point of the gesture, had not changed. The test's there and back
  sweep failed on 377 racks and is the only thing that said so. Recorded because
  the wrong rule is the one that sounds more careful.

  A move between racks has no vacated slot in the destination to aim at, so
  there the run slides downward, which is Steinberg's documented direction, and
  upward only when the rack has room but none of it below.

- **A move to another insert is refused when the destination rack is full**,
  rather than displacing a plugin out of it. Nothing documents the full rack
  case, and displacing would destroy an instance and its automation on a mouse
  slip, which is the one outcome no manual describes and nobody would expect.
- **The gesture is refused while recording**, which is the one restriction Avid
  documents on it: "Plug-ins cannot be moved or duplicated during recording".
  It protects the same thing `RecordAlign.h` latches its figure to protect.

### What was built

`Source/FxMove.h`, with no JUCE in it: the rack arithmetic and the address
remap, as one plan that the engine applies and the project reads. `AudioEngine`
keeps only the part that needs JUCE, which is swapping the prepared slots under
the graph lock and recomputing the compensation.

### Knowingly shipped with this, and it is the one thing to read before the
### next night in this corner

**Undo does not reach the rack, so it does not reach the remap either.** A
move rewrites the automation and modulator addresses in the project, which are
undoable state, while the rack itself is engine state and has never been in the
undo history, exactly as loading and removing a plugin have never been. So an
undo that crosses a move restores the addresses from before it against a rack
that is still arranged after it, and a lane whose old slot now holds a
different plugin is redirected onto it.

Two things keep that from being a reason to hold the feature, and both are
worth stating rather than assuming.

The hazard is **structural and already here**, not introduced tonight: an
address names a slot, and slot occupancy is not undoable, so removing a plugin
and loading a different one into the same slot already redirects every lane
aimed at it, with no undo involved. Carrying the lanes through a move strictly
reduces the number of ways a lane ends up on the wrong plugin.

And the real fix is the one the research arrived at independently from this
project's own rules: **an automation target should address a plugin instance by
a stable id rather than by a slot number**, which is the discipline
`Synth/ModMatrix.h` already uses for modulation routings and `PanOneParams.h`
for knobs. Then a move needs no remap, an undo cannot disagree with the rack,
and an id nobody recognises drops the lane rather than redirecting it, which is
the right way round. It needs a field in `AutoTarget`, so it needs `Project.h`
and a file format version, and both are held tonight. That is the next night in
this corner.

### What the audit found

Ten findings, and the first two are the reason this project does not merge
anything in this corner without one. Both are in the JUCE facing half, which is
the half no test here can reach and no compiler in this sandbox can see.

**The feature could not be reached at all.** The move menu was opened from a
right click test inside the slot row's `onClick`, which is false on Windows and
Linux and true on macOS only for ctrl+click. `juce::Button::mouseUp` passes its
own event modifiers down to `clicked (const ModifierKeys&)` and then calls
`onClick` with nothing, and every platform peer clears the mouse button bits
out of the global modifiers before the mouse up is dispatched:
`withoutFlags (rightButtonModifier)` in `juce_XWindowSystem_linux.cpp`,
`updateModifiersWithMouseWParam` before `doMouseEvent` in
`juce_Windowing_windows.cpp`, `withoutFlags (getModifierForButtonNumber (...))`
in `juce_NSViewComponentPeer_mac.mm`. The event survives because
`Component::internalMouseUp` builds it from the modifiers saved before the
release. The rows are a small `juce::TextButton` subclass now, overriding
`clicked`, which is handed the real ones.

Two things about it worth more than the fix. The comment above the guard cited
the arm and monitor override buttons on the strip as the precedent for the
idiom, and **four older uses of it in this same file are no-ops for the same
reason**: `MixerComponent.h`'s solo, arm and monitor override handlers and the
control room's dim button. The first three are harmless, since what they guard
against cannot happen through them either; the fourth makes the dim amount menu
reachable only by ctrl+click on macOS. Left alone tonight because they are
somebody else's lane and not this change, and recorded here so they are not
rediscovered one at a time. And the thing the guard was written to prevent does
not exist: the rows are children of `MixerComponent`, which has no `mouseDown`
and adds no mouse listener to them, so nothing was competing for the click.

**The remap was written into the project and never handed to the engine.**
Automation runs off `AudioEngine::Snapshot`, which holds copies of every
target, and the only thing that rebuilds it is `pushArrangement` off
`project.changed()`. `edited()` marks the project dirty and retitles the
window, which is all the mixer has ever needed, because everything else it
writes is engine state. So the project was right and the engine was a move
behind: a lane on the effect that had just moved drove whatever arrived in the
slot it left, every block, for as long as it played. The worst part was how it
healed. The next unrelated edit anywhere pushes the arrangement, the lane snaps
onto the right plugin, and whatever the curve did to the other one in the
meantime stays. `moveFx` calls `project.changed()` now.

**The undo gap is sharper than the section above says**, and the audit is right
about it. There is no undo step for a move, because `edited()` does not reach
`commit()`. So the **first** Ctrl+Z after a move, including one aimed at an
edit from well before it, pops the pre-move state, restores the old addresses
and pushes them into the engine, while the rack does not move. The user sees an
undo that did nothing and gets every lane on that insert one slot wrong,
attributed to an action that had nothing to do with it. Still shipped, for the
reasons in the section above, and the owner facing notes say so plainly rather
than leaving it to be found.

**A move to another insert landed in the lowest free slot**, which the comment
called an append. It is not: the master with slot 1 empty and an EQ in slot 2,
which is exactly what a downward reorder of the master's own rack leaves
behind, took a limiter in front of the EQ. It lands after everything in the
rack now, falling back to the lowest gap only when there is no room after the
last effect.

**The header claimed the chosen slide rule moves the fewest plugins.** The
audit measured it over all 7168 reorders of an eight slot rack that do
anything: the rejected nearest gap rule emits fewer shifts in 334 of them, six
against one in the worst case. Since every shifted plugin is a lane to remap,
the rule chosen is the more expensive one on the measure that matters most
here. It is still the right rule, for the order it gives, and the comment now
says that instead. A justification that is present, plausible and wrong, which
is the thing `CLAUDE.md` is most emphatic about, two entries after the last
time.

**One of the four properties the test's own banner leads with could not
fail.** "Nothing outside the span moves" skipped exactly the slots the plan
names, and the applier only ever writes those, so it was a restatement of the
applier. Measured against all 23 mutations with every other message silenced:
it caught none. It is bounded against what the user asked for now, the slots
from and to, rather than against the plan, which a rule sliding the wrong way
or one slot too far breaks.

**The modulator half of the remap is defence, not a fix.** No modulator can
name an effect slot: `Project::assignModulation` writes `channelParam` and
`AudioEngine::applyModulation` reads nothing else. Three comments and this
entry claimed a move would otherwise redirect a modulator routing. Corrected
where they said it; the pass stays, because it costs nothing and is what stops
this becoming a hole the day modulators reach an insert.

**A refused move said nothing.** Choosing Move Down mid take did nothing and
gave no reason. The menu now says why, in a disabled item, rather than
offering items that will be silently refused.

**Knowingly shipped, both found by the audit and both needing a held file:**

- **An asynchronous plugin load can overwrite a moved effect.** `loadFx` in
  `MainComponent.cpp` captures its insert and slot and completes seconds later,
  so loading a slow plugin into slot 2 and moving an effect there while it
  loads ends with the moved effect destroyed and its lanes on the new arrival.
  If what moved there was a missing plugin, its saved state is erased. The
  closure's assumption is older than this change, since two loads into one slot
  race the same way, but a move is a second gesture that can reach it. The fix
  is a check in that callback that the slot is still empty, and the file is
  held by #77.
- **A cross insert move leaves the automation clip on the source insert's
  playlist track.** The lane plays correctly, because the engine applies it by
  target, but it is drawn under the wrong strip's track and that track's
  automation menu no longer offers the moved plugin's other parameters. Lanes
  live on tracks and tracks carry an insert, so following the move means moving
  a clip between tracks, which is `Project.h` and the playlist.

**And one comment describing a state that cannot occur**: the local that
carries the leftovers out from under the graph lock was said to be holding the
previous plugin's buffer, and a slot with no plugin owns no allocation, because
`setFx` moves empty ones in as it empties a slot. The code is right to be
conservative and the comment says why for the real reason now.

**What the audit checked and found sound**, which is worth recording because it
is most of the change: the rack arithmetic against an independently written
list reorder model over all 8192 reorders; lift first and the aliasing of
source and destination for a reorder; `remap` being injective, so the missing
plugin table cannot drop an entry; nothing allocated or freed under the graph
lock, traced through `std::swap`'s own temporary and the real 9.0.3
`AudioBuffer`, `HeapBlock` and libstdc++ vector behaviour; the engine's
validator being unfoolable in either direction, since its occupancy is always a
subset of the mixer's; bypass travelling with the effect and being read before
it is cleared; an open plugin editor surviving, because the window map is keyed
on the instance; playback still matching export, since the change moves state
rather than signal flow and a render holds the lock throughout; and save and
reload after a move being consistent. It also grepped for everything that
addresses an effect by slot rather than trusting the list in the pull request,
and found only the three the change handles plus the async closure above.

### What shipped, and why no release

Merged as `fad9101`. The whole matrix is green on exactly this code: `tests`,
`ubuntu-latest`, `windows-latest` and `macos-latest` all succeeded on the pull
request's run **48962607545**. macOS took 100 minutes against the 24 to 30 the
last two releases took, which is slow runners today rather than anything in the
change: the run on `main` queued behind it and was still compiling the same code
when this was written, having already passed the other three jobs.

**No release.** `v0.13.0` was cut yesterday and this is one commit past it. The
standing question counts the span with `git rev-list --count v0.13.0..HEAD`
rather than from what a session remembers merging, and one user visible change
one day later is not a span. The release note is in `RELEASE_NOTES.md` under a
heading of its own for what comes after v0.13.0, so whoever cuts the next one
has it written. The top summary paragraph was deliberately left alone, because
it describes what is downloadable.

### Deliberately left for later

- **Copying an effect, which is Alt-drag in three of the references.** Needs
  plugin instantiation, which the mixer has no reach into. See the table above.
- **Dragging, as well as the menu.** Every reference's gesture is a drag and
  this ships a menu, on Image-Line's documented precedent, because a popup menu
  is code this sandbox can reason about and a drag and drop interaction across
  a rack and a strip grid is code that is only ever tested by running it. The
  arithmetic and the engine operation are the same for both, so the drag is a
  component change and nothing else.
- **Making the automation path fail safe when an address and the plugin in
  that slot disagree.** The target already remembers `paramName` for display,
  so a lane could be dropped rather than applied when the name in the slot is
  not the one the lane was drawn against. It is the cheap half of the stable id
  fix and it would make every redirect in the paragraph above a loss instead.
  Not done tonight because resolution happens per block in `applyAutomation`,
  on the audio thread, where a string comparison does not belong: it wants
  resolving once when the snapshot is built, which is a change to the
  arrangement push rather than to the mixer.

---

## 2026-12-10: the meter's fall rate, which was a constant per block, plus the hold and the over it never had

### What was looked at

Nine pull requests are open, all of them the hardening lane's, and between them
they hold `RELEASE_NOTES.md`, `Project.h`, `MainComponent.cpp`,
`PlaylistComponent.cpp`, `PianoRollComponent.cpp`, `Meter.h`, `SongLength.h`,
`LoudnessMeter.h`, `TruePeak.h`, `Punch.h`, `NoteSelection.h`,
`LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`, `Fx/Svf.h` and
`Fx/BellMatch.h`. `Source/Synth` and `Source/Fx` are built by hand and out of
bounds whatever the pull requests say.

`Meter.h` being held does not hold this corner, which is worth writing down
because the name suggests otherwise: `Meter.h` is the time signature, and the
level meter is `MeterTap.h`, `AudioEngine::publishMeter` and the bar
`MixerComponent` draws. All three are free.

| Candidate | Verdict |
|---|---|
| **The meter's ballistics, its peak hold and an over indicator** | **Chosen.** Last night's entry named this corner as the next one and named the fall rate as the next thing to look at in it. The fall is a constant per block, so the meter is a different instrument at every buffer size, and there is no hold and no over indicator at all. Every file it needs is free. Daily for this owner twice over: it is how a record level gets set and how a ruined take gets noticed. |
| Automation recording, with Pro Tools' Touch and Latch modes | **Still the strongest candidate in the project and still blocked twice over.** `AutoLane` is in `Project.h` and the commit discipline is in `MainComponent::changeListenerCallback`. Both held, a third night running. |
| A per send panner | Deferred, third night. `SendTap.h` is free and nothing holds it. It loses again on how often it is reached. |
| Mix groups, with Ardour's relative gain linking | Free on files, real on merit, and it wants its own night with the sources read. Listed rather than rejected, same as last night. |
| Pitch shift on an audio clip | The ratio is per clip, which is `Project.h`. Deferred on that file, not on merit. |
| Subgroup buses | Needs `LatencyGraph.h`, which #72 holds. |
| Loudness normalisation on export | Deferred, eighth night. `ExportJob` still takes its depth and dither as constructor arguments in `MainComponent.cpp`. |
| Markers and a tempo map | Still `Project.h`, still bigger than one night. |
| A compressor | Still the largest missing effect and still out of lane. |

### Why this is worth a night

`AudioEngine::publishMeter` is two lines:

```
ctl.peakL.store (std::max (left,  ctl.peakL.load() * 0.9f));
ctl.peakR.store (std::max (right, ctl.peakR.load() * 0.9f));
```

A factor of 0.9 **per block**, which means the fall rate is a function of the
buffer size. At 64 samples and 48 kHz a block is 1.33 ms, so 0.9 per block is
-686 dB/s; at 1024 samples it is -43 dB/s. Sixteen times the rate for the same
instrument, decided by a control in the audio preferences that has nothing to
do with metering. This owner tracks at a small buffer and mixes at a large one,
so he gets both, and the one he gets while setting a level is the one that
falls too fast to read.

There is also no peak hold, so the maximum of a take has to be caught by eye as
it goes past, and no over indicator, so a transient that went over full scale
leaves nothing behind to say that it did. Those are the two things that answer
"was that take clean", and the studio currently answers neither.

### The specification, and the four findings that changed the design

The `dsp-researcher` agent was given six questions and told to read Ardour's
source and the manufacturers' own manuals. It read Ardour at commit `e280ac1`,
the free ITU and EBU primaries, and Avid's, Apple's, Steinberg's, Image-Line's,
Bitwig's and Harrison's own documentation. Four of its findings decided the
design and two of them reversed what was about to be built.

**There is no standard for any of this, and the Ardour manual says so in as
many words**: "There are conventions for fall-off-time and peak-hold, but no
exact specifications." The standards that do specify a return time, IEC
60268-10's Types I, IIa and IIb and EBU Tech 3205, specify it for a quasi peak
programme meter, which is a different instrument from a dBFS sample peak
meter. So the header says plainly that the numbers are borrowed from peak
programme meter practice rather than mandated by anything, which is what
CLAUDE.md asks for where a standard genuinely does not exist.

IEC 60268-10 and IEC TR 60268-18 are both paywalled and were not read, which
leaves the existing note in `MeterTap.h` standing. The citable primaries for
the ballistics are free ones: **ITU-R BS.645-2 Annex 2 Table 1**, which
tabulates each national instrument with its IEC type and its fall back, and
**EBU Tech 3205-E clause 3.10**, which states the EBU instrument's return time
directly. DIN 45406 was not obtained either, so the DIN ballistic is cited
through IEC Type I via the ITU table and not from DIN.

| Instrument | IEC type | Published fall back | dB/s | Source |
|---|---|---|---|---|
| German and OIRT maximum amplitude indicator | Type I | 20 dB in 1.7 s | 11.765 | ITU-R BS.645-2 Annex 2 Table 1 item 3 |
| BBC peak programme meter | Type IIa | 26 dB in 3 s | 8.667 | ITU-R BS.645-2 Annex 2 Table 1 item 2 |
| EBU peak programme meter, normal | Type IIb | 24 dB in 2.8 s | 8.571 | EBU Tech 3205-E clause 3.10 |
| EBU peak programme meter, slow | Type IIb | 24 dB in 3.8 s | 6.316 | EBU Tech 3205-E clause 3.10 |

**The unit is dB per second everywhere, and nobody makes it a function of the
buffer size.** Two references publish the unit outright: Reaper's user guide
says its meter decay is "measured in dB/sec", and Ardour's constants carry the
comment "These rates are db/sec". Ardour then multiplies by
`nframes / sample_rate` to get a per block amount, in both of its two
implementations, `meter.cc:111` in the dB domain and `port_manager.cc:64-99` in
the linear one. That is exactly the arithmetic missing here, and it is the
whole of the fix.

**The default is 13.3 dB/s and it is attributed as Ardour's, not as a
standard.** It is `meter_falloff` in `rc_configuration_vars.inc.h:195` and the
only published default of any reference the agent could find. Two cautions came
back with it and both are in the header: the label Ardour prints beside it
credits an "EBU Digi PPM, IRT Digi PPM" figure of 20 dB in 1.5 s whose document
could not be found, so the number is attributed to Ardour and not to the EBU;
and Ardour's 6.6 dB/s is labelled "BBC standard" while no published BBC figure
gives 6.6, so that one is not copied at all.

**THE FINDING THAT REVERSED THE OVER RULE.** The design was going to be the
three consecutive samples rule, which is real, published and the wrong
instrument. It comes from converter manufacturers: RME's M-32 AD manual says
"Clipping is detected when three consecutive samples reach digital full scale
(0 dBFS)" and Apogee's Symphony I/O documentation says its Over indicator
"lights when three or more consecutive full scale samples have occurred".
Audacity's clipping analyser defaults to three as well. But **it is not in
AES17**, whose body is paywalled and was not read, and whose preview shows no
over indicator at all; and the AES paper that discusses the practice, Nielsen
and Lund's "0dBFS+ Levels in Digital Mastering", gives no number, attributes it
to nobody, and then demolishes it: "Rules based only on the number of
consecutive samples clipped are useless if we want to prevent 0dBFS+ levels
from occurring", because "it is easy to subtract a few LSBs from the signal
every time full scale is hit".

And **not one studio uses it**. Ardour has no consecutive sample rule anywhere:
the agent grepped `clip_level`, `consecutive`, `n_clips` and `clip_count`
across `libs/ardour` and `gtk2_ardour` and the strip's indication is one
comparison, `level_meter.cc:145-148`, against a latching maximum, with the
threshold `meter_peak` defaulting to exactly 0.0 dBFS
(`ui_config_vars.inc.h:107`). Pro Tools, Logic, FL Studio and Reaper all
describe a single sample over the threshold.

The two are asking different questions. A converter asks "did my output stage
actually clip", and three samples is a reasonable floor for that. A strip meter
on a 32 bit float bus asks "is this signal too hot to send anywhere", and on
that question one sample is a real answer and three is a converter's criterion
applied to a bus with no converter on it. So the rule is **one sample at or
above the threshold**, with six references behind it, and the three sample
convention is written into the header with its sources and its criticism so
nobody reinstates it thinking it was overlooked. The run length is still
carried across block boundaries, because the count is a setting away and a run
split across a block edge is the fault that would ship silently.

**THE SECOND REVERSAL: it is an over, not a clip.** Three references document
the distinction and one encodes it in its interface. Avid: "Because Pro Tools
uses 64-bit floating point calculations for the mixer there will never be any
internal clipping in the mixer", and their indicator is two colours, red when
"clipping at the audio interface input or output converters" and yellow when
"the audio signal exceeds 0 dBFS in the internal mixer". Image-Line say the
same of their insert meters and add "However, not all signals over 0 dB are
bad." Ardour calls its setting a "Peak indicator threshold" and never says
clipping on a strip. This engine mixes in 32 bit float, so nothing has clipped
when the indicator lights: what it means is that the signal will clip if it
reaches a converter or a fixed point export at this level. The header says that
in those words and points at `TruePeak.h` and `Dither.h` for the two places it
becomes a fault.

**The peak hold, and the Ardour quirk deliberately not reproduced.** The hold
time is 3.0 s, following the only published default from a full studio: Avid
state "Pro Tools meters provide a 3 second Peak Hold indicator". A new maximum
rearms the whole hold, which is Ardour's `fastmeter.cc:712-714` and is not
the same as holding for three seconds from the first peak. What happens when
the hold expires **no reference documents at all**, so the only authority is
implementation, and Ardour's does two things: it snaps the marker to the
current level, and then, because its counter has reached zero, it freezes the
marker there until the level rises above it again. The snap is kept and the
freeze is not, because a frozen marker is a number that is present, plausible
and wrong, which is this file's recurring subject. The held value is also not
made to fall at the meter's rate: nothing does that, and a marker that falls is
indistinguishable from the bar it sits on.

Two more figures taken from Ardour's implementation rather than from any
manual, both of which exist to stop a float bus pinning the meter.
`meter.cc:153` clamps the incoming peak at linear 100, which is +40 dBFS, with
the comment "cut off at +40dBFS for falloff": unclamped, a plugin handing over
+200 dB leaves the meter at the top for half a minute. And
`port_manager.cc:121-125` floors the level to exact zero below 1e-10 rather
than letting it crawl through denormals forever.

**Where the references disagree, recorded rather than resolved silently.** The
clip threshold is exactly 0 dBFS on Ardour's meter indicators and about -0.1
dBFS on its own waveform colouring, in the same application. Whether the
indicator times out: Pro Tools defaults to infinite, Ardour has no timeout at
all, Logic latches, while Apogee offers 2 s, Pro Tools 3 s and RME 5 s as
options. Whether a held peak resets when the transport starts: Bitwig always
does, Reaper offers it, and Ardour, Pro Tools, Logic and Cubase do not, which
is two of seven. What clears it by hand is unanimous, a click on the meter.

### What is being built

A JUCE free `Source/MeterBallistics.h` with the whole decision in it: the fall
as a multiplier derived from a rate in dB per second and the block's length in
seconds, the hold as a plateau with its rearm and its snap, and the over as
a run of samples at or above a threshold carried across blocks. `publishMeter`
becomes a call into it, `InsertControls` gains a held peak and a latched over
per channel, and the mixer strip draws the hold as a line and the over as a
latched top segment, with a click to clear one strip and a modifier click to
clear every strip.

Deliberately **not** in tonight's scope, and listed so it is a decision rather
than an omission: none of the four figures is a preference. The fall rate, the
hold time, the threshold and the consecutive sample count are constants in the
header with their sources beside them. Ardour and Reaper expose all four and
Pro Tools and Logic expose none of them, so shipping researched defaults is the
majority behaviour as well as the finishable one, and a preferences page for
them is the named next thing in this corner.

### What the test asserts

The agent's report ends with twenty three properties and the test is built from
them. The two that matter most are the two that are the bug: that the reading
after a given number of seconds is the same at every buffer size from 16 to
4096 and every sample rate from 44.1 to 192 kHz, to within one block's decay,
which is what a per block constant cannot satisfy; and that an over trips for
every placement of a run against every block boundary, including re blocking
the same signal into blocks of 1 and 7 samples, which is what a run length held
in a local cannot satisfy.

### Finished on 2026-12-11, and what two audits found

The night of the 10th was cut off partway through, with the branch pushed and
the draft open, which is the arrangement working as intended: nothing was lost
and the description said what was left.

**The first audit found three faults and corrected seven claims.** The over
latch was not reset on project load, so an over from a closed project would
have sat red on that strip for the whole of the next session; the held peak
marker was guarded against exactly zero while the bar is only forced to zero at
-200 dBFS and the scale ends at -60, drawing 10.5 seconds of dashes along the
floor of every meter after every sound; and the transport bar's "In" meter was
still falling by a constant factor per block, one function above the fix, in the
one meter a record level is actually set by.

**One fault found before the second audit**: the `ProjectIO` reset block sat
inside the per insert loop, running seventeen times with the inner loop's
counter shadowing the outer one. Idempotent, so never a wrong answer, which is
why it would have stayed.

**The second audit's first finding is about the test rather than the code, and
it is the one worth keeping.** The first audit's own fix added a floor on the
incoming peak, with fourteen lines of header comment explaining why the bar and
the marker have to agree about what silence is, and did not add a mutation for
it. So `meter-ballistics-mutations.py` went on reporting 58 caught out of 58
while the test could not see that line reverted at all. The audit proved it
rather than inferring it: reverted exactly those two lines, compiled with
`run.sh`'s flags verbatim, clean exit.

That is the failure this harness's own docstring describes happening to
`meter-tap-mutations.py`, one level out. **A mutation harness measures the test
against the mutations in it, and a fix that arrives without one makes the score
go up by being unasked.** The sweep already generated the input, shape 3
straddles the floor, and the only invariant that could have seen it passed
because a sub floor denormal is comfortably above zero. Five anchors were also
stale after the clamp renamed what the countdown reads, which is the whole
reason the harness checks its anchors and exits non-zero on one. Sixty two
mutations now, sixty two caught.

The other five: the marker was **still** drawn one pixel outside the meter in a
band just above the scale floor, because the first fix guarded on the decibels
and the truncation to whole rows happens after that, so a level just above -60
dBFS normalised to something positive that truncated to zero rows and put the
marker at `getBottom()`, one past the column; the tooltip claimed a rolling
three second maximum the code does not implement, over-reading by 47 dB three
seconds after a transient; a bounce wrote the over latch, which never expires,
so an export could leave a strip red over a signal nobody heard, since a render
is fully compensated and unmonitored on purpose and can go over where playback
never did; `inputMeterState` had no ownership note beside a member a reader
would assume is symmetric with the per insert array; and `scanMeterOver`'s
publish of the latch is dead at both call sites, with a comment claiming an
ordering nothing depends on.

**The fix for the bounce is the one that needed the audit's other finding to get
right.** The obvious move is to save and restore every piece of meter state
around the render. That would have been wrong for the transport bar's "In"
meter, which the device callback advances outside the graph lock, ahead of both
the try-lock and the `offlineActive` return: a render never writes it, so
restoring it from the render thread would have added a race that does not exist
and clobbered a live input reading with one from before the bounce. The per
insert ballistics are saved and restored; that one is deliberately left alone,
with the reason written where somebody would otherwise add it.

### Still not done here, and still a decision

None of the four figures is a preference. A preferences page for the fall rate,
the hold time, the threshold and the consecutive sample count remains the named
next thing in this corner, and the test is built so that it cannot see a default
change: the over rule could become the three consecutive samples convention the
header rejects with six references and the file would pass unchanged. That is a
property of checks that take their expectation from the configuration they are
handed, which is what makes them checks on behaviour, and it is the reason the
six figures have a pinning check of their own against the sources.

## 2026-12-09: where the strip meter taps, which was one place and the wrong one for tracking

### What was looked at

Nine pull requests are open, all of them the hardening lane's, and between them
they hold `RELEASE_NOTES.md`, `Project.h`, `MainComponent.cpp`,
`PlaylistComponent.cpp`, `PianoRollComponent.cpp`, `Meter.h`, `SongLength.h`,
`LoudnessMeter.h`, `TruePeak.h`, `Punch.h`, `NoteSelection.h`,
`LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`, `Fx/Svf.h` and
`Fx/BellMatch.h`. `Source/Synth` and `Source/Fx` are built by hand and out of
bounds whatever the pull requests say.

`Project.h` and `MainComponent.cpp` together rule out every candidate that
needs saved arrangement state or a transport control, a toolbar item or a
keyboard shortcut, which is most of the arranging and editing half. What is
free is the mixer and the engine: `AudioEngine.{h,cpp}`, `MixerComponent.h`,
`ProjectIO.cpp`, `SendTap.h`, `StripInput.h`, `PanLaw.h`, `SoloGraph.h`,
`Preferences*.h`. Insert state lives in `AudioEngine::InsertControls` and is
saved by `ProjectIO` straight off the engine, so a new mixer control needs no
`Project.h` change at all. That is what decided the lane tonight.

| Candidate | Verdict |
|---|---|
| **A metering point per mixer strip** | **Chosen.** The studio has exactly one meter tap and it is the last thing on the strip, so a strip's meter cannot be made to show what is being recorded through it. Six of eight references ship a control for this and three vendors independently say an armed strip's meter should follow the capture. Every file it needs is free. Daily for this owner: it is how a recording level gets set. |
| Automation recording, with Pro Tools' Touch and Latch modes | **The strongest candidate in the whole project and blocked twice over.** Writing a fader ride needs `AutoLane` in `Project.h` and the commit discipline in `MainComponent::changeListenerCallback`. Both held. Worth naming as the next night the day those two are free, because riding a vocal fader is drawn point by point here and recorded in one pass everywhere else. |
| Pitch shift on an audio clip | Rubber Band is already fetched and compiled and does pitch scaling natively, so this is cheap to build and expensive to store: the ratio is per clip, which is `Project.h`. Deferred on that file, not on merit. |
| A peak hold and an overload indicator on the strip meter | Deferred, and deliberately the sibling of tonight rather than part of it. Pro Tools, Cubase and Bitwig all publish one. It is the other half of "set a level safely" and it belongs in the same header, which is the argument for it being the next night in this corner rather than a second feature in this one. |
| A per send panner | Deferred again, second night. `SendTap.h` names it and the file is free, so nothing holds it. It loses on how often it is reached: a send pan is a mixing refinement and a meter that cannot show an input is in the way of every take. |
| Mix groups, with Ardour's relative gain linking | Free on files, real on merit, and it loses tonight on specification depth: the gain arithmetic at the clamp is the interesting part and it wants its own night with the sources read. Listed rather than rejected. |
| Subgroup buses | Needs `LatencyGraph.h`, which #72 holds. A routing change is a compensation change, and contriving a way around that file would be worse than waiting. |
| Loudness normalisation on export | Deferred, seventh night. `ExportJob` still takes its depth and dither as constructor arguments in `MainComponent.cpp`. |
| Markers and a tempo map | Still the two largest gaps in the arranging half, still `Project.h`, still bigger than one night. |
| A compressor | Still the largest missing effect and still out of lane. |

### Why this is worth a night

`AudioEngine::processInsert` ends with two lines that store the buffer's
magnitude into `ctl.peakL` and `ctl.peakR`, and they sit after the fader, the
pan, the mute and the whole chord of strip gain ramps. That is the only meter
tap on a strip and there is no way to move it.

The consequence is the one that matters while tracking: **the strip meter does
not show what is being recorded.** Both recorders are upstream of the strip,
the input ones at the device and the instrument one at a channel's own output,
which `processInsert`'s own comment already says. So on an armed, monitored
strip the meter reads the take after a trim, after eight effect slots, after a
fader and after a pan, and the take on disk carries none of them. A fader at
minus ten reads minus ten quieter than the file. Setting a preamp level by that
meter is setting it by a number that is present, plausible and wrong, which is
the shape of fault this file keeps recording.

### The specification, and the finding that changed the design

The `dsp-researcher` agent was given nine questions and told to read Ardour's
source and the manufacturers' own manuals. The report is summarised here with
its citations, because three of its findings decided the design and one of them
reversed the obvious choice.

**Ardour** has five positions, `libs/ardour/ardour/types.h:229-235`:
`MeterInput`, `MeterPreFader`, `MeterPostFader`, `MeterOutput`, `MeterCustom`.
Where each taps comes from `Route::setup_invisible_processors`
(`route.cc:5693-6033`), and the order for an ordinary audio track is

```
[Input] -> disk writer -> disk reader -> polarity -> trim
   -> plugins -> [PreFader] -> fader -> [PostFader] -> main outs {mute, panner} -> [Output]
```

so `MeterInput` is **before** the trim and the polarity and immediately before
the disk writer, and `MeterPostFader` is **before** the panner and the mute,
which are inside `Delivery::run`. The default is `MeterPostFader` for every
ordinary route (`route.cc:129-130`) and `MeterOutput` for the master and
monitor busses (`route.cc:166-169`). There is no global default: the point is
per route and saved per route, by name rather than by number
(`route.cc:2652` writes `meter-point="MeterPostFader"`).

**The finding that reversed the obvious choice.** "Post fader" is not one tap
point across the references, and this studio's existing tap is not the one that
word names anywhere:

| Reference | its "post fader" carries the pan? | the mute? |
|---|---|---|
| Ardour and Mixbus `Post Fader` | no | no |
| Ardour and Mixbus `Output` | yes | yes |
| Cubase `Post-Fader` | no, explicitly | not stated |
| Cubase `Post-Panner` | yes | not stated |
| Pro Tools, Logic | not stated | not stated |

This studio's one tap is after the fader, the pan, the mute and the ramps, so
it is Ardour's `MeterOutput` and Cubase's `Post-Panner`, and it is **not**
either product's "post fader". Calling the default "post fader" and then
keeping today's behaviour would have shipped a name that disagrees with both
references that define it, and resolving the name the other way would have
moved the reading of every project already mixed the moment a strip is panned
off centre or muted. So the third position here is called **output**, the
header says which two conventions that word matches and which one it does not,
and the default is the output tap, which is what every existing project reads
today to the sample.

**The strongest consensus in the report, and it is the thing the owner needs.**
Three vendors, by two different mechanisms, say an armed strip's meter should
show the capture rather than the fader:

- Ardour forces the point to `MeterInput` while a track is record prepared and
  restores it afterwards, in `Track::update_input_meter`
  (`libs/ardour/track.cc:363-413`). It is unconditional and not configurable.
- Harrison document the same as shipped behaviour: "When a channel is
  record-armed, the meter point will automatically move to meter the channel's
  input."
- Avid: an audio track's meters "indicate the level of the signal being
  recorded or played back from the hard drive", and on an armed track they show
  "record or input monitoring levels".
- Steinberg frame their Post-Fader position as the one that lets you "check the
  level of the audio being written to a file on your hard disk".

Ardour's rule is sharper than "armed" and the sharpening is the useful part: a
rolling, non recording, auto input track goes **back** to its normal point,
because in that state it is hearing disk rather than its input. So the rule is
"meter the input when the input is what you are hearing", which is a question
this studio already answers per insert, every block, in `MonitorRule.h`.

**Scope: global is the majority and per strip is what the two deepest
implementations do.** Global in Cubase ("Global Meter Settings > Meter
Position", three positions), Pro Tools (Options > Pre-Fader Metering, two),
Logic (Mix > Pre-Fader Metering, two), Reaper (Preferences > Appearance > Track
Meters, two) and Harrison's Fender Studio Pro (one global switch). Per strip in
Ardour and Mixbus, which are also the only two with more than three positions
and the only two that move the meter on arm. Five to two for global, and per
strip is taken anyway, for three reasons written down so the departure from the
count is on the record: every other choice on this strip is already per insert
(the pan mode, the monitor override, the send tap), the two per strip
references are the two whose behaviour is being followed, and a global switch
would want a toolbar control in `MainComponent.cpp`, which is held. The third
reason is a practical one and is not pretended to be a principle.

**There is no standard for where a meter taps.** IEC 60268-10 and -17 specify
the instrument, its ballistics, its scale and its accuracy; AES-R7-2018 is
about peak versus true peak accuracy; BS.1770-4 and EBU Tech 3341 specify a
measurement. None of them says where in a console the signal is taken from. The
header says that plainly rather than implying an authority, which is what
`CLAUDE.md` asks for where a standard does not exist. IEC TR 60268-18 is
paywalled and the researcher could not open it, so the header claims nothing
about its contents.

**Terminology.** Ardour's tooltip is "Metering point" (`gain_meter.cc:184`) and
its manual defines it as "the place in the signal chain where the meter taps
the signal". Harrison and Steinberg both say "meter position". "Pre-fader
metering" is Avid's and Apple's name and is the right name only for a two state
global toggle, so borrowing it for a multi position per strip control would be
the nearly right thing that misleads. The studio says **metering point**, after
Ardour, and the file is `MeterTap.h` because `Meter.h` is the time signature.

### What is built, and the one position this engine cannot offer

Three positions rather than Ardour's five, and the two that are missing are
missing for reasons rather than for effort:

- **input**, before the input stage, so before the trim and the polarity. This
  is Ardour's `MeterInput` exactly, including its intent: what is upstream of
  this point is what the recorders write, which `processInsert` already says in
  its own comment.
- **pre fader**, after the effect slots and before the strip's gains. This is
  the point `SendTap::Tap::preFader` already taps, so the meter and a pre fader
  send read the same buffer at the same moment by construction.
- **output**, after the fader, the pan, the mute and the ramps. Today's tap,
  unchanged, and the default.

**No separate post fader position, and this is a fact about this engine rather
than a shortcut.** The fader, the pan and the cut are not three gains here:
`GainRamp::Strip` travels all of them together and `processInsert` multiplies
by one product per sample, which `GainRamp.h` explains is the only arrangement
that keeps a move off the buffer size. There is no instant in this code where
the fader has been applied and the pan has not, and manufacturing one to hang a
meter off would be the per sample restructuring `CLAUDE.md` warns about in the
one place it is most expensive. Pro Tools, Logic and Reaper ship two positions
and Cubase three, so three is not a thin set.

**No custom position.** Ardour's is a draggable processor in the processor box,
whose own comment limits it to "after trim to before panner/main_outs", and
there is no processor box here to drag it in.

### Why the override resolves rather than moves

Ardour's mechanism changes the route's own meter point when a track is armed,
which means it has to remember the old one, which means the old one has to be
saved to the session file: `std::optional<MeterPoint> _saved_meter_point`
(`track.h:205`), written at `track.cc:211-213` and read back at
`track.cc:289-291`. It also has to exempt `MeterCustom`, and exempt a user who
had already chosen `MeterInput`, so that the restore cannot clobber a
deliberate choice.

All three of those exist because the mechanism mutates the stored choice. Here
the chosen point is never touched: `MeterTap::resolve` is a pure function of
the choice, whether the insert is the master, and whether the insert is hearing
its live input this block, and the engine asks it per block. Nothing to save,
nothing to restore, nothing to clobber, and the already chose input case is not
a special case at all because resolving input to input is the identity. The
behaviour is Ardour's and the mechanism is not, and the reason is written in
the header so nobody re-adds the saved copy.

### What is checked

`Tests/MeterTapTest.cpp`, thirteen checks, with the engine wiring itself the
part that cannot be compiled here, which is the fifth such decision in this
corner and is listed in the pull request beside the six single line mutations of
that wiring which the whole suite passes.

The strongest check is the exhaustive sweep over all seventy two states of
`resolve`, and it is strongest because it writes Ardour's rule out
independently rather than calling the function under test. That is what caught
the fault below.

Thirty eight mutations, thirty four caught by the tests, four rejected by the
compiler, none surviving. Measured by deleting each check and re-running every
mutation, the checks that own something outright are what is actually metered
(thirteen), what an `.ahp` stores (six), the menu order and the clamp (three),
and the names against what they carry (one). The eight placement checks overlap
deliberately and not one of them is the sole catcher of anything.

### The audit, which found the feature shipped dead

One serious finding, four real ones, three small, and seven categories clean.
All fixed. The serious one is the night's lesson and it is this file's usual
shape, one more time.

**The override resolved off `MonitorRule::inputAudible`, which returns false
unconditionally when the project's monitor choice is `off`, and off is the
shipped default.** So the override could not fire in the configuration the
studio ships in. Somebody recording a guitar with the studio's monitoring off,
which is exactly what anybody listening through their interface's own direct
monitor does, got the old post fader reading through every take: the number this
entry opens by calling present, plausible and wrong, left in place by the change
written to remove it.

The cause was a misreading of the reference the entry above cites. Ardour's
condition is

```
meter_input = _record_prepared && ! (rolling && ! recording && auto_input)
```

The arm is the whole predicate and the clause after it is one exception inside
it. The first version of `MeterTap.h` made that exception the whole predicate,
and the paragraph defending it is quoted in the pull request: it said the rule
is "meter the input when the input is what you are hearing", which reads as the
same idea and is not. **A sentence that reasoned correctly about what you hear
and concluded about what you capture.** The 11-27 entry's shape, in the argument
rather than in the signal, in a file whose own header comment warns about it
twice.

Worth keeping for the method rather than only the fix: what caught it was
reading the cited source again rather than reading the code. The code did
faithfully what the header said, the test asserted what the header said, and
thirty five mutations agreed with all three. Nothing inside the change could
have found it, because the fault was in the specification the whole change was
built from. The only check that sees that class of fault is going back to the
primary source with the implementation in hand, which is what an auditor who
has not spent the night convincing itself is for.

The mirror image was in there too and the same fix covers it:
`Override::always`, which is how somebody checks a microphone on a strip they
have not armed, was pinning that strip's meter to its input for ever, with the
menu showing a tick beside a position the meter never read. No reference pins
the meter on a route nobody has armed.

The other four findings, each a real fault:

- **A strip metering its input had a frozen meter for the whole of an export.**
  `updateMeterPoints` was called once, in `renderOffline`'s `firstBlock` branch,
  under a comment arguing that nothing it reads can change during a render. That
  argument is true of resolving and false of publishing, and the function does
  both: called once, the strip got one reading of ninety per cent of whatever
  the live session had last left on it and then held that figure for the length
  of the bounce, so a strip that was peaking red before the export stayed red
  throughout it. **Two jobs in one function, and the cadence of the quieter one
  taken from the louder one.**
- **Choosing the input position on an instrument strip was two clicks to a dead
  meter**, sitting at zero while a take was being captured off that strip,
  because the input position reads a device socket and an instrument strip has
  none. The position is declined where no input is assigned, and the header now
  says plainly that the instrument recorder's tap is metered by no position
  rather than letting the input position claim to show everything recorded.
- **The fader tooltip was stale in exactly the moments it exists for.** Arming
  a strip and pressing play moves the live position and nothing on that path
  refreshes a strip, so the tooltip named the old one. Rebuilt now on the frames
  the position actually moves.
- **`isOverridden` and `shortName` were dead in `Source`**, each with a comment
  describing a caller that was never built: a strip label with three characters
  in it, and a strip asking a question it has not got the state to ask. Both
  removed. A comment claiming the opposite of what the tree does, again, and
  both of them written in the same night as the entry above about exactly that.

### The mutation harness was publishing a figure it had stopped measuring

Found by the same audit and worth its own heading, because it is the 12-08
entry's lesson with the subject changed.

`Research/meter-tap-mutations.py` was committed reporting thirty five of thirty
five. The very next commit reworded three declarations in the header, four
mutations' inner `.replace` stopped matching, and the harness went on scoring
them: a no-op compiles clean and the test passes, which it printed as
**SURVIVED**, the strongest possible result. Two more went the same way later
the same night when `resolve`'s signature changed. Two of the six were the
mutations backing the entry's central compatibility claim, so the published
number covered exactly the claim it was cited for and did not test it.

Anchor matching was never enough: a mutation has to be checked for having
changed the file at all. That check is in the harness now, next to the stale
anchor check it is the quiet cousin of, and a no-op is reported as a broken
mutation rather than as an uncaught one. **Nothing in CI runs this file**, so
nothing else would ever have noticed.

### Three things left alone, with the reason

- **The meter's fall is a decay per block**, `peak * 0.9f`, so it falls faster
  at a smaller buffer size. That is older than this change, it is left byte for
  byte as it was found, and it is named here as the next thing to look at in
  this corner. It belongs to the hardening lane rather than this one: it is a
  ballistic with no reference behind it, and getting it right means a figure in
  decibels per second and a sample rate, which is a measurement rather than a
  feature.
- **`meterPointLive` is not reset by `ProjectIO::resetEngine`.** It self heals
  on the next block that takes the graph lock, so the only consequence is that
  the fader tooltip can name the previous project's live position while the
  device is idle. Left rather than fixed because the array is audio thread
  output and not state, and resetting engine output from the loader is the
  wrong shape; said here so the next reader does not have to work that out.
- **`monitorViewFor`'s comment still says "one resolve per insert per block"**
  and there are now three callers. It was already two on `main`, so this change
  makes an existing stale comment worse rather than introducing one. Not
  corrected here because the file is shared with the hardening lane's reading
  of the same function and a one line prose fix in it is not worth a conflict.

### The release decision

**No release cut tonight, and the reason is the rule rather than the tree.**

The last tag is v0.12.0, cut on 12-08. `main` is one commit past it, the
hardening of the drawn automation curve, which is not user visible. Tonight's
change is user visible and would be the first thing in a v0.13.0, so the
question is real rather than skipped.

It is deferred on the standing question's own first condition, and the honest
version of that is narrower than the first draft of this paragraph said. The
change **did** merge, green on the tests, on Windows and on Linux, as 9dfecfb,
and the release note went in after it as ae4c2ad. What was not available was
the thing the release rule actually asks for: all three platforms green on the
tree that would ship. The merged tree's own build was still running and the
release note commit's was still queued behind it when this run ended, with
macOS not yet reporting on either, which is the same place the 12-02 and 12-08
releases were held.

Dispatching a release build on top of two queued runs is how the 12-02 entry's
four queued runs across three branches happened, so the queue is a reason in
itself and not only the unknown macOS result.

**The next run in this lane should cut v0.13.0 before choosing anything new**,
and should not treat that as optional: by then it will be one user visible
change sitting unreleased with nothing holding it, the third deferral on
essentially the same span, and the note is already written and sitting under its
own heading. The only thing to check first is that all three platforms came
green on `main` at ae4c2ad or later.


## 2026-12-08: finishing the gate, and what a pull request description is not

**Nothing new was chosen tonight.** The 12-05 work was sitting in pull request
#106, green on the tests and on all three platforms since 11:10 that morning,
not a draft, and unmerged. The run that built it was cut off somewhere between
CI going green and the merge, which is exactly what the "save as you go"
discipline exists for and is the second time this project has lost a run that
way.

So tonight was steps 3 to 6 of that change rather than a new one. What makes it
worth an entry of its own is what reading the tree turned up.

### How that work was lost, which is a mechanism rather than carelessness

Added by the run that wrote the description, three days later, because the
entry below reasonably infers that the work "was never written down anywhere
that compiles" and the truth is worse and more useful: **it was committed, and
the push reported success, and it went nowhere.**

That run had its branch checked out, committed the second pass as `8873c49`,
and ran `git push origin feature/monitor-track-media`. The commit existed. The
push printed nothing, which from `git push -q` is success. What nobody noticed
is that the run was on a **detached HEAD**: `git status -sb` said
`## HEAD (no branch)`. A push that names a branch pushes **that ref**, not
`HEAD`, and the local `feature/monitor-track-media` ref was still sitting at the
previous commit. So git was asked to push a branch that had not moved, found
nothing to do, and said so by saying nothing.

Every signal pointed the right way. The commit was in `git log --oneline -1`.
The push exited zero. The pull request description was updated from a tree that
really did contain the work. The only thing that would have caught it is the
one check the "save as you go" discipline does not currently name: reading the
**remote** ref back, not the local one.

So the lesson is narrower than "push as you go" and worth having in those
words: **a quiet `git push` is not evidence that anything moved.** After a push
that matters, `git log --oneline -1 origin/<branch>` and compare it to `HEAD`,
or use `git status -sb` and look for `ahead`/`behind` rather than
`HEAD (no branch)`. One line, and it is the difference between this entry and
the one below it.

How the detached HEAD happened is not recoverable from the tree and is not the
point. What is the point is that it is invisible unless something looks for it,
and that two runs of this task have now lost work to a push that appeared to
succeed.

### A pull request description is not a commit

The description of #106 carried a section headed "The second audit pass",
describing a second hostile review of the fix, its verdict, one new artifact it
found, the fix for that artifact, and three further corrections. **None of it
was in any commit.** The last commit on the branch is the first audit's fix. The
description was updated and the work was never written down anywhere that
compiles, and because the pull request was already marked ready, nothing about
its state said so: the draft check the next run makes would have walked straight
past it.

Three of the four claims were checkable against the tree in a minute, and all
three were false of it:

- The latch the description says was added does not exist. `grep` for anything
  latching `clipGateRamps` finds nothing at all.
- `Research/BACKLOG.md`'s own reference table still said Reaper's option is
  "switched off **by default**", which a correction note further down the same
  entry already disclaims as unpublished. The note describing the fix was
  committed; the fix was not.
- `MonitorRuleTest`'s failure message still said the word "Monitor" is "how the
  input items open". No item in that menu opens with it: they are "Follow the
  project rule", "Always monitor this input" and "Never monitor this input". The
  rule the check enforces is right and the sentence defending it described a
  string that does not exist.

**This is the fault this file keeps recording, moved one level out.** A comment
that claims the opposite of what the code does is bad because a reader believes
the comment; a pull request description that claims the opposite of what the
branch does is worse, because it is the first thing the next reader reads, it is
what a reviewer approves, and it is the one artefact in this whole process that
nothing executes. The 11-27 entry's shape, a sentence reasoning correctly about
one quantity and concluding about another, needs a sibling: **a conclusion
recorded in the place a reader trusts most, about work that was never done.**

The practical rule for later nights: when picking up an unfinished change, do
not trust its own description. Check the claims against the tree first, and
check a non-draft pull request for them as well as a draft one, because a run
can be cut off after it has marked the work ready.

### The artifact that was described and not fixed

It is real, and it is the mirror of the one the first audit fixed.

Making the clip gates travel while the transport is stopped removed the tick of
the previous take at the top of a take. It also meant that under
`Rule::tapeMachine` an armed, monitored strip hears its input while stopped, so
its arrangement is gated shut, and the moment somebody presses play the input
goes away and the arrangement is wanted back. Slewed from silence at
`GainRamp::levelSeconds` it arrives over **239 samples, which is 4.98 ms at
48 kHz, and over the first 128 its mean gain is 0.269 and its energy is 10.2 dB
below unity**. A downbeat sitting at sample zero loses its attack, every time
the transport starts. The old frozen ramp got that cell right by accident.

Both figures are quoted because they are not the same quantity. 0.269 is the
average of the gain, and 20 log of an average gain is not a level; 10.2 dB is
the mean square, which is what `CLAUDE.md` says a level has to be measured as.
The check prints both, and an audit was right to point out that the first
version of this entry printed one and called it the other.

The start of playback is not a gain change, which is what `latch` is for, and
`AudioEngine.h`'s own comment on those ramps **already claimed this moment as
one of its cases** while the code did not do it. So the comment was true of the
design and false of the tree, which is the ordinary form of the same fault.

Latched after `updateClipGateTargets` rather than at the edge where the edge is
found, because the answer left standing by a stopped transport is the opposite
one under exactly that rule. In the device callback rather than in
`latchGainRamps`, which `renderOffline` also calls and where it would move live
state from inside an export. And the flag is sticky, so a block the graph lock
was not available for defers the latch rather than dropping it. Precisely, it
defers to the first block that takes the graph lock, which is not always the
first block that reads a clip: an audit asked for that distinction and it is in
the header, because reasoning about the block that reads clips while the code
tests the block that holds the lock is how the faults in this file usually
start.

### What is checked, and what still cannot be

The engine line cannot be tested, and that is now the fourth such decision in
this corner, all listed in the pull request. What can be tested is the two
halves either side of it, and both are:

- `MonitorRuleTest` enumerates the whole state space and asserts that **exactly
  one cell of 324 moves when the transport starts**, names it, and asserts the
  direction. So a later change that made a second rule read the transport cannot
  leave that one engine line answering for a case nobody thought about, which is
  the only way this fix can rot.
- `GainRampTest` measures the fade the latch removes, so the figures above come
  from something that still runs, and asserts that a latched gate reads back
  **exactly** its target over a whole block, at both ends of the travel and over
  fifty thousand generated values.

### Why exactly, and what these two checks are actually worth

Both of those paragraphs were written with a reason beside them that an audit
then took apart, and the corrections are the useful part of the night.

**The stated reason for asserting exactness was arithmetically false.** It said
a latch landing a thousandth short of unity would still put a fade on the front
of the arrangement, only a shorter one. It would not: one step at 48 kHz is
1/240, four times a thousandth, so the first sample clamps to unity. Measured
through the real header there are **zero samples below unity at 44.1, 48, 96 and
192 kHz**, and a latch of zero scaled by 0.999 is still exactly zero, so it
settles as well. What inexactness really costs is the exact comparison in
`gatedGain`'s fast path and in `settled`, which is what lets a block that is not
moving be one constant multiply, and a fade needs an error of a whole step: a
tenth short gives 22 samples below unity at 44.1 kHz, 23 at 48 and 95 at 192.
Both are mutations now, so neither number has to stand for the other. **A
sentence that reasoned correctly about a fade and concluded about a thousandth,
in the argument rather than in the signal, which is the 11-27 entry's shape
again and in a paragraph that was itself about not doing that.**

**And the new checks catch almost nothing the suite did not already catch.**
The honest table, measured by deleting each new check and re-running the
mutations rather than by reading the harness's first failure line:

| mutation | caught with the new check deleted |
|---|---|
| the tape machine stops reading the transport | yes, by `theTapeMachinePhases` |
| the tape machine's transport term inverted | yes, same |
| a second rule reads the transport | yes, by the rule checks |
| the latch does nothing | yes, by `checkSteadiness`'s two lines |
| the latch lands a thousandth short | yes, same |
| the latch is exact at one end only | yes, same |
| the open gate fast path reached from either side | **no. Only the new check** |

So the one that pays for itself is the **contrast measurement**, not any
assertion about the latch: `check (below > 0 && mean < 0.9)` is the only thing
in the suite that notices a fast path reachable from `value != 1, target == 1`,
which would make every gate opening instantaneous and click on every punch out.
That is the opposite of the emphasis the first version of this entry gave them.
`theTransportEdgeMovesTheGate`'s value is real but forward looking: it catches
nothing today and it fails the day a new rule or a new media value reads the
transport, which is the only way that one engine line can quietly stop being in
the right place.

Worth keeping as a method rather than only as a correction. **A mutation score
says nothing about which check earned it.** Reading the harness's output, all
seven were caught and the new checks fired on every one; deleting the new check
first is what shows that six of the seven were being caught by something else
entirely.

### What the audit found that was left alone, and why

**A record press on a rolling transport gets no latch**, because
`MainComponent::toggleRecord` stops, arms and starts again within microseconds
on the message thread, so the audio thread never sees `playing` go false and no
edge is found. The audit called it a fault: with `silenced` set, the first five
milliseconds of a punch carry the old take at a mean gain of 0.731, fading out
as the live input fades in.

**That is the designed crossfade, not the artifact.** `MonitorRule.h` says the
gate fades rather than switches, and the 12-05 entry argues at length that the
arrangement falling over the same five milliseconds the monitor rises is right,
citing Ardour going out of its way to get that overlap by ORing `MonitoringDisk`
back in for the length of its own fade. The thing tonight's latch removes is
different in kind: a fade **in** from silence at the start of playback is not a
crossfade with anything, because nothing was playing a sample earlier, so it is
a truncated attack rather than an overlap. Punching in and punching out are both
crossfades with real signal on both sides, and both are left exactly as they
were.

What the audit was right about inside that finding is the comment:
`advanceClipGates` claimed the tick was fixed "every time" and took sole credit
for both directions, when the latch is what makes the start of playback exact
and the unconditional advance decides nothing audible while the transport is
stopped. That comment is corrected, including what the advance is still the
whole mechanism for, which is every gate move while the transport rolls.

### The lesson repeating, one commit later

The audit found the seven mutations **unstaged in the working tree**, with the
harness's own docstring paragraph about the latch, after this entry had been
committed and pushed with its title about descriptions that are not commits.
Everything the night claimed about mutation coverage existed in one checkout and
a cleanup would have destroyed it. Written down rather than quietly fixed,
because a lesson recorded and then broken within the hour is better evidence for
the rule than the rule.

### The release decision, and why it is no again

**No release cut tonight, and the two reasons are the two the standing question
at the top of this file says are the only good ones.**

The last tag is **v0.11.0**, cut on 12-03, and `main` is seven commits past it
over five days, of which two are things the owner would notice: the per insert
monitor override on 12-04 and tonight's arrangement gate. The 12-04 run also
deferred, so this is the second deferral in a row on the same span, which is
worth saying plainly rather than letting it sit.

**macOS had not finished building the merged tree**, which is the same thing
that held the 12-02 release. The rule for merging is the tests plus two of three
platforms, which the branch had: tests, Windows and Linux green, macOS still
going. The rule for releasing is all three on the tree that would ship. Twenty
five minutes after the merge that run had reported nothing at all, which is what
the first version of this paragraph said; by the time the entry was pushed the
merged tree had tests, Linux and Windows green and macOS still in progress, so
the paragraph is corrected rather than left standing. The merge rule was met on
the merged tree and the release rule was not.

**And a second session is live in this same corner right now.** A branch
`fix/gate-prose-corrections` was pushed at 10:05, three minutes after the merge,
carrying "Two prose corrections the audits asked for, and the mechanism that
lost a run's work". It is based on tonight's merge, so it is additive and
nothing conflicts, but the 12-02 entry already records that two sessions
dispatching a release build over the same span would be worse than neither
doing it, and four queued CI runs across three branches is what that looks like
from the outside.

The next run in this lane should check whether all three platforms came green on
the merged tree and, if the prose branch has landed too, cut v0.12.0 rather
than defer a third time. The notes for both user visible changes are already
written and sitting under the v0.11.0 heading.

## 2026-12-05: hearing the old take while you punch in, and the five references that disagree about it

### What was looked at

Nine open pull requests, every one a `harden/` branch, so there was no draft of
this lane's own to finish. Between them they hold `Project.h`,
`MainComponent.cpp`, `PianoRollComponent.cpp`, `PlaylistComponent.cpp`,
`RELEASE_NOTES.md`, `Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`,
`Punch.h`, `NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`,
`Fx/Svf.h` and `Fx/BellMatch.h`. `Source/Synth` and `Source/Fx` are built by
hand and out of bounds whatever the pull requests say.

Every candidate the 12-04 entry listed is still held by one of those files, so
this night took the one thing in that corner that both `MonitorRule.h` and the
12-04 entry name as the next night and that nothing holds: what the
arrangement does on a strip whose live input is being monitored.

| Candidate | Verdict |
|---|---|
| **A per insert choice of whether the arrangement is heard under a monitored input** | **Chosen.** `MonitorRule.h` names it, the 12-04 entry names it, and the files it needs are all free: `MonitorRule.h`, `GainRamp.h`, `AudioEngine.{h,cpp}`, `MixerComponent.h`, `ProjectIO.cpp` and `Tests/MonitorRuleTest.cpp`. It is daily for this owner: punching in on a guitar part today means hearing the old take and yourself at once for the whole pass. |
| A per strip delay to time align two microphones | **Deferred, fifth night.** Still `LatencyGraph.h`, still held by #72. The arithmetic belongs in that header and contriving a way around it would be worse than waiting. |
| Loudness normalisation on export | Deferred, sixth night. `ExportJob` still takes its depth and dither as constructor arguments in `MainComponent.cpp`. |
| The dim amount persisted, and a control room light on the toolbar | Deferred on `MainComponent.cpp`, owed since 11-26. |
| A per send panner | **Rejected for tonight, and worth keeping listed.** `SendTap.h` names it and names its established default (Ardour ships `link-send-and-route-panner` true), so it is well specified and the file is free. It loses to this one on how often it is reached: a send pan is a mixing refinement, and hearing the old take over yourself is in the way of every punch in. |
| Markers and a tempo map | Still the two largest known gaps in the arranging half, still `Project.h`, still bigger than one night. |
| A compressor | Still the largest missing effect and still out of lane. |

### Why this is worth a night

The engine adds a monitored input to an insert and leaves the arrangement's own
clips on that insert playing. So punching in on a guitar part means hearing the
previous take and the guitar at the same time, for the whole record pass,
because this studio begins the recorder before the transport rolls and ends it
after it stops.

### The specification, and the thing that changed the design

The `dsp-researcher` agent was given seven questions and told to read primary
sources. It sparse cloned Ardour at
`b38ef9be00ffaaf297ea3cb72b84bbfb39d8904c`, the same commit `MonitorRule.h`
already cites, and read `libs/ardour` and `gtk2_ardour` as bytes. It read
Avid's Pro Tools Menus Guide 10.1, Avid's web user guide and Pro Tools First
12.3 help, Steinberg's shared Cubase and Nuendo topics and the Cubase Pro 11
Operation Manual, the Reaper User Guide 7.26 and the ReaScript API reference,
Apple's current Logic Pro guides and the 9.1.6 manual, and Harrison's Mixbus
32C v6 manual. It wrote no code and tagged every claim as read-from-source,
read-from-manual or inference.

**The headline is that the five references do not agree, and not at the
edges.** They disagree about the central question.

| Reference | What the track's own playback does under a monitored input | Source |
|---|---|---|
| **Ardour** | **Switched off.** `MonitorState` is one three valued decision over input and disk together, and `disk_reader.cc:330` drives the disk gain to zero unless the `MonitoringDisk` bit is set. Hearing both is a named state, `MonitoringCue == MonitoringInput \| MonitoringDisk` | read-from-source |
| **Pro Tools** | **Switched off**, in four phases around the punch. Avid: "monitors existing track material up until the punch point", "While punched in, the input signal is monitored", "On punch-out, monitoring switches back to the existing track material" | read-from-manual |
| **Cubase / Nuendo** | **Summed, stated flatly.** "If you use monitoring via Nuendo, the input signal is mixed with the audio playback." The four Auto Monitoring modes gate the input only; the playback is never gated | read-from-manual |
| **Reaper** | **Switched off, with a per track option to sum**, named "Monitor track media when recording", `I_RECMONITEMS`, 0 off and 1 on. Which of the two it ships on is not published: see the correction recorded in the 12-05 entry below | read-from-manual |
| **Logic Pro** | **Summed.** "When Auto Input Monitoring is off, you hear the track's regions and its input signal during playback." The control gates the input, never the regions | read-from-manual |

**So what this studio does today is not a bug by every reference's standard: it
is exactly Cubase's documented behaviour and exactly Logic's.** It is wrong by
two of five. That is why this is built as a choice with the summing behaviour
as its default rather than as a fix, and why the header says so rather than
implying every studio agrees.

**And the control is Reaper's, not Ardour's, which is the finding that changed
the design.** Both `MonitorRule.h` and the 12-04 entry named the missing
feature as Ardour's `RecordMode { RecLayered, RecNonLayered, RecSoundOnSound }`.
Reading the bytes shows that is the wrong name to borrow, for a reason worth
not relearning:

- `AudioTrack::get_input_monitoring_state` (`audio_track.cc:190-203`) tests
  `rmode == RecSoundOnSound` **and nothing else**. `RecLayered` and
  `RecNonLayered` produce byte identical monitoring on an audio track in every
  branch at every monitoring model. **For audio, the layering half of
  `RecordMode` is invisible to monitoring.**
- What Layered against Non-Layered actually decides is how regions are laid
  down: `track.cc:1331` passes `RecNonLayered == rmode` as `auto_partition` to
  `Playlist::add_region`, which trims whatever already occupies the span, and
  sound on sound instead sets `Properties::opaque` false
  (`track.cc:1114`) so lower layers are still read. Ardour's own tooltip
  (`application_bar.cc:430`) says it: "**SoundOnSound**: Behaves like
  *Layered*, except underlying regions will be audible."
- So `RecordMode` is one enum doing two unrelated jobs, and a control that
  gates playback and does nothing to how clips are laid down is not it.

**Reaper ships exactly the control this studio is about to build**, per track,
two values, orthogonal to the monitoring rule, and documents the combinations.
User Guide 7.26 section 3.16: "The record button context menu includes the
option **Monitor track media when recording**. If you enable this when punching
in, say, a guitar or vocals, regular Monitor Input will cause you to hear both
the existing and the new material right up to the punch, and during the punch.
Monitor Input (tape auto style) will monitor only the existing materials up to
the punch, but both existing and new during the punch." The ReaScript reference
gives the machine readable form: `I_RECMONITEMS : int * : monitor items while
recording, 0=off, 1=on`, a per track integer sitting beside `I_RECMON`, which
is the monitoring rule. **That is the shape this engine already has**, a per
insert value orthogonal to a project rule, which is why it fits without
inventing anything.

**Four more findings that went into the build rather than the notes.**

**Ardour's figures, for the ramp, and the honest conclusion that none of them
is this one.** `DiskReader::DeclickAmp` (`disk_reader.cc:1679-1684`) is a one
pole exponential held in four sample steps, `a = 800/sr` per step, so a time
constant of 5.0 ms that is sample rate independent, snapped at
`GAIN_COEFF_DELTA = 1e-5` after about 57.6 ms. The main outs mute for
`MonitoringSilence` is a different constant and cadence, `a = 156.825/sr` per
sample, 25 Hz, about 73 ms. The loop boundary fade is 31.3 ms and linear.
**Nobody publishes a figure for how long gating a track's own playback should
take**, so this uses `GainRamp::levelSeconds`, the studio's own 5 ms linear
travel, and says that it is the studio's choice rather than borrowed. The near
coincidence with Ardour's 5 ms is a trap `MonitorRule.h` already warns about:
one is a linear slew that arrives, the other a time constant that is 63 per
cent of the way there.

**Ardour's punch in is a crossfade, not a switch, and this engine gets that for
free.** At `disk_reader.cc:386-394` the `MonitoringDisk` bit is re-ORed back in
for the length of the fade, through a non committing ringbuffer read
(`:475-491`), so the disk is summed into the input while it fades out: for
about 58 ms after a punch in, Ardour plays the input plus the old take falling
away underneath. Here the clip gate falls over the same 5 ms that the monitor
ramp rises, so the overlap happens by construction. Nothing had to be written
for it, which is worth recording so nobody later removes the overlap thinking
it is sloppy.

**Ardour does not declick a non realtime export** (`disk_reader.cc:345-350`),
which is a smaller version of the rule this engine already has: a bounce has no
monitoring in it at all.

**And two factual corrections to `MonitorRule.h`, found by reading the bytes it
cites.** The header said hearing both at once is "reached only through
`RecSoundOnSound` record mode or inside the record pre-roll window". There are
four routes, and the one a user actually meets is two clicks away:
`RouteUI::monitor_release` (`route_ui.cc:923-942`) XORs one bit per button, so
pressing In and then Disk leaves `monitoring_choice() == MonitorCue`, which
`route.cc:6629-6641` returns directly. The other two are the session wide
`MonitorChoice` and the pre-roll window. The sentence was true of the automatic
path and did not say so. The second correction is that
`AudioTrack::get_input_monitoring_state` begins at `audio_track.cc:191` at that
commit rather than at 197, which is the `get_record_mode()` read inside it.

### What was built

`MonitorRule::Media { heard, silenced }`, per insert, defaulting to `heard`
because that is what every project saved before tonight was doing, so no
existing mix moves: the same argument `SendTap::defaultTap` makes.

The decision is `MonitorRule::playbackAudible`, and it is written in terms of
`inputAudible` rather than beside it, which is what makes the tape machine
behaviour fall out instead of being implemented twice. Under
`Rule::tapeMachine` the input is not audible during playback, so the
arrangement is heard; the input is audible once the pass starts, so the
arrangement is gated; and the per insert override, the arm and the transport
all reach the gate through the one function that already reads them.

### The audit, which found the change broken, and what it cost

The `auditor` agent was given the diff and told to assume it was wrong. It read
the pre-change `mixMonitorInput` and `renderAudioClips`, `renderOffline`, the
device callback, `updateLatency`, `latchGainRamps`, `InputSource::resolve`, both
tests and the mutation log, reran the mutation harness itself, and wrote four
scratch programs against the real headers to measure the claims. **It found one
critical fault and six smaller ones, and the critical one would have shipped a
studio that exports the wrong file.** Six and not the five this said at first:
the one that was softened rather than fixed, the shared gatherer's "cannot
drift", is still a finding, and a second pass counted it.

**A bounce WAS gated, and chopped once per block.** The engine forced the ramp's
**target** to one for a render and left the **read** alone. During a render
nothing advances the ramp, because the live mixer is paused for the whole of
one, so a gate frozen closed by live playback travelled from where it sat
towards one over five milliseconds from the start of every block and then began
again. The exported file carried an amplitude sawtooth at the block rate.
Measured at 48 kHz: at 2048 samples the mean gain is 0.94, at 512 it is 0.77,
and at 128, which is what somebody tracking a guitar is running, it is 0.27,
which is **11.4 dB down and buzzing at 375 Hz**. Reproduced here independently
before anything was changed.

Three things about it are worth more than the fix.

**The comment above it said the opposite of what the code did**, which is the
defect this file keeps recording. It read "A BOUNCE IS NEVER GATED, whatever
monitoring is doing ... this flag is exactly am I in a bounce and cannot go
stale." Every clause of that is true and the conclusion does not follow: the
flag was fine and the thing it was wired to was a target rather than a gain.
The auditor named the shape exactly, and it is the shape the 11-27 entry
recorded: a sentence that **reasons correctly about one quantity and concludes
about another**. That entry was about a bin and a band. This one is about a
target and a gain.

**It was in the engine, which is why nothing could see it.** `CLAUDE.md` says
that decisions moved back into the engine stop being testable, and this change
moved one there and it was the one that was wrong. The fix is not a patched
expression: the decision is now `GainRamp::Ramp::gatedGain`, which answers with
the gain, and `Tests/GainRampTest.cpp` sweeps it over every ramp position,
target, step and offset while rendering and asserts the answer is exactly one.
That sweep is three lines. It would have failed on the first run.
`checkABounceIsNeverGated` also reconstructs the old form and prints what it
measured, so the figures above come from something that still runs rather than
from a scratch file, and it asserts the old form really was more than 6 dB down
at 128 samples, so nobody can later read the whole thing as a tidy up.

**The mutation harness had named this exact gap and the number looked clean
anyway.** Its own header said the bounce rule was the auditor's to cover rather
than something it could reach, 27 of 27 were caught, and the feature was broken
the whole time. A mutation score is a number about whatever the mutations can
reach, and the honest reading of a list of things a harness cannot reach is not
"these are covered elsewhere" but "these are the decisions still sitting
somewhere nothing tests". Four mutations now reach `gatedGain`, including the
fault exactly as it shipped.

**The second finding was the same frozen ramp from the other end.** The ramps
were advanced at the end of `renderAudioClips`, which only runs while the
transport is moving, so a gate whose target had gone to zero while the
transport was stopped, which is an armed strip with a microphone on it, was
still wide open when somebody pressed play: the first five milliseconds of that
strip's arrangement were a tick of the previous take, every time. And the
mirror case faded an arrangement in at the top of the next playback. The
advance is now `AudioEngine::advanceClipGates`, called once per block from the
device callback outside the `sequencing` test.

**Four smaller findings, all taken.**

- **"Reset this strip" did not reset it.** That menu item's own comment makes
  the general argument, written after an earlier audit found the input stage
  missing from it: "a strip reset to its defaults and left holding one setting
  nothing else holds is a strip that behaves differently with nothing on it to
  say so." This was the fourth instance of it and the strongest, since a strip
  left on `silenced` goes quiet whenever its input is monitored and a reset is
  exactly what somebody reaches for. The audit quoted the function's own
  comment back at it.
- **A comment that said the opposite of its own strings.** `mediaName`'s doc
  comment claimed the word "monitor" was avoided in both names. Both names use
  it. The hazard it described is real, and what actually keeps these apart from
  the three input items beside them is that the **arrangement** is the subject
  in both. The comment now says that, and the test asserts it: the first
  version of that check encoded a weaker rule which both strings happened to
  satisfy, which is a test written to the code rather than to the claim.
- **A source overstated in one paragraph and disclaimed in another.** The
  reference table said Reaper's option is "switched off **by default**", and a
  paragraph further down said Reaper's default for it is not published. Both
  were in the same comment. The table now says what is sourced, which is the
  behaviour with the option off, and points at the note.
- **Two figures quoted from a measurement nobody kept.** `GainRamp.h` said the
  closed form disagrees with the iteration on "about one sample in 260",
  "measured over 102 million samples". The committed check sweeps three and a
  half million and reports about one in seventy. The bound, 8.7e-15, was
  honest. The rate and the count were from a scratch sweep, which is precisely
  what `CLAUDE.md` asks a quoted number not to be, so the header now quotes the
  bound only and says to read the rate off a run.

**And three things the audit checked and did not find**, recorded because a
clean finding is worth as much as a fault. The refactor of `mixMonitorInput`
onto the shared gatherer is behaviour preserving cell for cell, including the
zero input device and the unassigned insert, and no comment carrying an earlier
audit finding was lost. The audio thread rules hold: no allocation, no lock, no
logging, fixed bounds, everything inside the existing try lock. And
`setInsertMonitorMedia` is right to take no graph lock and skip
`updateLatency`, verified structurally rather than taken: `mayBeAudible` does
not take a `Media` and `playbackAudible` calls `inputAudible` rather than the
reverse, so no graph input can depend on it.

One claim was softened rather than fixed. The header and the engine said the
shared gatherer means the two decisions "cannot drift". They share the code and
not the values: it is called twice per block with `renderAudioClips` between,
so an arm flipping in that window is read at two instants. The consequence is
bounded by one block of a five millisecond ramp, so it is documented rather
than latched, with the weaker word.

### What is deliberately not in it, named rather than left to be found

- **The gate is per insert and there is no project wide default.** Reaper's is
  per track only and has the same gap. Sixteen strips means sixteen settings
  for somebody who wants the tape behaviour everywhere, and a project wide
  default with the per insert value overriding it is the obvious next night in
  this corner.
- **An instrument channel folded into the same insert is not gated**, only the
  playlist's audio clips. The arrangement's audio on a strip is what a player
  records over; an instrument that happens to fold there is a different source,
  and gating it would be a surprise nobody asked for.
- **For about ten milliseconds after somebody changes a strip's input while
  monitoring it, that strip is quiet on both counts.** The monitor fades out,
  swaps the channels at silence and fades back in, and the gate follows the
  decision rather than that level on purpose, because following the level would
  bring the arrangement back for those milliseconds and take it away again,
  which is a flutter rather than a fade. The audit went looking for a both
  silent path and this is the one it found; the header now says so rather than
  stating an absolute.
- **Nothing here reaches a punch.** `Capture::recording` is still the whole
  record pass rather than the punch window, for the reason `MonitorRule.h`
  already sets out at length, so the gate closes when the pass begins and not
  at the punch point. Avid's four phase definition is the primary source
  showing exactly what that costs, and it is quoted at the header rather than
  left as a general regret.

## 2026-12-04: a per insert monitor override, and the premise it breaks

### What was looked at

Nine open pull requests, every one a `harden/` branch again, so there was no
draft of this lane's own to finish. Between them they hold `Project.h`,
`MainComponent.cpp`, `PianoRollComponent.cpp`, `PlaylistComponent.cpp`,
`RELEASE_NOTES.md`, `Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`,
`Punch.h`, `NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`,
`Fx/Svf.h` and `Fx/BellMatch.h`. `Source/Synth` and `Source/Fx` are built by
hand and are out of bounds whatever the pull requests say.

The 12-03 entry did this lane a favour by re-deriving a deferral rather than
copying it, and the candidate it unlocked is the one taken tonight. Its words:
the per insert monitor override "is now a live candidate for any night: nothing
holds it". Re-checked rather than taken on trust, and it is still true. The new
state is one atomic per insert, saved at the `INSERT` element of
`ProjectIO::save`, restored in `load`, reset in `ProjectIO::resetEngine`, and
not undoable because no mixer state is. Every one of those files is free.

**Corrected after the audit, because this entry had that in the wrong place,
and it is the second entry running to make the same mistake about the same
thing.** It said the state is an atomic in `AudioEngine::InsertControls`. It is
not: it is a separate `std::array<std::atomic<MonitorRule::Override>,
kNumInserts>` declared beside `insertInput` and `insertArmed`, which is the
group it belongs to, and `AudioEngine.h` argues for that placement at the
declaration. The 12-03 entry's own lesson was that a claim about where insert
state lives went uncorrected for five nights because the nights that copied it
were the nights nobody checked it. This entry quoted that lesson and then
repeated the error in the paragraph under it. The code was always right; the
record was not.

| Candidate | Verdict |
|---|---|
| **A per insert monitor override, defeating both the arm and the project rule** | **Chosen.** Unanimous across the four studios that have one and this studio has nothing like it. It is the half of the monitoring work the 11-25 entry deferred and named as the next night in that corner. Daily for this owner: hearing yourself on a strip without arming it is how you set a level or check a microphone, and Apple document that as the control's purpose. And the research found it carries a latency consequence that is a correctness matter rather than a convenience, which is below. |
| A per strip delay to time align two microphones | **Deferred, fourth night.** Still `LatencyGraph.h`, still held by #72. |
| Loudness normalisation on export | **Deferred, fifth night, on a hold re-checked by the 12-03 entry and still real:** `ExportJob` takes its depth and dither as constructor arguments at `MainComponent.cpp:3204`. |
| The dim amount persisted, and a control room light on the toolbar | Deferred on `MainComponent.cpp`, owed since 11-26. |
| Muting a track's own playback while its input is monitored | **Still deferred, and the research sharpened why.** It is Ardour's `RecordMode`, and in Ardour the monitoring decision does not make it: it reads it. Building it here means the arrangement gating one playlist track's clips while a take runs. A night of its own, and it is the feature that would make this studio's monitoring states match Ardour's four rather than its own two. |
| Markers and a tempo map | Still the two largest known gaps in the arranging half, still `Project.h`, still bigger than one night. |
| A compressor | Still the largest missing effect and still out of lane. |

### Why this is worth a night

The studio has one monitoring answer for all sixteen inserts: the toolbar's
`Choice { off, armed, always }`, plus the project wide `Rule` that 11-25 added
for what "armed" means while the transport rolls. **There is no way to say
anything about one strip.** Every reference has one, and the thing it buys is
the ordinary case: hearing yourself on a strip you have not armed.

Apple state that as the control's whole purpose, in their own words: "You can
turn on input monitoring to monitor audio tracks that are not enabled for
recording." For somebody recording guitar and vocals through an eight input
interface, that is checking a microphone, setting a preamp level, or playing a
part along with the arrangement before committing to a take, and today the only
route to it is arming the strip, which also arms it to record.

The other half is the strip that should never be monitored at all, which this
owner's interface makes likely rather than exotic: a UMC1820 has eight inputs,
and a reamp return or a second room microphone left plugged in is monitored on
every pass under `Choice::armed` the moment it is armed, and under
`Choice::always` whether it is armed or not.

### The specification, with each answer's source

The `dsp-researcher` agent was given twelve questions. It sparse cloned Ardour
at `b38ef9be00ffaaf297ea3cb72b84bbfb39d8904c` and read `libs/ardour`,
`gtk2_ardour` and `libs/pbd` as bytes, and it read Avid's Pro Tools First 12.3
help, the Pro Tools 10 Menus Guide, Avid's Pro Tools Shortcuts 2025.10, Avid's
current web user guide, Apple's Logic Pro User Guide and the Logic Pro 9.1.6
manual, the Reaper User Guide 7.26, the ReaScript API reference, and
Steinberg's shared Cubase and Nuendo topics. It wrote no code, it marked every
claim as read-from-source, read-from-manual or inference, and it named what it
could not reach. **Four of its findings changed the design and one of them is
the reason this entry exists.**

**Nobody ships the control this studio is about to build, and that is said
plainly rather than papered over.** The count:

| Reference | Per track control | States | A "defer to the global rule" value? | Can force monitoring off for one track? |
|---|---|---|---|---|
| Ardour `MonitorChoice` | two latching buttons, In and Disk | two bits, four combinations | yes, `MonitorAuto = 0`, and it is the default | the input yes, by choosing Disk; silence no |
| Pro Tools TrackInput | one button | two | yes, the unlit state is "follow Auto Input" | no |
| Logic Input Monitoring | one button | two | yes, off follows the arm and Auto Input Monitoring | no |
| Cubase Monitor | one button | two | no, the automatic modes drive the button | under Manual only |
| Reaper `I_RECMON` | arm button's context menu | three: 0 off, 1 normal, 2 tape style | **no**, value 2 is a rule rather than a deferral | yes, `I_RECMON = 0` |

So two-state is the majority shape, by three independent manufacturers, **and
the two-state ones can only force monitoring on**: their off state means
"defer". The two references that can force one track silent are the two that
are not plain two-state buttons. **No reference ships a single tri-state off,
automatic, on control**, and this studio's is a synthesis of Logic's "force on
and defeat everything" with Reaper's off value, built as three values because
this studio has a project wide rule to defer to and a two-state button with no
deferring value is the one shape nobody has. `MonitorRule.h` says that it is a
synthesis rather than borrowing an authority that is not there, which is what
`CLAUDE.md` asks for where a standard genuinely does not exist.

**Ardour's `MonitorChoice` is a two-bit field, not a tri-state**, which was the
first assumption to go. `types.h:524-529`: `MonitorAuto = 0`, `MonitorInput =
0x1`, `MonitorDisk = 0x2`, `MonitorCue = 0x3`, used bitwise throughout, with two
independent latching buttons in the GUI that XOR one bit each
(`route_ui.cc:923-942`). So in Ardour force on and force off are not opposite
ends of one control, and **`MonitoringSilence` is unreachable from the per route
control at all**: the explicit block ORs in only the bits that are set and is
entered only when at least one is, so Ardour's "off" for the input is spelled
"hear the playback instead". The same control is declared to automation as a
three point enumeration, Auto, Input, Disk (`parameter_descriptor.cc:211-220`),
so both shapes are true of one control. The tri-state here is right for this
engine because this engine has no disk side, which `MonitorRule.h` already
documents at length: with nothing to say about the playback, two bits collapse
to one axis. That is a derivation and the header says so.

**The precedence: the override is read before the project rule, before the
transport and before the arm.** `Route::monitoring_state()`
(`libs/ardour/route.cc:6619-6752`) in order: a null guard, then the per route
explicit request which **returns** at `:6629`, then the triggerbox mask, then a
**session wide `MonitorChoice`** which also returns, and only at `:6667-6673` are
`session_rec`, `roll`, `auto_input` and the arm read at all. Two things follow.
An explicit choice of Disk silences the input **while the track is actively
recording**, which is reachable in Ardour by one click and is the cell most
likely to be got wrong. And Ardour's layering is three deep rather than two:
the per route choice and the session choice are **the same type with the same
four values**, differing only in which wins. That is a stronger precedent than
the 11-25 entry knew about, and it is the argument for the override and the
toolbar's gate sharing a vocabulary.

**Pro Tools' definitions are now sourced, closing a gap the 11-25 entry
recorded as open.** Avid's Pro Tools 10 Menus Guide, pp. 30-31, defines Auto
Input Monitoring: "when session playback is stopped, Pro Tools monitors audio
input", "When playback is started for a punch-in, Pro Tools monitors existing
track material up until the punch point", "While punched in, the input signal is
monitored. On punch-out, monitoring switches back to the existing track
material", "This is similar to the auto-switching logic found on digital and
analog multitrack tape machines." Three things in that. The 11-25 gap is closed,
by a 2011 document for a current behaviour, which is said when it is cited.
**Avid name the tape machine too, so it is three manufacturers and not two**,
and `MonitorRule.h` said two. And Avid's Auto Input is punch aware in four
phases, which `Rule::tapeMachine` is not and cannot be: that is the primary
source showing exactly what the punch gap in that header costs, quoted at it
rather than left as a general regret.

**Logic is the closest reference to what is built here**, and its per track
button defeats both the arm and the global rule in one direction: "the Record
Enable button and the auto input monitoring feature do not affect software
monitoring", and "This works when Logic Pro is stopped or playing", and "You can
leave the Input Monitoring button turned on before, after, and during
recording."

**Storage is a number, and Ardour has a comment in its own loader saying why.**
It writes both a name and a number for the per route choice and reads the
number, because `MonitorCue` is the OR of the other two bits, so its bitfield
name serialiser collapses every nonzero value to `MonitorCue`
(`route.cc:3394-3400`, with that comment; `enums.cc:366-370`). So the existing
`ruleToStored` and `ruleFromStored` discipline is the established one, with the
caveat the researcher drew out: do not give the override's values bit
semantics, because the moment one value is the OR of two others a named form
stops round-tripping.

**The declick is already here and the figure matches.** Ardour declicks the
explicit choice and the automatic rule with the same machinery because they
come out of the same function, through one preference, `use_monitor_fades`,
default true. Its `DiskReader::DeclickAmp` is a one pole with `a = 800/fs`
applied every 4 samples (`disk_reader.cc:1675-1684`), which is a **5 ms time
constant, sample rate independent**: the same figure as this engine's
`GainRamp::levelSeconds`. So the override goes through `inputAudible` and comes
out at `mixMonitorInput`'s existing ramp with nothing new added, and the header
now cites the quantity that is actually the same rather than the Pro Tools one
it was overstating, which is a punch boundary crossfade from the v6 reference
guide and not a floor on monitor path gain changes at all.

### The finding that is a correctness matter

`MonitorRule.h` carries a section headed "Latency: nothing moves, and that is
a finding", which states that a monitoring rule is not something
`updateLatency` has to be called for, and gives the reason: every rule in that
file is a function of the transport and the arm, which the compensation graph
already refuses to depend on.

**A per insert override breaks that premise, and the header's own prose would
have been the thing that caused the bug.** The override is per insert state
that changes on the message thread and that changes whether a live input is
audible, which makes it exactly like the monitoring choice and nothing like the
arm. `CLAUDE.md` names forgetting `updateLatency` as the compensation fault
least able to announce itself. So that section is rewritten rather than left,
and every path that sets the override calls `updateLatency` under the graph
lock.

Both directions of it matter, and only one is an optimisation.

**Forcing a strip on must make it exempt even when the toolbar says off.** The
exemption today is `monitorMode.load() != Monitor::off && ...assigned`
(`AudioEngine.cpp:483-486`). An override that makes a strip audible while the
gate is off, against an exemption still gated on that same gate, is a player
hearing themselves through the full compensation delay, which is precisely the
state the exemption exists to prevent. That is not a trade, it is the bug.

**Forcing a strip never should return it to full compensation**, and the
references support the scoping more cleanly than they support anything else
that was asked of them. Every reference that reduces compensation for
monitoring scopes the reduction to tracks that are **record enabled** (Pro
Tools' Low Latency Monitoring, which bypasses plugins and sends on armed tracks
routed to the monitor outputs; Cubase's Constrain Delay Compensation) or leaves
it alone entirely (Ardour, Reaper, Logic). **Nobody scopes it to "has an input
assigned", which is what this engine does.** So a strip told it will never be
monitored is paying an exemption that buys nothing, and the header says it
follows the scoping the references use, explicit intent or the arm rather than
mere wiring, rather than claiming anybody specifies it.

**So the graph and the audio path must answer from the same place**, and that
is what decides the shape of the header. `inputAudible` cannot serve the graph:
it reads the transport and the recorder, which `updateLatency` must not depend
on. So there is a second predicate, `mayBeAudible`, over only the things that
change on the message thread, and the invariant between them is the property
the test is built on: **anything `inputAudible` makes audible, `mayBeAudible`
must already have exempted.** An engine that can open an input on an insert the
graph did not exempt is the fault with no symptom, and it is now one line of
arithmetic in a JUCE free header over a state space small enough to enumerate
whole.

### What Ardour does with its monitoring choice and latency, which is nothing

Worth recording because it was asked as a leading question and the answer came
back no. Every caller of `monitoring_state()` and `monitoring_choice()` was
enumerated: the disk gain and buffer routing, the declick, the MIDI fallback and
the GUI display. **None is in a latency path.** From the other side,
`Session::update_latency_compensation()`, `Session::update_latency()`,
`Route::set_private_port_latencies()` and `Route::update_port_latencies()`
contain no reference to monitoring at all. Changing the per route choice
recomputes nothing latency related: `Track::monitoring_changed` forwards to each
processor, and `Plugin::monitoring_changed` sets `_resolve_midi = true`, which
flushes hanging notes. Ardour's answer to monitoring latency is `MonitorModel
{ HardwareMonitoring, SoftwareMonitoring, ExternalMonitoring }`, which hands the
job to the interface rather than exempting a route.

Reaper goes the other way and is worth knowing: it lets compensation delay the
monitor path and then offers "Preserve PDC Delayed Monitoring in Recorded
Items" so that what you heard is what you get. The opposite architectural
choice from an exemption. So this studio's exemption is its own decision, which
is already documented at `updateLatency`, and the override narrows it rather
than extending it.

### What could not be established, named rather than filled in

- **What Pro Tools' blue and green InputMonitoring modes mean.** Avid's
  Shortcuts 2025.10 proves they exist and that they are a **delay compensation**
  distinction on the per track input monitoring button, which makes them the
  single most relevant precedent for the paragraph above, and no reachable Avid
  document defines them. `kb.avid.com` refuses automated fetches and no current
  Pro Tools Reference Guide is on a reachable host. The best gap in this entry,
  and the one most worth another attempt.
- **The current Pro Tools Reference Guide, at all.** Open since 11-25.
- **Whether Cubase's per channel Monitor button does anything under the three
  automatic modes.** Steinberg documents the modes and the button separately
  and never their interaction. The researcher's reading, labelled inference: the
  three automatic modes drive the button from the arm and the transport rather
  than replacing it, so Cubase is one two-state switch plus a rule for who sets
  it rather than an override at all.
- **Which Auto Monitoring mode Cubase ships with.** Still not printed. Open
  since 11-25.
- **Whether Reaper has a global monitoring gate.** Only new track defaults were
  found. Not found rather than does not exist.
- **Any documented ramp for a per track monitor toggle in Reaper, Logic or
  Cubase.** Nothing in any of them. Absence from the manual is not absence from
  the product.

### The audit, and the two things that shipped broken in the first version

The `auditor` agent was given the diff and `CLAUDE.md`, and it ran twenty four
mutations of its own against the real header on top of the test author's
thirty eight. It could not break the invariant, the compensation graph, the
export path, the file format, the four things new state needs, the strip's
pixel budget or the test, and it says what it tried so nobody repeats it. What
it found was the interface and the prose.

**One of the three states of the new control drew invisible**, which is the
finding worth the most. This look and feel fills a toggled button with
`buttonOnColourId`, which is set application wide to `Ahp::bone`, and the first
version wrote `Ahp::bone` as the text colour for `never`: bone on bone, a
contrast ratio of exactly one, so the word was not dim but absent. The comment
sitting above it is why it got through, and it is the instructive part: it
reasoned about the colour the **border** goes to when a button is toggled,
rejected `Ahp::muted` as "grey on grey", and never looked at the fill at all.
`Ahp::muted` on bone is legible. The option rejected for being illegible was
the more legible of the two.

Of every control on the strip this is the one that had to be readable in that
exact state. The argument for clearing the override in "Reset this strip" is
that a strip left on `never` is silent and somebody cannot see why, and a blank
white button is the thing that would have told them.

**Right clicking the new button cycled the override and opened the menu
together**, which from `automatic` advances to `always`: a live input opened,
the insert taken out of delay compensation, and then a menu with "Always
monitor this input" already ticked, so the state looks like it was asked for.
Escape leaves the microphone open. The tooltip the change itself adds tells
people to right click, so it is a path the feature advertises.

`juce::Button` does not filter on which mouse button and the strip is a mouse
listener on its own buttons, and **this project has audited that exact hazard
twice and written it down both times**, including the note at the control room
that "the hazard was known and the guard written one control too narrowly".
Then it was written one control too narrowly again. The `arm` button next door
had the same hole and had had it since before either of the other guards was
written, so both are fixed here: a right click on `arm` was a take that
silently did not happen, or one that silently did.

### The prose findings, which are most of them

Seven, and the pattern in them is worth more than any one.

**The five millisecond equivalence was wrong, in the sentence correcting
another wrong figure.** The first version of that paragraph cited a four
millisecond Pro Tools crossfade as a floor on monitor path gain changes, which
overstates a punch boundary behaviour. The correction replaced it with Ardour's
declick figure and claimed five milliseconds was "the same quantity rather than
a comparison". Ardour's is a one pole **time constant**: 63 per cent of the way
there at 5 ms and about 23 ms from done. `GainRamp` is a linear slew that
arrives, so a full travel takes exactly 5 ms. Same digits, different
quantities, and the engine's transition is about five times the faster of them.
`GainRamp.h` already said in its own words that nobody publishes a figure for
this, so the second version was quietly contradicting another header and
borrowing an authority it explicitly denies. No number is quoted there now:
`GainRamp.h` is where the argument lives.

**A citation was stretched to cover something it does not say.** `always`
beating the toolbar's gate was justified with Logic's "the Record Enable button
and the auto input monitoring feature do not affect software monitoring", which
is about the arm and the automatic rule and says nothing about a studio wide
switch. The behaviour is right and the reference for it is Ardour, read as
bytes: it has a **session wide** `MonitorChoice` of the same type and the same
four values as the per route one, and the per route one returns before it is
reached. Two references, each covering a different half, cited separately now.

**An example that pointed at a gap that does not exist.** Both engine call
sites and the header said an assignment to input 7 on a two input device is
assigned and does not resolve. `InputSource::resolve` **clamps**, so that strip
is monitored from input 2 and resolves perfectly well; `valid` is false for one
reason only, a device with no input channels at all. The asymmetry between the
two callers is real and the direction the implication needs still holds. The
example was the thing a reader would use to judge how far apart the readings
are, and it was wrong.

**`parameter_descriptor.cc:214` was cited as a default and is a range bound**
(`lower = MonitorAuto`), so Ardour's shipped default is twice over and not
three times. **The explicit return was cited at its branch**, `:6629`, rather
than at the return itself, `:6641`. Both now say what is there.

**A comment said the submenu was above the project wide one** and gave the
reading order mirroring the precedence order as the reason, while the code
added it below. The code moved rather than the comment, because the argument
was right.

**A tooltip named the one pair of things that cannot be the cause.** It said
the question this control generates is "I set it to always and I still cannot
hear myself" and that the answer is the toolbar's monitoring control or the
project rule. Those two are exactly what `always` outranks. It now names the
causes that really can silence such a strip, in the order to check them.

**And `Choice`'s own documentation had aged into a false claim**, two hundred
lines above the section that was rewritten for precisely that reason: "`off` is
nothing" stopped being true of an overriding insert the moment this landed. The
Latency section was rewritten on that argument and this sentence was missed in
the same pass, which is as neat a demonstration of the failure as this file
has.

**This entry was wrong about where its own state lives**, which is corrected
in the paragraph at the top. The 12-03 entry's lesson was that a claim about
where insert state lives survived five nights because the nights that copied it
were the nights nobody checked it, and this entry quoted that lesson and then
repeated the error underneath it.

### What is deliberately not done, and the one hazard in it

**The toolbar still says "Monitor: off" and does not say a strip can override
it.** `MainComponent.cpp` is held by #77, and that file owns the monitoring
combo box, its item text and its tooltip.

The hazard is specific rather than cosmetic, so it is named rather than left to
be found. A microphone on a strip set to `always`, speakers on, the room starts
to ring: the obvious move is the toolbar's monitoring control, and selecting
"Monitor: off" will not stop it, because that is what `always` means and what
every reference that layers these two does. Nothing at the toolbar says so.

Three things make it a gap rather than a reason to hold the work. The strip's
own tooltip says it plainly, including "Use headphones: it stays open even with
monitoring switched off up there", which is where somebody who set the override
is looking. The state cannot arrive by accident any more now that the right
click hole is closed: it takes a deliberate choice on one strip. And the same
judgement was made on 11-26 for the same file, over the dim amount and the
control room light, on the argument that holding features on a file lock with
no known end date is worse. What is owed when `MainComponent.cpp` comes free:
the combo box items and tooltip should say that a strip can override them, and
the toolbar should show when any strip is doing so. That is the fourth thing
owed on that file now.

**No per send override**, for the reason the 12-03 entry gave about per send
polarity: a send is a copy of a strip that already carries the strip's answer.

**No punch awareness**, which is the gap `MonitorRule.h` has carried since
11-25 and which this does not close. Avid's four phase Auto Input definition is
now quoted at it so the shortfall can be read rather than inferred. An override
settles the punch for one strip by answering for the whole pass instead of per
phase, which is the honest workaround and not the fix.

### Shipped, and the release decision

Merged as #104 with all four CI jobs green on all three platforms, which is
more than the merge rule asks for: `tests`, `windows-latest`, `ubuntu-latest`
and `macos-latest` all came back success on `7024886`. The Windows job passing
is also the ASIO configure check passing, since that step matches on CMake's
own line.

Written up under a **new `## Since v0.11.0` heading** in `RELEASE_NOTES.md`.
Worth a note because the heading was not there: v0.11.0 was cut on 12-03 and
carried the strip input stage, and the newest heading in the file was still
`## Since v0.10.0`, the one that release was cut from. So a change written
straight into the newest heading would have been filed under a release that
already shipped without it. The summary paragraph at the top leads with the
override, which is the thing the 11-26 entry had to fix by hand before
dispatching a build.

**No release cut tonight, and the reason is the span rather than the state of
the tree.** The last tag is v0.11.0, cut yesterday, and `main` is two commits
past it: this change and one `harden/` merge. One user visible thing over one
day is not a release, and the standing question above is explicit that "the
span has grown" is no reason on its own. Nothing here is unfinished or red.
What would make it a release is a second or third thing a musician touches
daily landing on top of this, which is exactly what the 11-26 entry described
as the test it passed.

### Citation drift, fixed while the file was open

Ardour moves these every release, and this is the second session running to
re-find the same lines. `MonitorRule.h` cited `route.cc:6622` for the explicit
early return, which is `:6629` now and is the null guard at the old number;
`:6710` and `:6722` are `:6715` and `:6727`; `types.h:536` is `:537`;
`disk_reader.cc:500` is `:502`; `audio_track.cc:190` is `:191` for the signature
and `:197` for the `RecordMode` read. The durable citation is the function name
plus the commit rather than the line, and the header's style is changed to that.


## 2026-12-03: the input stage of a mixer strip, which the studio diagnoses and cannot fix

### What was looked at

Nine open pull requests, every one a `harden/` branch again, so there was no
draft of this lane's own to finish. Between them they hold `Project.h`,
`MainComponent.cpp`, `PianoRollComponent.cpp`, `PlaylistComponent.cpp`,
`RELEASE_NOTES.md`, `Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`,
`Punch.h`, `NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`,
`Fx/Svf.h` and `Fx/BellMatch.h`. `Source/Synth` and `Source/Fx` are built by
hand and are out of bounds whatever the pull requests say.

The three candidates recorded on each of the last five nights were checked
again rather than copied forward, and **one of the three deferrals turns out to
have been wrong about where the state lives.** That finding is the reason
tonight had a candidate at all, so it is written down first.

### The deferral that was wrong, and the general lesson in it

Five entries running have recorded "a per insert monitor override, deferred on
`Project.h`", on the 11-25 entry's reasoning: "it needs per insert state that is
saved, loaded and reset, and that state belongs in `Project.h`".

**Per insert state does not live in `Project.h` and never has.** It lives in
`AudioEngine::InsertControls` as atomics, and the four things `CLAUDE.md`
requires of new state are, for an insert, in files that are not held:

- saved in `ProjectIO::save`, at the `INSERT` element (`ProjectIO.cpp:602`),
- restored in `ProjectIO::load`,
- reset in **`ProjectIO::resetEngine`** (`ProjectIO.cpp:389`), not in
  `Project::clearAll`,
- and undo does not come into it: `Project::capture` (`Project.h:2079`) holds
  tracks, selection, groove and clips, and **no mixer state at all**, so the
  fader, the pan, the mute, the sends and the send taps are none of them
  undoable. New insert state that follows them is not a gap.

So the lock on that corner of the mixer was never real. The 11-28 entry's own
warning is exactly this shape, written about a different deferral: "a deferral
ages into a false claim about what is missing". It applied to three of its own
lines and nobody re-read them. **The lesson for a later night: re-derive a
deferral's lock from the code before copying it forward, especially one that has
survived several nights, because the nights that copy it are the nights nobody
checks it.**

Loudness normalisation on export is **not** in that category and stays deferred
for the fourth night, on a hold that was re-checked and is real: `ExportJob` is
constructed at `MainComponent.cpp:3204` and takes its depth and dither as
constructor arguments, so the choice cannot reach it without that file. The
preference route the shaped dither used reaches `Preferences.h` and
`PreferencesWindow.h` only; what reads a preference and hands it to the job is
still that one line.

### Why this is worth a night

The mixer has no polarity switch and no input trim on any strip. Every console
has both in its preamp, every studio on the reference list has both or an
equivalent, and this one has neither, on any of its sixteen inserts.

What makes it sharper than an ordinary absence: **the studio already diagnoses
the fault it cannot fix.** The control room section merged on 11-26 with a mono
fold and a per leg polarity invert, and the tooltip on that invert
(`MixerComponent.h:1268`) says in so many words that "a polarity problem
between two mics shows up as the fold going thin". So the owner can hear that
he has one, and there is no control anywhere in the studio that corrects it.
The mix report's MONO COMPATIBILITY number points at the same thing from the
other side.

It is also the candidate that most helps this owner specifically. He records
guitar and vocals, and the two arrangements that produce a polarity error are
the two ordinary ways of recording a guitar: a microphone and a direct box on
the same instrument, and two microphones on one cabinet. Each insert already
takes its own input and any number of them record at once, so recording a
source two ways is something this studio can already do and cannot then blend.
A polarity error is the usual reason such a blend sounds thin, and the usual
reason somebody reaches for an equaliser to fix a problem that an equaliser
cannot fix.

| Candidate | Verdict |
|---|---|
| **A per insert input stage: polarity invert per channel, and an input trim** | **Chosen.** Missing entirely, standard everywhere, daily for this owner, already diagnosed by the studio and not fixable in it, and every file it needs is free. The arithmetic goes in a JUCE free header beside `PanLaw.h` and `ControlRoom.h`. |
| A per insert monitor override | **No longer deferred on a file, and the deferral was wrong.** See above. It is now a live candidate for any night: nothing holds it. Not chosen tonight only because the input stage is worth more to somebody recording one source two ways. |
| Loudness normalisation on export | **Deferred for the fourth night, on a hold that was re-checked and is real.** See above. |
| The dim amount persisted, and a control room light on the toolbar | Deferred on `MainComponent.cpp`, owed since 11-26. |
| A per strip delay to time align two microphones | **Deferred, and this is the one place tonight's scope is smaller than the 11-18 entry asked for.** That entry wanted polarity and a delay on the same night, on the argument that the delay is the half that actually fixes comb filtering. It is right about the arithmetic and the delay is still the better half, but a delay changes the compensation graph and `LatencyGraph.h` is held by #72. Polarity on its own is not a partial delay: it is the control that fixes a wiring error rather than a distance, it is what every console puts in its preamp, and the two are separate controls in every reference read tonight. Taken with the finding in Q7 below: a sign and a scalar move no compensation figure, so this half needs that file and the other half does. |
| Markers and a tempo map | Still the two largest known gaps in the arranging half, still `Project.h`, still bigger than one night. |
| A compressor | Still the largest missing effect and still out of lane: `Source/Fx` is built by hand and has two open branches in it. |
| A phase rotator or all pass alignment beside the polarity button | **Rejected, and the reason is the terminology finding below.** It has frequency dependent group delay, so unlike polarity it is not latency free and would need the held file. Putting it next to a polarity switch is also how the two get confused. |

### The specification, with each answer's source

The `dsp-researcher` agent was given eight questions and the project's rule
about established definitions. It sparse cloned Ardour at `4f6d47e` and JUCE at
the pinned 9.0.3 and read the real source, and it read the Ardour manual, the
Harrison Mixbus v10 and Mixbus32C v3 manuals, the Reaper user guide and
ReaScript reference, the Steinberg Cubase and Nuendo operation manuals, Avid's
Pro Tools help, the PreSonus Studio One 5 reference manual, SSL's own 4K B
channel strip guide and ORIGIN install guide, the AMS Neve 88RS manual, AES26
and the AES Pro Audio Reference. It wrote no code and it named what it could
not reach.

**Where the stage goes: first in the strip, and the references are unanimous.**
Ardour's `Route::setup_invisible_processors` (`route.cc:5693`) pushes trim to
the front (`:5841`) and inserts polarity immediately ahead of it (`:5926-5932`),
so both sit before the plugin chain, before the fader, before every send and
before the meter at every meter point but `MeterInput`. Mixbus says it in words:
"the input trim value is applied immediately after track playback, and BEFORE
any plugins in the redirect box". Cubase puts Pre-Gain and Phase in the Pre rack
and says "the Pre-Gain slider allows you to change the level of a signal before
it reaches the EQ and the effects section". Studio One's Input Gain adjusts the
signal "before it is sent anywhere else". SSL's channel strip documents the flow
as input, trim, polarity, then the rest. **Nothing read tonight puts either
control after the inserts.** So it goes at the head of `processInsert`, which is
also the one function both playback and `renderOffline` call.

**Polarity is per channel, not per strip.** Ardour's `PhaseControl` holds a
bitset with `inverted (chn)` (`phase_control.h:50-58`) and
`PolarityProcessor::run` applies `_control->inverted (chn) ? -1.f : 1.f` per
channel (`polarity_processor.cc:70-73`); its GUI gives one button per channel up
to three. Studio One's stereo channels get two polarity buttons that "work
independently". Reaper is the dissenter with one boolean per track (`B_PHASE`).
Per channel is taken, because it is what the two references that publish their
model both do and it is the only one that can fix the real case: one microphone
of a pair, or one side of a stereo recording that was wired up wrong.

**The trim is +-20 dB, linear in decibels, exactly unity at the centre.** Ardour
publishes the range as a coefficient pair with the decibels in the comment,
`lower = .1`, `upper = 10` (`parameter_descriptor.cc:76-81`), and its interface
mapping is linear in dB; its knob carries an `ArdourKnob::Detent` at unity
(`mixer_strip.cc:131`), a dead zone that snaps. SSL's input trim is "+/-20 dB"
in SSL's own words. Studio One's is -24 to +24 in 0.1 dB steps. Neve's 88RS line
gain is -15 to +15 "with a centre detent". Pro Tools' Trim plug-in is an
attenuator, minus infinity to +6 or +12, which is a different control. +-20 dB
is the figure with two independent primary sources behind it, and the detent at
unity has two as well.

**What is recorded is not affected, and Ardour is the one reference that can be
read rather than inferred.** Its `DiskWriter` copies out of the buffer set at
its own position in the chain (`disk_writer.cc:617-628`), and at the default
`DiskIOPreFader` point that position is ahead of trim, with the code's own
comment reading "insert BEFORE TRIM" (`route.cc:5882`), and ahead of polarity
too. Pro Tools reaches the same answer by construction: its input stage is a
plug-in, and "inserts do not alter the original audio source files, but process
audio in real time, during playback". Cubase separates the input bus from the
track channel. **This studio gets that answer for free and it was checked
rather than assumed:** both recorders tap upstream of an insert's strip buffer.
The input recorders take the device's input through `InputSource`, and the
instrument recorder takes `channelSlots[].buffer` at the line whose comment
already reads "tap it before the mixer" (`AudioEngine.cpp:2060`). So a take on
disk carries neither the trim nor the polarity, which is what every reference
that documents it does, and the monitored and bounced mix carries both.

**The meter reads after the stage**, which is what a trim is for: the gain
staging it exists to do is done against the meter. Ardour's default meter point
is post fader (`route.cc:129`), downstream of both, and it makes the point
selectable rather than fixed. Here the strip meter already reads `slot.buffer`
after the effect slots (`AudioEngine.cpp:3066`), so it is downstream of the new
stage with no change at all. Nobody else publishes a meter tap.

**The click, which is the question with the surprising answer.** A polarity flip
on a running signal is a step of twice the sample value, and a trim read once a
block steps by however far it travelled. **Ardour smooths both, and it is the
only reference that does anything at all.** `PolarityProcessor::run` never
multiplies by +-1: it holds a per channel `_current_gain` and ramps toward the
sign through `Amp::apply_gain`, which is a one pole on the linear gain with
`a = 156.825f / sample_rate` (`amp.cc:260-286`), 24.959 Hz, a 6.37 ms time
constant at every sample rate, crossing zero about 4.4 ms in and landing within
1e-5 of the target after about 78 ms. Its trim is an ordinary `Amp` and gets the
same treatment. JUCE has no polarity facility anywhere in 9.0.3, and
`dsp::Gain`'s default ramp duration is zero, so out of the box it steps; its
`Multiplicative` smoothing cannot change sign at all and asserts on a target of
zero. **No manual from any of the studios mentions the click, in either
direction.** So the ramp time here is this project's own choice and the header
says so rather than implying an authority, in the same voice `GainRamp.h`
already uses about `levelSeconds`.

**Latency is unchanged, and that is a finding rather than an assumption.**
Neither `Amp` nor `PolarityProcessor` overrides `Processor::signal_latency`,
which returns zero (`processor.h:85`), so neither contributes anything to
Ardour's delay lines, and `PolarityProcessor::configure_io` refuses to change
the channel count, which is the other thing that would force a recompute. A sign
and a scalar are a per sample multiply with no state that delays anything: the
smoothing is a filter on the gain, not on the audio, so it adds no group delay.
This is why the night is available with `LatencyGraph.h` held, and the test
asserts it rather than trusting it.

**The word is polarity, and the control is not a phase shift.** AES26-2001
(s2017) is the standard for the quantity and uses "polarity" throughout. The AES
Pro Audio Reference's usage note is the sentence worth keeping: "Being 180
degrees out-of-phase and having inverse polarity are DIFFERENT things. We
wrongly say something is out-of-phase when we mean it is inverted. **One takes
time; the other does not.**" That is also the reason the latency finding above
holds for this control and would not hold for a phase rotator, which is why one
was rejected rather than added beside it. There is no standardised graphic
symbol: Ardour and SSL's ORIGIN print a slashed zero, SSL's channel strip
documentation prints a phi, and the careful sources mix the words themselves
(Ardour's class is `PolarityProcessor`, its control is `PhaseControl` and its
saved attribute is `phase-invert`; SSL names the control POLARITY and then
describes it as inverting the phase). The studio says polarity and prints the
slashed zero the control room section already prints, and the header records
that neither symbol is standardised.

### The five departures from the sources, each with its reason

**One ramp per channel carries both controls, rather than a ramp for the trim
and a sign applied separately.** The polarity is folded into the ramped gain as
its sign, so the target is `+-trimGain` and a flip travels continuously through
zero to the other side. Ardour does this for a send's polarity already
(`delivery.cc:723-725`, `target_gain()` multiplied by minus one) and keeps a
separate processor for a route's, which is a consequence of its processor
architecture rather than a decision about sound. Folding them is why a flip and
a trim move at the same moment cannot fight each other, and why there is one
state to latch for a render instead of two.

**The ramp is the project's own slew limiter rather than Ardour's one pole.**
`GainRamp::Ramp` is already a clamped slew limiter on a linear gain with its
state held across blocks, and the argument for it over a one pole is written out
at length in that header: it arrives exactly, so a settled strip is one exact
multiply and a steady mix is bit identical from block to block, where Ardour
needs an epsilon snap in four places because its one pole never arrives. A
target of minus one needs nothing added to it. At the existing `levelSeconds`
the full travel from +1 to -1 is 10 ms at every sample rate, which is the travel
at the trim's detent and not at every trim: see below.

**The flip is given a constant of its own, set to the level time.** Not a
different time, which an earlier version of this heading claimed and which
inflated this list by one: `rampSeconds = GainRamp::levelSeconds`, so a trim and
a fader of the same travel move at the same speed. It is a constant of its own
only so that a later night can change it without changing every fader.

The 10 ms is a travel and not a time, and the audit of 2026-12-03 is where that
is set out. It scales with the trim, because the sign is folded into the trim's
gain and the ramp is a slew limiter: 1 ms at -20 dB, 10 ms at the detent, 100 ms
at +20 dB. What does not scale is the figure the dip argument rests on, about
1 ms within a tenth of full scale, because that is two tenths of a unit of
travel wherever it starts. Ardour's 1.28 ms is comparable to that number and to
nothing else here, since its polarity ramps between plus and minus one only and
through a one pole whose arrival does not depend on the distance. The choice of
figure is admitted as a choice: no reference publishes one and no audibility
threshold for the artifact exists in the literature, which `GainRamp.h` already
found and recorded.

**Insert 0 has no input stage.** Ardour's master takes both. This studio treats
insert 0 as a different object in four other places already, each written down:
it is always a balance control rather than a panner, it never takes an input, it
is never the monitored insert, and it is what every other insert is lined up to.
A trim on the master is a gain on the whole mix, which is what the master fader
already is, and a polarity invert on the whole mix is inaudible on its own while
being exactly the kind of switch somebody leaves on. The loader refuses it on
the strip rather than silently honouring it, which is what the solo attributes
already do.

**The stage is skipped entirely when it is doing nothing.** Both channels
settled at exactly unity means no multiply at all, which is the common case by a
long way and the same argument the send ramps already make for their settled
path. It is exact rather than approximate because the trim law returns exactly
1.0 at 0 dB, which the test asserts as a property of its own.

### What is in the tree

- `Source/StripInput.h`, with no JUCE in it: the trim law, the polarity as a bit
  per channel with its stored form, the two folded into one signed target per
  channel, the pair of ramps the engine holds, and the two questions the engine
  asks per block, which are whether the stage can be skipped and what one
  channel of one block comes to.
- `Source/AudioEngine.{h,cpp}`: the two controls as atomics on `InsertControls`,
  the ramps on `InsertSlot`, the stage at the head of `processInsert`, the latch
  beside every other latch in `latchGainRamps`, and five accessors that all
  refuse insert 0.
- `Source/ProjectIO.cpp`: saved, loaded, reset in `resetEngine`, at format
  version 12.
- `Source/MixerComponent.h`: the trim knob and the two polarity buttons at the
  top of the strip, which is where they are in the signal path, and the strip 47
  pixels taller to carry them.
- `Tests/StripInputTest.cpp`.

### Mutation testing: 32 tried, 30 caught, and the two survivors are proved

The `test-author` agent wrote the test and mutated the header 28 times, catching
26, each broken copy compiled with the sanitizers exactly as `Tests/run.sh` has
them. Four more came out of the audit and are described below; all four are
caught now, and the control case was re-run to show the harness still passes
the real header.

The two survivors are both genuine no-ops and both were re-derived
independently by the auditor rather than taken on trust. `trimGain`'s exact
unity early return: IEEE 754 and C99 Annex F.10.4.4 require `pow (x, +-0)` to be
exactly 1.0 for any `x`, so removing it changes nothing, and the header already
says the line is for the reader rather than for the arithmetic. `canSkip`
comparing a ramp against `stage.target (c)` rather than against 1.0: the
function has already returned on `! isUnity()`, and `isUnity` is exactly "no
channel's target differs from 1.0", so the two calls are the same call.

Three things the mutation run paid for rather than confirmed: a check that was
being reached only through a sanitizer abort, which lost its diagnostics and now
reports in words; a latch case that used a trim of -4.5 dB, whose gain no float
can hold, which is what pins the multiply to double; and the discovery that
three breakages of the bounds guards are out of bounds reads that only the
sanitized build catches, which is `CLAUDE.md`'s own warning arriving again.

### What the audit found, which was four things and one of them is the night's lesson

The `auditor` agent was given the diff and the ten claims the change makes. It
broke two of them, found a user visible regression nothing in the diff
accounted for, and verified every citation against a fresh clone of Ardour at
the commit this entry names.

**The strip grew 47 pixels of controls and did not grow 47 pixels.**
`Strip::resized` takes from the top in sequence and gives the fader whatever is
left, so adding a row is not a layout that breaks but a fader that quietly
shrinks: it measured 33 pixels against 80 before, and the meter 29 against 76,
which puts the whole +10 dB above unity into 8 pixels of a control whose
interval is 0.001. The file two lines below the new block already cites an audit
that measured text to the pixel on the mute and solo buttons, and nobody
measured this. `stripH` is 297 now.

**The test never touched `StripInput::Ramps`, which is the only part of the
header the engine's ramps go through.** It drove a pair of loose ramps and its
own line for line copy of `Ramps::latch`, which is exactly what `CLAUDE.md`
names: a probe that demonstrates a fault against its own reimplementation of the
code demonstrates nothing. Four breakages survived the whole sanitized suite,
and the first of them is the reason this entry is worth reading:

**`canSkip` over a `Ramps` returning `true` silences the entire feature on
every block, and nothing anywhere says so.** The knob still moves, the button
still lights, the project still saves and loads, no meter changes, nothing
errors. That is the same fault as the reported latency of zero that would have
defeated the whole ASIO fix, and the same as the modulation sum flattened back
to the number it started at: a guard that defeats the feature it guards. The
other three were `latch` visiting channel 0 only, which is a 45 ms pan on the
front of every bounce at +20 dB; `latch` using channel 0's target for both
channels, so a strip with one side inverted slews across zero at the head of a
render; and the unity seeding dropped, which is masked today by
`audioDeviceAboutToStart` latching and would be a strip fading up the moment
anything stopped latching.

The general lesson, which is not about this feature: **a test that builds its
own copy of the thing under test will pass every breakage of the real one, and
the copy looks like a test harness rather than like a mistake.** The harness
here was correct, well commented and exactly wrong, and what found it was
asking which entry points the engine actually calls and grepping the test for
them. Worth doing on any header whose caller holds state on its behalf.

**"Reset this strip" left the input stage alone.** The menu item resets the
fader, the pan, the mute, the solo and the solo isolate, and the new controls
were not added to it. Its own comment is the argument against that: a strip
reset to its defaults and left solo isolated behaves differently from every
other one with nothing to say so, and a polarity invert is the stronger case,
because it is the one control on a strip whose effect is only audible against
another strip.

**And the stored string is not Ardour's format, though two comments said it
was.** `PhaseControl::get_state` prints its bitset through boost, whose contract
for `to_string` is that character `i` is bit `size() - 1 - i`, while its channel
0 is bit 0. So Ardour writes `"01"` for the case this writes `"10"`: the same two
characters with opposite meanings. Nothing is misread, because the save, the
load and the test all agree with each other. The fault was entirely in the
claim, which is the third time in this file that a comment has been the defect,
and anybody who believed it and wrote an import would have put the inversion on
the wrong microphone. The order here is kept, because channel 0 first is the one
that survives the strip getting wider, and the comment says that now instead of
borrowing an authority that reads the other way.

What the audit could not break, having tried: that playback and the export
cannot diverge, traced through every producer that writes into an insert buffer
including both send taps, the stems, the preview, the metronome and monitoring;
that the compensation graph does not move, and that neither `updateLatency` nor
`updateSolo` is owed a call; that both recorders tap upstream, verified from the
code rather than from the comment, and the loopback measurement with them; that
a strip at rest is bit identical to before the change; that no path leaves a
ramp at zero or mid travel into a render; that insert 0 cannot be given an input
stage, including through a hand edited file; that a file older than 12 opens
identically and a corrupt attribute comes back safe rather than wrong; and that
nothing added to the callback allocates, locks or logs. Every one of the
fourteen Ardour citations in the header and this entry was checked against the
real source and is exact, and the four figures quoted from Ardour's one pole
were re-derived.

Two notes it left that are not findings: `trimDb` is an atomic float while the
control, the clamp and the file are all double, so 0.1 dB comes back as
0.10000000149011612, which matters nowhere because the only exactness anything
claims is at 0 dB; and the glyph variable is named `phi` while holding a slashed
O, which is copied verbatim from the control room section including the name, so
the new code is consistent with the old and the inconsistency predates it.

### What is deliberately not built

- **No per strip delay**, which is the other half of time aligning two
  microphones and the better half. It needs `LatencyGraph.h`, held by #72, and
  the finding that this half does not is what made tonight available.
- **No detent on the trim**, which two references have. Both are a dead zone a
  drag can pass through rather than a snap, which is a slider behaviour of its
  own, and the thing that is easy to write instead would repeat a fault this
  project already names at the fader: a snap at unity makes -0.3 dB unreachable,
  and a trim is exactly where a third of a decibel is the point.
- **No per send polarity**, which Ardour has (`delivery.cc:723-725`). A send is
  a copy of a strip that already carries the strip's polarity, so this is a
  second control for an unusual case rather than the missing one.
- **No phase rotator or all pass alignment**, and it is rejected rather than
  deferred. It has frequency dependent group delay, so it is not latency free,
  and putting it beside a polarity button is how the two get confused.


## 2026-12-01: noise shaping on the 16 bit export, designed rather than tabulated

### What was looked at

Ten open pull requests, every one a `harden/` branch, so again there was no
draft of this lane's own to finish. Between them they hold `AudioEngine.cpp`,
`MainComponent.cpp`, `MixerComponent.h`, `PianoRollComponent.cpp`,
`PlaylistComponent.cpp`, `Project.h`, `SendTap.h`, `SoloGraph.h`, `Meter.h`,
`SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`, `Punch.h`, `NoteSelection.h`,
`LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`, `Fx/Svf.h` and
`Fx/BellMatch.h`. `Source/Synth` and `Source/Fx` are built by hand and are out
of bounds whatever the pull requests say.

`AudioEngine.cpp` being held is the new constraint and it is a severe one: the
mixing loop, the device callback and every per block path run through it, so
last night's shape of work, a quality fix with no user interface, was not
available in the engine at all. The three candidates recorded on each of the
last four nights are still held by the same two files and are recorded again
rather than rediscovered:

- **Loudness normalisation on export**, first in the queue since 11-26, still
  one line out of reach: `ExportJob` takes its bit depth and its dither through
  a constructor called in `MainComponent.cpp`.
- **The dim amount persisted, and a control room light on the toolbar**, owed to
  `MainComponent.cpp` since 11-26.
- **A per insert monitor override**, deferred on `Project.h` since 11-25.

Checked and found already built, so nobody looks again: arrangement level
automation (`Project.h`'s own comment, "Automation used to live only inside a
MIDI clip"), relative sample paths and collect-on-save in `ProjectIO`, autosave,
count-in, clip gain, 24 bit recording, MIDI import and export with the file's
tempo and signature, and R3 engine stretching. **Genuinely missing and the top
candidate for whoever gets `Project.h` free: a tempo map.** Tempo is one number
for the whole project, `tempoMap` appears nowhere, and every studio in the
reference set has tempo changes. Also missing: arrangement markers, and formant
preserved transposition (`StretchCache` passes no formant option, so Rubber
Band's default shifts the spectral envelope with the pitch, which is what makes
a transposed vocal sound like a chipmunk).

What was chosen is the one item in the queue whose unlock was research rather
than a file: **noise shaping on the 16 bit export**, rejected on 10-22 and
deferred on 11-12 with the unlock named both times, "from the paper itself,
with the filter designed at the running rate". Every file it needs is clear.

### Why this is worth a night

A 16 bit export from this studio is flat triangular dither and nothing else.
That is honest, and it is one step behind every tool somebody would otherwise
reach for: Logic ships POW-r 1, 2 and 3 plus UV22HR, Ozone ships MBIT+ with
four shapes, Waves IDR ships Moderate, Normal and Ultra, Pro Tools has a noise
shaping button, WaveLab has three shaped options, SoX has eight filters and
Audacity defaults to its shaped mode. The thing all of them are doing is moving
the quantisation noise out of the band the ear is most sensitive to, and the
published figures for how much that is worth are 5 to 10 dB (Logic's POW-r 2),
about 20 dB in the 2 to 4 kHz region (POW-r 3), 6, 12 and 18 dB (Waves'
three), and 10.9 dB for the design this is modelled on.

So this is not a missing feature so much as the one part of the export path
that is measurably behind, and it is reachable: the whole of it lives in
`Dither.h`, `ExportJob.h`, `PreferencesWindow.h` and `Preferences.h`, none of
which anybody holds.

### What the research settled, and the two things it corrected

Launched `dsp-researcher` with the previous rejection's own reasoning as the
brief: the five tap set in circulation is not shippable here because no source
states which sample rate it is for, and this studio runs at whatever rate the
interface is set to. It came back with the structure, the theorem, a design
procedure and six sources' worth of manufacturer documentation, and corrected
two things this file had written down.

**Correction one, to the 10-22 entry.** It says FFmpeg "files it under 44100".
That is true of the five tap set alone. FFmpeg files `fwe44`, `mew44` and
`iew44` under **46000**, which agrees with gdither's "only really works for
46kHz-ish signals" rather than contradicting it. The disagreement that
justified the rejection is real but narrower than recorded: it is confined to
the five tap set. The rejection still stands on the stronger ground, which is
that a 2002 code comment, a 2008 data table and a third party's README are
three secondary guesses and not a specification.

**Correction two, and it is the useful one.** The coefficients are now
largely traced. Zölzer's *Digital Audio Signal Processing*, 2nd edition,
chapter 2, prints the three tap, five tap and nine tap sets and attributes
them to Wannamaker, in an explicitly error feedback structure; the five tap
set there is exactly the one rejected, and the nine tap set is exactly SoX's
`fwe44`. Ardour's maintainer states on the record that Ardour's is "Fig 6b in
that paper". And Christou's 2008 Waterloo thesis, Example 1.6.6, **designs**
a nine tap shaper by minimum phase factorisation against an ear sensitivity
curve and lands on `fwe44` to four significant figures without citing anyone
for the numbers. That last one is the finding that mattered: it says the
published sets are reproducible by a design procedure, which turns them from
something to copy into **a regression target to measure against**.

### The specification, with each constant's source

**The structure, and which of the two it is.** Zölzer prints both variants
side by side in section 2.3 with numbered equations, and they give different
error spectra, so the choice is not cosmetic. Variant A, equations 2.117 and
2.122, adds the dither before the quantiser and feeds back the quantisation
error alone, giving `E1(z) = E(z)(1 - z^-1) + D(z)`: the dither stays flat.
Variant B, equations 2.123, 2.126 and 2.130, puts the dither inside the loop
and feeds back the total error, giving `E1(z) = E(z)(1 - z^-1) + D(z)(1 -
z^-1)`: "a highpass spectrum shaping is obtained for both the error signal and
the dither". **Variant B is what the published gains are for**, confirmed two
ways: Lipshitz and Vanderkooy's own appendix in "Why 1-Bit Sigma-Delta
Conversion is Unsuitable for High-Quality Applications" (AES 110th, paper
5395, 2001) writes `w_n = x_n - e_{n-1} + v_n` and `y_n = w_n + e_n - v_n`,
where their `E` is the error extracted around the **dithered** quantiser; and
FFmpeg's `dither_template.c` feeds back `d1 - d`, which is the quantiser
output minus the pre-dither value, with the dither added inside the loop.

So, with `c` the feedback coefficients and `v` the dither:

```
d_n = x_n - sum_j c_j e_{n-1-j}
y_n = round(d_n + v_n)
e_n = y_n - d_n                  the quantisation error plus the dither
NTF(z) = 1 - (c_0 z^-1 + c_1 z^-2 + ... )
```

**The sign is the mistake worth writing out**, which is why it is above and
asserted in the test. Under the convention here the five tap set is -16.6 dB at
DC and +19.4 dB at Nyquist, which is the point of the exercise. Flip the sign
and it is **+5.4 dB at DC**, boosting noise into the ear's most sensitive band.

The research's claim about what a flip survives was that it stays monic, stays
minimum phase and keeps a zero log integral, so that nothing structural could
see it and only the gain at DC could. **Half of that is wrong, and the test
caught it rather than anybody reasoning it out.** Negating keeps monic and keeps
the unweighted penalty to the last bit, both being about magnitudes. It loses
minimum phase: the flipped five tap set reads +9.62 dB of log integral and the
designed ninth order sets +9.43 and +12.92, which is Jensen's theorem reporting
zeros outside the unit circle, and the inverse filter diverges rather than
decaying. So the log integral is a stronger check than it was sold as, and both
are kept, because a reading of +9 dB says only that something is wrong where a
lift at DC says what.

Recorded in those terms because it is the shape this file keeps meeting from the
other side: a claim about what a check cannot see is the argument somebody would
later use for deleting that check.

**The constraint that makes a design possible at all.** For `NTF = 1 - H(z)`
with `H` strictly causal and stable, so that `NTF` is monic, Jensen's theorem
gives

```
(1 / 2 pi) integral ln |NTF| dtheta  =  sum_j ln |alpha_j|  >=  0
```

over the zeros outside the unit circle, with equality if and only if `NTF` is
minimum phase. That is the Gerzon-Craven noise shaping theorem, and the
"equal areas above and below" phrasing in the audio literature is the same
statement: Lipshitz and Vanderkooy 2001 state it as the areas being equal on a
linear frequency, logarithmic amplitude plot and note that it "implies a net
increase in total noise power from noise shaping". **Gerzon and Craven's own
preprint could not be obtained**, so the theorem here is assembled from
Jensen's inequality as the Christou thesis states it and the arXiv restatement
in "Rate-Distortion Analysis of Quantizers with Error Feedback"
(arXiv:1609.01383, equation 15 and theorem 1), rather than quoted. Said
plainly rather than implied.

**The optimum, and therefore the design.** Minimising weighted noise power
subject to a zero log integral gives `|NTF_opt| = G / W` with `G` the geometric
mean of the weighting, so the best achievable weighted gain is the arithmetic
mean of `W^2` over its geometric mean: **the mean of the weighting minus the
mean of its decibel values.** Which is also the linear prediction problem for a
process whose power spectrum is `W^2`, so the design is Levinson-Durbin on the
autocorrelation of the weighting. That route is chosen over cepstral
factorisation for three reasons that are properties rather than preferences:
monic by construction, minimum phase by the standard guarantee on a positive
definite Toeplitz system, and optimal for the order. The cepstral route needs a
Hann window to behave at low order and can push zeros outside the unit circle,
which destroys the very property the bound rests on.

**The weighting is ITU-R BS.468-4**, whose twenty one point table was read from
the ITU's own PDF and cross checked against a second source value by value. It
is the curve specified for "measurement of audio-frequency noise voltage",
which is this job exactly, and it is the only candidate whose numbers were
obtainable from the issuing body.

**The order is nine.** That is where the industry stopped (Waves L2 and POW-r 3
are both ninth order) and it is where the measurement stops improving: order 32
buys under a quarter of a decibel more, 0.236 dB at 44.1 kHz and 0.229 at 48.

Corrected on 12-02, by the audit of this change. This entry and the header both
said "under 0.2 dB", which is not true at either of the two rates anybody
exports at, while the test beside it asserted a quarter of a decibel and the
probe printed 0.236. The figure was right in the test and wrong in both places
a reader would look, which is this file's own recurring subject.

The order sweep also found a second reason for nine that nobody was looking for.
**At 44.1 and 48 kHz the optimum under this weighting starts lifting DC once the
order passes nine**: 44.1 kHz reads 2.25 dB down at nine, 0.36 down at twelve,
and 1.35 and 6.08 up at sixteen and thirty two. It is the design doing as it is
told, since 468 calls 31.5 Hz 29.9 dB less audible than 1 kHz, so a filter with
taps to spare buys midrange quiet by putting noise down there. Every shipped
design cuts at DC and the margin at 44.1 kHz is only those 2.25 dB, so the test
asserts it where somebody raising the order will meet it.

### The five departures from the sources, each with its reason

- **The weighting is not the one the paper used.** Lipshitz, Vanderkooy and
  Wannamaker optimised against Fielder's modified E-weighting as a model of the
  15 phon audibility curve, which is confirmed from their own abstract. **No
  numbers for that curve could be found anywhere**, in the Fielder paper or any
  document reproducing it, and neither could "F-weighting" or "improved
  E-weighting" as curves. So the weighting here is ITU-R BS.468-4 and the
  header says so rather than implying the paper's curve. The consequence is
  recorded with it: this shaper is optimal for 468 and the published sets are
  optimal for a low level audibility curve, so measuring them against 468
  understates them and measuring this one against theirs would understate it.
  Neither reading is the other's correction.
- **Holding the weighting flat outside its defined range is this project's
  choice and not the ITU's.** 468 is defined from 31.5 Hz to 31.5 kHz, and at
  96 or 192 kHz most of the band is outside it. The bound is an arithmetic over
  geometric mean, so a weighting extrapolated towards zero gives an unbounded
  and meaningless answer: extrapolating at the curve's own terminal slope, which
  is about 104 dB per decade, produced a "bound" of 53 dB at 192 kHz, which is
  pure artefact. Held flat it is 33 dB. **Where the curve is held is the single
  most consequential free parameter in the design and no source specifies it**,
  so it is named at the table, it is tested, and the probe sweeps flat against
  sloped.

  Corrected on 12-02, by the audit of this change. This entry originally said
  "and flooring it at -60 dB", and called the hold and the floor two parameters
  of which both were named, tested and swept. **There is no floor and there
  never was one.** `weightDb` holds flat at both ends and does nothing else, so
  the lowest value it can return is the table's own endpoint of -42.7 dB, which
  is what the header says. A -60 dB floor is not named at the table, not
  tested, and not swept by the probe, because it does not exist. Worth leaving
  in rather than quietly deleting: the research record is what keeps a design
  honest when the sources could not all be obtained, and it had invented a
  second free parameter and then credited itself with having tested it.
- **The coefficients are a shipped table, not computed at export time**, and
  this is the one place the research's recommendation was followed over the
  instinct. `Dither.h` claims that two exports of an unchanged mix are the same
  file on all three platforms, and that claim is load bearing: it is the only
  way to tell a change in the mix from a change in the noise. Designing at run
  time breaks it, because the design needs `pow`, `log` and `cos` and no libm
  is bit identical with another. So the designer lives in the header, is run by
  the test, and the shipped numbers are its output pinned as decimal literals
  for the six rates an interface actually offers. **The test asserts the table
  equals what the designer produces**, so the numbers cannot drift from their
  derivation, which is the whole difference between this and the five
  coefficients that were rejected.
- **A rate with no table entry falls back to triangular dither** rather than
  being shaped by the nearest set. The tolerance is five per cent, which is
  FFmpeg's own rule (`llabs(out_sample_rate - f->rate) * 20 <= f->rate`,
  falling back to its highpass TPDF) and is backed by measurement here rather
  than taken on trust: 44.1 and 48 kHz are 0.4 dB apart, so one filter could
  honestly serve both, while a 96 kHz design run at 44.1 kHz measures
  **negative**, which is worse than not shaping at all. The status line already
  reports the dither actually used rather than the one asked for, so this is
  visible rather than silent.
- **The error fed back is clamped.** The theory assumes an infinite quantiser,
  which `Dither.h` already quotes the 1992 survey's footnote 1 for, and a
  clipped sample produces an error of thousands of LSB. Fed back through
  coefficients summing to about 12 that re-clips the next sample and the loop
  can sit at the rail, turning a passage pinned above full scale from clipping
  into a sustained square wave. No source addresses it: FFmpeg attenuates the
  signal slightly so that "clips are few if any, but not guaranteed none",
  Ozone offers a limit peaks option and advises a decibel of headroom, and
  Waves warns about clicks rather than preventing them. Clamping the fed back
  error to the largest value an unclipped quantiser can produce is this
  project's decision, it is stated as such, and it bounds the loop
  unconditionally.

### What was rejected, and why

- **Copying any published coefficient set.** The reason has not changed since
  10-22 and is now better documented rather than weaker: no source states a
  rate for any of them, the only rate statements in existence are three
  secondary guesses that disagree, and a 96 kHz set at 44.1 kHz measures worse
  than nothing. They are cited and measured against instead.
- **Three graded shaping amounts**, which is what the serious tools ship (Waves
  Moderate, Normal and Ultra; POW-r 1, 2 and 3; Ozone's four shapes). Rejected
  on the resample quality setting's own argument from 11-28: a choice earns its
  place when the top quality cannot be afforded, and here the cost is nine
  multiply-adds a sample on a background thread. Graded amounts exist in those
  products mostly to trade the unweighted noise penalty, and a single optimal
  design at the running rate is the thing none of them claim.
- **Auto-blank**, Ozone's option and Waves' "auto-blacking", which stops the
  dither when the input is digital silence. Rejected on the 1992 survey's own
  grounds: a dither that switches off is signal dependent noise, which is
  precisely the noise modulation that dither exists to remove, and it would
  make the shaped mode behave differently from the triangular mode on the same
  material. Recorded rather than dropped, because a shaped tail ringing into a
  silent passage is the case it would be for.
- **Shaping above 16 bit.** The existing policy already matches the field and
  the field is unanimous where it speaks at all.
- **Making it the default.** Six vendors say the same thing in their own words:
  do not process after dithering and do not dither twice, and Ozone adds that
  a doubly shaped file is worse than a doubly dithered one. Somebody exporting
  a mix that is going to be mastered elsewhere wants flat dither or none, so
  flat triangular stays the default and the new mode is the third entry.
- **The Lee criterion peak gain constraint** from the sigma delta literature.
  It is a one bit quantiser requirement, the paper that uses it says it is
  "neither necessary nor sufficient", and a 65536 level quantiser has no
  overload argument against full TPDF dither at all. Noted because the sigma
  delta literature is the nearest large body of work and most of it does not
  transfer: "full TPDF dither is never allowable in a 1-bit noise shaper" is
  true there and irrelevant here.

### What could not be sourced, named as such

- **Lipshitz, Vanderkooy and Wannamaker, "Minimally Audible Noise Shaping",
  JAES 39(11), 836 to 852 (1991).** Paywalled, every AES host unreachable. Its
  coefficient tables, its figure 6b and the "within 0.6 dB of the limit" claim
  are **unverified**. The 10.9 dB figure and the Fielder weighting are confirmed
  from the abstract.
- **Wannamaker, "Psycho-Acoustically Optimal Noise Shaping", JAES 40(7/8)
  (1992).** Same. Its weighting function is unverified.
- **Gerzon and Craven, AES preprint 2822 (1989).** Unobtainable; Oxford's
  Gerzon archive lists it without a PDF.
- **Stuart and Craven, "The Gentle Art of Dithering", JAES 67(5) (2019)**, which
  is open access and whose host was unreachable from here. It is the theorem's
  surviving author writing a modern review, so it is the first thing for a
  later night to fetch.
- **Helmrich, Holters and Zölzer, "Improved Psychoacoustic Noise Shaping for
  Requantization of High-Resolution Digital Audio" (AES 31st, 2007)**, which is
  the paper on exactly the high rate question this design answers by measurement.
- **Fielder's modified E-weighting, in any form.** No numbers anywhere.
- **ISO 226:2003's equations**, which were garbled in the preview and which one
  published critique says carry a misprinted constant. Table 1 was obtained and
  is cited as the alternative weighting.

### Finished on 12-02: the mutation testing and the audit

The 12-01 run was cut off after the designer, the table, the loop and both
tests were written and passing, with the checklist on the draft pull request
still showing them unticked. So this entry is one improvement over two nights
rather than two improvements, which is what the draft was for.

**Mutation testing: 38 deliberate mistakes, 37 caught, one a proven no-op.**
`Research/noise-shape-mutations.py` runs each one against both
`NoiseShapeTest` and `DitherTest`, with the sanitizers on and exactly the
flags `Tests/run.sh` uses. Running against both rather than only the header's
own test is the useful part: the sign mutations are caught by the structural
checks and by the measured spectrum independently, while the loop algebra
mutations are mostly caught only by the spectrum, which says which half is
carrying which claim.

The one that survives is the normalisation at the end of `autocorrelation`,
and it is a genuine no-op rather than a gap. Levinson-Durbin is scale
invariant, so deleting the division leaves every coefficient **bit for bit
identical** and scales only the residual, by exactly 4096. Measured rather
than argued, at all six rates, comparing bit patterns. The residual's only use
is the ratio `r[0] / residual`, in which the constant cancels. The remedy is
not a test but a sentence on `design` saying the residual is meaningful only
as that ratio, because the fault it invites is somebody later reading it as an
absolute level.

**The audit found nothing wrong with the DSP and five things wrong with the
numbers around it**, which is the more interesting result. The `auditor` agent
reimplemented the weighting, the autocorrelation and the recursion from
scratch in Python, drove the real `Dither::Quantiser` from its own program
with its own transform, and verified the sign convention three independent
ways without going through `ntfDb`, which is part of what was under test. The
sign, the loop algebra, the member initialisation order, the rate rule, the
clamp, the settings compatibility and the export and playback separation were
all correct.

What it found instead, every item confirmed here by independent computation
before being changed:

- **`Tests/DitherProbe.cpp` no longer compiled.** `Quantiser` gained a fourth
  parameter and the probe's three call sites were not updated. `Tests/run.sh`
  deliberately does not run `*Probe.cpp`, so no CI job could ever have said
  so, and that probe is the measurement behind every figure in `Dither.h`'s
  own opening: the harmonic clearance, the variance wander, the amplitude
  sweep, the JUCE path's half LSB of DC. The claims were in the repository and
  their measurement did not run. Fixed by passing the rate, which no figure in
  that file depends on because every one of them measures a flat mode.
- **"Orders 16 and 32 buy under 0.2 dB more" was wrong**, in the header and in
  this file, while the test beside it asserted a quarter of a decibel and the
  probe printed 0.236. Order 32 buys 0.236 dB at 44.1 kHz and 0.229 at 48,
  which is to say the figure was wrong at both of the rates anybody exports
  at. The test had it right and both places a reader would look had it wrong.
- **Three more figures were single rate numbers written as general ones.** The
  unweighted penalty is 8.7 to 17.5 dB across the table and was published as
  "around 13"; the weighted gain is 8.8 to 32.8 dB and was published as
  "roughly 9 to 11"; the peak excursion is 9.2 to 26.0 steps, which is -71.0
  to -62.0 dBFS, and was published as "about 18 steps, which at 16 bit is -65
  dBFS". Each was true of 44.1 kHz. The concrete harm is the one the penalty
  comment itself names: somebody exporting at 192 kHz, seeing the mix report's
  noise floor move, coming to this header to find out whether it had regressed,
  and being told to expect 13 dB where the real figure is 8.7.
- **This file had invented a design parameter and then credited itself with
  testing it.** Departure two said the weighting was "held flat outside its
  defined range, and floored at -60 dB", called those two choices "the single
  most consequential free parameter", and said both were named at the table,
  both tested, and both swept by the probe. **There is no floor and there never
  was one.** `weightDb` holds flat and does nothing else. Left in with its
  correction rather than quietly deleted, because the research record is what
  keeps a design honest where the sources could not be obtained, and this is
  what it looks like when the record itself drifts.
- **Four surviving mutations the harness had not thought to try**, all now
  closed and all kept in the harness as the regression record: `resolve`
  guarding on the asked mode rather than the depth resolved one, which dithers
  a 24 bit export at an undesigned rate where the policy forbids it;
  `name (Mode::shaped)` returning the triangular string, which would put two
  identical entries in the menu and report a shaped file as flat in the status
  bar; the window edge turned from `<=` into `<`, which the half hertz probes
  either side cannot see; and `correction` running one tap past the order,
  which is exactly a no-op at every shipped order and an out of bounds read of
  both arrays at `maxOrder`. The last is worth the detail: nothing in the
  studio or the probe had ever built a `Shaper` above order nine, so the suite
  could not distinguish a latent out of bounds read from correct code. The
  test now drives one at `maxOrder`, and the sanitizer reports index 32 out of
  bounds on the mutated copy.

**One claim is now weaker than its wording and is recorded rather than
reworded.** `Dither.h` claims every export is bit identical on all three
platforms, and gave three reasons that were exhaustive before the shaper
existed. `shaper.correction()` is a nine term dot product in double, which GCC
contracts into fused multiply-adds by default and MSVC under `/fp:precise`
does not, so the platforms really can differ in its last bits. The exposure
was measured rather than left as a worry: over 52,920,000 samples the largest
difference between the contracted and uncontracted sums was 3.55e-15 of a
step, the closest any rounding decision came to a tie was 4.18e-8, and two
builds forced to contract and forbidden to contract wrote identical codes. So
the claim holds at something like one chance in ten million per export and is
no longer a proof. The comment now says exactly that, and says what the fix
would be if it ever needs to be a proof again.

### For the hardening lane, not taken here

**CI compiles no `*Probe.cpp` at all.** The `DitherProbe` break above was
invisible for a day for that reason, and it is the second time this project
has found a probe to be the thing holding a published number up. `Tests/run.sh`
is right not to *run* them, since they need minutes and third party sources,
but compiling them is seconds and would have caught this. Not done here
because `Tests/run.sh` is test infrastructure and a change to it could redden
the hardening lane's own runs, and because `WarpStretcherProbe.cpp` genuinely
cannot compile without Rubber Band, so whoever does it needs a rule for which
probes are expected to build rather than a blanket loop.

Also noted and not taken: nothing pins the five non 44.1 kHz rows of the
header's published measurement table, which the audit verified by hand and
found correct. `DitherTest` pins the 44.1 kHz row as literals. The other five
are a reasonable thing for the hardening lane to pin.

### A second audit, on the same change, which found what the first did not

Two `auditor` runs read this change, one per night, and **they overlapped less
than anybody would have guessed.** The second reimplemented nothing and went at
the prose and the interface instead, and it found five things the first did not.
Recorded as a finding about auditing rather than only as a list: the first audit
reimplemented the weighting, the autocorrelation and the recursion in Python and
drove the real quantiser from its own program, which is why it could clear the
DSP and the sign convention so thoroughly, and it is also why it read the
sentences less closely than the one that had no arithmetic to check.

- **None of the new text in the preferences note would have been visible**,
  which is the only user visible defect either audit found. The note went from
  539 characters to 1051 in a box nobody resized, and the draft had a blank line
  in it, which matters more than the length. A `juce::Label` fits text to its
  bounds, so a note slightly too long is squashed and looks wrong; but
  `drawFittedText` has a separate branch for text containing a newline, taken
  before any of the fitting, which word wraps and lets the component's bounds
  clip the remainder. So everything from the second paragraph on was drawn
  outside the label and silently lost, including the only place the interface
  says the shaping needs a filter for the sample rate. The newline is gone, the
  box is 170 high rather than 104, and the reason is written at the layout.
- **The square wave at the rail does not happen.** The argument for feeding back
  the quantiser's own error rather than the written code's said the alternative
  would re-clip every sample and sit at the rail. The auditor built it both ways
  and measured the loop self limiting: as the correction grows the clipped error
  grows the other way, and the clamp holds it under 16.4 steps regardless. What
  the alternative really does is saturate the history and stop it moving, 0.08
  of correction spread against 2.23. The decision is unchanged, on the bound and
  on matching the references. The reason was dramatised, and three of the four
  checks dressed as its guard cannot fail at the level they test, which is
  written at them now.
- **The recorded gap in `modeFromStored` was deleted rather than closed.** The
  old comment said the range guard was unobservable while there were two modes
  and named the arrival of a third as the day that would change. A third
  arrived, and the draft of this entry duly announced the gap closed. The audit
  removed the guard and watched both tests pass: it had not closed, it had moved
  one function along to `modeAt`'s own default, which is exactly what the depth
  side already records about `depthFromStored`. It is recorded as open.
- **A check claimed a property its inputs could not see.** The comment above the
  rate lookup said it tested picking the nearer of two overlapping windows;
  45000 and 46500 each qualify at one entry only, so the tie break was never
  exercised, and replacing nearest with first match passed both test files.
  46100 is in both windows and nearer 48000, and the table is in ascending
  order, so that mutation now fails.
- **A NaN was the one value the clamp handed straight back**, both of
  `std::clamp`'s comparisons being false, and a NaN in the history makes every
  correction after it a NaN and then the cast to an integer undefined.
  Unreachable from the quantiser, which cannot produce one, and reachable from
  the caller the clamp exists for. It reads as nothing now, with two mutations
  for it.

**And the two nights disagreed about one measurement, which is worth more than
either figure.** Both measured the bit identity exposure from the shaped
correction's fused multiply-adds. Comparing a contracted sum against an
uncontracted one from the same history gives 3.55e-15 of a step over 52.9
million samples; running two whole loops, each feeding back its own error, gives
7.3e-12 at 44.1 kHz and 1.6e-10 at 192 kHz, because the divergence accumulates
through the feedback rather than staying at the dot product's own error. The
second is the experiment that matches what a build does. Neither produced a
differing code. `Dither.h` now carries both, says which to quote, and says the
fix is a fixed summation order with contraction off rather than a rewording.

### What is in the tree

- `Source/NoiseShape.h`, no JUCE: ITU-R BS.468-4's table, the weighting read
  off it, the autocorrelation of that weighting integrated directly rather than
  through a transform, Levinson-Durbin over it, the Gerzon-Craven bound, the
  six shipped designs, the rate lookup, and the loop's own state.
- `Tests/NoiseShapeTest.cpp`: the weighting, the designer, the table against
  the designer, the lookup, and the shaper's arithmetic against a convolution
  computed in the test.
- `Tests/DitherTest.cpp`: the quantiser and the loop, including the error
  spectrum measured against `(q^2 / 4) |NTF|^2` band by band, which is the only
  check that can tell error feedback from a filter applied to the dither alone.
- `Tests/NoiseShapeProbe.cpp`, not run by the suite: the order sweep, the gain
  at DC by order, the cross rate matrix, the two ways of extending the
  weighting, the grid convergence, the shipped designs' response across the
  band, and the published sets measured.
- `Source/Dither.h`, `Source/ExportJob.h`, `Source/Preferences.h` and
  `Source/PreferencesWindow.h`: the third mode, the policy, and the words.
- `Research/noise-shape-mutations.py`: the deliberate mistakes, each run against
  both tests.

### How it closed

Merged as #100 with `tests`, `windows-latest` and `ubuntu-latest` green, which
is this project's merge rule, and **macOS came green on the branch head
afterwards, so all four jobs passed on the tree that was merged.** Checked
rather than assumed, because "two of three is enough" is a rule about when to
merge and not a reason to stop looking. On merged `main` the same three are
green with macOS still building.

Two runs of this task worked on it, a night apart, and the second found the
draft pull request exactly as the instructions intend. Worth one note for
whoever reads this next: for a while both were pushing to the same branch, which
produced two independent audits and two independent mutation passes, and that
turned out to be worth more than it cost. The merge kept both accounts. The cost
was one duplicated fix and a four file conflict; the gain was five findings the
first audit did not have, including the only user visible defect in the change.

### What is deliberately not built

- **No loudness normalisation on export**, which is still first in the queue and
  still held by `MainComponent.cpp`. It would sit naturally beside this.
- **No shaping above 16 bit**, which matches the field.
- **No second shaping amount.** The references ship three graded ones; the
  argument against is in the rejected list above.
- **No auto-blank**, for the reason in the rejected list: a dither that stops is
  signal dependent noise, which is what dither exists to remove.


## 2026-11-28: how an audio clip is read, which was the cheapest interpolator there is

### What was looked at

Nine open pull requests, every one a `harden/` branch again, so there was no
draft of this lane's own to finish. Between them they hold `Project.h`,
`MainComponent.cpp`, `PianoRollComponent.cpp`, `PlaylistComponent.cpp`,
`RELEASE_NOTES.md`, `Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`,
`Punch.h`, `NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`,
`Fx/Svf.h` and `Fx/BellMatch.h`. `Source/Synth` and `Source/Fx` are being built
by hand, so both are out of bounds whatever the pull requests say, and `Fx` has
two open branches in it besides.

The same three candidates as the last three nights are still held by the same
two files, and they are recorded again rather than rediscovered:

- **Loudness normalisation on export**, first in the queue since 11-26 and
  still one line out of reach: `ExportJob` takes its bit depth and its dither
  through a constructor called in `MainComponent.cpp`.
- **The dim amount persisted, and a control room light on the toolbar**, owed
  to `MainComponent.cpp` since 11-26.
- **A per insert monitor override**, deferred on `Project.h` since 11-25.

So the search was again for something needing no saved project state and no
transport, toolbar or menu change. It was found by reading the one function
that every audio clip in the studio passes through, `renderAudioClips`, and
looking at the two lines that actually produce the sound:

```
left[i]  += (srcL[f0] + (srcL[f1] - srcL[f0]) * frac) * gain;
right[i] += (srcR[f0] + (srcR[f1] - srcR[f0]) * frac) * gain;
```

**Every audio clip in this studio, in playback and in every bounce, is read
with two point linear interpolation**, which is the cheapest and worst
interpolator there is. `renderPreview`, which auditions a file in the browser,
has the same two lines.

### Why this is worth a night, and the measurement that decided it

The fractional read position is non zero in three ordinary situations, and
nothing in the studio avoids any of them:

- The file's sample rate differs from the device rate. A 44.1 kHz file in a
  48 kHz session is every sample interpolated.
- The clip is stretched or warped, so the read position moves at something
  other than one source sample per output sample.
- **The clip was simply trimmed, or nudged, to a position that is not a whole
  number of source samples**, which is what a mouse does every time. The step
  is then exactly one and the fractional part is a constant.

The third is the common one and it was measured first:

| at 10 kHz | at 15 kHz | at 20 kHz |
|---|---|---|
| -2.01 dB | -5.11 dB | -11.74 dB |

That is the loss at a half sample offset in a 48 kHz session, and it is a
closed form rather than an estimate: at fractional delay `d`, linear
interpolation is the one zero FIR `H(z) = (1-d) + d z^-1`, so at `d = 0.5` the
magnitude is `cos(pi f / fs)`. The amount depends on where the clip happens to
have been trimmed, and the limit case is the one everybody has met somewhere:
a two tap average.

So a guitar take trimmed by hand is played back through a lowpass filter
nobody asked for, whose corner depends on the trim, and a second copy of the
same take trimmed a sample later sounds different. Nothing errors, nothing
crackles, no meter moves. Dattorro's own description of the effect is the right
one to put in the header: linear interpolation has "a dynamic zero at the
Nyquist frequency, creating muffled (veil-like) sounds", and "the only
frequency for which there is no amplitude error is dc".

The 44.1 into 48 case is the one that is genuine distortion rather than a tilt.
Measured, with a 6 kHz tone, the worst spurious product sits **32 dB** below
it. Peer reviewed corroboration exists for the order of magnitude: Valimaki and
Bilbao, JAES 71(3) 2023, upsampling 44.1 to 96 kHz, report that under linear
interpolation "some of the images are attenuated by only about 40 dB", against
"-98 dB or lower" for a high order polyphase FIR.

| Candidate | Verdict |
|---|---|
| **A bandlimited read for every audio clip, replacing the linear interpolation** | **Chosen.** It is in the signal path of every clip in every project, in playback and in every bounce. It has a canonical published method, it is measurable to a number, and the whole of it fits in a header with no JUCE in it. It touches no held file. |
| Loudness normalisation on export | **Deferred on a file hold, not on merit, for the third night running.** |
| The dim amount persisted, and a control room light on the toolbar | Deferred on `MainComponent.cpp`, owed since 11-26. |
| A per insert monitor override | Deferred on `Project.h`, unchanged since 11-25. |
| Markers and a tempo map | Still the two largest known gaps in the arranging half, still `Project.h`, still bigger than one night. |
| A resample quality setting, the way Reaper has one | **Rejected, and the reason is this project's own rule rather than the file hold.** See below. |
| A separate, better resampler for the bounce, the way Ableton documents one | **Rejected on `CLAUDE.md`.** See below. |
| A compressor, which the studio has none of | Genuinely the largest missing effect and genuinely out of lane: it belongs in `Source/Fx`, which is being built by hand and has two open branches in it. |

### What the research settled, and the finding that redesigned the test

The `dsp-researcher` agent was given the three cases above and the project's
rule about established definitions. It read Julius Smith's "Digital Audio
Resampling Home Page" at CCRMA in full, including the implementation and table
sizing pages, the Kaiser window design equations from three sources that each
attribute them to Kaiser 1974, the NIST DLMF entry for the modified Bessel
function, two peer reviewed papers for the target figures, Dattorro's JAES
paper for the analysis of linear interpolation, and the published documentation
of Reaper, Ableton Live, Logic, Cubase, Ardour and libsamplerate. It wrote no
code and it named what it could not reach.

**The most important thing it found is that the most common case produces no
distortion at all, so a distortion test cannot see it.** At a constant
fractional offset and a step of exactly one, linear interpolation is linear and
time invariant. Measured, the worst spurious component is 250 dB down: there
are no new frequencies, because nothing non linear is happening. The entire
defect is the static tilt in the table above.

A test suite built around aliasing, images or THD would therefore have passed
the old code with full marks on the case the product hits most, and the night
would have shipped a header full of correct figures about cases nobody meets.
**So the first test is a magnitude response sweep over fractional offset and
frequency, and it is the only test in the file that fails if the read goes back
to a lerp.** That is the single reason this entry exists in the shape it does.

### The specification, with each constant's source

The method is Smith's: a tabulated Kaiser windowed sinc, stored as the right
wing only, read with linear interpolation between table entries.

| Parameter | Value | Where it comes from |
|---|---|---|
| Kernel | Kaiser windowed sinc, symmetric, linear phase | Smith, CCRMA |
| Stopband attenuation A | 120 dB | Valimaki and Bilbao, JAES 71(3) 2023: "the dynamic range should be at least 120 dB for highest-quality work". Carson, Valimaki, Wright and Bilbao, arXiv:2501.18470, choose the same figure for the same problem |
| Kaiser beta | 12.26526 | computed from `0.1102 (A - 8.7)`, the `A > 50` branch of the piecewise form attributed to Kaiser 1974 |
| Half width | 48 zero crossings, so 96 taps at a step of one or less | **Verified by measurement, and 96 rather than the formula's 84 is a judgement about margin.** See below |
| Cutoff | the lower of the two Nyquist frequencies | Smith, quoted: `h_s(t) = min{1, Fs'/Fs} sinc(min{Fs,Fs'} t)`, "where the scale factor maintains unity gain in the passband" |
| Amplitude scale | `min(1, 1/step)` | the same quoted sentence, which states what the factor is for |
| Table entries per zero crossing | 512 | Smith's own reference design, and the point past which a denser table buys nothing: measured -148.3 dB at 512 and -132.9 at 1024, which is the float storage floor arriving |
| Between entry lookup | linear, against a stored difference table | Smith's equations (3) to (5) |
| Largest step the cutoff follows | 4 source samples per output sample | Smith: beyond some ratio "the required extra input data becomes infinite, and some limit must be chosen". **The engine can ask for more**, which the audit section below records |

**The Kaiser length formula's answer meets the specification by 0.08 dB**,
which is to say exactly, and that figure went through two corrections before it
was right. Both are kept here because the second one is the more instructive.

The research reported 84 taps at 79 dB and the formula 41 dB optimistic, from a
48 kHz source with a tone at 24.1 kHz. **A 48 kHz file cannot carry a 24.1 kHz
tone**: generating one produces its own alias at 23.9 kHz, which lands
somewhere else against the stopband edge. So that measurement was of a signal
that cannot occur, and the first draft of this entry repeated it.

The replacement, measured here, was 84 taps at -117.68 dB, a fail by 2.3 dB.
That was wrong too, in a smaller and more interesting way: it was one hardcoded
tone, and moving it by three hertz moved the figure across the specification.
Measured properly, as the worst over every place an alias can land between 10
and 20 kHz, 84 taps reads -120.08 dB and 96 reads -121.08 dB.

So **84 taps would have been adequate and 96 is a judgement about margin,
recorded as one** rather than dressed up as a measured necessity. Twelve more
taps is 14 per cent more arithmetic bought for a decibel against an empirical
formula whose own documentation says a filter designed this way "will meet the
specifications approximately, but you should verify this". What the measurement
does say is that going lower is a cliff and not a slope: 64 taps reads
-54.75 dB, 65 dB worse than 84, because the transition width goes as one over
the length and a shorter kernel's stopband has not begun by the time the alias
arrives.

The useful part for a later night is the shape rather than the number. Three
figures, each measured, each wrong, each wrong for a different reason: a test
signal that cannot exist, a single tone standing in for a band, and then the
right answer. The first two both sounded more convincing than the third.

**The unit convention in that formula is a factor of 6.28 waiting to happen.**
Sources state the length as `(A - 7.95) / (2.285 dw)` with `dw` in radians per
sample, and as `(A - 7.95) / (14.36 df)` with `df` in cycles per sample. They
are the same constant, since `dw = 2 pi df`. Mixing them gives a filter six
times too long or too short. The header says which pairing it uses, and the
test measures the window against its own specification so the confusion cannot
survive.

### The three departures from what the sources say, each with its reason

**The cutoff sits exactly at the lower Nyquist rather than backed off below
it.** Smith's rule says exactly that, and it was checked rather than assumed:
at 32 taps a cutoff at 0.90 of Nyquist loses 1.6 dB at 20 kHz and one at 0.95
loses 0.39 dB, while the cutoff at Nyquist with enough taps loses 0.00001 dB.
The transition band is bought with taps instead of with passband.

**Per phase gain normalisation is applied, and `Fx/Oversampler.h`'s reasoning
for it does not transfer even though its conclusion does.** That header says an
interpolating filter's taps must sum to one per phase because "the interpolator
sees a zero between every input sample, so only every other tap has anything
under it". That is a correct and complete account of integer factor zero
stuffed polyphase interpolation, and there is no zero stuffing here at all:
every tap sits on a real source sample. The right reason is simpler. The tap
set for a given fractional position is an independent FIR filter, and its DC
gain is the sum of its taps, which has to be one. For an infinite unwindowed
sinc that is automatic; with a window and a finite length it is not, and the
residual is a gain that varies with the fractional position, which is a
modulation of a steady signal.

The magnitude is the part worth having rather than the argument. Measured on
this design, the raw table's per phase DC gain is already correct to -132.8 dB,
so against a 120 dB target the normalisation is a nicety that costs nothing at
build time rather than the necessity it was in the oversampler, where the
measurement was five parts in a million. The oversampler's figure is not quoted
here, because it is a different number about a different filter.

Three conditions on doing it are recorded in the header because each breaks
silently: it is exact only because linear table interpolation is a convex
combination; a per entry scale is a per phase scale only because phase `p` and
phase `L - p` use the identical entry set, which holds only while the kernel is
symmetric; and the difference table has to be built from the normalised values
rather than the other way round.

**One read serves playback and the bounce, which is the opposite of what three
of the studios document.** Ableton says plainly that its export path uses a
different and better resampler from its realtime path, and that its high
quality clip read is an opt in with a CPU cost; Ardour and Logic both document
a quality choice on import. `CLAUDE.md`'s rule is the other way and it wins
here: "anything added to playback and not to the export makes a bounce sound
different from what was heard, which is among the worst bugs a studio can
have". `renderAudioClips` is called by both paths, so there is one read and the
bounce gets it for free, and at 96 taps it is affordable enough that there is
nothing to trade.

### What was rejected, and why

- **A resample quality setting.** Reaper has one, and its user guide names the
  range: "Playback and render resample mode, from Lowest (point sampling) thru
  Medium (64 Sinc) to Extreme HQ (768 HQ Sinc)". Rejected on two grounds. The
  honest one first: a setting is a route from a stored preference to the engine,
  and the one route this studio has is `preferenceActions()` in
  `MainComponent.cpp`, which is held. The better one is that a quality choice
  only earns its place when the top quality cannot be afforded, and at 96 taps
  it can. One quality, measured, is worth more than three, two of which are
  there to be wrong.
- **A separate, better resampler for the bounce.** See above. It is a
  deliberate divergence in the one place this project's own rules say
  divergence is worst.
- **Backing the cutoff off below Nyquist** to buy a shorter kernel. Measured
  and rejected: it spends passband, which is the thing being fixed.
- **Trusting the Kaiser length formula.** Verified rather than trusted, which
  is not the same as rejected: its answer meets the specification by 0.08 dB.
  The extra twelve taps are margin and the entry above says so.
- **Carson et al.'s passband specification of plus or minus 0.5 dB.** It is the
  closest published analogue to this problem and the figure is not
  transferable: they justify it by a 16 kHz passband on the grounds that "in
  guitar processing these frequencies would typically be attenuated by the
  speaker cabinet", which is true of a guitar amplifier model and not of a
  studio reading a file. Their 120 dB and their stopband reasoning are taken;
  their passband is not.
- **Smith's "-80 dB".** His own pages mention 80 dB attenuation as an example
  of how a specification might be stated, not as the method's performance, and
  his reference design carries no attenuation figure at all. Not quoted.
- **libsamplerate's prose figure of 97 dB.** Recorded because it is this
  project's favourite shape of mistake, found in somebody else's
  documentation. Its documentation page gives "a worst case Signal-to-Noise
  Ratio (SNR) of 97 decibels" for its best converter and the same 97 dB for all
  three of its sinc converters, differentiating them only by bandwidth, while
  the library's own description strings read 144 dB, 121 dB and 97 dB. Three
  converters cannot plausibly differ in bandwidth by seventeen percentage
  points and not at all in SNR: the 97 dB is the floor of the measurement that
  was used, reasoned about correctly and then attached to three things. The
  description strings are the credible set, and 120 dB was chosen to sit
  between its medium and its best rather than to claim to beat the field.
  Its "bandwidth" percentages are of Nyquist and not of the audio band, which
  is the other half of that page worth not misreading: 80 per cent means 3 dB
  down at 17.6 kHz in a 44.1 kHz session.
- **Copying any implementation.** Smith's `resample` is LGPL and his prose
  carries no licence, libsoxr is LGPL, and libsamplerate is BSD-2-Clause and so
  would actually have been compatible. None of them is used. The equations and
  the published measured figures are facts; the code is nobody's to take.

### What could not be sourced, named as such

- **Reaper's full mode list and its default.** The user guide sentence quoted
  above gives two endpoints and one midpoint and no default, reaper.fm refuses
  this sandbox, and the Cockos wiki page search returns now redirects to the
  company's front page. The mode names in circulation, "Good (64pt Sinc)" and
  "Better (192pt Sinc)", appear in a Sound on Sound reader's question rather
  than in anything Cockos published, so they are not quoted as documentation.
- **Whether Ableton's Hi-Q defaults on.** The manual does not say.
- **Logic's current sample rate conversion page.** Apple's Logic 9 manual
  documents one checkbox and no quality choice, which is a sourced negative;
  the current page's body could not be extracted.
- **Ardour's conversion quality level names.** The manual documents that the
  drop-down exists and does not list its entries.
- **Niemitalo's polynomial interpolator paper and Crochiere and Rabiner.**
  Both unreachable from this sandbox. No figure from either is quoted, from
  memory or otherwise.
- **Kaiser 1974 itself, and Oppenheim and Schafer's equation numbers.** The
  full citations were obtained; neither text was reached. The formulas are
  quoted from three secondary sources that agree on all five constants, and
  the header says so rather than implying the primary was read.

### Mutation testing: 43 tried, 33 caught, 10 survive with reasons

`Research/clip-resample-mutations.py`, compiled with the sanitizers and exactly
the flags `Tests/run.sh` uses. Two rounds, because the first found two real
gaps in the test and the audit found a third thing wrong with the harness
itself.

What the first round's survivors changed in the code:

- **The read loop ran two taps wider than the taps that can contribute**, so
  dropping a tap off either end was a no operation. The range is now the
  contributing one, and there is a structural check that puts an impulse at the
  outermost sample that should reach the read and at the first one beyond it.
  That check exists because the one of those two mutations the suite did catch
  was caught by 0.04 dB, which is a coin flip on the last bits of `libm` and
  would have reported differently on another platform.
- **Every step the tap count was asserted at was a whole number ratio**, so
  rounding it down rather than up gave the same answer for all of them. A
  48 kHz file in a 44.1 kHz session costs 52.23 taps a side and the test now
  pins 53.
- **The Kaiser shape parameter is pinned against the quoted formula on all
  three of its branches.** Measuring the designed filter does not catch a beta
  with the length formula's numerator in it, or one off the 21 to 50 dB branch:
  both land close enough to pass every measurement while being a different
  filter from the one the header describes.

One survivor is recorded as a **gap rather than a no operation**, which is the
honest outcome and is written into the harness rather than left out of it.
Building the difference table from the unnormalised taps makes the two tables
describe different kernels, which is the third of the three conditions the
header calls out as breaking silently, and it moves the central residual from
-109.06 dB to -109.05. It cannot be caught at any tolerance this file could
honestly set, because the normalisation is itself only worth -132.8 dB against
a 120 dB specification. So the condition is right, the code honours it, and
nothing checks it. Said plainly, because an unrecorded gap is how a real one
hides next time.

### What the audit found, which was again almost all in the sentences

The `auditor` agent was given the diff and the six places I already distrusted.
It reported that the DSP is right and said so with measurements rather than by
reading: the step formula, the cutoff rule, the `reach` bound, the warp cursor,
the audio thread rules and the playback against export equivalence all hold,
and it checked `updateLatency` is correctly not called because a symmetric
kernel has no group delay. **Every finding was in the prose, the recorded
reasons, or a signal level consequence nothing had written down.** That is the
third audit running on this project to land in the same place.

The two that were faults rather than wording:

**The step lived in the engine, where nothing could reach it.** It is the
quantity that decides the cutoff, and the audit pointed out that inverting it
in `AudioEngine.cpp` leaves all 57 test programs green while a 96 kHz file read
into a 48 kHz session passes everything above 24 kHz through, folded, at full
level. That is `CLAUDE.md`'s warning about `LatencyGraph.h` word for word, on a
new decision: the kernel was thoroughly tested and the two lines feeding it
were not tested at all. `ClipResampler::stepFor` and `stepForWarpSlope` are now
in the header, and the test pins both, including that the warped and unwarped
forms agree, which is the check that catches an inversion in either.

**The test's overflow bound checked 1.5 against a comment naming a quantity
that is 2.95.** The sum of the magnitudes of one phase's taps is the most a
read can produce from full scale material, and it was neither computed nor
reached: the check ran on buffers of up to 120 samples, where most of the
kernel hangs off the end. `Kernel::phaseGain` now exposes it, the test asserts
against it, and the worst case signal is constructed and required to come close
to it, so the bound is the real one rather than a loose one.

The sentences, which were worse in aggregate:

- **A comment said a bounds check could not fire. It fires one or two times per
  output sample on the most ordinary conversion the studio does.** `half` is a
  ceiling, so whenever the step is not a whole number ratio the loop runs over a
  tap or two that cannot contribute, and the guard is what trims them: reading a
  48 kHz file in a 44.1 kHz session produces table indices up to 24931 against
  a table of 24577. Deleting it reads 1416 bytes past the end of a heap vector
  on the audio thread. The comment now says it is load bearing and says what it
  is bearing. **Two of the recorded mutation survivor reasons rested on the same
  false claim** and both are rewritten with the mechanism that is actually true.
- **`std::floor` was written up as a correctness requirement and is worth a part
  in ten million.** The audit measured truncation towards zero at -144.5 dB.
  Flooring is still right, and `CLAUDE.md` already carries one case of exactly
  this shape in `Tuner::InputRing`, so the comment now says what the margin is.
- **"A bounce of an untouched take reproduces the file bit for bit" is true of
  the kernel and false of the product.** The phase zero tap set really is an
  exact impulse, so an integer read position returns the stored sample exactly.
  The engine's read position is an accumulated beat and lands near a whole
  sample rather than on one: simulated, at 128 bpm with a clip at beat 64 it is
  bit exact for 284 output samples in 48000 and up to -108.7 dB out. Inaudible,
  below a sixteen bit word, and not a null. The old read was equally inexact so
  nothing regressed, but it was a checkable claim stated as a guarantee.
- **Three figures about backing the cutoff off below Nyquist could not be
  reproduced by anything in the repository**, because the kernel had no way to
  build one. The constructor now takes a cutoff fraction for that single
  purpose, the probe measures the table, and the figures are this kernel's:
  at 96 taps, 20 kHz loses 8.35 dB at 0.90 of Nyquist, 0.25 dB at 0.95 and
  0.00003 dB at the Nyquist. The old numbers were from the research's setup, not
  this one.
- **"Measured 250 dB down" was not measured and cannot be**, through float
  buffers: the measurement floor arrives at about -156 dB. The claim is
  analytic, so it is stated analytically.
- **"Better than that at larger steps" was true only of the whole number
  steps.** Every step above one that is not a whole number sits at about
  -115 dB whatever its size.
- **The documented four times limit is not the engine's limit.** A clip's
  stretch is clamped to [0.1, 10] in `Project.h` and `followTempo` sets it from
  a tempo ratio with no clamp at that site at all, so the step reaches 8 for a
  96 kHz file at four times speed and around 12 for a tempo matched one, where
  the cutoff is pinned and the read aliases. Still better than what it replaced,
  which aliased at every step. Clamping the stretch is a change in `Project.h`,
  which an open pull request holds, so it is recorded rather than fixed.
- **"At 96 taps there is nothing to trade" is too strong.** One sounding stereo
  clip is 1.1 per cent of a core at 48 kHz, 65 times what the two point read
  cost, and twenty four tracks of audio playing at once is about a quarter of a
  128 sample callback before a single plugin runs. Affordable, and a budget.
- **The comment justifying the widened range check was flattering.** Keeping
  the old narrow one would not have cut any of a clip's own content; what it
  would have refused is the kernel's ring out beyond the file, which for an
  ordinary clip is outside the clip's span and never emitted. It is a margin for
  the case where a clip does reach past its file, and now says so.

### Two things this changes rather than fixes, both found by the audit

Neither is a fault and neither was written down anywhere until the audit asked.

**A read can come out above the input's peak.** Linear interpolation was a
convex combination of two samples and could never leave the input's range; a
windowed sinc overshoots. Measured, a full scale square wave reads 2.15 dB
above full scale and the worst case signal reads 9.4 dB above it. This is
correct bandlimited reconstruction and the same fact `TruePeak.h` exists for,
but the consequence is real: a master limited to exactly full scale, imported
at 44.1 kHz into a 48 kHz session, now reads above full scale on its insert, so
a bounce to a fixed point word length can clip where it did not before and the
same project bounced before and after this change differs at the top.

**A trimmed clip carries about a millisecond of what was trimmed off.** The
read is non causal by the kernel's half width. A full scale transient ten
samples before the trim arrives at roughly -24 dB, and a step from full scale
to silence at the trim point reads about half amplitude. Again this is what the
bandlimited reconstruction of that file is, a comp join is crossfaded so the
folder case is masked, and the de-click fade covers the clip case wherever it is
set. Recorded because it changes what a hard trim means.

### What is in the tree

- `Source/ClipResampler.h`, no JUCE: the Bessel function, the Kaiser
  parameters, the kernel table with its per phase normalisation, the worst case
  gain, the step, and the read.
- `Tests/ClipResamplerTest.cpp`.
- `Tests/ClipResampleProbe.cpp`, not run by the suite: the lerp's tilt against
  its closed form, the tap count against both things it has to buy, the cutoff
  table, the table density, the per phase gain with and without its
  normalisation, the overshoot, and the cost.
- `Source/AudioEngine.{h,cpp}`: one kernel built in the constructor, and the
  read in `renderAudioClips`, which both playback and `renderOffline` call, and
  in `renderPreview`.
- `Research/clip-resample-mutations.py`: 43 deliberate mistakes.

### What is deliberately not built

- **No resample quality setting.** Reaper has one. Its route to the engine is
  `preferenceActions()` in `MainComponent.cpp`, which is held, and the better
  reason is in the table above: a quality choice earns its place only when the
  top quality cannot be afforded.
- **No separate resampler for the bounce**, which three of the studios
  document. It is a deliberate divergence in the one place this project's own
  rules say divergence is worst.
- **No fast path at a step of one**, where the tap set is constant for a whole
  block and the read degenerates to one fixed FIR with no table lookup. It is
  the obvious next thing and it is measured in the probe rather than guessed at.
  It was not needed to afford this.
- **No clamp on a clip's stretch**, which is what would make the four times
  limit the engine's limit too. `Project.h` is held.

### How it closed, and why no release was cut

Merged as #98 with `tests`, `windows-latest` and `ubuntu-latest` all green and
macOS still building after thirty five minutes, which is the rule this project
already set for a slow runner: two platforms plus the tests, and no failure
anywhere. **macOS came green on the branch afterwards, so all four jobs passed
on the tree that was merged**, and on the merged tree itself `tests`, Windows
and Linux are green with macOS again still building. Checked rather than
assumed, because "two of three is enough" is a rule about when to merge and not
a reason to stop looking.

**No release.** `v0.9.0` was cut two days ago and `main` is two commits past it,
one of which is the hardening lane. The standing question at the top of this
file sets the test as a specific reason rather than a general one, and "a clip
reads better" with the build two days old is not one. It will be the lead item
of the next release and the notes are written and staged under
`## Since v0.9.0` rather than left for somebody to reconstruct.

The notes name the two things this changes rather than fixes, in the owner's
own terms: a clip can read above the loudest sample in its file, which matters
only when bouncing an imported full scale master to a fixed point word length,
and a hard trim now carries about a millisecond of what was trimmed off. They
also name the CPU cost and offer a cheaper mode behind a setting if a large
session at a small buffer starts dropping out, because that is the one way this
can make the studio worse for him rather than better and he should not have to
guess at the cause.

## 2026-11-27: a spectrum analyser, and the tilt that would have double counted

### What was looked at

Nine open pull requests, every one a `harden/` branch again, so there was no
draft of this lane's own to finish. Between them they hold `Project.h`,
`MainComponent.cpp`, `PianoRollComponent.cpp`, `PlaylistComponent.cpp`,
`RELEASE_NOTES.md`, `Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`,
`Punch.h`, `NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`,
`Fx/Svf.h` and `Fx/BellMatch.h`. `Source/Synth` and `Source/Fx` are being built
by hand, so both are out of bounds whatever the pull requests say.

The same two holds as last night decided most of it, and it is worth recording
that they have now cost three strong candidates on three separate nights rather
than one:

- **Loudness normalisation on export**, which the 11-26 entry recorded as the
  first thing to build when `MainComponent.cpp` frees up. It is still the
  sharpest workflow gap in the tree and it is still one line out of reach:
  `ExportJob` takes its bit depth and dither through its constructor, which is
  called in `MainComponent.cpp`, so the choice cannot be plumbed to it. The
  research for it is half done in that entry. Unchanged, and still first in
  the queue.
- **The dim amount, and the control room light on the main toolbar**, both owed
  to `MainComponent.cpp` by last night's own account.
- **A per insert monitor override**, deferred on `Project.h` since 11-25.

What is left is anything that needs no saved project state and no transport,
toolbar or menu change. Taking inventory of that: there is no tempo map, there
are no markers, there are no track groups, there is no freeze, and there is no
frequency display of any kind. The first four all need `Project.h`. The fifth
does not.

### What was chosen

**A spectrum analyser on the master, in fractional octave bands.**

The mix report already measures integrated loudness, true peak, loudness range
and stereo correlation, and tells the owner in words what each one means. It has
nothing to say about *where in the spectrum* the mix sits, which is the first
question anybody asks about a mix they cannot quite place. Every studio on the
reference list ships one: Ableton's Spectrum, Logic's MultiMeter and Channel EQ
analyser, Cubase and Studio One's frequency displays, Reaper's, plus the
specialist tools the manuals for this were read from. Here there is nothing.

It is also the candidate that most helps the owner specifically. He records
guitar and vocals and mixes, and a frequency display is the check that finds the
two faults that monitoring cannot: energy below what the speakers reproduce, and
a resonance sitting where the room already flatters it. It is the natural
companion to the control room section that merged last night: the mono fold says
what survives a collapse, and this says where the mix's weight actually is.

| Candidate | Verdict |
|---|---|
| **A fractional octave spectrum analyser on the master** | **Chosen.** Missing entirely, standard everywhere, daily while mixing, and the arithmetic is band geometry and power sums that go in a JUCE free header beside `RealFFT.h`. Touches no held file. |
| Loudness normalisation on export | **Deferred on a file hold, not on merit, for the second night running.** See above. |
| The dim amount persisted, and a control room light on the toolbar | Deferred on `MainComponent.cpp`, owed by last night's entry. |
| A per insert monitor override | Deferred on `Project.h`, unchanged since 11-25. |
| Markers and a tempo map | **Both confirmed absent and both genuinely wanted.** Markers are how anybody navigates an arrangement and a tempo map is how anybody writes a song that changes speed. Both are saved project state, so both are `Project.h`, and both are bigger than one night. Recorded as the two largest known gaps in the arranging half of the studio. |
| Track groups and freeze | Absent. Both need `Project.h`. Lower than markers. |
| Speaker set switching, A/B/Alt | **Deferred, and the reason changed since last night.** It was named as the next thing in the control room corner, and on inspection the calibration it needs (which output pair, and the trim per set) is exactly the kind of state that must be saved, and the one route from a stored preference to the engine is `preferenceActions()` in `MainComponent.cpp`. Shipping a second control room calibration that is relearned on every launch would repeat a gap this project has already named. Wait for the file. |
| A correlation meter | **Already there.** `MixReading::correlation` and the mix report's "MONO COMPATIBILITY" number. Checked rather than assumed. |
| A spectrogram over the arrangement | Rejected for tonight. `Spectrogram.h` is held, and a time against frequency view of a whole song is a view of its own rather than a panel. |
| A per band analyser on each mixer strip | Rejected. Sixteen analysers is sixteen FFTs for a display nobody can read at strip width, and the question "where is this mix heavy" is asked of the mix. |
| Claiming IEC 61260 conformance | **Rejected on the research's own finding, and the single most important thing not to do.** See below. |

### What the research settled

The `dsp-researcher` agent read IEC 61260-1:2014 (official preview, clauses 3.x
and 5.1 to 5.5 in full), the full text of ANSI/ASA S1.11-2004, ISO 266:1997,
IS 15575-1:2005 which is the Indian adoption of IEC 61672-1:2002, and Harris's
NUC TP 532 of 1976, which carries the same Table I as the 1978 Proceedings
paper. It cross checked every display convention against manufacturer manuals:
Voxengo's SPAN and Primary guides, FabFilter's Pro-Q 4 help and manual, the
Ableton Live 12 audio effect reference, Apple's Logic Pro 7 Plug-In Reference
and the current Logic MultiMeter and Channel EQ pages, and the iZotope Insight
help. Nothing was taken from source code of any project.

**The tilt would have double counted, exactly and completely, and nothing in the
picture would have said so.** This is the finding the night turned on. SPAN and
Pro-Q both document a default display slope of 4.5 dB per octave pivoting
"around 1 kHz", and it is the obvious number to copy. It is right for those two
displays and wrong here, because both are per FFT bin, constant bandwidth
displays, where pink noise falls at 3.01 dB per octave and the tilt is what
flattens it. A constant ratio band display summed as power **already reads pink
noise flat**, exactly: band power for a 1/f density is proportional to
`ln(f2/f1)`, which is the same for every band whatever its centre, measured
across 20 Hz to 20 kHz as 6.2e-15 dB of spread. Add 4.5 dB per octave on top and
pink noise rises at the full 4.5, which is 45 dB end to end over the ten octaves
of the display. The default here is therefore **0.0 dB per octave**, which is
what copying SPAN's *intent* rather than its number means, and the residual
preference tilt that survives the move to bands is **1.49 dB per octave** rather
than 4.5. It is worth stating plainly that this would have looked right on
music: a real mix carries more low frequency energy than pink noise, so the
tilt partly cancels it, and only a noise source would have shown it up.

**Band energy is an integral, not an average, and that is the same lesson
`Fx/Tilt.h` already carries.** Dividing a band's power by its bandwidth in hertz
is the other way to destroy the property: measured, it turns pink from -0.003 to
-3.013 dB per octave. The two mistakes are the same mistake in opposite
directions and both leave a plausible looking spectrum.

**One sixth octave bands are centred by a different formula than one third
octave bands, because b is even.** IEC 61260-1:2014 clause 5.4.1 gives
`f_m = f_r * G^(x/b)` for odd b and clause 5.4.2 gives
`f_m = f_r * G^((2x+1)/(2b))` for even b, with `f_r` exactly 1000 Hz and
`G = 10^(3/10)` from clause 5.2.1. So 1 kHz is a band centre at one third
octave and a band **edge** at one sixth octave. Building sixths with the odd
formula gives the right count, the right ratios and the right widths, with every
centre out by `G^(1/12)`, which is 99.66 cents, almost exactly a semitone. The
test pins it from the other side as well: with the correct formula, sixths nest
exactly in pairs inside thirds, which ANSI S1.11-2004 clause 3.5 Note 1
sanctions, and the nesting breaks the moment the formula is wrong.

**Base ten, not base two.** `G = 10^(3/10)` is the definition in the body of
IEC 61260-1:2014; `G = 2` is an informative annex. They are identical at 1 kHz
and differ by -23.27 cents at the 20 Hz band and +17.79 cents at the 20 kHz
band, so a check written at 1 kHz passes under either and says nothing.

**An FFT binned analyser cannot claim IEC 61260 conformance and must not say it
does.** Both standards specify filters, with tolerance masks on the skirts, and
neither mentions the FFT at all; ANSI S1.11-2004 clause 1.3 leaves the
realisation to the manufacturer provided the instrument conforms. The band
*definitions* are the standard's and are cited as such. The band *filters* here
are brick walls over FFT bins and are not conformant. Logic's MultiMeter is the
one analyser on the reference list that claims to comply with IEC 1260, and it
is a filter bank.

**The two window normalisations are different constants and both are needed, in
different places.** Harris Table I, for the Hann window: coherent gain 0.50 and
equivalent noise bandwidth 1.50 bins. Those are exact at every size for the
**periodic** window, `0.5 - 0.5*cos(2*pi*i/N)`, which is Harris equation (27b)
and which `Spectrogram.h` already uses; the symmetric form gives 0.499878 and
1.500366 at 4096, which is inaudible and makes the constants depend on the
size, so no test can assert them. Getting the choice between them wrong is a
fixed error of 1.76 dB, or 3.01 dB, or the 4.77 dB of both together, and
chasing that as one bug is a dead end.

**Correction, written the same night: the sentence that stood here was wrong,
and it is the one thing in this entry that would have shipped a fault.** It
said the band path wants the window sum normalisation and then **no** division
by the noise bandwidth, "which is the one combination that makes a full scale
sine read its own level and pink noise read flat at the same time". That is
true of a reading taken off ONE BIN and false of a band, which is a sum of
bins. The periodic Hann puts a tone on three bins at relative powers 1, 1/4 and
1/4, so any band wide enough to hold the main lobe collects 1.5 times the peak
bin and reads 1.7609 dB high. Measured at 48 kHz and a transform size of 16384:
peak bin 0.0000 dB, band sum +1.7609 dB.

What shipped is `2 * |X|^2 / (N * sum(w^2))`, which is the window sum
normalisation divided by the noise bandwidth, so the per bin quantity is the
power in one bin's worth of bandwidth and a band sum is the integral of the
density across the band. That reads a full scale sine at 0.0000 dB **and** sums
a broadband signal's bands to its own mean square within 0.016 dB. Both at
once, which is what says it is the right constant.

Left on the record rather than edited out, because this file is what a later
night reads to avoid relitigating a decision, and an entry that records the
wrong answer silently is worse than no entry. The code was right from the
first commit; an audit found that the correction had gone into the header and
not into here.

**A band narrower than one FFT bin has to be refused, not approximated.** The
20 Hz one third octave band is 4.6044 Hz wide. At 48 kHz that is 1.57 bins at a
size of 16384 and 0.20 bins at 2048, and a band that catches no bin reads
whatever the fallback happens to be, which is a confident wrong number at the
exact frequency people argue about most. So a band resolving to less than one
bin width of weight reports no reading at all, which is the same way round as
`Tuner::InputRing` refusing a snapshot it cannot serve safely. No standard and
no manufacturer documents this, and the header says so.

**Summing the channel powers, not the channels.** Four defensible channel
combinations span 6 dB, and two of them cancel anti correlated content
completely. Logic's MultiMeter offers a "Mono" that is the time domain sum, so
an out of phase bass guitar vanishes from it. Summing the per channel powers
cannot cancel, reads 3.01 dB above one channel alone on correlated material, and
is the same convention as ITU-R BS.1770, so the analyser and `LoudnessMeter.h`
agree about what "the mix" is instead of sitting 3 or 6 dB apart for reasons
nobody can reconstruct later.

**The ballistics are the sound level meter's, on the mean square.**
IEC 61672-1 clause 3.4 defines a time weighting as an exponential function
weighting the *square* of the instantaneous pressure, clause 5.7.1 gives
F = 0.125 s and S = 1 s, and clause 5.7.2 gives the acceptance windows for the
decay rate: at least 25 dB/s for F, and between 3.4 and 5.3 dB/s for S. The
ideal rates those constants imply are 34.74 and 4.343 dB/s. Smoothing the
magnitude or the decibel value instead gives a level dependent decay that meets
neither, and the test asserts against the standard's windows rather than against
the implementation's own arithmetic.

**Where no standard exists, the header says so.** The bin to band mapping, what
to do when a band holds less than a bin, window and overlap defaults, the exact
tilt pivot, the peak hold convention, whether 0 dBFS means a full scale sine's
peak or its RMS, the channel combination, and the nominal labels for one sixth
octave bands. On the last one, IEC 61260-1:2014 Annex E.3 is normative and is
paywalled, and ISO 266 standardises only the one third octave series, so no
preferred series is invented: the axis is labelled by frequency, placing each
ISO 266 preferred frequency where it actually falls, which at one sixth octave
is the join between the two bands nested inside a third.

### What is in the tree

- `Source/SpectrumAnalyser.h`, no JUCE: the band geometry from IEC 61260-1, the
  bin to band weights, the window and its two constants, the power sums, the
  IEC 61672-1 ballistics and the hold.
- `Tests/SpectrumAnalyserTest.cpp`.
- `Source/AudioEngine.{h,cpp}`: one ring holding the two legs interleaved, fed
  from `measureMix`, which is where the loudness and the true peak are already
  measured and is therefore the mix rather than the speaker feed. It is a
  `Tuner::InputRing`, reused rather than reimplemented, because a second copy
  of a tear check that took two audits to get right is a second chance to get
  it wrong.
- `Source/MixReportPanel.h`: the display, under the four numbers it belongs
  beside.
- `Tests/SpectrumProbe.cpp`, not run by the suite: where every figure the
  header quotes about narrow bands comes from, over every rate, transform size
  and bandwidth. It exists because the first set of those figures was measured
  at 48 kHz with the longest window and one third octave bands, which is the
  only combination in which every band resolves, and three of them were wrong.
- `Research/spectrum-mutations.py`: the mutation harness, 56 deliberate
  mistakes compiled with the sanitizers.

`renderOffline` is not touched: an analyser is a display and has no counterpart
in a rendered file.

### What the audit found, which was again mostly in the sentences

Ten findings. Two were behaviour and the rest were claims:

**The display read every stereo mix 3.01 dB high.** The scale was referenced so
that a full scale sine in ONE channel read 0 dB, while the two channels are
summed as powers, and the panel always feeds both. So a full scale stereo tone
read +3.01 and the panel's own comment said nothing could go above zero. The
reference is the stereo one now, which needs no offset at all: a full scale
sine in both legs has a summed mean square of exactly one. A band can still go
over the top under a tilt, and a bar that does is capped in red rather than
flattening silently.

**"Nothing is lost, it is only shared" was false at the bottom of the
display.** It is true between two resolved bands and not true where the band
next door is refused: half of a tone on that boundary lands in a band drawn as
stripes, so 53 per cent of it is drawn nowhere and the bar that is shown reads
up to 4.09 dB low. The threshold is still one bin, because refusing at four
would blank the whole bass range, but the cost is now written down, measured,
asserted, and said on the panel in words.

**At one sixth octave the frequency axis had no labels at all.** The panel
matched preferred frequencies to band centres within three per cent, and by the
exact nesting the header is proudest of, every third octave centre is a sixth
octave EDGE, 5.93 per cent from the nearest centre. Sixty two bars and a blank
axis. Labels are placed by frequency now, which lands them on the join where
the frequency actually is.

**Two rings could not promise what the comment said they did.** The two legs
were read one after the other, so a block arriving in between left them a whole
block apart, against an engine bound of 8192 samples, which is four times the
shortest frame. One interleaved ring now, so a snapshot is one frame of both
legs by construction.

**Reopening the view drew a stale spectrum at full confidence.** The ring's
counter is cumulative and the tap only stops being written, so the first frame
after the display came back was whatever was playing when it was last closed,
and the analyser seeds on its first frame. The engine marks the ring's position
when the display is turned on and refuses a frame until a whole window of fresh
audio has arrived.

**And five numbers did not reproduce**, which on this project is the category
that matters: the Nyquist truncation was 0.30 dB and not 0.74, the broadband
conservation was 0.016 dB and not 2 parts in 10000, the join case ran to
-4.09 dB and not -3.3, the width table had a row for a band width that does not
exist at the rate it claimed to be measured at, and the comment on the clamp
that keeps a band's lowest bin in range said it was load bearing and gave a
worked example that disproves it. All corrected, with the probe as the source,
and the wrong figures left on the record where they were argued.

Two things not changed, deliberately. The five new controls are not saved, which
matches the panel's own precedent, since the loudness target beside them is not
saved either; `Preferences.h` is where they would go and `MainComponent.cpp` is
what is holding that. And there is no overlap mechanism, so the hop is the
display's refresh interval: at the shortest window and the highest rates some
of the audio is never looked at, which the header now states and which matters
only for a peak hold on a very short transient.

### How it closed

Merged as #96 with the `tests` job, `windows-latest` and `ubuntu-latest` green
on the final commit, which is the rule this lane runs under; macOS was still
building at that point and is routinely the slow one. **All four jobs then came
green on the merged tree as well**, macOS included, which is the state to
record rather than the state at the moment of merging. The platform builds
matter more than usual here because `MixReportPanel.h` is the one file in the
change that nothing local can compile, and they are what says the panel's
layout arithmetic, its JUCE calls and the new engine members are real.

Final verification, in one place so a later night does not have to reconstruct
it:

- `./Tests/run.sh`, all 56 test programs, green.
- 58 mutations, 53 caught by the test. The five survivors are no-ops and
  `Research/spectrum-mutations.py` now holds the list with each one's reason
  and checks it in both directions: a new survivor fails, and so does an
  expected survivor that has started being caught.
- One `auditor` session that did not write the code, which returned ten
  findings. Two were behaviour, five were numbers that did not reproduce, and
  the rest were claims. All fixed in one commit.
- `Tests/SpectrumProbe.cpp`, kept rather than discarded, which is where every
  figure the header quotes about narrow bands comes from.

**No release was cut, and the reason is specific rather than general.** v0.9.0
went out yesterday, 2026-11-26. All three platforms built, so there was nothing
stopping one; that is a permission rather than a reason. One user visible change
the day after a release is not a reason to cut another, and the standing question at the top of this
file is about the opposite failure: a pile that nobody ships. There is no pile.
The notes are written and staged under a new `## Since v0.9.0` heading, so
whoever cuts the next one has them, and the thing that would make it worth
cutting is the next two or three changes rather than this one.

Worth noting what is now unblocked rather than only what is not. The loudness
normalisation on export, which this entry and the 11-26 one both record as the
best candidate on merit, is still held by `MainComponent.cpp` through
`ExportJob`'s constructor. So are the control room's dim amount and its toolbar
light. That is three nights running, and the three of them together are a
stronger argument for the hardening lane finishing #77 than any one of them is
on its own.

## 2026-11-26: a control room section, and the one place in the engine that is not the mix

### What was looked at

Nine open pull requests, every one a `harden/` branch, so there was no draft
of this lane's own to finish. Between them they hold `Project.h`,
`MainComponent.cpp`, `PianoRollComponent.cpp`, `PlaylistComponent.cpp`,
`Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`, `Punch.h`,
`NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`,
`Fx/Svf.h`, `Fx/BellMatch.h` and `RELEASE_NOTES.md`. `Source/Synth` and
`Source/Fx` are being built by hand and `Synth/ModMatrix.h` merged yesterday,
so both are out.

Those holds decide more than they look like they do, and the first half of
this night was spent finding out what is left rather than what is best. Every
candidate that needs saved project state is ruled out by `Project.h`, and
every candidate that needs a transport change, a toolbar control or a
keyboard shortcut is ruled out by `MainComponent.cpp`. Two strong candidates
died on that:

- **The per insert monitor override**, which the 11-25 entry left as the next
  night's work in this corner. It needs per insert state that is saved,
  loaded and reset, and that state belongs in `Project.h`. Still the right
  next thing; still unavailable. It is held by a file, not by a reason, so it
  comes back the first night `Project.h` is free.
- **Loudness normalisation on export**, which is the sharpest workflow gap
  found all night. The studio already measures integrated loudness and true
  peak and already tells the person they are 3.2 dB over their target in
  `MixReportPanel`, and then makes them apply that gain by hand. Reaper,
  Logic and Studio One all normalise on render. It dies on one line:
  `ExportJob` is constructed at `MainComponent.cpp:3204`, so the choice
  cannot be plumbed to it. **Recorded as the first thing to build when
  `MainComponent.cpp` frees up**, because the research is half done already:
  the two-pass render, the gain being the lower of the loudness offset and
  whatever the true peak ceiling allows, and the targets already named in
  `MixReportPanel`.

### What was chosen

**A control room section: mono fold, dim, per leg cut, per leg polarity
invert, on the speaker feed only.**

Missing entirely, standard everywhere that has a control room at all, and
the one thing on the list that touches no held file: it lands in a new header
with no JUCE in it, three atomics and about thirty lines in the device
callback, and a panel under the master strip in `MixerComponent.h`.

It is also the candidate that most changes what the owner can actually do
today. He records guitar and vocals and mixes, and there is currently **no
way at all to hear the mix in mono**. Mono compatibility is the one check
that finds a polarity problem between two mics on a cabinet or a doubled
vocal, and the difference listen that comes free with a per leg invert is the
louder, easier to hear half of the same measurement: a mono fold tells you
what survives, and the difference tells you what is being destroyed.

| Candidate | Verdict |
|---|---|
| **A control room section: mono, dim, per leg cut, per leg polarity** | **Chosen.** Missing, standard, daily, and the arithmetic is a 2x2 matrix that goes in a JUCE free header. Touches no held file. |
| Loudness normalisation on export | **Deferred on a file hold, not on merit. Build it the night `MainComponent.cpp` is free.** See above. |
| A per insert monitor override | Deferred on `Project.h`, unchanged from 11-25. |
| Speaker set switching, A/B/Alt | **Deferred, and it is the next thing in this corner.** The most universal control room feature after the level control (SSL AWS LS SELECT, UAD Console ALT 1/2, Grace m908, PreSonus Monitor Station V2 A/B/C). It needs a second output pair chosen and held open, which is device work in `AudioSettingsPanel.h` rather than mixer work, and it is a feature of its own rather than a button. |
| Per speaker trim and a calibrated reference level | Deferred with speaker switching, which is what it is for. SSL AWS p. 4-23 trims any speaker by +-10 dB; Steinberg has a recallable Reference Level. Without more than one speaker set there is nothing to trim against. |
| Talkback with automatic dim | Rejected for now. It is a second input path and a second output path, and the owner records himself, so there is no control room and live room to talk between. |
| A monitor level knob of its own | Rejected deliberately, and this is the one place this section departs from every reference. Ardour, SSL, UA and Grace all have one. Here the device's own output level is the speaker level, and a second gain in front of it that is not saved and not shown on any meter is a second place for the mix to be quiet from. Revisit with speaker switching, where a per set trim is what the knob is actually for. |
| A plugin insert local to the control room path, for room correction | Deferred. It is the feature that makes the "never in the export" guarantee load bearing, and it is a plugin chain, which is a night of its own. |
| A control room meter | Rejected. The master meter already reads what the mix is, and a second meter reading the speaker feed would read dim and mono as if they were the mix, which is the exact confusion this section has to avoid. Sources disagree on where it even taps: Sequoia's is post monitor volume, UA's is pre. |
| Ardour's "SiP Cut" on the control room panel | **Rejected on the research's own finding, and worth keeping listed.** Ardour puts a solo in front control on the monitor panel (`monitor_section.cc:224-238`) that writes the session wide `solo-mute-gain`, which changes what every bus does to non soloed material and is therefore in the export path. A control with session wide signal consequences on a panel whose whole contract is "nothing here reaches the file" is a trap. If solo in front is ever wanted it goes with the solo model. |
| Letting the click bypass the control room | Rejected, and this is the second deliberate departure. See below. |
| Persisting the latches | Rejected, and this is the third. See below. |

### What the research settled

The `dsp-researcher` agent read Ardour's `libs/ardour/monitor_processor.cc`
as bytes (sparse clone, HEAD `dd32a199e5`), Ardour being the one readable
reference implementation, and cross checked every number against hardware
manuals: the Digidesign C|24 Guide chapter 7, the SSL AWS 900+ SE Owner's
Manual and Duality Delta User Guide, the Grace Design m908, the PreSonus
Monitor Station V2 Owner's Manual, UAD Console, Magix Sequoia and Steinberg's
Control Room. Ardour is GPL-2.0-or-later and was read for behaviour only.

**The mono fold is 0.5 per leg, not 1/sqrt(2).** Ardour's
`MonitorProcessor::run` scales by `1.f / chn`, which is exactly 0.5 for a
stereo path, with no compensation of any kind; the C|24 Guide documents a 6 dB
default reduction on its Mono switch. Three reasons it is also the right
answer rather than only the common one, and all three are in the header: it
leaves centred content at exactly the same level, so what you hear change in
the fold is only what actually changed; it cannot overflow, since
`|0.5*(L+R)| <= 1` whenever both legs are inside one, which is the overload
ATSC A/52 section 7.8.2 writes its own 1/2 scaling to prevent; and with a
polarity invert on one leg it gives exactly `0.5*(L-R)`, so the two buttons
together produce the textbook mid and side signals rather than something off
by a factor.

The 1/sqrt(2) that is also in circulation was tracked to its actual source
and is not a stereo to mono law at all: **ITU-R BS.775-3 Annex 4 Table 2** is
a 3/2 to mono downmix, where L and R take 0.7071 and the centre channel takes
1.0, and its normalisation is chosen for power across mostly decorrelated
channels rather than for level continuity on a correlated centre image.
BS.775 contains no two channel stereo to mono equation. Worth having written
down, because 0.7071 is exactly the number somebody would reach for from
memory and it would put a correlated full scale mix 3 dB into clipping on the
speaker feed.

**The per leg controls go before the fold, and that is a real decision.**
Ardour applies cut, dim, polarity and solo in its per channel stage and folds
after it, so cut left plus mono gives `0.5*R` on both legs rather than `R` on
both. It is invisible from the UI and it is the kind of thing to pin in a
test rather than discover, so the test pins it.

**Per leg is a cut set, not a solo set.** SSL ships one pair of buttons that
is a cut set or a solo set depending on a mode switch, as does the Grace
m908; Ardour is the outlier in offering both at once as separate columns.
Cut is the default state of that switch on every console that has it, it
composes with mono without surprise, and two cuts are reachable where two
solos are not.

**The polarity invert is per leg and it is standard.** Ardour has it as a
per channel control; SSL's AWS manual gives the purpose verbatim, "checking
for any phase anomalies in a stereo mix", and the Duality manual states the
consequence directly, that with MONO engaged the invert switches the monitor
to the difference. The Grace m908 makes the difference listen a first class
feature and makes it momentary, push and hold on the MONO button. Sequoia
inverts the right leg where SSL inverts the left; the two differ by an
overall sign and nobody standardises which.

**The dim amount has no standard and everybody makes it adjustable.**
Ardour's default is -12 dB over a -20 to 0 dB range, stored as a linear
coefficient (`monitor_processor.cc:58-61`). The C|24 documents a 20 dB
reduction, UAD Console defaults to -17 dB over seven discrete steps, PreSonus
trims -30 to -6 dB and fixes its talkback cue dim at -20 dB, the Grace m908
goes -30 to 0 dB in half decibel steps. Nobody ships a fixed dim on the main
speaker path. So: adjustable, stored in dB, **-20 dB default** as the
majority of the console side, over **-30 to 0 dB**, which covers the console
side of that spread and not all of it: UAD's three lowest steps go below -30
and are deliberately out of reach, because a 60 dB dim is a mute with extra
steps. The header says plainly that the number is a choice between sources
rather than a specification, and names them.

An earlier draft of this paragraph said the range covered every published one,
which an audit disproved against this entry's own citations. Left on the
record rather than quietly corrected, because a claim that is present,
plausible and wrong is what this project keeps meeting, and here it was in the
argument for a number rather than in the number itself.

**Where it sits, and what it must not reach.** In Ardour the control room is
not a processor on the master at all: it is a separate route, and
`Session::add_monitor_section` disconnects the master's output ports from the
hardware and routes them through it. Three consequences were confirmed in
code rather than assumed. Export cannot see it:
`export_profile_manager.cc:566-580` builds the default export channels from
the master bus's own output ports, which are upstream of the control room
route. The master meter cannot see it: the meter is a processor on the master
route, and the loudness dialog analyses "the signal at the master-bus"
through the export path. Recording cannot see it: disk writers are processors
on each track, many routes upstream. PreSonus states the same rule for the
hardware in the form that is easiest to test against, twice: "Note that the
Mono button has no effect on the Main L/R Line Outputs."

And the rule the hardware manuals state consistently and that is worth
having in one sentence: **the control room section affects the speaker feed
and nothing else.** Not the print path, not the cue feed to the player, not
the line outs. The C|24 is explicit that Dim and Mute hit the control room
outputs and not Headphone, Cue or Studio LS.

### The three deliberate departures, each with its reason

**The click goes through it.** Ardour's metronome does not:
`session_click.cc:254-256` sends the click straight to its own ports, and
Harrison documents the consequence, that the monitor volume knob does not
control the click. That is the wrong trade for this studio. Dim is the thing
you reach for while somebody is playing, and a dim that leaves the click at
full level is not a dim. A mono check that includes a click that was never in
the mix is not a mono check either. On a console everything the room hears
goes through the monitor path, and that is the behaviour taken here. In
practice the click is centred, so the fold leaves it alone; what changes is
that dim dims it and a cut cuts it.

**None of it is saved, and only half of that is a decision.** Ardour saves
all of it in the session, `mono` included (`monitor_processor.cc:260`), and
offers a `monitor_active()` flag for a UI to warn with that its own monitor
section then does not blink. UAD Console persists the lot to the application.

The latches, mono and dim engaged and the cuts and the inversions, are
deliberately not saved: they are momentary checks and arriving in one of them
is a silent wrong state. An hour of mixing in mono is not recoverable and a
cleared check costs one click. Hardware cannot persist a latch at all, so
there is no hardware precedent either way, and the mitigation Ardour reaches
for and does not use is shipped here instead.

The dim amount is a different kind of thing and should be saved, because it
is calibration rather than a check. **It is not**, and that is a hold rather
than a view: the one place in this studio where a stored preference is
applied to the engine is `applyPreferences`, whose actions are populated in
`MainComponent.cpp`, which an open pull request is holding. So the amount is
adjustable from the dim button, which is where a console keeps it, and is
relearned on every launch. It is the first thing to finish in this corner.

Recorded this way because the first draft of this entry, of `ControlRoom.h`
and of the pull request all said the amount was saved, and nothing in the
tree saved it: `Preferences.h` had been written and then reverted when the
hold was noticed, and three descriptions of it were not. An audit found all
three. That is the shape of fault this project keeps meeting, in the
sentences rather than in the signal, and it is worth more written down than
quietly corrected.

**The indicator is half a mitigation, and the other half is owed.** The
argument above for not persisting the latches leans on something saying the
speaker feed is not the mix. What ships is on the control room panel itself:
the border and the title go red, and the panel says which check is engaged.
The panel is in the mixer, and the mixer is a separate window that is closed
on launch. So press mono, close the mixer, and nothing on screen says you are
mixing in mono, which is the same hazard the no-persistence decision was taken
to avoid, reached by a different route.

This studio already has the right answer to exactly this problem and it is
`soloAlertButton` on the main toolbar, which lights when anything in the
mixer is soloed and clears it when clicked. The control room needs the same
thing, and it is in `MainComponent.cpp`, held by the same pull request as the
preference. Two things owed to one file, and an audit is what turned "the
mitigation is shipped" into "half of it is".

**It is called the control room, not the monitor section.** Ardour and SSL
say monitor; Steinberg says Control Room. Both are established, and `Monitor`
is already taken in this codebase for input monitoring, which is a different
thing entirely: one decides whether the player hears themselves, the other
decides what the speakers do with the finished mix. Two features called
Monitor in one engine is a collision waiting to confuse somebody reading
`mixMonitorInput` next to a mono fold.

### What is in the tree

- `Source/ControlRoom.h`, no JUCE: the state, the 2x2 matrix it resolves to,
  the dim bounds, and the neutrality test. The whole section is linear, so
  the state becomes four coefficients and the engine applies a matrix rather
  than a sequence of cases.
- `Tests/ControlRoomTest.cpp`.
- `Source/AudioEngine.{h,cpp}`: the atomics, and the matrix applied once at
  the end of the device callback, after the preview and the click, with the
  four coefficients slewed through `GainRamp` so a button is not a
  discontinuity. Ardour's mono fold is unramped and clicks
  (`monitor_processor.cc:325-361` switches instantly while everything beside
  it ramps at line 319), which is the one piece of its behaviour not copied.
- `Source/MixerComponent.h`: the row on the master strip, and the indicator.
The dim amount is a menu on the dim button, which is where a console keeps
it, and the list is Ardour's own monitor section presets
(`monitor_section.cc:251-255`) with this header's floor added. It is not in
`Preferences.h`, for the reason given above.

`renderOffline` is not touched, which is the whole point, and the reason is
written at the one place the matrix is applied rather than at the place it is
absent from.

### What the audits found, which was all in the sentences

Three sessions other than the one that wrote the code: the `dsp-researcher`
for the specification, the `test-author` for the test and its mutations, and
the `auditor` over the finished diff. The division was worth it and the
result is worth stating in one line: **nothing in the arithmetic, in the
audio thread rules, in the containment claim or in any number anywhere was
wrong, and seven things that were written down were.** On this project that
is the dangerous category rather than the harmless one, and two of the seven
were real faults rather than wording.

The test came back at 57 of 59 mutations caught, with the two survivors
argued to be unreachable rewrites of `isNeutral`. It also found the first
real fault, which is in the body of this entry: `describe` claimed a
difference listen whenever the fold was on and the two polarities differed,
and with one leg cut and the other inverted that is half of the surviving leg
rather than a cancellation. A centred signal came out at half level while the
strip said it was gone, four button presses away, invisible to every other
check in the file.

The auditor then found the same fault a second time, in the place nobody had
looked:

**On a one output device the strip described a matrix that was never
applied.** The engine applied one leg's gain, correctly, while `describe` and
`isNeutral` were asked about the full six button state. So pressing mono lit
the "this is not the mix" indicator and changed nothing audible, which is
exactly what `isNeutral`'s own comment says it was defined on the signal to
prevent, and mono with the left leg cut printed "mono, right leg only" over a
speaker that was silent. The fix is the general one rather than a case in the
strip: `ControlRoom::asHeard (state, legs)` reduces the state to what that
many speaker legs can express, everything that asks a question asks it about
the reduced state, and `oneChannelGain` is now that same reduction through
the same matrix rather than a second law beside it. The three controls that
have nothing to act on are greyed and the panel says why.

Worth keeping the shape of it rather than only the fix. The first fault was
found by a test that pinned words against the signal. The second was the same
fault in the one path that test could not reach, because nothing crossed the
one leg case with the words. A check that exists is not the same as a check
that covers.

**The pack and the unpack were in the file no test can compile.** The six
latches travel to the audio thread as one word, and the engine held both the
mapping and its inverse: two hand-written lists of six, which is twelve
chances to transpose a pair. A pair transposed in the unpack alone is a
studio that works with the speakers swapped under one button. `ControlRoom.h`
already makes that argument about naming its four coefficients rather than
indexing them, and the code then put the one order convention in this feature
somewhere unreachable. Moved into the header, where the round trip is a
property in one line, and the test now also checks that the 64 states pack to
64 distinct words, which is what catches two latches sharing a bit.

**Right clicking five of the six buttons toggled a latch.** `juce::Button`
does not filter on which mouse button, which is written down in this file
beside a strip's solo button and was written down again beside the dim
button, one control too narrowly. The panel's own menu was unreachable from
five sixths of its area. The guard is in the shared wiring now.

The other four were sentences, and each is corrected in place with the
correction left visible: the comment on the in-place matrix named the wrong
leg and the wrong effect (written one at a time it is the **right** output
that reads the left leg it has already overwritten, giving a quarter of the
left plus three quarters of the right under a fold, which sounds like a mix
decision); `isNeutral`'s stated principle, "nothing is happening to what you
hear", is not its definition, since both legs inverted is inaudible on its
own and is correctly reported as not neutral; the dim range claim above; and
the invert tooltips claimed the difference listen unconditionally, which is
the `describe` fault once more in a sentence the user reads before pressing
anything.

Two things the auditor proved that are worth having on the record because
they were assumed:

**The loopback probe cannot be corrupted by this, by construction.** JUCE
sums the output of every audio callback added after the first into the buffer
once the first has returned, and `AudioEngine::start` adds the engine before
any UI exists, so `LatencyCalibration` is always downstream. The probe tone
goes out at full scale through a dim, a cut or a fold, and the measurement is
of the round trip and nothing else. That is the right way round and it is
luck turned into a fact by reading `juce_AudioDeviceManager.cpp` rather than
assuming.

**The same mechanism makes one claim in the code false**, and it is named in
the comment now rather than left overstated: JUCE's own Test tone in
Preferences > Audio is summed in after every callback, so pressing it while
the speakers are cut or dimmed for somebody puts a 440 Hz tone out at half
scale. It is JUCE's button rather than one of ours, and the honest thing is
to say so where the comment used to say "everything the speakers will hear".

And one gap the auditor closed with a proof rather than a test: the overflow
bound during a gesture is asserted over slews that start from a reachable
state, never from an interrupted one. The property holds anyway, and the
argument is short enough to keep. For one row, `|a| + |b|` with both ramps
slewing at one rate toward fixed targets can only change slope from more
positive to less positive at an arrival, or from negative to positive at a
zero crossing, never from positive to negative. So it has no interior maximum
and is bounded by its endpoints, every reachable endpoint is at most one, and
the engine starts latched at pass through. By induction it holds at every
sample however many times a gesture is interrupted.

Mutation testing across the three sessions: **90 tried, 88 caught.** The two
survivors are the same rewrite of `isNeutral`, comparing only the diagonal
with and without a tolerance, and both were established as genuine no-ops
twice over: a matrix with a nonzero off diagonal is a folded one, no
coefficient of a folded matrix can exceed 0.5, so a unit diagonal already
implies the identity, and the dim is common to both legs so a diagonal near
but not at unity cannot leave the other at exactly one. Enumerated over 1.9
million states by the test author and derived independently by the auditor.
Both become real bugs the moment this section grows a crossfeed or a per leg
dim, which is why it is written down here rather than treated as covered.

The thirteen mutations over the code the audit itself produced, the pack and
the unpack, `asHeard` and the reordered `describe`, were all caught.


## 2026-11-25: what monitoring does when the transport is rolling, which nothing here was asking

### What was looked at

Ten open pull requests again, every one of them a `harden/` branch, so there
was no draft of this lane's own to finish. Between them they hold `Project.h`,
`MainComponent.cpp`, `PianoRollComponent.cpp`, `PlaylistComponent.cpp`,
`Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`, `Punch.h`,
`NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`,
`Fx/Svf.h`, `Fx/BellMatch.h` and `RELEASE_NOTES.md`, and `Source/Synth` and
`Source/Fx` are being built by hand. `Project.h` rules out new project state
held there, `MainComponent.cpp` rules out both a new toolbar control and a new
entry in `PreferencesActions`, and `LatencyGraph.h` rules out moving any
compensation figure.

The candidate was found by reading `mixMonitorInput` and noticing what is not
in it. The studio has one monitoring setting, `Monitor { off, armed, always }`,
and **nothing in the monitoring decision consults the transport at all**. So a
strip left armed is heard live over the whole of playback, and during a punch
the player hears their own input across the entire pass, including the part
they are listening back to. Every studio looked at has a transport-aware
monitoring rule and two of them name it after a tape machine.

The first of those two faults is what this night fixes. **The punch one is
not fixed**, and the audit section below is where that is worked through,
because this entry claimed it was until an audit said otherwise.

| Candidate | Verdict |
|---|---|
| **A transport-aware monitoring rule: what "armed" means while the transport rolls** | **Chosen.** It is standard in all five studios looked at, two of them name the same three-case rule independently, and the one input it needs the engine does not already have is nothing: `playing` and each insert's own recorder are both already read in that function. No held file, no compensation figure, and it lands in a header with no JUCE in it. |
| A per insert monitor override, defeating both the arm and the rule | **Deferred, and it is the next night's work in this corner.** Unanimous across the four studios that have one (Ardour's per route `MonitorChoice`, Pro Tools' TrackInput button, Reaper's Monitor Input item, Logic's Input Monitoring button) and this studio has nothing like it. It is a second feature: new per insert state, a button on the strip, and save, load and reset. Its unlock is nothing being held, so it is available now. |
| Muting the track's own playback while its input is monitored | **Deferred with its reason written down below, and it is the half this night does not build.** It is not a monitoring setting at all: in Ardour it is `RecordMode`, and it needs the arrangement to be able to gate one track's clips. See "The disk side" below, which is the most important thing the research found. |
| Ardour's talkback, input when stopped on tracks that are not armed | Rejected for now, on Ardour's own shipped default rather than on taste: `auto_input_does_talkback` ships **false** (`rc_configuration_vars.inc.h:146`), and `Monitor::always` already covers somebody who wants to hear everything. |
| A pre FX send tap | Still deferred by `LatencyGraph.h`, exactly as the 11-24 entry left it. |
| Polarity invert and a per strip trim | Still deferred: the half that fixes comb filtering is a per strip delay, which is `LatencyGraph.h`. |

### What the research settled, and the four things it corrected

The `dsp-researcher` agent read the Ardour tree as bytes (sparse clone, commit
`f2f67d8b5ca3a747267689c3e0e1957a90ed4ecb`) and the Steinberg, Avid, Apple and
Reaper manuals through a fetch tool, and it said which class each source was
in. Four of its findings changed what is being built, and one of them changed
the shape of the whole thing.

**There is no `Track::monitoring_state()`.** The decision lives entirely in
`Route::monitoring_state()`, `libs/ardour/route.cc:6614` to `:6749`, with a
per type virtual `get_input_monitoring_state (bool recording, bool talkback)`
that answers what monitoring input means on that kind of track. Anything
written from memory of the other arrangement would not have found the
function.

**There is no `get_tape_machine_mode()` either, and the polarity is
backwards.** `grep -rn "tape_machine" libs/ardour gtk2_ardour` in that tree
returns exactly one hit, a comment at `route.cc:6741`. The option was inverted
and renamed to `auto_input_does_talkback`, which Harrison's own Mixbus 32C v6
manual states as a rename: "in versions prior to v6, the option was called
'Tape Machine Mode' and it had the reverse effect". So tape machine behaviour
is `auto_input_does_talkback == false`, which is the shipped default. A night
that had implemented a `tapeMachineMode` flag from memory would have had the
sense of it inverted, and nothing about an inverted monitoring flag announces
itself: it is heard as "monitoring is wrong somehow".

**Cubase's four modes are a flat enumeration over three near-independent
questions, and the one that separates its last two modes is a single cell.**
Steinberg's own wording, from the shared Cubase and Nuendo preferences topic
`preferences_vst_r.html`, Preferences > VST > Auto Monitoring:

- Manual: "Turns input monitoring on or off when you click Monitor."
- While Record-Enabled: "Connects the audio source to the channel input when
  you click Record Enable."
- While Record Running: "Switches to input monitoring during recording only."
- Tapemachine Style: "Activates input monitoring in stop mode and during
  recording, but not during playback."

Set the last two side by side and the only difference is what happens when the
transport is stopped and the strip is armed. Both close the input during
playback and both open it while recording. That is the cell a truth table is
most likely to collapse, and a test that checks each mode against its own
expected row will pass a table in which two modes have become accidentally
identical, so the test asserts that the three rules **differ**, at the cell
that separates each pair.

**Reaper names the same rule after the same machine, independently.** The
Reaper User Guide 7.26 has "Monitor Input (Tape Auto Style)", which "monitors
input only when the transport has stopped or when you are recording", and
"During playback you will hear only the timeline audio, not the input." Two
manufacturers arriving at the same three cases and the same name is about as
close to an established definition as this corner of the field gets, which is
why this is implemented as the published rule rather than as a preference
somebody here invented.

What could not be sourced is named rather than filled in: **Steinberg does not
print which of the four modes is the default** on the VST preferences page or
anywhere the researcher could reach, and **Avid's definitions of Auto Input
and Input Only monitoring are not on any host that could be fetched** (the
Pro Tools Reference Guide proper). Avid's Pro Tools First 12.3 help did give
the control's name and shape: "When the TrackInput button in a track is
disabled, the track monitors in Auto Input mode", enabled and green is Input
Only, and it can be toggled "during playback, recording, while stopped, and
even when a track is not record-enabled". So Pro Tools' structure is a global
two way mode plus a per track override, which is structurally Ardour's
`auto_input` plus the per route `MonitorChoice`, and that is cited for the
shape only. The gap is recorded here so a later night does not think it was
answered.

### The disk side, which is the most useful thing the research found

Asked whether input monitoring also mutes that track's playback, the answer
came back from Ardour's source as yes, structurally rather than by a rule:
`disk_reader.cc:330` takes the disk gain to zero unless the `MonitoringDisk`
bit is set, `:435` reads the disk into a scratch buffer rather than the output
when `MonitoringInput` is set, and `:500` mixes it back in only for the state
that wants both. `MonitorState` has four members, `MonitoringSilence`,
`MonitoringInput`, `MonitoringDisk` and `MonitoringCue`, and
`MonitoringCue == MonitoringInput | MonitoringDisk`.

So **monitoring is not a boolean about the input. It is one three valued
decision about the input and the playback together**, and hearing both at once
is a named state that Ardour reaches only through `RecSoundOnSound` record
mode or inside the record pre-roll window. The researcher's own conclusion:
an input rule that leaves playback alone produces a fifth state none of the
studios has, which is the player hearing themselves on top of their old take.

That is worth being exact about, because it is the reason this night builds
one half and says so rather than claiming the whole thing:

- **That fifth state is what this studio does today**, for the whole time a
  strip is armed, and it is not created by this change. What this change does
  is shrink it from "the entire time a strip is armed" to "only while a take
  is actually being recorded", and under the rule somebody chooses.
- **Muting the playback of the track being recorded into is not a monitoring
  setting.** In Ardour it is `RecordMode { RecLayered, RecNonLayered,
  RecSoundOnSound }`, a session setting, and the monitoring decision reads it
  rather than deciding it (`audio_track.cc:190` to `:203`). Building it here
  means a gate on one playlist track's clips inside the arrangement, which is
  a real feature of its own with its own night, and it is layered against
  sound on sound recording rather than a monitoring mode.
- So `MonitorRule.h` is honestly scoped to the input side, the header says
  that is what it is, and it names the state it cannot reach and what reaching
  it would take. A header that declared a `disk` or `both` state nothing could
  produce would be the "declared destination nothing reaches" failure this
  project keeps meeting.

Also from the same reading, and already satisfied here: a monitoring change is
a gain discontinuity and has to be ramped. Ardour spends `route.cc:491` to
`:494` and `disk_reader.cc:331` to `:368` on declicking one, with a preference
of its own distinct from the transport fades. This engine's monitor path
already ramps, at `GainRamp::levelSeconds`, five milliseconds, which is the
one figure the whole mixer moves at, and it is above the four millisecond
floor Pro Tools publishes for its own monitor only crossfade, recorded in the
11-07 entry. **A rule that switches during playback is exactly what that ramp
was built for, and it needed no change.** Worth stating because the first
thing a transport-aware rule does is switch monitoring at a moment nothing
used to switch it.

### What this stores where, and why it is project state

Ardour keeps `auto_input` in the **session**, not the application:
`session_configuration_vars.inc.h:38`, default **true**. So the rule goes in
the project here, saved, loaded and reset the way the pan law and the mute
point are, and for the same reason written at `ProjectIO::resetEngine`: a
setting left behind would make the same session behave differently depending
on what had been open before it.

That also answers where the control goes, which the file locks had made the
awkward question. `PreferencesWindow.h` says in its own header comment that
monitoring deliberately stays on the toolbar because it is "a decision made
while working, several times a session", and that is right about the
monitoring choice. The rule is not that: it is set once and then left, which
is where Cubase and Ardour both keep it. It goes on the mixer strip's context
menu, beside the pan law and the mute point, which is where this project
already keeps the settings that belong to the whole project, and the item says
so on itself.

### The divergence from Ardour, stated at the flag

Ardour's armed and rolling and not recording row is decided by `session_rec`,
the session's own record state (`route.cc:6710` to `:6727`), while its
`track_rec` is that route's own arm. Here the rule reads **this insert's own
recorder** instead of a global record state, and the reason is that the two
engines differ in the underlying fact rather than in the intent: arming a
track mid pass in Ardour starts capturing it, and arming a strip mid pass here
does not, because the recorders are begun once in `startAudioRecording`. So
"is this strip being recorded" is answered here by the recorder, and
`mixMonitorInput`'s existing comment had already chosen that discipline for
the same reason: "This insert's own recorder, not the instrument one."

The happy consequence is the count-in. The recorders begin before the
transport rolls, so an armed strip is monitored through the count, which is
also Ardour's answer for its record pre-roll window: input, at
`route.cc:6722` to `:6726`. One less input to the rule and no special case.

### The default, which is deliberately not Ardour's

Ardour ships `auto_input = true`, so its default closes the input during
playback. This ships **"while armed"**, which is what the studio does today,
so **nothing anybody hears changes until they choose otherwise**. Two reasons,
and the first is the stronger:

- A run that nobody is watching should not silently change what comes out of a
  musician's headphones. Of all the settings to move under somebody, the one
  that decides whether they can hear their own guitar is the worst.
- Playing along to the arrangement before pressing record is a real use, and
  it is the use the tape machine rule takes away. It is why Cubase offers
  "While Record-Enabled" at all, and Reaper's own default is plain input
  monitoring rather than its Tape Auto Style: "By default, Input Monitoring
  should be on."

So the disagreement with Ardour is deliberate, and is written down at the
flag. The tape machine rule is the one to recommend to somebody who punches
in, and that belongs in the release note rather than in a silent default.

### What is being built

- **`Source/MonitorRule.h`**, no JUCE: the monitoring choice (which moves out
  of `AudioEngine` into the header and is aliased back, so the toolbar's cast
  keeps working and there is one enum rather than two), the three rules with
  the source for each, the stored number for each, the names, and one
  function that decides for one insert from the choice, the rule, the
  transport and that insert's own state. The disk side and the latency
  statement are in there as statements with their derivations.
- **`AudioEngine`**: the rule as an atomic with a setter, the transport
  latched once per block before the insert loop so one block is monitored
  under one answer, and `mixMonitorInput` asking the header instead of
  deciding for itself. **No change to the compensation exemption**, and that
  is a finding rather than an oversight: it is already deliberately not
  conditioned on the per insert arm, "which changes without a graph update",
  so an insert can be exempt while not monitoring today and still can. The
  trade is the one already documented there.
- **`ProjectIO.cpp`**: the rule saved by its stored number, restored, and
  reset to the default for a new project.
- **`MixerComponent.h`**: a submenu beside the pan law, each item carrying
  what it does, with the names coming out of the header so the words somebody
  reads and the behaviour they get cannot drift apart.
- **`Tests/MonitorRuleTest.cpp`**: the properties, over the whole state space
  exhaustively, plus the distinguishability of the three rules at the cells
  that separate them.

### What the mutation pass and the audit found

**Mutation testing, in two passes, both compiled with the sanitizers exactly
as `Tests/run.sh` has them**, which CLAUDE.md is emphatic about after a
harness weaker than the real test run misled an audit here.

Thirty hand written mutations of the header. Twenty five caught on the first
pass, five survived, and two of the five were real gaps:

- **`ruleAt (index + 1)`**, rotating the menu. It survived because the check
  on menu order counted each rule once as a **set**, and a rotation of three
  rules is still a set of three. What it would have done is put the default
  rule last, which is the one position the project's own convention says it
  must not be in: the first entry of a choice list is the one that is safe to
  fall back to. Menu order is now pinned position by position, and that the
  first position is the default is pinned separately.
- **`Capture::idle = 7`**, reordering the capture states, survived as a
  genuine no-op because nothing stores a capture state or compares one for
  order. Rather than leave a survivor to be rediscovered, the numbers came
  out of the enum: there is now nothing there to reorder, and the header says
  why that enum carries no numbers while `Rule` does.

The other three survivors are the three post-switch fallbacks, and all three
are unreachable for any value the type can hold: every `Rule` in the program
comes from `ruleFromStored`, `ruleAt` or `defaultRule`, so reaching them needs
a cast of an out of range integer, which is undefined behaviour. They cannot
be removed either, because a function whose end is reachable is a warning and
CI builds with `-Wall -Wextra`. Recorded as no-ops rather than counted as
caught.

**Then every cell of the table, one at a time.** The decision has 108 states:
three choices, three rules, three capture states, rolling or stopped, an
input or none. A wrapper compiled into the header negates the answer for
exactly one state, chosen at compile time, and the test was built and run 108
times, once per state. **All 108 were caught.** That is the check worth having
for a table, because a table is the one shape where a mutation that nothing
notices is not a missing case in the code but a missing case in the test, and
no set of hand written mutations can prove their absence.

**The `auditor` agent then reviewed the branch**, and it sent back three
faults, three overclaims and two risks. All six of the first two groups are
fixed. It also ran its own 144 cell sweep over the version it was given,
independently, which is how two of those were found.

**The punch case was claimed as fixed and is not fixed.** The worst of the
three, and it was in the header's opening sentence, in the commit message, in
the pull request and in the entry above. A recorder here is begun before the
transport rolls and ended after it stops, because this studio deliberately
captures the whole pass and trims it afterwards, which is what makes a
punch's lead in and its pre-crossfade possible at all. So `capturing` means "a
record pass is running", for the whole of its length, where Cubase and Reaper
mean the stretch the transport is actually in record for, which begins at the
punch in. Under every rule in this header a player punching in still hears
themselves across the whole pass, including the lead in bar whose entire
purpose is listening to what is already there.

The header now says so in a section of its own, names the one input that
would reach it, whether the transport is inside the punch range this pass,
and names where that input is (latched in the window at the top of a take).
The recommendation no longer points somebody who punches in at a rule that
does nothing for them. **What the change does fix is the strip left armed
during playback**, which is the case somebody meets every time they listen
back, and that is what it now claims and no more.

**Two flags that could be exchanged with nothing noticing.** The insert's
state was `armed` and `capturing`, two adjacent bools filled from two adjacent
arrays of atomics inside one aggregate initialiser. Exchange them and it still
compiles, the gate is symmetric so nothing changes there, `whileArmed` ignores
both, and the other two rules then answer on the arm: **both new rules become
the old behaviour, the menu still offers three, nothing errors, and every cell
of the table still passes, because the swap is in the engine and not in the
header.** The one state that differs is a take running on a strip whose arm
was cleared under it, which nobody would ever notice.

They are now one value, `MonitorRule::Capture`, built by a ladder in the
engine where each branch names its own state, so there is nothing of the same
type sitting next to anything else. It also says something true that the pair
could not: these are three states and not four, because a recorder is only
ever begun for a strip that was armed, and an arm cleared under a running
take leaves recording without armed.

Worth keeping the general lesson rather than only the fix. The header had
already given `Transport` a type of its own precisely so it could not be
swapped at a call site, and had said so. It protected the one value that was
hardest to confuse and left unprotected the two the whole table turns on. A
guard written against the hazard somebody thought of is not a guard against
the hazard, and the test could not see either way: **the boundary of what a
JUCE free header can be tested for is exactly the line where the engine fills
its arguments in**, and on this branch that line is four lines long.

**The format version was not bumped, on one real precedent and one false
one.** The claim was that this follows the feel and the de-click fade, which
were added without a bump. The feel was. The de-click fade was not: the
version history at the top of the same file records it as part of version 5.
Worse, the argument itself, that an attribute changing nothing audible in the
file can skip a bump, had already been made and already rejected at version 8,
where the comment says plainly that "a studio where the record button means
two different things depending on which build opened the file is worse than
one that says the file is too new". Version 6 is the case in point: it bumped
because an older build would ignore a solo isolate and then write the file
back without it. Exactly that happens here. The version is bumped, like every
bump since 2.

**Three overclaims, all corrected.** `Choice::always` was described as
Steinberg's "Manual" mode and is not: Manual follows a button on each channel
and this studio has one answer for every strip, which the entry above lists as
the deferred per insert override. A comment listed "the punch the player is
rolling into" as one of the moments the rule switches monitoring at, which it
cannot. And the test's own opening comment said the space it exhausts has 288
states where the enumeration has 108, which in the one file whose entire
argument is exhaustion is the number most worth getting right.

**Two risks, recorded rather than fixed, both with the reason.**

- **The toolbar still describes the old behaviour, at the worst moment.** The
  monitoring combo's tooltip says "armed = only the mixer strips that are
  armed to record", and selecting a mode prints "Monitoring 2 inputs at 11.6
  ms round trip" immediately. Under the two new rules that sentence can be
  printed while nothing is monitored at all, to the person with a silent
  guitar in their hands, who is the exact person it was written for. Not fixed
  because the toolbar is `MainComponent.cpp`, which open pull request #77
  holds. **It is the first thing to do in this corner when that lands**, and
  it is one tooltip and one status line.
- **Under tapeMachine the compensation exemption is paid throughout playback
  and buys nothing**, because no player is hearing anything during playback,
  and playback is the activity the rule exists to improve. The exemption's own
  comment weighs its cost against "unplayable latency" felt by a player, and
  in that cell there is no such player. Nothing regresses: the same state was
  reachable before this branch, with mode armed and a strip wired but not
  armed. It is an opportunity rather than a fault, and taking it means
  conditioning the exemption on something that changes without a graph update,
  which is the thing that line refuses to do. `LatencyGraph.h` is held by #72
  anyway.

**What the audit confirmed rather than found**, listed because a claim nobody
checked is worth less than one somebody attacked: the compensation exemption
genuinely does not need to move and no new state is reachable; `renderOffline`
cannot pass a live input under any choice or rule, structurally, because
`mixMonitorInput` has one call site in the device callback and the callback
returns early while `offlineActive` is set; aliasing `AudioEngine::Monitor` to
`MonitorRule::Choice` preserves every value, every comparison and the
settings file; the project state is saved, restored and reset, the reset is
reached by both paths that start a project, and a garbled attribute lands on
the default; the transport latch gives one block one answer and there is no
second place in the engine that decides monitoring; the count-in, an arm
cleared mid take, an arm set mid take and an input cleared mid take all behave
as the header says; and nothing on the branch allocates, locks or logs on the
audio thread, `inputAudible` being branch only and the one new read being an
atomic load.

### Outcome

Merged as #92, squashed, on `tests`, `ubuntu-latest` and `windows-latest`
green, which is the threshold the brief sets. **macOS came green afterwards on
the same tree**, so all four jobs passed on exactly what was merged and the
written-down threshold was never actually leaned on. That also means the
precondition for cutting a release was met, so not cutting one is the decision
recorded below rather than a block.

One audit round, six findings fixed and two recorded, and two mutation passes.
The counts and the findings are in the pull request and above.

**No release cut.** v0.8.0 was cut on 11-18 and `main` is a handful of commits
past it, mostly hardening branches that strengthen tests over code already
shipped. This is one feature a week after a release, which is not the pile the
standing question at the top of this file was about.

**Two things to flag for whoever reads this next.**

`RELEASE_NOTES.md` is a file open pull request #77 also changes, so tonight's
write-up may give #77 a conflict in it, exactly as the 11-24 entry warned it
would. It is an append under a heading in a file of prose and resolves by
keeping both.

The two earliest commits on the branch carry `Co-Authored-By` and
`Claude-Session` trailers, which `CLAUDE.md` forbids. Rewriting them was not
permitted in this environment. The branch is squash merged, so the message
that landed on `main` carries neither, but it is worth knowing that every
other squashed commit on `main` does carry them: the repository's history and
its own rulebook disagree about this, and somebody should decide which wins
rather than each night deciding again.

### What is deliberately not built

- **No fix for the punch**, and the reason is the whole of the audit section
  above. Its unlock is one field: the punch range latched in
  `MainComponent::startRecording` pushed into the engine, plus a comparison
  per block. `MainComponent.cpp` is held by #77.
- **No disk side**, which is Ardour's `RecordMode` and wants the arrangement
  to gate one track's clips.
- **No per insert monitor override**, which is the next night's work in this
  corner: unanimous across the four studios that have one, nothing holding the
  files it needs, and it is per insert state, a button on the strip, and save,
  load and reset.
- **No talkback**, on Ardour's own shipped default rather than on taste.

## 2026-11-24: where a send is tapped off a strip, and the mute point that decides what solo does to it

### What was looked at

Ten open pull requests, every one of them a `harden/` branch, so there was no
draft of this lane's own to finish and the choice was free. What those ten hold
between them is `Project.h`, `MainComponent.cpp`, both editors, `Meter.h`,
`SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`, `Punch.h`, `NoteSelection.h`,
`LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`, `Fx/Svf.h` and
`Fx/BellMatch.h`, and `Source/Synth` and `Source/Fx` are being built by hand.
`Project.h` rules out new project state, `LatencyGraph.h` rules out any change
to the signal topology, and `MainComponent.cpp` rules out a new menu item.

So this is the second night running inside the mixer strip, where the state is
`AudioEngine::InsertControls` and the files are `AudioEngine.{h,cpp}`,
`SoloGraph.h`, `ProjectIO.cpp` and `MixerComponent.h`, none of which any open
branch touches.

The candidate did not have to be found, because two comments already in the
repository name it:

- The 11-18 entry's own table deferred "pre fader sends, and Ardour's mute
  point" as "deferred rather than rejected: well specified in
  `libs/ardour/delivery.cc` and a real mixing control".
- `SoloGraph.h`, in the middle of explaining what its one gain per insert
  covers: "One gain per insert is enough to get both here only because this
  mixer's sends are taken post fader out of the same buffer the fader was
  applied to. **If a pre fader send is ever added, this is the comment that
  says it needs its own figure.**"

A night that picks the thing a header already predicted it would need is worth
more than a night that picks the thing nothing has asked for.

| Candidate | Verdict |
|---|---|
| **A tap point per send: post fader or pre fader** | **Chosen.** Every send in this mixer is taken after the one multiply that applies the fader, the pan and the solo answer, so there is no way to have a reverb whose level does not follow the fader. Every studio looked at has this control and four of the six have no other send option at all. It touches no held file and, crucially, no latency figure. |
| A pre FX tap as well, which is Reaper's third mode | **Rejected for tonight, and the reason is a measurement rather than a preference.** It is the only tap that moves a compensation figure: taken above the effect slots it leaves at `inLat[i]` rather than `outLat[i]`, so it needs `LatencyGraph.h`, which #72 holds. Four of the six studios have no pre FX tap at all. Deferred with its unlock named: that file, plus a test of its own for the figure. |
| Per send pan, and per send polarity | Deferred. Established (Ardour's `link-send-and-route-panner`, Cubase's Link Panners, Pro Tools' FMP, Reaper's `B_PHASE`) and cheap once a send has its own gain stage, but it is a second feature and the tap point is the one that is missing. |
| Polarity invert and a trim on each strip | Still deferred, and still for the reason the 11-18 entry gave: the half that fixes comb filtering is a per strip delay, which is `LatencyGraph.h`. |
| A subgroup, an insert feeding another insert | Still deferred by the same lock, and still the right lock. |

### What the research settled, and the three things it corrected

The `dsp-researcher` agent was launched first. It read the Ardour tree as bytes
(sparse clone, master `e5e3257bdbae91e6c81e4d264ba46ade58693e23`) and the
Reaper, Logic, Cubase, Pro Tools, Studio One, Mixbus and Yamaha QL manuals
through a fetch tool with a 125 character quote cap, and it said which class
each source was in rather than presenting them as equal. Three of its findings
changed what is being built.

**The tap points, and the fact that the studios disagree about what the third
one is for.** Reaper's User Guide section 5.12: "There are three types of send
- Post-Fader (Post Pan), Pre-Fader (Post FX) and Pre FX." Logic also has three
and spends the third on pan rather than on FX: "If you choose Post Pan, the
signal is not only post fader, but also post pan", and its pre fader tap is
explicitly "pre fader, post EQ", so Logic has no pre FX send at all. Cubase,
Pro Tools and Studio One are binary, pre or post fader, with no third option.
Ardour has no mode enumeration whatever: a send is a processor in a list and
`Route::set_processor_positions` (`route.cc:5469`) calls everything before the
Amp pre fader, so an Ardour pre fader send is pre FX or post FX depending only
on where the user dropped it. The one tap every studio has is the pre fader,
post FX one, which is what this builds.

**Do not apply the pan at the pre fader tap, and the existing post fader send
already has a name.** Not one of the six studios reads a post pan buffer for a
pre fader send, and none mono sums one. In Ardour it is structurally
impossible: the panner lives inside the Main Outs delivery, which
`route.cc:5762` pushes onto the end of the processor list after every send, so
every Ardour send taps upstream of the strip pan. The other studios answer the
pan question with a separate follow switch (Pro Tools' "FMP (Follow Main Pan)",
Cubase's Link Panners, Ardour's `link-send-and-route-panner`, default true),
which is the proof that the pan question is not the fader question. What this
settles for here: because this engine copies the send out of the buffer the one
multiply has already been applied to, **its existing send is a post fader, post
pan send in Reaper's exact sense**, which is a named, documented, default
behaviour rather than an accident. The new tap skips the whole multiply, which
is Reaper's "Pre-Fader (Post FX)" exactly. The asymmetry, post fader sends
carrying the pan and pre fader ones not, is not a wart to apologise for: it is
precisely what Reaper's two names assert.

**The mute point governs mute and solo together, and that is one control
rather than two.** Ardour's `MutePoint` (`mute_master.h:44`) has five members
and `Delivery::target_gain` (`delivery.cc:689`) picks `PreFader` or `PostFader`
from the send's own position and asks `mute_gain_at` for that point. The same
bitmask is consulted for mute by self, mute by masters and
`muted_by_others_soloing_at` (`mute_master.cc:92,173`), so there is no separate
"solo affects pre fader sends" setting and an implementation that decides mute
and solo in two places has built two controls that will contradict each other
the first time somebody mutes a track that is also soloed out. The researcher
also corrected the preference wording this night started with: the current
labels are "Mute affects pre-fader sends" and so on
(`rc_option_editor.cc:4770`), not the Ardour 2 vocabulary, and there are five
points now, not four.

### The one place this deliberately departs from Ardour, and why

`mute-affects-pre-fader` ships **false** in Ardour
(`rc_configuration_vars.inc.h:129`), so out of the box an Ardour track silenced
by somebody else's solo keeps feeding its pre fader sends at full level. That
is deliberate there and the reason is documented in Avid's words for what a pre
fader send is for: "Pre-fader sends: Independent of the track's volume fader
(useful for headphone mixes)". A cue mix that rebalances itself every time the
engineer auditions something is useless to the player wearing it.

**This studio ships the point on, which is Reaper's behaviour, and the reason
is this engine rather than taste.** There is exactly one output path here.
There is no monitor section, no second bus to assign and no headphone mix for a
pre fader send to be protecting, so the only thing Ardour's default would buy
is the failure without the feature it pays for: solo a vocal and the guitar is
still heard through its pre fader reverb, at full level, because the reverb bus
is audible from upstream. A solo that is not a solo is worse than a cue mix
that moves, for somebody mixing their own guitar through one pair of outputs.

So the setting exists, it carries Ardour's name and Ardour's exact semantics
(one flag, governing mute and solo mute together at that point), and its
default is the opposite of Ardour's, with the disagreement written down at the
flag rather than discovered. Reaper has no such preference at all: its mute is
applied at the head of the chain as well as the end, so a muted track there
feeds nothing, pre fader or pre FX.

### Latency: nothing moves, and that is a finding rather than an assumption

Ardour computes a send's compensation from its real position, walking the
processor list in reverse and accumulating what is still downstream of the tap
(`route.cc:4820`, `send.cc:163`). Between a post FX pre fader tap and a post
fader tap sit the Amp and nothing else, and a gain multiply and a pair of pan
gains have no latency, so the figure is identical at both. Here the same thing
holds for the same reason: all eight effect slots are before the fader, and the
only thing between the two taps is one multiply.

**So a send's tap point does not join the list of things that must call
`updateLatency`, and `LatencyGraph.h` takes no new input.** Written into
`SendTap.h` as a statement with its derivation, because the next person to add
a pre FX tap needs to know that it is the one tap for which this stops being
true.

### What is being built

- **`Source/SendTap.h`**, no JUCE: the two taps, the stored number for each,
  both of their names, which buffer each one is copied out of, what each one
  carries, the composition of a send's ramp target, and the latency statement
  above.

  A stored integer rather than a string id, which is the opposite of what this
  entry said while it was being planned and is worth correcting here rather
  than quietly. The reason is in the header: the mixer settings saved in the
  same element already use a small integer, and the protection string ids buy
  in `Synth/ModMatrix.h` comes from the mapping being explicit rather than from
  it being a string, so an explicit switch gives the same guarantee. A pre FX
  tap takes 2 and the two existing numbers do not move, which the test pins.
- **`SoloGraph.h`**: `Settings::muteAffectsPreFaderSends` and a second gain per
  insert, `State::preFaderSendGain`, which is exactly the figure the header's
  own comment said a pre fader send would need. The reachability matrix does
  not change at all: Ardour's `direct_feeds_according_to_reality`
  (`route.cc:3979`) ignores placement entirely, so a pre fader send keeps its
  destination audible and propagates solo both ways exactly as a post fader one
  does.
- **The engine**: the tap latched once per block in `processInsert`, a pre
  fader copy taken after the effect slots and before the multiply, and
  `routeSends` reading the latched tap rather than the atomic, so the two
  functions cannot disagree about which buffer a send is coming out of inside
  one block. A tap change crossfades between the two taps over the five
  milliseconds every other level in the mixer moves in, with each side resolved
  to a steady state so the answer cannot overshoot either of them, and without
  touching the alignment line, whose destination has not changed. The first
  version of that branch did neither of those things, and the two audit rounds
  are what found it.
- **`ProjectIO.cpp`**: the tap saved by id and the mute point saved, reset and
  restored.
- **`MixerComponent.h`**: a two state button on the send's own row, because a
  mixer row has space for "pre" or "post" and not for a menu. Reaper's full
  names are in the tooltip, and both strings come out of `SendTap.h` so that
  the words somebody reads and the behaviour they describe cannot drift apart.
  The project setting goes on the strip's context menu beside the pan law,
  which is the other setting there that belongs to the whole project.

### Outcome

Merged as #90, squashed, on `tests`, `ubuntu-latest` and `windows-latest`
green, which is the threshold the brief sets. **macOS came green afterwards on
the same tree**, so all four jobs passed on exactly what was merged, and the
written-down threshold was never actually leaned on. Two audit rounds, four
real faults, all fixed; the counts and the findings are in the pull request.

**No release cut**, and with all three platforms green the precondition for
cutting one was met, so this is a decision rather than a block. v0.8.0 was cut
six days ago on 11-18 and `main` is a
handful of commits past it, mostly hardening branches that strengthen tests
over code already shipped. One feature six days after a release is not the
pile the standing question above was about, and the lesson recorded there was
about a reason that never stops being true rather than about releasing on
every occasion.

**One thing to flag for whoever reads this next.** `RELEASE_NOTES.md` is a
file open pull request #77 also changes, so the write-up committed to `main`
tonight may give #77 a conflict in it. It is an append under a heading in a
file of prose, so it resolves by keeping both, and the alternative was
skipping the step the brief asks for. Worth knowing rather than discovering.

### What is deliberately not built

- **No pre FX tap.** See the table above. Its unlock is `LatencyGraph.h` free
  plus a test for `inLat[i]`.
- **No per send pan and no per send polarity.** Established, cheap later, and a
  separate feature.
- **The mute point is one setting for the project, not one per insert.**
  Ardour's is a preference supplying the default for a per route saved bitmask.
  Sixteen copies of a flag whose whole purpose is to answer one question about
  the studio's single output path would be fifteen more ways for a session to
  be confusing, and the pan law is already kept project wide here for the same
  reason.

## 2026-11-21: finishing the hold pedal, and the message no conformant receiver can see

### Status: finished, mutation tested a second time, audited a third time

Not a new feature. The open draft pull requests were listed first, as the
instructions say, and #87 was there: the hold pedal, from the night of
11-20, with the research written, the header built, the engine wired and two
audit rounds done, left as a draft when that run was cut off. Finishing it
was the night's one improvement. Nothing new was started.

`main` had moved by two merges, #86 and #88, both in `Source/Synth` and
`Source/RealFFT.h`, neither touching anything on this branch. The merge was
clean.

### What was still missing, which was the verification rather than the code

The two commits that closed the second audit round changed the most important
function in the file after the mutation run had already been done, so the
78 mutations recorded in the 11-20 entry were measured against a version of
`needsNoteOff` that no longer existed. That is the gap this night was for.

Forty five fresh mutations were run against the final state, each compiled
against the real test with the sanitizers `Tests/run.sh` uses and an
unmutated control opening the batch. **Forty two caught, three survived**,
and the three divide into one real gap and two proved no-ops. Two of the
caught ones are caught only because the sanitizers are on: dropping either
note number bounds check is an out of bounds read that exits zero at a plain
`-O2`, which is the third time this project has reproduced CLAUDE.md's
warning about a weak mutation harness.

**The real gap was the MIDI channel nibble.** Every other call in the test
file asks for channel 1, where `(midiChannel - 1) & 0x0f` and
`midiChannel - 1` are the same byte, so removing the mask entirely survived
1496 lines of test. It matters twice: the engine calls `releaseSequence` once
per MIDI channel of a slot, so a nibble that did not follow its argument
would send all sixteen channels' note offs to one channel and hang the other
fifteen, and the mask is also what keeps the status byte a legal MIDI message
if a channel outside one to sixteen ever reaches it. Without it the number
runs into the status nibble and a note off becomes some other kind of message
entirely, which is worse than landing on the wrong channel.
`everyMessageCarriesTheChannelItWasAskedFor` now walks all sixteen and five
out of range values.

The two survivors that are genuine no-ops:
`stillDown = c.pedalDown()` without `&& ! liftPedal`, because the trailing
`setPedal (c, 0)` turns every remaining latched key silent anyway; and
swapping the two rows in `selected[2]`, which the header already documents as
unobservable because both rows reach the same voices through one cable. Both
were proved rather than argued, the first by the auditor independently.

### The audit, which found the main claim had no oracle that could see it

The `auditor` was launched on the whole diff and found no fault in the
arithmetic. It confirmed `releaseSequence` exhaustively rather than randomly,
over every combination of rows, lift, backstop, pedal state and key state
against a separately written receiver, and found no state where the model
calls a key silent that a receiver still sounds. It re-confirmed the JUCE
uses against the real 9.0.3 headers, the pointer arithmetic against every row
size, that the audio thread neither allocates nor locks, and that
`renderOffline` goes through the same `scheduleMidi` so a bounce cannot
diverge from playback.

Then it found the thing this night is really about, and it is a test fault
rather than a code fault, which makes it the harder kind to notice.

**The belt over braces note off was pinned by one assertion, and that
assertion was a restatement of the expression under test.** `needsNoteOff`
answers `isSounding` when the pedal is coming up, so a latched key gets an
off it does not strictly need, and that message is **invisible to a
conformant receiver by construction**: the lift goes out ahead of it and a
conformant receiver releases everything the pedal was holding on the lift, so
the off behind it changes nothing it could observe. Both randomised checks in
the file compare against a conformant receiver, so both agreed with the
header whether the message was sent or not. The only thing holding it was
`check (needsNoteOff (s.live[60], true))`, which is the function's body in
English.

Measured, not argued. With `needsNoteOff` cut back to `key == sounding`,
which is what the second audit round had just moved it off, and the one
assertion removed, the whole 1496 line file stayed green and the engine sent
at a stop byte for byte what it sent before the pedal was modelled at all.
That is the regression the branch exists to prevent, surviving the branch's
own test.

**The oracle has to be the receiver the header names as the reason for the
message.** The header says the off "covers the receiver that implements the
pedal badly enough to drop the release it was holding", and that is the only
thing in the world that can tell whether it was sent.
`aReleaseSilencesAReceiverThatDropsWhatItDeferred` is that receiver: it
defers a note off under the pedal, as required, and then forgets it on the
lift rather than acting on it, which is a real half implementation and not an
invented one. A plugin written that way sounds correct until somebody uses a
pedal and then hangs the chord. The check runs with no All Notes Off backstop,
which would silence any receiver by itself and hide the whole question, and it
measures that 8755 keys across its streams would hang without the message
rather than assuming any would.

Confirmed afterwards, by running each check alone against the mutation: the
conformant receiver check **survives** it, and the sloppy receiver check
catches it on its own. The audit's diagnosis was exactly right.

### Two more gaps, both about a number nothing compared

**`kMaxReleaseMessages` was load bearing and unchecked.**
`AudioEngine::stopTrackedNotes` puts an array of that length on the stack and
reads the returned count, and a refusal there is not a safe failure: the loop
runs zero times, so every note off **and** the pedal lift for that MIDI
channel are dropped with nothing in the signal to say so. At a stop that is
every tracked note on the channel hanging, which is a louder version of the
fault the whole change exists to end. Cutting the constant by one, which is
the backstop's slot, left the suite green, because both randomised generators
draw each key independently from three states and never once produce all 256
keys sounding. `theWorstCaseFitsExactly` writes that case out by hand, and
the engine now asserts the answer is not a refusal rather than letting the
loop swallow it.

**Nothing compared the room counted up front against the room used.**
`releaseSequence` counts what it will write, refuses if it will not fit, and
then writes it, and every existing check handed over a buffer with room to
spare, so the two loops agreeing was never tested. Changing the counting
loop's question from "does this key need an off, given what the pedal is
doing" to "is this key sounding" survived the file.
`theRoomCountedIsTheRoomUsed` gives every release a buffer exactly as long as
the number of messages due, with the expectation built from the key states
rather than by asking the function under test, so a count that is too high is
a refusal at a capacity that should have sufficed and a count that is too low
runs off the end of a buffer that is exactly the right length, which address
sanitizer reports on the line that did it. 60000 releases now run at exact
capacity.

### Comments that said what the code and the companion file do not

The same class of fault this change had already found twice in its own
files, found a third time.

- **`TransportSilence.h` claimed `HoldPedal.h` "carries the provenance for
  every quote in this area".** It does not. `HoldPedal.h` enumerates exactly
  what was read on a page, and the All Sound Off quote `TransportSilence.h`
  leans on is not among them: it comes from the Channel Mode Messages
  section, which is the one section both files record as unreachable from the
  sandbox. So the single quote in the pair taken from a page nobody could
  open was the one left looking checked, by a diff whose whole purpose was
  adding caveats. It now carries its own note. The claim beside it, that All
  Sound Off is not latched by the pedal either, was also attributed to
  `HoldPedal.h`, which says nothing about it anywhere: it is written down
  where it is made, as a belief with no normative sentence behind it, and
  with the note that nothing rests on it because a panic lifts the pedal
  first.
- **The sentence about removing an unverified page number understated what it
  removed**, having also dropped the document version and the MMA number.
- **`HoldPedal.h`'s inventory of where the release policy lives was one
  literal short.** It named two booleans in `scheduleMidi` and missed the
  `false` in `releaseStaleClipNotes`. A section whose stated purpose is
  saying where the residual risk sits is the wrong place for an incomplete
  list, and that is now said in the section.
- **"the one release that does not lift the pedal" is two**, the loop wrap
  and `releaseStaleClipNotes`.
- **`stillDown`'s dead term is now documented as dead**, and the comment says
  which line actually keeps the lift path correct. The risk was never the
  term: it was somebody reading it as load bearing and deleting the trailing
  `setPedal` as redundant, which is a real fault and one the test does catch.
- **A sentence in `AudioEngine.h` had lost a word across a line break**, the
  second instance in the same diff of the fault the previous commit on the
  branch was titled after.
- Two justifications in the test cited things that do not exist: a
  `renderMidiClips` function, and a second MIDI device daisy chained behind
  this one, when the engine's MIDI only ever reaches hosted plugins.
- **The 11-20 entry argued both sides of its own main question**, 70 lines
  apart, for the second time: the audit section still described
  `needsNoteOff` as `sounding` alone, which the second audit round had
  already superseded. Kept with the correction attached rather than rewritten,
  because reading it as the final state is the mistake it would otherwise
  invite.

### The release question, answered rather than drifted past

Not cut tonight, and recorded as a decision because the standing question
above is about exactly this drifting. **v0.8.0 was cut on 2026-11-18**, three
days ago, and `main` is seven commits past it: three hardening branches, one
feature, and three release note commits. The lesson of the standing question
was that a reason which is equally good on every occasion is not a reason to
wait, and the pile it was protecting had grown to a time signature, a tuner
and punch recording. That is not the situation here. One feature three days
after a release is not a pile, and the hardening branches strengthen tests
over code already shipped.

What was found while writing the notes is worth more than the decision.
**v0.8.0 was cut from the "Since v0.7.1" section, and two write-ups had since
been added to that same section**: the MIDI record alignment from 11-19 and
this night's hold pedal. So the section describing what v0.8.0 gave somebody
was advertising two features no released build contains. Fixed by moving the
heading rather than the text, and it is the same shape as everything else in
this entry: a document that is present, plausible and says something untrue,
with nothing about it looking wrong. Worth a check on any night that writes
release notes, since the instruction to file under the version a change comes
after exists because this keeps happening.

### What is still not done, carried forward

- **Controller 64 is not recorded into a take and not written to an `.ahp`.**
  A clip carries notes and automation lanes, so a pedal pressed while
  recording is heard and not kept. That is the other half of this feature and
  it needs `Project.h`, which an open pull request still holds.
- **PAN One has no branch for controller 64 at all.** `Source/Synth` and
  `PanOne` are being built by hand, so the instrument's half is out of lane.
  Every hosted VST3 instrument is covered by the engine's half.
- **`setChannelPlugin` does not clear the rows or the pedal for the slot**,
  deliberately, because that leaves the model above what the receiver is
  sounding, which is the safe side of the invariant, and it converges at the
  next lift of the foot. The reasoning is in the 11-20 entry.
- **Swapping the four arguments of `stopTrackedNotes` is still untestable
  here**, which `Research/HARDENING.md` already names as a known gap. It now
  has a fourth argument, so the gap is wider than when it was written down.

## 2026-11-20: the hold pedal, modelled at last, and the re-press that the specification forbids

### What was looked at

The open pull requests decide the area, as every night. Nine hardening
branches hold `Project.h`, `MainComponent.cpp`, both editors, `Meter.h`,
`SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`, `Punch.h`,
`NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`,
`Fx/Svf.h` and `Fx/BellMatch.h`. `Source/Synth` and `Source/Fx` had work
merged into them yesterday, in #86, so both are off limits under the lane
rule. `Project.h` being held rules out any new saved state, and
`MainComponent.cpp` being held rules out any new wiring in the window, which
between them rule out most of what a feature usually needs.

`AudioEngine.{h,cpp}` is clear, and so is `TransportSilence.h`.

| Candidate | Verdict |
|---|---|
| **The hold pedal, modelled in the engine** | **Chosen.** Written up yesterday as the cause of a fault whose symptom had been moved rather than removed, and the one thing in the studio's MIDI path with a normative specification that nothing implements |
| The three transport edges lost to a failed try lock | Deferred. It is concurrency rather than policy, nothing in `Tests/` can reach a device callback, and yesterday's entry asks for the auditor on it as its own change |
| `unloadInstrument` reaching for the panic | Blocked. The fix is one line in `MainComponent.cpp`, which #77 holds |
| Fading a stolen voice | Blocked. `VoiceAllocator.h` and `PanOne` both had work merged yesterday |
| Per strip polarity and delay, a subgroup, pre fader sends | Deferred for the third night by the same lock: all three need `Project.h` |

### What the specification actually says, and the thing it says not to do

`dsp-researcher` went to the primary sources. The normative text is in the
MIDI 1.0 Detailed Specification's appendix, under the heading "The
Relationship Between the Hold Pedal and 'All Notes Off'", read from the IEEE
Computer Society Press reprint of the specification body (Haus, ed., *Notes
About MIDI Specifications*, 1995), at
https://www.lim.di.unimi.it/IEEE/MIDI/SOT5.HTM. The MMA printing of v4.2.1
itself could not be opened from here, so the section headings are cited and
the printed page numbers quoted in `TransportSilence.h` are **not** verified.
That is worth correcting there rather than leaving.

Three sentences decide the whole design:

> "If Note Off messages are received while the hold pedal (controller 64
> (40H)) is 'on' ... they must be recognized but not acted upon until the
> release of the hold pedal."

> "The same is true for the All Notes Off message."

> "A Hold or Sustain pedal 'On' message takes priority over Note Off and All
> Notes Off until it is released."

So the ringing note at the loop wrap is not a misbehaving synth. It is a
conformant synth doing what the specification requires, and the engine
sending a message it has no reason to believe took effect.

The threshold has one answer once transmitter and receiver are separated, and
both halves are in one paragraph of the Control Change section
(https://www.lim.di.unimi.it/IEEE/MIDI/SOT1.HTM). A transmitter *may* send 0
and 127; a receiver **must** read 0 to 63 as off and 64 to 127 as on, and the
specification gives its reason: "a receiver has no way of knowing whether the
message information is from a switch or a continuous controller". The later
restatement, AMEI/MMA M2-113-UM v1.0 section 6, keeps only the receiver rule.
So the engine reads incoming CC64 by threshold and emits only 0.

**And the obvious fix is specified to misbehave.** The design this entry
started out intending was: at a loop wrap, lift the pedal, send the clip note
offs, then put the pedal back down, because the player's foot still is.
M2-113-UM section 6 says what a receiver does with the third of those:

> "If the level of a note that has been released ... is greater than the
> envelope Sustain level, the device should switch back to the Decay or
> Sustain portion of the envelope ... So, for example, an Organ note, having
> received a note-off followed by a Damper ON, will not be 'caught' by the
> damper. A piano note, however, with its Sustain level of zero, would be
> 'caught.'"

A piano's sustain level is zero, so every note just released is still above
it, so every one of them is specified to be re-caught, with its decay
restarted. The sequence is a no-op on the instrument people use a sustain
pedal with, and worse than a no-op because it restarts the envelope. It would
have measured as working on anything with a non-zero sustain level, which is
most test tones, and failed on a piano.

That is the night's most useful result and it cost nothing but asking: the
plausible fix, built from intuition, would have been wrong in exactly the way
CLAUDE.md's research section describes, and wrong only on the material where
it matters.

### What the other studios do, which is that they disagree

- **Ardour** lifts the pedal and leaves it up, with the same ordering this
  studio already has, and its code says why: `MidiPort::resolve_notes`,
  `libs/ardour/midi_port.cc`, sends CC64 at nothing on all sixteen channels
  ahead of All Notes Off, commented "we need to send all notes off AND turn
  the sustain/damper pedal off to handle synths that prioritize sustain over
  AllNotesOff". At a loop wrap it does the whole panic, by default:
  `midi_panic_when_looping` is `true`, switchable in Preferences under
  "Output Port Panic". Six places in Ardour write CC64 and **every one of
  them writes zero**.
- **Reaper** offers the reset at the loop boundary as a preference, "Reset
  MIDI CC/Pitch on playback start and/or playback stop and/or playback
  loop/skip", and separates the hardware path, where "pitch/sustain" is a
  named reset category, from the plugin path.
- **Logic** chases rather than panics, and is the only one that names this
  exact case: its chase options include "Notes: Sustained", described as
  "Sends any notes that are still playing at the playback start point (due to
  a sustain pedal event)", and a separate "Chase on Cycle Jump".
- **Cubase** has "Chase Events" and a "Never Reset Chased Controllers"
  preference, whose existence says its default is to reset chased controllers
  to nothing on stop and on locate. Its cycle boundary behaviour is not in
  the pages that could be read, and is recorded here as unverified rather
  than guessed.

Chasing itself is convention and not specification: there is no normative
text anywhere about what a sequencer re-sends when the play head moves, which
was checked against the MMA addenda list as well as the specification. So the
comment in the new header says the field disagrees, and does not imply an
authority that is not there.

### What is being built

Not a change of policy at the wrap, which is where this looked like it was
going. The engine's fault is one level under that: **it does not know what is
still sounding**, because it clears its own note rows on a note off and on
All Notes Off whether or not a pedal is holding those notes up. Every release
path downstream then reasons from a model that is wrong exactly when the
pedal is down.

`Source/HoldPedal.h`, no JUCE, is the receiver's own rule: the threshold, the
three states a key can be in (silent, sounding, latched by the pedal), the
transitions for note on, note off, CC64, CC120, CC123 and CC121, and the
sequence of messages that leaves a conformant receiver silent. The engine
keeps only the pointer arithmetic over the rows it already has.

Two consequences are worth stating as the user visible part, because the
loop wrap is not where the hanging note lives:

- **The live channel switch leaves a pedalled note sounding, and the player
  cannot release it.** `scheduleMidi` sends note offs and All Notes Off to
  the channel being left, and no pedal lift. Both are latched by a pedal that
  is down. And the lift, when the player's foot eventually comes up, is routed
  to the newly selected channel, so the channel that was left never hears it
  at all.

  **Corrected after the audit:** the first version of this entry said "rings
  until somebody finds the panic button", and that is overstated. The next
  Stop, rewind or click in the ruler lifts the pedal on every slot, because
  `TransportSilence` asks for the lift on a jump as well as on a stop. So it
  rings until the transport is touched, which while tracking over a stopped
  transport is a long time and can be the whole of a take, but it is not
  panic-only and it is not for ever. The other half of the claim was checked
  and holds: the lift really does go to the newly selected channel and the
  channel being left really never hears it.
- **At a stop, the note offs for pedalled notes are not sent at all**, and
  the path works only because All Notes Off is behind them and the pedal lift
  is ahead of them. The specification is explicit that this is not good
  enough: "Since recognition of All Notes Off is not required of the receiver,
  all notes should first be turned off by transmitting individual Note Off
  messages".

  **This is the one the first implementation failed to deliver, and the way
  it failed is the most useful thing in this entry.** The lift was put in a
  function of its own, `liftSustain`, called by the two paths that want it
  immediately before `stopTrackedNotes`. Correct bytes, correct order, and
  completely self-defeating: lifting the pedal releases every key the pedal
  was holding up, so by the time the note offs were worked out there was
  nothing left that needed one. The engine sent byte for byte what it sent
  before the pedal was modelled at all, with a model underneath it that
  nothing could read. Nothing looked wrong, no test failed, and a listener
  would have heard the correct thing, because a conformant receiver releases
  those notes on the lift anyway. The auditor found it by running the two
  versions side by side and counting the messages.

  The lift and the note offs are one call now, which is what the header said
  it was for before the engine went and separated them.

  **And a second round of the audit found that fixing it still did not
  deliver this bullet**, which is worth the space because it is the same
  mistake in a quieter form. With the lift and the offs fused, the offs that
  went out were for keys in the `sounding` state only, and a pedalled note is
  by definition latched rather than sounding, so a stop still sent it nothing
  and the engine's output was still byte for byte what `main` sent. The file
  then argued both sides of its own main question, 350 lines apart: the bullet
  promised the offs and `needsNoteOff` explained why they would be a no-op.

  The decision was to deliver them. `needsNoteOff` now takes the release's own
  answer about the pedal: lifting it, everything sounding gets an off, a
  latched key included; leaving it down, only a key that has not already been
  told to stop. The latched off is belt over braces, since a conformant
  receiver is holding the first one, and it covers the receiver that
  implements the pedal badly enough to drop it. The specification recommends
  exactly that trade in the same situation for Reset All Controllers: "should
  send what they believe to be the initial state of all controllers first,
  followed by this message". And the wrap, which does not lift, still sends
  nothing redundant, so the duplicates stay dead.

The wrap keeps the policy it has, deliberately, and now keeps a true record
of what it left latched, so the notes it defers are released by the next
foot lift or by the next stop rather than being forgotten by the engine and
releasable only by a panic. Ardour's louder default is cited beside it as
the alternative that was considered and not taken, because "a loop wrap is a
continuation" is this studio's own documented position and lifting the pedal
there breaks the player's pedal for the rest of the pass.

PAN One's half of this is deliberately not in scope: the instrument has no
branch for controller 64 at all, and `Source/Synth` and `PanOne` are being
built by hand. The engine's half is what every hosted VST3 instrument needs,
and it is what makes the engine stop lying.

### Mutation testing: 78 tried, 75 caught

`test-author` broke `HoldPedal.h` one way at a time and compiled each copy
against the real test with the sanitizers `Tests/run.sh` uses, with an
unmutated control run opening every batch to prove the harness was running the
real test. 65 of the first 75 were caught, seven of the ten survivors were
real gaps and are now closed, and the three that remain were proved no-ops by
driving the mutant and the real header over 1.6 million identical randomised
steps and comparing every byte of the state and every message emitted.

Three of the caught ones are caught **only** because the sanitizers are on:
dropping either note number bounds check or the two byte guard in `receive`
exits zero at a plain `-O2`. CLAUDE.md's warning about a mutation harness
weaker than the real test run reproduced itself exactly here.

The four real gaps had one cause: the randomised check drove the live row
only, correctly, since a note from the wire only ever reaches the live row,
which left the arrangement row compared against nothing at all. It is now
driven the way the engine drives it, through `noteOn` and `noteOff` directly,
against the same separately written receiver.

And the agent found a tautology it had written itself while closing them,
which is worth recording because it is the third time this project has met
one: it asserted `c.pedalDown() == (s.down != 0)`, where `c.down` points at
`s.down`, so both sides read the same byte and the assertion held whatever
the header did.

### The audit, which found the change did not do the main thing it claimed

Launched on the whole diff. It found no fault in `HoldPedal.h`'s arithmetic,
confirmed the JUCE uses against the real 9.0.3 headers, confirmed
`MidiBuffer::addEvent` keeps insertion order for events at the same sample
(`juce_MidiBuffer.cpp`, `findEventAfter` skips while the time is `<=` the new
one), checked the pointer arithmetic against every row size, and confirmed
the audio thread neither allocates nor locks and that `renderOffline` goes
through the same `scheduleMidi` so a bounce cannot diverge from playback.

Then it found five things, and the first one mattered:

**The lift erased the state before anything could read it.** Written up above
with the fix. The individual note offs the whole change is about were never
sent, and the engine's output was identical to `main` in every reachable
state. Proved by building both versions and counting messages, not by
reading.

**The wrap sent a note off for every finished note, at every wrap.** A clip
note released under a held pedal was latched, and the release re-sent its off
on every pass for as long as the foot stayed down: five on a five note
pattern, forever. Harmless on a conformant receiver, which defers them again,
but it is a behaviour change at the wrap this change said it was not making.
Fixed by the thing the specification already implies: a latched key has
already had its off sent and the receiver is required to be holding it, so
another one can achieve nothing. `needsNoteOff` became "needs one sent",
which at that point was `sounding` alone, and `isSounding` is the separate
question the receiver comparison asks.

**Superseded seventy lines above, and this sentence is kept with the
correction rather than rewritten**, because reading it as the final state is
the mistake it would otherwise invite. The second round of the audit found
that `sounding` alone does not deliver the stop bullet either, so
`needsNoteOff` takes the release's own answer about the pedal: coming up,
everything sounding gets an off, a latched key included; staying down, only a
key that has not already been told to stop. The wrap still sends nothing
redundant, which is what this finding asked for.

**An incoming All Notes Off wiped the arrangement's keys**, which was a
regression against what the studio did before: it used to clear only the
player's keys on that one MIDI channel. The justification was that the plugin
releases the arrangement's notes too, which assumes the plugin acts on a
message the same file argues twice that nobody may assume. On a plugin that
ignores it, the arrangement's note was then beyond the reach of the next stop.
`receive` no longer acts on controller 120 or 123 at all. The rows are an
upper bound on what is sounding, the test asserts them as one, and the engine's
own releases are what clear them. Forgetting is the expensive guess; a note
off nobody needed costs nothing.

**`TransportSilence.h` had become a comment saying the opposite of the code.**
It still said "nothing in the studio tracks the pedal's real position", "the
real fault is that the pedal is not modelled at all", and that the pedal was
waiting in this file. All three were false the moment this merged, in the one
file this change pairs with, after a header whose own text says two real bugs
here lived behind comments claiming the opposite. Rewritten, along with two
unverified page numbers and a section heading that was missing its first four
words.

**One claim was overstated and is corrected above**, and one quote turned out
not to be on either page this change cites. The quote is load bearing, so it
now carries a provenance note rather than looking checked.

Two further gaps in the test, both proved by mutation rather than argued:

- **Nothing checked which note offs came out.** Sending every off one key too
  high passed the entire file. That is the worst thing this code can do, since
  at a stop it hangs every tracked note and cuts a neighbour instead. Both
  randomised checks now match the offs to the keys that owed them, per key,
  because a total cannot tell the right number of wrong notes from the right
  ones. And the receiver check now runs in the configuration the engine
  actually sends, with no All Notes Off at the end: with the backstop there,
  "nothing is left sounding" held however wrong the offs were, because the
  backstop silences a conformant receiver by itself.
- **A counter was measuring something else.** `leftLatched` claimed to count
  the state the header exists for and actually counted every latched key lying
  around at the end, including the ones the generator had planted. With the
  pedal forced up, so that no release could possibly latch anything, it still
  read 160537 against a threshold of 100000, and with it blind the old lie
  survived the whole file. It counts keys the call itself latched now, and a
  second counter watches the keys it must leave alone. A number that is
  present, plausible and measuring the wrong thing, which is the shape this
  project keeps meeting.

### Found and not fixed

- **`setChannelPlugin` does not clear the note rows or the pedal for the
  slot.** Swap a plugin while the pedal is physically held and the model
  credits the new plugin with a pedal it never heard, so a clip note off is
  recorded as latched while the new plugin has already acted on it. Left
  alone, and the reason matters: that puts the model ABOVE what the receiver
  is sounding, which is the safe side of the invariant this design rests on,
  and it converges at the next lift of the foot. The cost is at most a
  redundant note off and never a missing one. A first version of this entry
  said the reason was that clearing the rows would change what the old plugin
  is sent on its way out, and the auditor pointed out that is wrong: the old
  plugin is released and destroyed on that path, so nothing is sent to it
  either way.
- **Switching the live channel while holding the pedal now dampens the clip
  notes on the channel being left.** The All Notes Off that path has always
  sent was previously deferred by the still down pedal; with the lift ahead of
  it, it acts. That makes the pedal down case behave like the pedal up case,
  which has always dampened them, so it is consistency rather than a
  regression, but it is new and audible and is written down here rather than
  discovered.
- **Controller 64 is not recorded into a take and not written to an `.ahp`.** A
  clip carries notes and automation lanes, so a pedal the player presses while
  recording is heard and not kept. That is the other half of this feature and
  it needs `Project.h`, which an open pull request holds.

## 2026-11-19: the sustain pedal is not modelled anywhere

Found while separating the two channel mode messages. Nothing in the studio
tracks the position of controller 64: not `AudioEngine::trackLiveMessage`,
which tracks notes and controllers 120 and 123 and nothing else, and not
`PanOne::handle`, which has no branch for it at all.

That is why neither answer at the loop wrap is right. Sending controller 64 at
nothing there, which is what the engine used to do, turns sustain off for the
rest of the pass with nothing to put it back. Not sending it, which is what it
does now, means the clip note offs that do go out are latched by a pedal that
is still down, so a clip note near the end of a loop that the next pass does
not retrigger rings on until the player lifts their foot. The symptom moved
and the cause did not.

The specification half of it is settled and worth writing down now so nobody
re-derives it: a note off arriving while the pedal is down "must be recognized
but not acted upon until the release of the hold pedal", and "the same is true
for the All Notes Off message", while All Sound Off has no pedal exemption at
all and silences a note the pedal is holding. MIDI 1.0 Detailed Specification
v4.2.1, MMA 96.1-4, Appendix, "Hold Pedal and 'All Notes Off'", p. A-5.

So the pedal is a piece of per channel state with a defined interaction with
three messages the studio already sends, and PAN One cannot implement its half
of All Notes Off correctly until it exists.

## 2026-11-19: unloadInstrument reaches for the panic, which now cuts

`MainComponent::unloadInstrument` calls `engine.panic()`. The panic goes to
every channel, and since the night that separated the two channel mode
messages, a panic cuts rather than releases. So unloading a plugin on channel
three now silences a sounding note on channel seven instead of letting it ring
out. Before that night it released, because every path released.

`clearSession` calling it is fine, since everything is going away, and
`stopAll` calling it on the second press of Stop is the point of it. This one
is not a panic, it is one channel being emptied, and it should stop that
channel's notes rather than reach for the thing that silences the studio.

Not fixed on the night it was found because the fix is in `MainComponent.cpp`
and an open pull request is already changing that file.

## 2026-11-19: nothing fades a stolen voice, and the panic cuts too

`VoiceAllocator::noteOn` computes `stolenFrom` and its comment says what it is
for: "the caller is told what it stole so it can fade that voice out rather
than cut it, which is the difference between a note ending and a click".
`PanOne::handle` passes a variable in and has never read it. So every steal
restarts a sounding voice where it stands, with the oscillator phases reset
under a level the amplitude envelope deliberately preserves.

Measured, the step a steal puts in the output is about nine times the
waveform's own largest sample to sample step at that moment, which is a tick
rather than a bang. `Voice::kill()`, which the panic now reaches for, is the
louder version: up to 0.234 of full scale at the voice output, approaching full
scale once sixteen voices are summed.

Both want the same thing, which is a short ramp to zero before the voice is
reused or dropped, and the steal is the common case. Worth doing as one change
with a measurement either side, rather than putting a ramp on the panic and
leaving the steal as it is.

Also in the same area, and smaller: the engine sends each channel mode message
on all sixteen MIDI channels, and PAN One ignores the channel, so a panic runs
`allSoundOff` and sixteen `kill()` calls sixteen times over. Measured at about
41 microseconds per instance per panic against about 3 if it ran once. Only on
a panic, so not urgent, but it is sixteen times the work the message means.

## 2026-11-19: a transport edge lost to a failed try lock leaves a note hanging

Found while auditing the silencing policy in `AudioEngine::scheduleMidi` and
deliberately not fixed alongside it: that change is policy and this one is
concurrency, and putting them in one pull request would have made both harder
to review.

`wasRunning = isRunning` and the `rewind` and `locateRequest` exchanges all run
outside the graph lock. `scheduleMidi` is called inside it, and there is no
branch for a block whose try lock failed. So if the message thread is holding
the lock for the block in which the transport stops, the edge is consumed and
thrown away: `wasRunning` is already false by the next block, nothing says the
transport stopped, and `scheduleMidi` returns early because it is not running.

Concrete: a clip note is sounding whose off beat lies past the end of the
arrangement, and the user presses Stop in the same few milliseconds as
something that takes the lock properly. `resetInstruments` is the dangerous one,
since it calls `releaseResources` and `preparePlugin` on every instrument and
can hold for hundreds of milliseconds. The note never gets its off and sounds
until somebody finds the panic button.

`panicRequest` is already the right shape and is the reason this is worth
copying rather than inventing: it is a sticky atomic consumed inside
`scheduleMidi`, so a panic raised during a contended block is still waiting in
the next block that gets through. The three transport edges want to be the
same: sticky atomics set where they are detected and consumed where
`panicRequest` is consumed, rather than locals computed outside the lock.

Worth doing with the auditor on it, because the failure only happens on a
contended block and nothing in `Tests/` can reach a device callback.

---

## 2026-11-19: where a recorded MIDI note belongs, after eight deferrals

### What was looked at

The open pull requests decide the area first, as they have every night. Nine
hardening branches hold `Project.h`, `MainComponent.cpp`, both editors,
`Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`, `Punch.h`,
`NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h`,
`Fx/Svf.h` and `Fx/BellMatch.h`, and `Source/Synth` and `Source/Fx` are being
built by hand. `Project.h` rules out any new saved state and `LatencyGraph.h`
rules out any change to the signal topology, which between them rule out the
three things the 11-18 entry wanted next: the per strip polarity and delay, a
subgroup, and pre fader sends. All three stay deferred by the same lock, which
is the right lock.

| Candidate | Verdict |
|---|---|
| **MIDI record alignment** | **Chosen.** Deferred on eight separate nights, every one of them with the same one line reason. |
| Polarity invert and a per strip delay | Deferred again, `LatencyGraph.h` held by #72. Unchanged from 11-18. |
| A subgroup | Deferred again, same lock, same reasoning. |
| Pre fader sends | Deferred again. Nothing new. |
| A user settable MIDI input latency | **Deferred with the unlock named**, and it is a real remaining gap rather than a tidy one. See below. |

### Why the eighth deferral was wrong, which is the point of this entry

The reason given on all eight nights, verbatim across most of them, was: "the
figure is easy and knowing whether the keyboard is being played live or a
pattern is being bounced off the grid is not."

That reason is sound. It is also about a different code path from the one it
was used to defer.

There are two MIDI capture paths in the engine and they are not the same thing:

- The **MIDI recording tap**, `AudioEngine.cpp:1638`, which writes whatever is
  in `liveMidi`. `liveMidi` is filled at `AudioEngine.cpp:1496-1498` from
  exactly two places: `midiCollector.removeNextBlockOfMessages`, which is the
  hardware MIDI input, and `keyboardState.processNextMidiBuffer`, which is the
  on-screen piano and the typing keyboard. **Both are somebody playing, live,
  now.** A pattern playing off the arrangement never passes through either.
- The **instrument recorder**, `AudioEngine.cpp:811-830`, which taps a
  channel's own output inside the mixer. This one genuinely cannot tell a live
  performance from a pattern being bounced, which is what its own comment says
  and why it is held at an offset of zero.

So the ambiguity is real, and it belongs to the instrument recorder, which is
not being changed. The tap has no ambiguity in it at all. Eight nights of
deferral attached the second path's hard question to the first path's easy one
and then declined to answer either.

Worth recording in exactly those terms, because it is the same shape as the
standing release question answered on 11-17: a reason that is equally good on
every occasion stops being a reason and becomes a habit. The difference here is
that the reason was not merely stale, it was about something else, and eight
readings of it never checked which path it described.

### What made it urgent rather than merely overdue

The 11-12 entry, which aligned the audio capture, left this comment at
`AudioEngine.cpp:1621-1637` and it has been true since:

> The consequence to know about is Rec: Audio and MIDI, which captures a socket
> and a keyboard in one take. The audio half is now aligned and the MIDI half
> is not, so the two sit apart by the compensation plus the output latency,
> where before they sat apart by the output latency alone.

Aligning the audio made the MIDI gap worse, by the engine's own compensation.
That is a regression that the change which caused it wrote down and left. It
is also the owner's case: he records guitar through a UMC1820 and builds
patterns, so a take with a socket and a keyboard in it is an ordinary thing for
him to do.

### What the research settled, and the thing it caught

The `dsp-researcher` agent read Ardour at `3cbecec3` and JUCE at 9.0.3 rather
than any summary of them.

**The structure of the answer is confirmed.** Ardour applies the same sum to
MIDI as to audio, by a different mechanism because MIDI cannot be aligned by
not writing samples. `disk_writer.cc:596-604` says so in a comment, and
`disk_writer.cc:701-706` subtracts `_accumulated_capture_offset` from every
event time. That accumulator converges to exactly `_capture_offset +
_playback_offset`, which is the audio figure: it starts at zero, adds `nframes`
per whole cycle and `rec_offset` for the straddling one, totalling
`_first_recordable_sample - _capture_start_sample`, which `disk_writer.cc:186`
defines as that sum. There is no MIDI specific offset anywhere in Ardour.

`_playback_offset` is `_signal_latency + _output_latency` (`route.cc:4885`),
which is this studio's `engine + output`. `_capture_offset` is the input
port's own latency (`route.cc:4890`), and for a MIDI port that is **not** the
audio converter's figure: `MidiPort` has no latency handling of its own, and
the backends report a per device systemic MIDI input latency that defaults to
**zero** and is user set (`alsa_audiobackend.h:313-322`,
`audio_backend.h:509-518`).

Ardour also writes down the assumption, at `audioengine.cc:518-523`: "We assume
the player listens and plays along. Recorded region is moved back by
playback_latency." That is this scenario exactly, and it is worth noting that
Ardour states it as an assumption rather than a law.

**And the thing the research caught, which is the reason to have sent it:
`juce::MidiMessageCollector` carries exactly one block of lag by construction,
and the figure is therefore `engine + output + blockSize`, not `engine +
output`.** The reasoning this night started from, and the comment in the engine
that has stood since 11-12, both had it as `engine + output`. Verified against
the JUCE source directly rather than taken on the agent's word:

`juce_MidiMessageCollector.cpp:73` stamps an arriving message
`(timeStamp - 0.001 * lastCallbackTime) * sampleRate`, where `lastCallbackTime`
is the instant of the **previous** drain. `removeNextBlockOfMessages` then sets
`startSample = numSamples - numSourceSamples` and places each message at
`samplePosition + startSample`. Writing `t_prev` and `t_now` for the two drain
instants and `t_a` for the arrival:

```
samplePosition = (t_a - t_prev) * fs
numSourceSamples = (t_now - t_prev) * fs
position = numSamples - (t_now - t_a) * fs
```

So sample index `numSamples`, the **end** of the buffer, is the instant the
callback drained the collector, and sample 0 is one block earlier. A note
played during block N is delivered in block N+1. The engine stamps it with
`blockBeats[position]`, so it is written down one whole block later than the
audio convention assumes. The scaling branch anchors the same way.

This is not a JUCE defect and Ardour's ALSA backend has the identical one
period lag (`alsa_midi.cc:172-228` postpones an event past the window end, and
`alsa_audiobackend.cc:1883-1889` calls `sync_time` after the drain, so the
window base is still the previous cycle's start). Ardour does not subtract it;
it expects it to be in the user's per device MIDI input latency, which is what
its Calibrate button measures. This studio has no MIDI loopback measurement, so
subtracting the part that is derivable is strictly better than leaving all of
it, and the part that is not derivable is recorded below as the remaining gap.

**The trim is halved.** The user's trim is `measured - claimed` round trip from
the audio loopback (`LatencyProbe.h:725-734`), an unattributed residual that
could belong to either converter. Only the output half is in front of a MIDI
note. Ardour's published convention for exactly this residual is to split it
evenly: `engine_dialog.cc:3202-3213` for MIDI and `:3222-3236` for audio both
compute `one_way = (measured - signal_delay) / 2` and write it into both
directions. So the MIDI offset carries `trim / 2`. That is a convention and not
a derivation, and the header says so rather than implying otherwise.

**Dropping, not clamping, for an event that lands before the record point.**
`disk_writer.cc:701-706`: "Event out of range, skip". A note played before
recording began is not part of the take. Keeping a note off whose note on was
dropped is safe here: `MainComponent::collectRecordedMidi` ignores a note off
with no held note.

### What was rejected, or deferred with the unlock named

- **A user settable MIDI input latency.** This is the honest remaining gap and
  it is deferred rather than quietly dropped. The MIDI hardware path has a real
  delay that nothing reports: USB MIDI polling, DIN MIDI's 320 microseconds a
  byte, and whatever the operating system's MIDI stack adds. Ardour exposes it
  per device, defaults it to zero, and fills it from a **MIDI loopback
  measurement** with its own Calibrate button, because a number nobody can
  measure is a number nobody can set correctly. The unlock is therefore a MIDI
  loopback probe, the MIDI counterpart of `LatencyProbe.h`, and that is a night
  of its own. Adding the control without the measurement would be offering a
  dial whose correct value is unknowable, which is worse than a documented
  zero. `midiInputLatency` is a named field in `Figures` set to zero, so the
  slot exists and the measurement is the only thing missing.
- **Treating the typing keyboard differently from the hardware input.** They
  are genuinely on different timebases and the research is right that no single
  offset is exactly right for both. `MidiKeyboardState::processNextMidiBuffer`
  with `injectIndirectEvents` puts a lone pending note at sample 0 of the
  current block (`juce_MidiKeyboardState.cpp:157-167`: with one event,
  `firstEventToAdd == getLastEventTime()`, so `pos` rounds to 0), where the
  collector anchors to the end of the block. So the typed keyboard's correct
  offset is one block smaller. Rejected anyway, and the reason is that the
  difference is one block while the typed path's own uncertainty, the message
  thread's dispatch delay before the note is even queued, is unmeasured and of
  the same order or larger. Giving it a second, different offset would claim a
  precision that is not there. It shares the one offset, which leaves it right
  to within a block where it was previously late by the whole compensation plus
  the output latency, and the header says that plainly.
  The other route, routing the keyboard state through the collector so the two
  share a timebase, was rejected on risk: it changes how every typed note
  reaches the synth, double delivery is the obvious failure, and JUCE cannot be
  compiled here to find out.
- **Changing the instrument recorder.** Explicitly out of scope, and this is
  the path the eight deferrals were really about. It taps a channel's output
  inside the mixer, there is no socket and no round trip in front of it, and it
  cannot tell a live performance from a pattern being bounced. It stays at
  zero.
- **Cubase's per track ASIO Latency Compensation**, which moves recorded events
  **later** rather than earlier (Steinberg, Cubase Pro/Artist 9 preferences:
  "By activating this option, all recorded events are moved by the current
  latency"). Not a contradiction and worth recording so nobody reads it as one:
  Cubase's premise is a player monitoring a soft instrument **through** the
  latency path, who therefore anticipates and plays early. Ardour's premise, and
  this studio's, is a player listening to existing material. Both follow the
  same rule, that a note belongs at the musical position of whatever the player
  was hearing. The two cases want opposite signs because the players are doing
  different things.
- **Reaper's figures.** Could not be obtained. reaper.fm is blocked to this
  session and the PDF user guide truncated before the relevant sections. No
  quote, so no claim: the sections to chase if somebody can open it are 3.28
  "Preserve PDC Delayed Monitoring in Recorded Items", 3.31 and 13.37.
- **Logic's Recording Delay.** Apple documents it as compensating "delays that
  are caused by the audio driver" and never mentions MIDI, and publishes
  neither units nor sign. Recorded as not applicable rather than as support.

### Mutations

**85 distinct breakages, 83 killed**, every one compiled exactly as
`Tests/run.sh` has them, with address and undefined behaviour sanitizers, on a
throwaway copy of the tree.

The two survivors are argued no-ops rather than gaps. `loopTo > loopFrom`
loosened to `>=` while the circular branch still existed, which the strictly
stronger condition after it already excluded; and the clamp's `<` loosened to
`<=`, which differs only at exact equality, where both branches return equal
doubles, and the only bit pattern that separates them is minus zero against
zero, which nothing downstream can tell apart.

### What the audit found, and it is the important part of the night

The `auditor` agent, over the whole diff, having read `CLAUDE.md` first. It
confirmed the figure, re-derived the one block term and its sign from the JUCE
source rather than from the header's account of it, and then found that
**everything downstream of one correct event was wrong**.

**The loop wrapping shipped broken, and the fault was worse than the symptom.**
`placeMidiEvent` wrapped each event on its own, so a note on landing a hair
before the loop start wrapped to the top of the cycle while its note off, a
beat later, did not. The pair then reaches
`MainComponent::collectRecordedMidi` out of order and it can only clamp the
note to a sixty-fourth. Measured through the shipped code at 48 kHz with a 16
ms offset: a downbeat pushed by two and a half milliseconds came back as
`on 31.995 length 0.01562`, where before the branch it came back as
`16.027 length 0.500`. An ordinary slightly early note came back as a blip at
the far end of the pattern, and the on-screen keyboard hit it every time
rather than occasionally.

So the change made the thing it was fixing worse, in the exact way this
project keeps meeting: nothing errors, nothing crackles, a note is simply
somewhere else and a sixty-fourth long.

Three things about it are worth more than the fix.

**The premise was imported rather than read.** The circular model came from how
other studios record patterns, and this studio does not do that: for MIDI,
`finishRecording` builds one clip starting at the record point and long enough
for the whole take, so loop passes are not folded into a cycle and the timeline
is continuous. The header's own comment justified the wrap by "the loop start
and the loop end are the same musical instant", which is true of a pattern
looper and false of this clip model. CLAUDE.md's rule about reading the
reference rather than implementing from memory has a counterpart that is not
written down anywhere: **read your own codebase too**, because a model borrowed
from another studio can be wrong about this one.

**The header named the failure and then closed only the measure zero case of
it.** The comment above the half open guard says, in those words, that a
wrapped note on whose note off did not wrap "would come back out of order,
which MainComponent::collectRecordedMidi can only resolve by clamping the note
to a sixty fourth". That was written while fixing a rounding instance of it
that needs the corrected beat to land within two hundredths of a microsecond of
the loop start. The ordinary instance, a window the whole offset wide at the
top of every pass, was described in the same sentence and not noticed. A
comment that states the consequence of a fault is not the same as a check for
it, and this one read as though it were.

**The test blessed the fault rather than missing it.** Every check placed a
single event, and `aLoopingTransportWrapsRatherThanDropping` asserted that "a
note belonging d beats before the loop start comes back d beats before the loop
end", which is precisely the behaviour that corrupts the pair. Fifty-one
mutations had been run against that file and all the real ones were killed, so
the strength of the mutation score said nothing at all about the property that
mattered. **A mutation score measures the test against the code, not the code
against the music.** The new check, `aNoteSurvivesAsANote`, takes a note on and
its note off through the placement together and models `collectRecordedMidi`'s
pairing directly, and it kills the restored wrap on the second note it tries.

**The drop became a clamp**, and that came out of the same review. Dropping an
event corrected to before the record point is Ardour's rule
(`disk_writer.cc:701-706`) and was cited as such, but it is wrong here for a
reason about this studio: a player pushing the downbeat is most players most of
the time, the correction is of the same order as the push, and
`finishRecording` rebases by the record start and keeps only `n.start >= 0.0`,
so the note is dropped a second time with no recovery. Under the old rule the
first note of a take vanished more often than not. The audio path in this same
header already argues the opposite for itself, that the pre-roll is kept in the
file precisely so a wrongly set trim cannot take the attack off a take with no
way back, and the MIDI clip has no pre-roll to keep it in. So the earliest
point the take can represent is where it goes.

**Three other paths write into the same take and had been left unmoved and
unmentioned**, which is the half of the audit that would otherwise have shipped
quietly:

- `Rec: Instrument sound and its notes` would have flammed. Its two halves are
  the channel's own audio and the notes that drove it, and the audio half
  cannot be offset because the instrument recorder cannot tell a live
  performance from a pattern being bounced. Offsetting only the notes makes
  the two halves of one performance disagree by the whole figure, and the
  project plays it twice, a flam that moves whenever somebody loads a plugin
  elsewhere. The tap now holds its offset at zero for exactly that mode. Both
  late together is the lesser fault and is what every version so far has done.
- The comment in `startAudioRecording` that said the instrument recorder's
  ambiguity was "the same open problem as the MIDI tap below" became false the
  moment the tap was fixed, and had been left pointing at it. Corrected, and
  recorded here because this is the fault CLAUDE.md lists more than any other.
- Recorded knob moves were still stamped on the raw transport by
  `pushRecordedParam`, so a knob moved and a note played in the same instant
  would have landed a whole offset apart **inside the same clip**. They take
  the same offset now, published once a block in beats because that function
  runs on whichever thread a plugin reports on and has no tempo to convert a
  sample count with.
- Plugin generated MIDI through `capturePluginMidi` keeps the transport
  position it was generated at, deliberately: a plugin generates against the
  transport, so a free running arpeggiator is already on the grid and moving it
  earlier would drag it off. That is the instrument recorder's reasoning again.
  One clip can therefore hold both conventions, a chord played in live sitting
  earlier than the notes the plugin made from it, and that is now said in the
  code rather than left to be discovered.

The nits were taken too: the header claimed the two offsets differ "exactly" by
a relation that is false whenever either floor binds, which the test already
knew and pinned, and `getMidiRecordOffsetSamples` was removed rather than left
as an unused accessor that would have reported a live figure while the take ran
under a latched one.

### What is left undone, and named

- **The MIDI figure is not shown anywhere.** The audio one is displayed in the
  audio settings for the stated reason that somebody should not have to guess
  whether anything is being applied. This one wants the same, and the panel is
  fed from `MainComponent`, which #77 holds.
- **A MIDI loopback measurement**, which is the unlock for
  `Figures::midiInputLatency` and the only honest way to stop halving the audio
  trim by convention. Ardour built exactly this and so should this.
---

## 2026-11-18: the fader, the pan and the sends stop stepping

### What was looked at

The open pull requests decided the area before anything else did. Nine
hardening branches hold `Project.h`, `MainComponent.cpp`, both editors,
`Meter.h`, `SongLength.h`, `LoudnessMeter.h`, `TruePeak.h`, `Punch.h`,
`NoteSelection.h`, `LatencyGraph.h`, `Envelope.h`, `Spectrogram.h` and two
files in `Source/Fx`, and `Source/Synth` and `Source/Fx` are being built by
hand. `Project.h` and `LatencyGraph.h` between them rule out almost every
arrangement and routing idea: new project state needs the first and any change
to the signal topology needs the second.

What that leaves is the inside of a mixer strip, and the mixer's state does not
live in `Project.h` at all: it is `AudioEngine::InsertControls`, which no open
branch touches, alongside `AudioEngine.cpp`, `ProjectIO.cpp` and
`MixerComponent.h`.

| Candidate | Verdict |
|---|---|
| **The fader, the pan and the send levels interpolated across the block** | **Chosen.** `processInsert` reads `volume` and `pan` once per block and applies each as a constant gain over the whole block; `routeSends` does the same with `copy.applyGain (level)`. So every fader move, every pan move, every send move and every block of a volume or pan **automation** curve steps the gain between blocks. Solo and input monitoring are already ramped, and the comment above the solo ramp makes the whole argument for why: "a gain that steps between two blocks puts a discontinuity on each of them at whatever the signal happened to be". That argument was never applied to the fader sitting two lines below it. |
| Polarity invert and a trim on each strip | Deferred, and worth its own night. Every console has a polarity switch in its preamp and this studio has none, which matters to anybody recording one source with two microphones, or a microphone and a direct box, where a polarity error is the usual reason a blend sounds thin. It is also the smaller half of the job: the thing that actually fixes comb filtering is a per strip delay to time align the two, and a delay changes the compensation graph, which is `LatencyGraph.h`, which #72 holds. Both halves on the same night, when that file is free. |
| A subgroup: an insert's output routed to another insert rather than to the master | Deferred by the same lock, and the lock is the right one. A drum bus or a guitar bus is standard everywhere and is a real gap in a sixteen insert mixer. It is a change to the signal topology, so the compensation arithmetic has to know about it, and that arithmetic is deliberately in `LatencyGraph.h` so that it can be tested. Building it against the engine instead would be exactly the "decisions moved back into the engine stop being testable" failure `CLAUDE.md` warns about. |
| Pre fader sends, and Ardour's mute point | Deferred rather than rejected. Well specified in `libs/ardour/delivery.cc` and a real mixing control, but it is worth less to somebody recording and mixing their own guitar than the thing that makes every existing fader move quiet. |
| Stem export, clip gain, autosave, count-in | **Not gaps at all, and the backlog was wrong about three of them.** `AudioEngine::renderOffline` already takes `stemInserts` and `ExportJob` already writes stems; autosave and crash recovery are in `MainComponent` and `Preferences`; the count-in is in the engine. The 11-12 entry deferred stem export on the grounds that the names live in `Project.h`. Recorded here so a later night checks the code before trusting a deferral: a deferral ages into a false claim about what is missing. |

### Why this one is worth a night

It is the second of the three kinds the brief asks for: present, and notably
weaker than the industry norm. The studio already has volume and pan
automation, through `AutoTargetKind::insertVolume` and `insertPan`, and an
automated fade is the single worst case for a per block gain, because it is a
gain moving continuously for as long as the fade lasts. An automated fade is
therefore not merely slightly rough here, it is the feature whose whole purpose
is defeated by the way the gain is applied.

The artifact is derivable, and the derivation is what says how much it matters.
A per block constant gain is the intended gain multiplied by a zero order hold
sampled at the block rate. For a control moving at a constant rate the error is
a sawtooth of period `N/fs` and peak to peak amplitude `dg`, the gain change
per block, whose `k`th harmonic has amplitude `dg/(pi k)`. Against a signal at
`f0` that puts sidebands at `f0 +- k fb` at `20 log10 (dg / (2 pi k))`
relative to the signal. Fading a channel from unity to silence over 100 ms at
48 kHz on a 512 sample buffer gives `dg = 0.107` and a first sideband at
**-35.4 dB**, at 93.75 Hz either side of every component of the signal. The
same fade over two seconds gives -61.4 dB. The sidebands are inharmonic and
they move when the buffer size changes, which is what the word zipper is
describing.

That derivation is sampling theory rather than an audio specification, and the
research found **no published audibility threshold for it anywhere**, so the
floor the test holds the ramped version to is this project's own number and the
header says so.

### What the research settled, and what it changed

The `dsp-researcher` agent read Ardour at `c453ffb4` and JUCE at 9.0.3 rather
than any summary of them. The full report is long; what decided the design:

**Ardour does not interpolate across the buffer, and the smoothing time is not
the block length.** `libs/ardour/amp.cc:195-213` runs a one pole low pass on
the *linear* gain, `a = 156.825f / sample_rate`, which is the small `w`
approximation to a 25 Hz corner: a time constant of 6.3765 ms, the same at
every sample rate, 29.3 ms to 99 per cent. `_current_gain` is a member, so a
move takes as many blocks as it takes. The same filter is applied to the per
sample automation curve at `amp.cc:106-116`, and the same `Amp` sits inside
every send's `Delivery`, so a send level is smoothed by exactly the same
figure.

**Ramping across the whole block, which is the obvious cheap fix, is the one
thing not to do.** It needs no state and always arrives by the end of the
block, and it makes the smoothing time a function of the buffer size: 1.33 ms
at 64 samples and 42.7 ms at 2048, at 48 kHz. `renderOffline` is a second code
path over the same graph, so a project would bounce differently from how it
played and differently again at another buffer size. That is the class of bug
`CLAUDE.md` calls among the worst a studio can have. Neither reference does it.

**Linear in gain, not in decibels.** JUCE's own documentation, at
`juce_SmoothedValue.h:228-237`: "Note that when you are using multiplicative
smoothing you cannot ever reach a target value of zero!", and it is asserted
rather than only documented. JUCE's `dsp::Gain` and `dsp::Panner` both use the
`Linear` type despite offering `Multiplicative`, and the Web Audio API throws
on an exponential ramp to zero. A fader has to reach silence and a mute has to
reach silence, so the decibel domain is the wrong one.

**A slew limiter beats a one pole, and this studio already has one.** Ardour's
one pole never arrives, so it carries an epsilon snap at `GAIN_COEFF_DELTA`,
1e-5 of linear gain, in four separate places to make it terminate
(`amp.cc:136, 219, 285`, `delivery.cc:354`). JUCE's `SmoothedValue` is a finite
linear ramp whose last step is an assignment rather than an increment, so it
arrives exactly with no accumulated drift. The solo and monitor ramps here are
already the better shape of the two: a linear slew clamped against the target,
which arrives exactly, holds its state across blocks, and is expressed as a
time rather than a sample count. The new ramps are the same arithmetic, which
is now in a header both can be tested through.

**The pan is the one place the two references disagree, and both are
defensible.** A pan position means two gains, and smoothing the two gains is
not the same as smoothing the position: the straight line from (1, 0) to
(0, 1) passes through (0.5, 0.5), whose power is exactly -3.01 dB, so a hard
left to hard right move dips in the middle. Ardour smooths the gains and bounds
the damage by making the span short, at most 64 samples, which is 1.45 ms at
44.1 kHz and 1.33 ms at 48 (`panner_1in2out.cc:161-180`); its *automated* pan
path instead interpolates the position and evaluates the law per sample
(`panner_1in2out.cc:257-300`). JUCE smooths the gains over 50 ms
(`juce_Panner.cpp:78-79`), which carries that 3 dB dip for fifty times as long
and is the worse of the two. This follows Ardour: the gains, over a short span,
expressed as a time rather than a sample count so it does not change with the
sample rate the way 64 samples does.

**Ardour's pan ramp itself is not worth copying verbatim, and the researcher
proved it rather than suspecting it.** `left_interp` is advanced by a delta
derived from the error in `left`, which lags it through a `0.9` pole, so the
arrival is a damped oscillation across block boundaries rather than a monotone
one: simulated for a centre to hard right move at 1024 samples a block, block 1
crosses zero and spends 1.3 ms at a **negative** left gain, 8.5 per cent of
full scale, before converging over five or six blocks. The test here asserts
monotone arrival, which an exact copy of Ardour's code would fail.

**Seed every ramp at the start of a bounce.** Ardour says this twice.
`disk_reader.cc:348-354` turns the declick off and sets the smoother's state
directly to the target when `_session.exporting () && !_session.realtime_export ()`,
and `amp.cc:409-428` reseeds `_current_gain` from the first sample of the
automation curve whenever the transport is discontinuous, which includes the
first block of a bounce. `latchSoloRamps` already does exactly this here, for
the solo ramp and for a device opening, and its comment already carries the
argument. The new ramps join it, and the function is renamed for what it now
does.

### What was rejected on the research

- **A one pole, Ardour's own mechanism.** Rejected for the slew limiter it
  already has, on two grounds. It never arrives, so it needs an epsilon snap
  bolted on in every place it is read, and a steady fader then sits 1e-5 away
  from its own gain rather than exactly on it, which costs the bit
  transparency that makes a mix reproducible. And the studio would then have
  two smoothing laws, since the solo and monitor ramps are slew limiters, so
  solo and the fader would move at different shapes through the same multiply.
- **Interpolating the pan position and evaluating the law per sample**, which
  is what Ardour's automated pan path does and is exactly constant power at
  every instant. Rejected on cost: `PanLaw::gains` is three sines, two
  divisions and three square roots under the -4.5 dB law, which is affordable
  once a block and not once a sample. The bounded alternative is measured
  instead: the test asserts the energy deficit through a full width sweep, so
  the span is defensible by measurement rather than by assertion.

  This entry originally gave a second reason, that it would mean a per sample
  loop in the mixer where there was one `applyGainRamp` per channel, and so
  would invite `CLAUDE.md`'s warning about advancing a smoother through one
  channel and continuing it into the next. An audit pointed out that the same
  night's change introduces exactly that loop and answers exactly that warning
  with `GainRamp::Strip`, so the structural half of the reason was
  self-contradicted by the commit that wrote it. Left on the record rather than
  quietly deleted: the cost ground stands on its own and did not need
  propping up.
- **A dead band, Ardour's 1e-5 absolute in linear gain** (`amp.cc:136`).
  Not needed by a slew limiter: a change smaller than one block's worth of
  travel completes inside that block and is applied as a ramp that ends exactly
  on the target, so there is nothing for a dead band to protect against. Worth
  recording because it looks like a missing safety net and is not.
- **Any figure from Reaper, Logic, Cubase or Pro Tools.** None of the four
  publishes a smoothing time. Pro Tools does publish "Smoothing" and
  "Thinning", and they are a false friend: both are about how many breakpoints
  a write pass records, not about gain interpolation. The cross studio numbers
  that exist, Pro Tools under 0.5 ms through to Studio One at about 320 ms, are
  one person's rendered measurement (Admiral Bumblebee, "DAW v DAW: Automation
  part 2") and are recorded as corroboration rather than as specification. The
  5 ms this studio already uses sits between Logic's measured 5 and Ardour's
  computed 6.4.

### Mutations

**61 deliberate breakages, 57 killed**, all compiled exactly as `Tests/run.sh`
has them, with address and undefined behaviour sanitizers, on a throwaway copy
of the tree.

52 against `GainRamp.h`, by the `test-author` agent: 37 killed at first and 15
surviving, of which 11 were real gaps that are now closed. The ones worth
remembering:

- **Both spans could be moved without anything noticing.** Every check took its
  expectation from the constant it was checking, because the span *is* the
  statement of how long a move should take, so 4.5 ms and 20 ms in place of 5
  passed the whole file while changing the sound of every fader, mute, solo,
  pan and send in the studio. Both figures are pinned to literals now. This is
  the same weakness the 11-17 entry records under a different name: a test
  written against the constant it is testing asserts only that the code is
  self-consistent.
- **`settled` had only half its claim checked.** Arrival landed exactly, but
  nothing asked whether a ramp that is *nearly* there reports itself settled,
  which is the half with the consequence, because the mixer stops advancing a
  settled ramp: a gain that believes it has arrived is frozen wherever it got
  to. `return (float) value == (float) target;` survived the entire file. Asked
  with `std::nextafter (1.0, 2.0)` now, which kills every epsilon down to one
  unit in the last place.
- **The `std::abs` in the derivation**, without which a fade *out*, which is the
  everyday direction, reports the artifact as absent.
- **The tolerance against the derivation** was 1.0 dB where the agreement is
  0.0038, so pi written as 3 passed. 0.05 dB now.

The four survivors are argued no-ops: `<` for `<=` in the clamp, equivalent by
case analysis; an epsilon below one unit in the last place, which cannot
disagree with exact equality for any target a float gain can tell from zero;
and two guard floors that only alter nonsense inputs.

9 further breakages against `GainRamp::Strip`, after the refactor below, all
killed.

### What mutation testing found in the engine, and what was done about it

Nothing in the repository compiles `AudioEngine.cpp`, so seven engine mutations
were worked through by reading rather than by running. Five are reported here
as genuinely uncatchable, which is the honest answer: `latchGainRamps` not
being called from the render; the fader target taken without
`FaderLaw::positionToGain`; `routeSends` testing the level alone without the
ramp; `sendFlush` never decremented or set from a constant; and `align.reset()`
dropped on a destination change. `SoloGraphTest` is the closest thing to a
mixer model in the tree and it is a steady state forward pass with one constant
gain per insert, so it sees none of them.

Two were worth answering by moving the arithmetic instead of by writing a test
that cannot reach it:

- the ramps advanced **once per channel** rather than once per sample pair,
  which halves every span and hands the left channel the first half of every
  move while the right gets the second: a pan on every gain change, and exactly
  the shape `CLAUDE.md` warns about
- the **two pan gains advanced at different rates**, which swings a pan move
  through an image the law never specifies and makes the 3.01 dB dip last the
  longer of the two spans rather than the shorter, which is the whole
  justification for the pan span being short

`GainRamp::Strip` now holds the four gains and hands back both channels from
one call, with one step argument for the pair of pan ramps, so neither is
spellable in the engine any more, and the pan sweep measurement drives the same
object the mixer does. The three laws moved with them into one `insertTargets`
that the mixer and the latch both read, because those two disagreeing is
uncatchable in the same way.

This is the general lesson of the night and is worth more than the feature: the
answer to "nothing can test this because it needs JUCE" is usually to move the
decision out of the engine, not to accept that it is untested. `CLAUDE.md`
already says so about `updateLatency`.

### What the audit found

The `auditor` agent, over the whole diff, having read `CLAUDE.md` first. It
confirmed the arithmetic and killed seven of its own eight mutations of the
header, and then found five things, one of which would have shipped a silent
fault into the export.

**The latch was in the wrong place, and the comment above it said why it was
right.** `renderOffline` latched every ramp before its loop, and
`applyAutomation`, inside that loop, writes a volume or pan curve's value
straight into the two atomics the mixer reads its targets from. So the latch
captured whatever the live transport or somebody's hand had last left in them
and the render's own first block then overwrote them, and the mixer slewed from
one to the other. Two consequences, both silent: a bounce of a range where a
curve sits at unity, taken after playing to a fade out, opens with the first
few milliseconds fading in from the fade's last value, so a downbeat at sample
zero loses its attack; and **rendering the same range twice gives two different
files**, because the first render leaves the atomics where its own last block
put them. The comment two lines above said "Nothing a ramp follows can change
during a render, because this function holds the graph lock for all of it",
which is false of two of the four, and is almost certainly why the latch was
there. Fixed by latching on the first block, after that block's automation, and
the same fix applied to a locate during live playback, where the same ordering
holds. Worth noting that the authority the change cites already said to do it
this way: Ardour reseeds from the first sample of the curve, not from the
control it left behind.

**A number in the argument was present, plausible and wrong.** The header and
the test both said a one pole "would take about 30 dB off this reading rather
than 11.7", which was an estimate nothing in the tree computed. The audit
measured 42.59 dB, four times out in amplitude, in the direction that flattered
the law that was kept. The figures now come from `Tests/GainRampProbe.cpp`,
which runs the same fader drag through both laws and prints what each costs a
mute as well. **The decision did not change and is now costed rather than
asserted**: a one pole removes 42.59 dB of the artifact against the slew
limiter's 11.71, and reaches -40 dB of a mute in 29.3 ms and exact silence in
73.3 ms against 5.02 ms, where five milliseconds is the figure this studio
chose for a mute and a solo on purpose. **That is the next thing to do in this
area**, and the probe means it can be taken with the measurement in hand.

**A new memset on the audio thread, every block, for sends that are switched
off.** The branch for an invalid destination emptied the send's alignment line
on every block rather than on the transition, and the line is sized by the
whole compensation depth: with a lookahead plugin reporting 4096 samples and a
64 sample buffer, over a megabyte a block walked through the cache, in a 1.3 ms
budget, paid by somebody who does not use sends at all. Not an allocation and
not a lock, so not a breach of the letter of the rule, and still wrong. The
transition already resets it, so the line is simply not touched there now.

**Two claims in the test that its own output did not support.** A comment gave
the pan sweep figures as 3.4 and 4.8 dB ms where the test prints 2.80 and 3.95,
stale since the measurement moved onto `Strip`. And the drag check's "floor"
was vacuous: the error it measures is the gain minus the ideal, and for that
case the gain *is* the ideal, so the array is identically zero and the check
could not fail whatever the transform did, while its comment claimed it said
how much of the reading was the measurement rather than the artifact. It is
labelled as a harness check now, and the real floor remains the one in the
artifact measurement, -122.65 dB against -55.40.

**One claim stronger than its check.** The header calls the multiply order in
`Strip` load bearing, and the audit broke the grouping and survived, because
every case there held a pan gain at unity or grouped the same way. Covered now,
over two thousand generated value sets. The fault it prevents is a one unit in
the last place difference between the channels, which is inaudible: a comment
that says a thing is load bearing should be covered or should not say so.

### Left for a later night

- **The one pole, costed above at 42.59 dB against 11.71.** The next thing to
  do here. It needs an epsilon snap, and it needs a decision about whether a
  mute and a solo keep the five millisecond slew while the fader, the pan and
  the sends get the pole, which is two laws meeting in one multiply.
- **A per sample automation curve.** The ramp removes the discontinuity and not
  the staircase, because a control that only changes once a block arrives as
  one: a slew that crosses the whole fader in five milliseconds crosses one
  block's worth of a curve in a few samples and then waits. The sidebands the
  derivation describes are unchanged by this change, and the test pins that as
  a limit rather than describing it. Ardour reads its curve into a per sample
  buffer and filters that (`amp.cc:106-116`). That is the complete fix and it
  belongs with the one pole.
- **The five engine mutations nothing can catch**, listed above. The structural
  answer worked twice tonight and would work again for at least two of them.

---

## 2026-11-17: finishing the loopback measurement rather than starting something new

### What was looked at

Nothing new, on purpose. The first thing a night here does is look for work
that was cut off, and this time there was some: the loopback round trip
measurement was written on 11-12, audited, mutation tested, pushed, marked
ready, and built green on all three platforms, and then never merged. It sat
for five days while `main` moved three commits past it. A feature that is
finished and unmerged is worth nothing to the person who records through this
studio, and it is the exact failure the "save as you go" rule exists to catch,
one step later than the rule looks.

So tonight is that one: bring it up to date, audit it again with eyes that did
not write it, fix what that finds, merge it.

### What the second audit found

The `auditor` agent, over the whole diff rather than the fixes alone, having
first been told what the first audit had already found so it would not spend
itself repeating that. It confirmed the four earlier fixes were really made,
confirmed the integration with today's `main` is clean, and confirmed both of
the findings that were deliberately left alone, re-deriving their numbers
rather than taking them: an unnecessary inversion lands the first bit's
residual on exactly 0.5 and so can never be accepted (13 readings in 2256 come
back flagged while settling, none accepted), and the denormal state takes 56
seconds to decay into the denormal range and 2.9 seconds to cross it, at
around 3 operations a sample, which is not a dropout risk.

Then it found four things nobody had.

**A reading the panel had dropped stayed on screen offering itself.**
`forgetMeasurement` cleared the reading and greyed the Apply button and left
the report. So the panel still read "the driver claims 5.33 ms, so it is
understating by 16.00 ms. Press Use this measurement to apply it." about a
device that was no longer open. The trim slider is immediately below it and
takes a typed value. Greying the button stops the button, and the number was
the thing that had to be withdrawn: the previous audit's whole finding, left
open through the one path that does not go through the button at all.

**"Nothing is coming back" was being said to an input at nearly full scale.**
A floating or unbalanced input sits at a DC offset, and DC demodulates to
exactly nothing at every one of the thirteen tones, so the probe hears silence
while the converter is almost clipping. The advice attached to that status was
"turn the input's gain up far enough to hear a quiet tone", which sends
somebody to the one knob that cannot help. The peak that tells the two cases
apart was already measured, packed into the published word and carried across
the thread boundary, and then nothing read it. It is a decision, so it is now
`LatencyProbe::hearingSomething` in the tested header rather than a condition
in the window.

The threshold is -40 dBFS and the header says plainly that it is this
project's own choice, because no reference publishes one: no other tool tells
these two cases apart at all. Fons's prints a level and leaves it to a person;
Ardour says it heard nothing. What is pinned in the test is the property
rather than the number: a converter idling at -80 dBFS must not read as a
signal and an input at -20 dBFS must.

**The channel pickers kept the id rather than the channel**, under a comment
saying they did the opposite so that "opening and closing the window does not
quietly re-point the cable". The ids are positions in the device's compacted
list of active channels, so they mean a different socket as soon as the active
set changes: untick Output 1 with a cable in Output 3 and the picker silently
moves to Output 4. Keyed by name now. The same fault `LatencyCalibration`'s
own comment already warns about, one level up from where it was guarded.

**The panel polled slower than the probe publishes.** Four readings a second
against eight written, so half were thrown away, and the one that matters most
is the transient: an input that goes over the ceiling for a moment could have
its "too hot" word overwritten by an ok one before the panel ever read it, so
the single message with an action attached to it would simply not appear. Ten
a second now, which is Ardour's rate for the same panel.

Plus three smaller ones, all fixed: `measurementText` took a second, newer
reading than the one the Apply button would write, so the panel could print a
figure it was not going to apply; `applyMeasurement` had a path that returned
without saying anything, which is the one failure a person cannot report
usefully; and two comments overclaimed, one of them written by the first
audit's own fix commit.

### Mutations

Nine against the new code, all killed, run the way `Tests/run.sh` runs: the
status gate removed from `hearingSomething`, `>` for `>=` and for `<`, the
threshold moved to 0.5, to 0.00001 and to zero, the packing's round to nearest
turned into a truncation, the rate term deleted from `stillApplicable`, and
the status test widened from `noSignal` to "not ok".

One of those survived at first and is worth writing down, because it is the
shape of weak test this project keeps meeting. The threshold check was written
in terms of `quietInput` on both sides, so moving the constant moved the
expectation with it and the check passed at any value, including zero. A test
written against the constant it is testing asserts only that the code is
self-consistent. The absolute pair above is what closed it.

Two more deliberate breakages are recorded as near no-ops rather than fixed:
the revert in the inversion retry (the readings it affects are refused anyway,
and the flag is only read after the status is found to be ok), and
`stillApplicable`'s rate term in the panel's own use (a reading is only kept
under figures with a real rate). The second is pinned by a test now anyway,
because a function whose whole job is to be the testable half of a decision
should not carry a term nothing exercises.

### Also

Another session pushed a second audit pass onto this branch while this run was
working, which arrived as a rebase: the device identity check moved inside
`measurementStillApplies`, the signature grew the driver type, and three more
stale comments were corrected. Both sets of fixes are in. Worth noting as a
fact about how these nights overlap: the branch was picked up precisely
because it looked abandoned, and it was not quite.

### Left for a later night

- The duplicated `RecordAlign::Figures`, still. The panel builds one and the
  engine builds another, and they still differ in the sample rate fallback. It
  belongs in `PreferencesActions`, which is built in `MainComponent.cpp`, which
  an open hardening branch still holds.
- The measurement is of the round trip only, and the MIDI round trip has its
  own algorithm in Ardour, `MIDIDM`, which is the one of the two that
  publishes a numeric quality figure. Still the reference if a MIDI alignment
  night ever happens.

---

## 2026-11-13: a groove taken from one performance and applied to another

The roadmap has carried "groove taken from one performance and applied to
another, which is the useful half of what a groove pool is for" for a while, and
`CLAUDE.md` names the same thing: "the useful part is that a feel can be
extracted from one performance and applied to another". The parametric half
exists and is tested: `Groove.h` carries the MPC swing number, a base
resolution, a timing amount, a velocity amount and a randomise amount. What it
cannot do is the thing a groove pool is for. A pattern programmed on the grid
can be swung by a percentage; it cannot be made to sit the way a part somebody
actually played sits.

Chosen over the alternatives mostly because of where the open pull requests
were. Seven hardening branches were open against `Source/Project.h`,
`MainComponent.cpp`, both editors, `Meter.h`, `RecordAlign.h`, `Punch.h`,
`LatencyGraph.h`, `Envelope.h`, `Spectrogram.h` and two files in `Source/Fx`,
and `Source/Synth` and `Source/Fx` are being built by hand. `Groove.h` is
untouched by any of them, `Project.h` holds the groove by value so new fields
inside `Groove` reach the undo history, `clearAll` and the equality check
without `Project.h` changing a line, and `ProjectIO.cpp` and
`ChannelRackComponent.h` are both clear. So the one roadmap item that could be
built properly tonight is also the one the roadmap ranks highest among the
things that are not screenshots or undo history.

### What the research found, and the one place the studios disagree

Full report from the `dsp-researcher` agent, from the manufacturers' own
manuals rather than from memory. The sources are listed at the end of this
entry. The useful findings:

**The central disagreement is whether applying a groove is a quantisation
toward the groove's own positions, or the groove's deviation added to the
note's existing position.** Pro Tools, Cubase, Logic and Cakewalk are
target based: the template is a grid, the note moves to it, and the percentage
is how far along that journey it travels. Ableton is deviation based. The
wording that settles Ableton, from the Live 12 manual section 14.1.1, is not
the sentence about moving notes "proportionally towards the positions of the
groove notes", which reads as target based; it is the one after it: "Notes in
the groove that fall exactly on the grid aren't moved at all, so the
corresponding notes in your clips will also not be moved." Under a target
model a clip note sitting off the grid, with a groove note sitting on the grid,
would be pulled to the grid. Live says it is not moved. That is only true if
what the groove contributes is the groove note's own deviation from its nearest
base grid point, which in that case is zero.

The practical difference is the whole point of the feature. Target based
tightens a loose part onto the donor's feel and destroys the recipient's own
timing: that is a quantiser with a crooked grid. Deviation based keeps the
recipient's timing and adds the donor's push and drag on top. They differ most
on exactly the material a groove feature is for.

**The two models are not exclusive.** A straight quantise to the base grid
followed by the full deviation lands the note exactly on the groove's position,
which is the target model exactly. Live exposes that first step as a separate
Quantize amount and says outright that it is "applied before the groove is
applied". So choosing deviation does not give up the other behaviour, it just
requires the quantise to be asked for separately.

**What a template is, as data.** Every published format that states what it
stores, stores offsets rather than positions: the DNA templates store "offsets
from the quantize points", and Live derives them from the live Base setting.
DNA pins its own numbers: two bars, 4/4, sixteenths, 192 ticks per quarter,
timing offsets plus a velocity map, no note lengths. Pro Tools' templates carry
timing, duration and velocity; Live's carry timing and volume; whether Logic's
carry velocity is not settled by Apple's own documentation, which describes the
template as timing deviations and then describes Q-Velocity as reading a
"template MIDI region", which may be a different mechanism.

**Logic's collision rule is a specification and we need it.** When several
notes fall at the same musical position, "only the first will be evaluated for
the groove template". Without that rule a chord with a spread voicing makes the
slot's timing depend on which voice the loop reached first, which is a template
that is not a function of its input.

**Cakewalk's documentation is the most explicit arithmetic anybody published**
and answers two questions nobody else does. Its window geometry: "The window
extends half the resolution distance before and after the quantization point",
so a window is a percentage of half the resolution and 100 per cent exactly
tiles the line. And its four "If Outside Window" options are the documented
answer to what happens to a note that is not near a template point: leave it,
quantise it to the plain grid, move it to the nearest template point, or scale
time between the two bracketing points.

**Wrapping and the anchor are documented by two manufacturers who disagree.**
Pro Tools anchors to song start: "a two-bar groove template repeats starting at
every odd-numbered bar". Cubase exposes the anchor as a control, Orig.
Position. Ableton and Logic document neither.

**The MPC agrees with us and gives a free test.** MPC swing is the special case
of a template whose odd slots carry a deviation of `(swing - 0.5) * 2` in
fractions of a slot. Note the factor of two: swing is a position within a pair
of slots, so a swing of 0.62 is 0.12 of the pair and 0.24 of one slot. Getting
that factor wrong gives something that looks like swing, sounds like swing and
is half the swing it claims, which is the failure the swing paragraph in
`CLAUDE.md` exists to prevent. Logic's Q-Swing uses the same convention.

### What was chosen, and what it departs from

- **Deviation, following Ableton**, for the reason above: a groove that
  destroys the recipient's own timing is a quantiser, not a groove. The comment
  says which studios disagree and that a straight quantise followed by a full
  deviation is their behaviour exactly.
- **The deviation is stored, in fractions of a slot, with the slot spacing
  stored beside it.** Live stores note positions and re-measures them against
  whatever Base is set now, which is a genuinely nice property and is not
  copied: this studio's base follows the channel rack's step resolution, so
  re-measuring would mean the feel of a pattern changing silently when somebody
  changes the rack from sixteenths to thirty-seconds. Re-extracting is one
  click. Fractions of a slot rather than ticks because every tick figure in the
  field is an arbitrary integer grid belonging to one host, 192 for DNA, 480
  for Cubase, 960 for Feel Injector, 3840 a bar for Logic, and this project is
  beat-based doubles throughout.
- **Velocity is stored absolute and applied as a deviation from the template's
  own mean**, which is Live's model, so a template whose accents are flat
  contributes nothing in the same way that a groove note on the grid moves
  nothing. The mean is a cached member recomputed by the only two functions
  that can change the slots, in the spirit of `WarpMap.h`'s normalisation
  discipline, and the test asserts the invariant rather than trusting it.
- **Live's negative velocity half is deliberately not implemented.** Live's
  slider runs to -100, which reverses the accents. Nothing in this interface
  would reach it, and a declared capability nothing reaches is the fault this
  project keeps meeting.
- **The anchor is the clip's own origin**, where `Groove::place` already counts
  its swing pairs from, rather than Pro Tools' song start. A song-start anchor
  means dragging a clip one bar changes its feel, which in a studio with a
  draggable playlist is a bug report waiting to happen.
- **An empty slot contributes no deviation**, which is Cakewalk's "Do Not
  Change". Its "Scale Time", interpolating between the bracketing filled slots,
  is the musically interesting option for a sparse donor and is not shipped:
  giving a slot the donor never played a deviation is inventing data.
- **The existing on-grid rule is kept for both halves rather than replaced by a
  window parameter.** `Groove::place` already leaves anything more than 0.02 of
  a step off the grid exactly where the performance put it. Keeping it means
  the donor performance is not itself re-grooved, and a programmed pattern,
  which is what the feature is for, is on the grid and gets the whole of it. It
  also means this studio does not grow a second thing that straightens notes:
  `Quantise.h` is the one that does that, and Live's Quantize amount is the
  same step folded into the groove.
- **No note lengths.** The least agreed dimension of the four: Live does not
  carry them, DNA explicitly did not, Logic carries them only through a
  separate mechanism.

### What was rejected, or left for later

- **Extracting a groove from audio.** Live, Cubase and Pro Tools all do it, and
  Cubase documents no other source. It needs transient detection over a take,
  which is a feature in its own right rather than part of this one, and the
  tempo detection and warp machinery it would share is not currently shaped for
  it.
- **A groove pool**: named, saved, browsable grooves independent of the
  project, Live's actual feature. The project file stores one groove, which is
  where the parametric one already lives, and a pool is a browser, a file
  format and a library before it is any arithmetic.
- **A per-clip groove assignment.** Live assigns a groove per clip; this studio
  has one groove for the song, which is where the swing already is. Changing
  that is `Project.h` work, and `Project.h` is in two open pull requests.
- **Live's Quantize amount**, for the reason above: `Quantise.h` exists.
- **Live's Global Amount**, which scales timing, random and velocity but not
  quantize, and goes to 130 per cent. One more multiplier over three knobs
  that already have their own; worth revisiting only if a pool arrives, which
  is what it is for.
- **Cubase's Max. Move and its Non-Q safe zone**, and Cakewalk's window as a
  parameter. The fixed on-grid rule above does the same job for the one case
  this feature has.
- **Note lengths, and Pro Tools' Duration percentage.** Rejected for now rather
  than deferred without a reason: Avid's own published help does not define
  what its Timing, Duration and Velocity percentages are percentages of, the
  full Reference Guide was not reachable, and writing a Pro Tools percentage
  from memory is exactly what the research rule forbids.

### Finished 2026-11-14, and what the audit found

The build, the tests and the persistence were in place from the first night.
The second night was the verification, and it was worth more than the first.

Found by measurement before the audit ran, and fixed:

- **A feel plus the humanise knob reordered the pattern.** A deviation reaches
  half a slot, which is the whole distance to the next note, so the humanising
  on top of it walked one note past the next. Measured at 0.42 of a slot
  backwards over 20000 generated feels. The two are bounded together now. The
  check that should have caught it swept neither knob.

Found by the `auditor`, worst first, and fixed:

- **A donor longer than the slot cap was folded into itself.** The count was
  capped and the notes were wrapped modulo the cap, so the far end of the
  performance landed in slots the near end had left empty: a 24 bar take read
  at thirty-seconds came back with bar 17's deviation and accent in a slot
  bars 1 to 16 never played. Reachable at over 32 bars at the default
  resolution, which is an ordinary recorded take. Notes outside the template
  are dropped now, so a long donor gives the feel of its first 32 bars, and
  the extraction path agrees with the parse path, which already refused.
- **The slot spacing out of a file was unbounded.** Ten beats a slot made the
  half-slot bound five beats, which threw a downbeat past the next four notes
  and is the reorder that bound exists to prevent; a millionth of a beat made
  an ordinary position's slot index overflow the humanising hash, which is
  undefined behaviour. Bounded to a 256th note and a bar of four, refused
  rather than clamped, and the hash multiply is unsigned.
- **The groove could get stuck switched on with no control that could turn it
  off.** Clearing a feel left `enabled` true with a straight swing, and the
  swing box reads "Straight" in that state, so picking "Straight" sends no
  change. The invariant that `enabled` implies a swing that is not straight
  holds again.
- **Two test gaps on the lines the night was about.** Deleting the humanise
  term from the feel path, making it four times too small and making it four
  times too big all survived the whole suite, as did `shade` reading the base
  resolution instead of the feel's own. Both are covered directly now.
- **Extraction was not a function of its input** for two notes sharing a beat
  and a pitch, which a stable sort leaves in input order. Reachable by pasting
  a note onto itself. The tie break goes to velocity after pitch.
- **The donor's grid and the recipient's grid could sit a fraction apart,**
  because extraction measured from the clip's offset and `place` counts from
  the pattern's origin. A part played uniformly late off a clip split at an
  unsnapped beat read back as perfectly straight. The anchor is rounded to a
  whole number of slots.
- Smaller: the menu held raw indices into `clips` across an asynchronous
  callback where `Clip::id` and `Project::find` exist for that; it offered
  clips whose playing portion has no notes, so the item did nothing when
  picked; the new "Bar N" label hardcoded four beats to the bar in a project
  that has had a time signature since 2026-11-10.

Four comments said something the code did not, which is the fault this project
keeps meeting and three of the four were written by the night that was
verifying itself. All four are corrected: the ordering comment claimed a
guarantee that no per-note function can make, the empty slot comment described
a guard that cannot fire, the velocity field comment described one of the two
things that field now means, and a test comment argued for rounding with a
reason contradicted by a case in its own table.

### A third audit round, and the decision that was asserted by nothing

Run by a session that had seen neither the change nor either of the two rounds
above. It could not break the parser, the audio thread, the export path or the
four things new state needs, and it enumerated each of those line by line
rather than taking them on trust. It found one thing that matters and it is the
one this entry is largely about.

**The deviation against target decision was unreachable, and the check named
after it could not fail.** `Groove::place` has always left a note alone unless
it is within 2 per cent of a step of the grid. The two models are *identical*
for a note exactly on the grid, by definition, because adding the donor's
offset to a note sitting at the grid point lands it on the donor's position.
So that window bounds the difference between the two models at 2 per cent of a
step, a couple of milliseconds, and nothing outside the window reaches the
arithmetic at all. Proved by replacing the whole feel branch with a full target
model, which passed every one of the 1600 lines of checks in
`GrooveTemplateTest.cpp`, `theFeelIsAddedRatherThanImposed` included. Both of
that function's assertions used a recipient a tenth of a step off the grid,
which the window rejects under either model, so both were testing the window.

Fixed in two halves, and the second matters more. The check now pins the model
with a recipient *inside* the window and off the grid, which is the only place
the two differ and the arithmetic is reached: with a donor a quarter of a slot
late and a recipient a hundredth late, deviation gives 1.26 steps and target
gives 1.25. A target model now fails three checks. And the comments in
`Groove.h`, `GrooveTemplate.h` and the test stop implying the choice is
audible: it is the shape of the arithmetic, and the thing the feature would
turn on if the window ever became a control, which is why it is written down
and pinned rather than left to a comment somebody can reverse.

**What the window costs, measured and recorded rather than fixed.** It decides
whether to apply, and what is applied is the whole deviation, so it is a step
rather than a fade. On a part played by hand at ten milliseconds of spread the
audit measured 4 notes of 64 taking the feel and 60 not, and the 4 take the
full shove, which reads as a few notes being wrong rather than as a groove.
The window is also what makes a song-wide groove safe, and that is the reason
it has not simply been widened: the groove is one setting for the whole project
rather than one per clip the way Live's is, so a feel read off a part somebody
played would otherwise be applied to that same part again on top of its own
timing. The real answer is the width as a control with the strength scaling the
move, which is what Cakewalk documents ("the window extends half the resolution
distance before and after the quantization point") and what the MPC ships as
Window plus Strength. That is the next piece of work on this feature. The
rejection of a window parameter higher up this entry stands for tonight, but
its reason has changed from "the fixed rule does the same job" to "the fixed
rule is the safe half of the job".

Also from this round: the asynchronous feel menu still captured a raw `this`
where the other three places in the studio that open a menu over project state
all capture a `SafePointer`, and it now does too.

### Left for the hardening lane, deliberately not changed here

- **`ProjectIO` admits a swing of 0.8 and a humanise of 1.0 together, where a
  pair can cross by a tenth of a step.** The crossing is `2 * swing - 1.5`
  steps: nothing at 0.75, 0.1 at 0.8, measured at 0.0979. The interface offers
  2/3 at most, where it measures zero. This predates the feel and narrowing
  what a saved project may contain is not a feature branch's business. Either
  clamp `grooveSwing` to 0.75 on load or bound the swing path's total shift
  the way the feel path's is now bounded.

  **`GrooveTest` sweeps swing to exactly 0.75, which is the last value at
  which a pair meets without crossing**, so that check cannot see this however
  many placements it makes. Whoever fixes the above should add 0.76 to that
  array in the same commit: adding it first turns the suite red, which is why
  it is not there now.
- **`ProjectIO` admits `rackStepsPerBar` from 1**, where the interface offers
  8, 16 and 32. At 1 the rack's step is a whole bar, so a feel extracted from
  such a file is licensed to move a note two beats. Clamping it to what the
  steps box offers is the same one line job as the swing above.
- **The channel rack still assumes four beats to the bar** in its position
  readout and its step arithmetic. The "Bar N" label in the feel menu is off
  that assumption now, but `rackStepBeats` and `positionLabel` are not.

### Sources

- Ableton Reference Manual, Live 12, chapter 14 "Using Grooves", sections
  14.1.1, 14.1.2, 14.2 and 14.2.1
- Steinberg, "Options for Quantizing to a Groove" and "Options for Quantizing
  to a Musical Grid" (Cubase Pro 12 / Nuendo 8), and "Creating Groove Quantize
  Presets" (Cubase AI 13)
- Apple, Logic Pro User Guide, "Create groove templates", and Logic Pro 10.4
  help, advanced quantization parameters
- Avid, Pro Tools Menus Guide 10.0; Pro Tools First help on Groove Quantize,
  Groove Templates, Groove Quantize Settings, Applying and Mapping Groove
  Templates; Beat Detective user guide
- Cakewalk Documentation, "Quantizing"
- WC Music Research, README.DNA and WC.TXT, the documentation shipped with the
  DNA Groove Templates
- Akai MPC software user guide and MPC3000 manual, Timing Correct
- US 7,525,036 B2, "Groove mapping" (Sony), for the piecewise map model only

---

## 2026-11-12: measuring the round trip instead of guessing at it

### What was looked at

Candidates, judged against daily recording, editing, arranging and mixing of
guitar and vocals through a UMC1820, and against what the open pull requests
left free. Six hardening branches were open, which between them hold
`MainComponent.cpp`, `Project.h`, both the playlist and the piano roll,
`Meter.h`, `SongLength.h`, `LatencyGraph.h`, `Spectrogram.h`, `Envelope.h`,
`Fx/Svf.h` and `Fx/BellMatch.h`. That rules out anything whose state lives in
the project file or whose wiring lives in the window.

| Candidate | Verdict |
|---|---|
| **Measuring the real round trip with a loopback cable** | **Chosen.** Named on 2026-10-08 as "a night's work on its own", and it is the one thing the record alignment built that night still cannot do for itself. |
| Stem export | Deferred. `renderOffline` is free now, but the names the stems would be written under live in `Project.h`, which #77 holds. |
| Clip gain on audio clips | Deferred for the same reason: the gain is a field on `Clip`. |
| MIDI record alignment | Deferred an eighth time, same reason as the seven before it: the figure is easy and knowing whether the keyboard is being played live or a pattern is being bounced off the grid is not. |
| Noise shaping on export | Deferred, not re-rejected. Still wants the paper itself. |

### What was chosen, and why

**The trim the studio offers for a lying driver is a figure somebody has to
guess.** `RecordAlign.h` compensates a take by `input + output + engine +
trim`, where the first two are what the driver claims. It also says, in its own
words, why there is a trim at all: the claim is only a claim, JUCE's ASIO
backend reports zero for both when the driver will not answer, and Ardour's
manual puts it plainly, "the only way to accurately learn about the total
(additional) latency is to measure it".

So the studio already has the right arithmetic and the wrong input to it. What
the trim slider's own tooltip told somebody to do, before tonight, was this:

> Record a click through a cable from an output back into an input, look at
> where the recorded clicks sit against the metronome, and dial this until
> they line up.

That is a real method and it is the method of last resort. It asks a musician
to eyeball a waveform against a grid line, at whatever zoom they happen to be
at, and then convert what they see into milliseconds. Every other studio that
takes this seriously measures it instead.

### Where the behaviour came from

The reference implementation is **Fons Adriaensen's MTDM**, which is what
`jack_delay` and `jack_iodelay` are, and what Ardour and Harrison Mixbus both
use for their own calibration. Read from his code rather than from anybody's
description of it: `jack2/tests/iodelay.cpp`, "Copyright (C) 2003-2008 Fons
Adriaensen", and the same algorithm as a class in Ardour's
`libs/ardour/mtdm.cc`. It is GPL-2 or later, so it may be taken at GPL-3,
which AGPL-3.0 may combine with through section 13 of each: the same argument
`CLAUDE.md` already records for the ASIO SDK.

**It is not an impulse and not a chirp**, which is the first thing worth
knowing, because an impulse is what anybody would reach for. It plays
**thirteen steady sine tones at once** and reads the phase of each by
quadrature demodulation. The fundamental's phase gives the delay to within one
of its own cycles; each of the other twelve contributes exactly **one bit** of
the whole number of cycles on top of that.

The whole design is in the frequency table, and the property that makes it work
is not stated in the source, so it was checked arithmetically rather than
taken on trust. With the increments Fons uses, every one of the twelve
satisfies

```
f_i / f_0 = odd / 2^(i+1)
```

exactly: 1/2, 3/4, 5/8, 9/16, 17/32, 17/64, 41/128, 97/256, 225/512, 833/1024,
1793/2048, 3841/4096. A change of 2^i cycles in the delay therefore moves tone
i's phase by an odd multiple of half a cycle, which flips a bit that nothing
else can flip. Which odd numerator is used at each step is free, and that
freedom is spent keeping all thirteen tones inside one mid band, between
`fs/60` and `fs/16`: 732 Hz to 2.8 kHz at 44.1 kHz. The frequencies are
proportional to the sample rate rather than fixed in hertz.

Twelve bits of sixteen samples each is **65536 samples of unambiguous range**,
and sub-sample precision inside it. A faithful transcription of his code,
driven by an analytically exact fractional delay, recovers a known delay to
better than 2e-5 samples.

What Ardour does with the figure, from `gtk2_ardour/engine_dialog.cc` and
`libs/ardour/audioengine.cc`: it subtracts the backend's own buffering from
the measurement and stores the remainder as "systemic latency". On its Windows
and PortAudio path what it subtracts is `Pa_GetStreamInfo`'s input and output
latency, which is **the driver's own claim**, so what Ardour stores there is
exactly measured-minus-claimed. That is the same quantity this studio's trim
already is, which is why the measurement can feed the control that exists
rather than needing one of its own.

The rejection rules are published too, in Ardour's
`check_audio_latency_measurement` and in `jack_iodelay`'s own output, and they
are taken as they are rather than invented:

- nothing came back: the fundamental's magnitude under 0.001, which works out
  at a received loop gain of -64 dB.
- too hot: Ardour refuses a result whose input peak is above **-3 dBFS**.
- inconsistent: the worst of the twelve bit decisions off by more than
  **0.2** of a half cycle makes the result unusable, and more than **0.3**
  means try it inverted.
- a reversed cable gives a worst residual of **exactly 0.5**, which is a
  signature rather than a failure, and inverting the demodulation recovers the
  right answer from it.

### Rejected, on the research

- **A click, or an impulse, and a correlation peak.** It is the obvious design
  and it is worse at this job. A correlation peak for a flat-spectrum probe is
  a sinc, and the three-point parabolic interpolation everybody reaches for to
  get a sub-sample answer out of it is **biased by up to 0.119 samples**,
  measured, with the error an S-shape against the true fractional delay that
  is zero at 0 and 0.5 and worst near 0.2. It does not average away over
  repeated measurements. Julius Smith's formula for it is exact for a
  **Gaussian** peak interpolated on a **log** scale, which is a spectral-peak
  context and not this one. MTDM's narrowband demodulation also survives noise
  that a single impulse would not: correct to 0.05 samples at +3 dB SNR, and
  **rejected rather than wrong** at -17 dB.
- **An exponentially swept sine, after Farina.** The right tool for an impulse
  response and more than is needed for one number. Worth recording why it was
  not built from the paper: the 2000 AES paper is paywalled, the repository
  record for it has no file attached, and the equation as recovered from
  Farina's own 2007 restatement came through a garbled PDF text layer. The
  inverse filter's slope is also in dispute in the secondary literature, +3
  against -6 dB per octave, from two different normalisations. Building from
  that would be building from a transcription, which is the thing this project
  does not do.
- **Splitting the answer into an input and an output figure.** Ardour and
  `jack_iodelay` both do, and both do it by halving: Fons's man page says to
  divide by two "if you believe that the latency is equally distributed
  between the input and output parts of your audio hardware (extremely
  likely)". Here there is nothing to split it for. The two figures are only
  ever added together, in `captureOffsetSamples`, so halving a number and then
  adding the halves back up would be arithmetic with a belief in the middle of
  it for no gain.
- **Any check that the signal came through a cable rather than through the
  air.** Neither reference has one and MTDM cannot have one in principle: it
  measures the phase of whatever arrives, by whatever path. Ardour offers a
  speaker and a microphone as a deliberate mode, not as a failure. What is
  here instead is a plausibility ceiling, and the comment says it is this
  studio's own rule rather than anybody's specification.

### Faults in the references, found before copying them

- **Ardour's peak tracker is broken**, in the four lines that feed its own
  -3 dBFS check. `mtdm.cc` tests `fabsf (vip) > peak` and then stores the
  **signed** `vip`, so one negative excursion sets the running peak negative
  and it loses every comparison after that; and the hold afterwards assigns
  `vip`, the last sample of the block, rather than `peak`. `get_peak()`
  therefore returns close to an arbitrary sample. Fons's own code has no peak
  tracking at all, so this is Ardour's addition. Written from scratch here,
  and tested.
- **The phase accumulator overflows.** Fons's `Freq::p` is an `int` advanced
  by up to 4096 a sample and then masked with `& 65535`. That is signed
  overflow after about eleven seconds at 48 kHz, which is undefined behaviour
  rather than a wrong answer, and a calibration left running reaches it. An
  unsigned accumulator masked to sixteen bits is the same arithmetic without
  the fault, and the sanitizers in `Tests/run.sh` would have found it.
- **`jack_iodelay`'s man page is wrong about its own program**, twice: it
  says the value is printed every 0.5 seconds and the no-signal line every
  second, and the source sleeps 250 ms. Recorded only so nobody takes the man
  page as the specification for the timing.
- **MTDM wraps silently past its range.** A true delay of 70000 samples reads
  as 4464 with a clean residual: the one failure mode that produces a
  confident wrong answer. That is what the plausibility ceiling is for.

### What is being built

- `Source/LatencyProbe.h`, with no JUCE in it: the thirteen tones, the
  demodulator, the bit ladder, an honest peak tracker, the rejection rules,
  and the arithmetic that turns a measured round trip into the trim
  `RecordAlign` already takes.
- `Tests/LatencyProbeTest.cpp`, driving all of it through an analytically
  exact fractional delay, which needs no interpolator because the probe is a
  sum of sinusoids.
- `Source/LatencyCalibration.h`: the JUCE side, which is a device callback and
  nothing else.
- The button and the readout in `Source/AudioSettingsPanel.h`.

The property worth asserting, which is the one a studio gets wrong: **the
total offset is independent of how honest the driver was.** A device whose
claim is right must produce a trim of zero, and a device claiming nothing must
produce a trim of the whole round trip, and `captureOffsetSamples` must land
on the same total either way.

### What the audit found

Nine findings, four of them real. The two that mattered were both in the JUCE
side, which is the part nothing tests, and that is the shape `CLAUDE.md`
already records about the old record alignment: "the fourth thing wrong with it
is why: the figure was in the window, where nothing tests it."

1. **A measurement could be applied to a device that was never measured.** The
   reading is kept after the measurement is stopped on purpose, because the
   useful way to use this is to watch it settle, stop and then decide. Nothing
   checked that the device decided about was the device measured. Measure an
   ASIO interface whose driver will not report its latency, stop, press Find
   the fastest device, land on a shared Windows mode, press Use this
   measurement, and a correction computed against a claim of 256 samples is
   applied against a claim of 1440: every take on a device that was already
   right is pushed 8.67 ms late, and nothing about it looks wrong. The buffer
   size alone does it with no device change at all. The fix put the decision in
   the header where it can be tested, as `LatencyProbe::stillApplicable`, and
   the panel drops the reading whenever the device changes at all, since which
   device this is cannot be seen from `Figures`.
2. **The input peak latched for the whole measurement while the panel promised
   it did not.** Once anything crossed -3 dBFS for one sample the reading was
   refused for the rest of the run, under a message saying to turn the gain
   down and it would settle again in a second. It never would. The trigger is
   the ordinary workflow: press Measure, then plug the jack in, and the
   contacts making is a full scale click. This is a divergence from the
   reference that had not been noticed: Ardour's `get_peak()` **clears** the
   peak as it reads it, so its check is on the peak since the last poll, which
   is what makes its own advice honest. The threshold had been copied and the
   reset had not. Worse, the test pinned the latch, so it would have held the
   bug in place.
3. **A memset of eighteen exabytes.** The output clear ran before the
   `numSamples <= 0` guard, and `FloatVectorOperations::clear` is `zeromem` of
   `num * sizeof (float)` bytes with no check of its own. The probe's own test
   already feeds it a block length of -4, with a comment saying a backend can
   hand that over while shutting down, and the tested header handles it
   correctly. The untested wrapper in front of it did not.
4. **The channel pickers went stale in two ways.** Repointed mid-measurement
   they were ignored, so the probe stayed on the old channels while the report
   named the new ones, which is the fault `activeChannels` exists to prevent
   arrived at from the other side. And the signature that noticed a device
   change counted channels rather than naming them, so swapping input 1 for
   input 5 was invisible, which on JACK can happen without anybody touching
   the chooser.

And a fourth misleading comment, after the three the mutation testing had
already found. `minBelievableSamples` said it refused "a measurement well under
the driver's own claim". It does not and cannot: `read()` has no `Figures` in
scope. A driver overstating its latency resolves perfectly happily and only
`trimFits` eventually refuses it. The comment now says so, and says why
refusing it on a tighter bound would be inventing a specification that no
reference publishes.

A second audit pass over those fixes found the applicability check was only
half where its own comment said it was. `measurementStillApplies` compared the
figures and left the device identity to the signature in `refresh()`, which
runs four times a second, while the apply path is reached straight from the
button. Two non-reporting ASIO drivers at the same rate and buffer both claim
nothing, which is the same claim, so only the names differ: a click inside that
quarter second applied the first device's correction to the second. Both halves
are in the one function now, and the signature carries the driver type as well,
since on Windows the three WASAPI modes enumerate the same endpoints under the
same name.

It also found three comments that the first round of fixes had left behind or
introduced, which makes seven in this file altogether and is worth counting:
`Reading::inputPeak` still said "since the measurement started", which is
exactly what the fix had stopped being true; `read()` was still described as
const in spirit after it became a method that consumes the peak, so a second
caller would silently lose the clipping guard; and the convergence figure put
in to replace a vague one was itself wrong, quoting the randomised check's
tolerance rather than anything measured. The real numbers, re-measured against
the header: the first accepted reading arrives at 48 ms with a residual of
0.198 and an answer already within 0.0014 samples, and half a second later the
residual is 0.001 and the answer is within a few hundred thousandths.

The pattern across all seven is the same and worth naming, because it is not
carelessness: every one of them was a true sentence about an earlier version of
the code that nobody reread when the code moved. A comment explaining why is
the thing this project values most, and it is also the thing that goes stale
without failing anything.

Two things the audit raised that were left as they are, with the reason
written into the code rather than fixed:

- **`inverted` means nothing unless the status is `ok`.** The recovery tries
  the other polarity whenever a reading disagrees with itself, which an
  unsettled reading always does, and on unsettled data the wrong polarity can
  come back with the lower residual by luck: measured, about seven reads in a
  thousand of a perfectly straight cable claim to be reversed while settling.
  An accepted reading cannot, because an unnecessary inversion puts the first
  bit exactly half a cycle out. So the field is documented as meaningful only
  when the status is `ok`, which is what the panel already relied on, and the
  test asserts it for accepted readings only.
- **Fons's denormal guard is not copied.** He adds 1e-20 to each filter line.
  His state is float and this is double, which takes about a minute of silence
  to decay that far and three seconds to pass through. Recorded in the code
  rather than silently dropped.

### Left for later

- **The panel builds its own `RecordAlign::Figures`, and the engine builds
  another.** They already differ: the engine falls back to its own stored
  sample rate when the device reports none and the panel does not. Today that
  only decides which sentence the panel prints, so it is a maintenance fault
  rather than a live one, but it is the exact shape of thing
  `claimedRoundTripSamples` was extracted to prevent one level down. It
  belongs in `PreferencesActions` next to `recordOffsetSamples`, which is
  already a `std::function<int()>` from the engine for this kind of question.
  Not done tonight because `PreferencesActions` is built in
  `MainComponent.cpp`, which an open hardening branch holds.
- The measurement is of the device as it is configured now. Change the buffer
  size and it should be taken again. Storing the difference rather than the
  absolute is what makes that mostly harmless, since the claim moves with the
  buffer size and so does the real round trip, but "mostly" is not "exactly"
  and nothing says so yet.
- Nothing here measures the **MIDI** round trip. Ardour has a second
  algorithm for it, `MIDIDM`, and it is the one of the two that publishes a
  numeric quality figure. If a MIDI alignment night ever happens, that is the
  reference.

---

## 2026-11-10: a time signature, and what the denominator must not be allowed to touch

### Status: merged

Pull request **#74**, squash merged as `8233b88` on 2026-11-11. All four checks
were green on the head that merged: the `tests` job and all three platform
builds. The release notes went in with it rather than behind it, which is what
`CLAUDE.md` asks for and is a change from the last few nights.

The 11-03 entry called this "the biggest single gap found tonight" and deferred
it because two of the files it reaches were open in another pull request. They
are both merged now and the engine is free, so this is the night.

What was there before tonight: nothing. `SongLength.h` carried
`kBeatsPerBar = 4.0` as a constant, `MidiFileIO.cpp` wrote a fixed
`timeSignatureMetaEvent (4, 4)`, the play head handed to every hosted plugin
was a default constructed `juce::AudioPlayHead::TimeSignature`, and twenty odd
call sites across the playlist, the piano roll, the rack and the transport
divided or multiplied by a literal `4.0` to get from beats to bars. A song in
3/4 or 6/8 could be played, because playback never asks what a bar is, and
could not be written, because every bar line, every click, every snap and every
position readout was wrong.

### What was looked at

The `dsp-researcher` agent was sent at seven questions, and came back with five
answered from primary sources and two marked unknown, which is the right shape
for an answer. The full report is summarised here because two of its findings
changed the design and one of them found a bug that is already shipped.

**The denominator does not touch the tempo.** This was the question that
decides every conversion in the feature, and the answer is quarter notes per
minute, always. Apple states it outright: "The tempo indicator in the LCD
always relates to quarter notes, even if eighth notes are chosen as the
denominator for the time signature", and on the same page, "Changing the time
signature does not affect project playback, but does determine the time grid in
the Tracks area and MIDI editors." (Logic Pro User Guide, *Set the project time
signature*.) Steinberg's own VST 3 `ProcessContext` expresses every musical
quantity in quarter notes and carries the signature as separate information.
Ardour's `Temporal::Tempo` carries a note type independent of the meter
denominator and documents its default as "Note Type (default '4': quarter
note)".

So in 6/8 at 120 bpm a bar is 3 quarter notes and 1.5 seconds, not 3.0. The
rule that falls out of it, and the one the test exists to defend: **the
denominator may not appear in any conversion to seconds.** Seconds per stored
beat stays `60 / bpm` with nothing else in it.

Two studios do something else and neither is a counterexample. Pro Tools has a
per tempo event "Tempo Resolution (BPM Rate)" which, following a dotted quarter
click in 6/8, makes 120 bpm mean 120 dotted quarters: a display and entry
reference rather than a different time base. Ardour did count denominator units
before 2008, in Paul Davis' own words on their forum, and changed it.

Cubase, Reaper and Live publish no answer to this question at all, and the
researcher marked them unknown rather than inferring from three manuals that do
not say. Recorded so nobody re-reads those three looking for it.

**The bar|beat display counts denominator units, so the storage and the display
disagree on the word "beat" and that is correct.** Logic, again explicitly: "A
beat corresponds to the denominator in the time signature." Ardour's
`temporal/tempo.h` names both coordinates and keeps them apart deliberately:
QUARTER NOTES, linear, and BEAT, "a fraction of a PULSE. Defined by the meter in
effect ... This means that measuring time in BEATS is potentially non-linear".
So 6/8 reads 1.1 to 1.6 and 7/8 reads 1.1 to 1.7.

That naming collision is where this feature goes wrong, so `Meter.h` never uses
the bare word: everything it computes is in quarter notes or in display beats,
named as such.

**A bug already shipped, found by reading JUCE rather than by looking for it.**
`juce::MidiMessage::timeSignatureMetaEvent` returns
`{ 0xff, 0x58, 0x04, numerator, powerOfTwo, 1, 96 }`. The specification says the
last two bytes are "the number of MIDI clocks in a metronome click" and "the
number of notated 32nd-notes in a MIDI quarter-note (24 MIDI Clocks)", which for
4/4 with a quarter note click are 24 and 8. JUCE writes 1 and 96: a click every
twenty fourth of a quarter note, and a quarter note notated as twelve whole
notes. Every MIDI file this studio has ever exported carries those two bytes.
Nothing reads them in practice, which is why it has gone unnoticed, and that is
not a reason to keep writing them. The event is assembled by hand now.

The spec's own 6/8 example is `FF 58 04 06 03 24 08`, and the widely mirrored
jglatt copy of that example gives the cc byte as `18`, which is 24 decimal, one
quarter note, contradicting its own prose. The spec's `0x24` is 36 decimal, a
dotted quarter, three eighths, which is what the prose says. Noted because that
page is the first hit for anybody checking a 6/8 meta event.

**Nobody publishes a default click pattern for a compound meter.** Cubase
publishes its 4/4 default and only that ("the click level of the first click is
high, while the level of the other beats is low"); Logic, Pro Tools and Reaper
publish the controls and no defaults; Ableton and Ardour could not be sourced at
all. Pro Tools is explicit that it accents beat 1 and nothing else. So the click
here sounds once per denominator unit with beat 1 accented, and the comment says
in as many words that this is a choice rather than a standard, with Logic's
separate `Group` click layer named as the way to add the compound pulse later.

### What was chosen, and why

**One signature for the project, stored as a map with one entry, reached
through accessors that take a position.** Every studio looked at allows the
signature to change mid song, with a primary citation for each, so a single
signature is not the finished feature and nobody will mistake it for one. The
reason to ship it anyway is that the map is the smaller half of the work: the
expensive part is the twenty odd call sites, and they are the same call sites
either way.

The trap the researcher named is worth quoting, because it is the whole reason
the interface looks the way it does: a no argument `beatsPerBar()` makes every
call site a site that has to be found again when the map arrives, and the ones
that are missed are silently wrong rather than failing to compile. So
`Meter::Map` ships `at (double quarters)`, `barLengthQuartersAt`,
`beatLengthQuartersAt`, `barBeatAt`, `roundUpToBarAt`, `barFloorQuartersAt`,
`snapQuartersAt` and `gridStepQuartersAt` from the first commit, each taking a
position and ignoring it. The argument is free now and is the whole migration
later. The free functions beside them take a `Signature` instead and are what
the arithmetic actually lives in.

**One call site that argument does not cover, and it is the hard one.** The
audio thread cannot read a map at all: no allocation, no lock, no pointer the
message thread could be rewriting. `audioDeviceIOCallbackWithContext` latches
one signature from two atomics at the top of each block and uses the free
functions. A mid song map needs a lock free handoff of its own, the way the
arrangement already gets one. Written down because an argument that quietly
does not cover its hardest case is worse than no argument.

Cubase's first signature event is the shape copied for the entry itself: "The
first signature event is always positioned at bar 1. You cannot change this."

**Denominators 1, 2, 4, 8, 16 and 32, and numerators 1 to 99.** That is
Ableton's published denominator set widened by 32, which Ardour's manual uses
as an example ("complex time signatures such as 11/8 or 27/32"), and the
numerator bound that Ableton and Avid both publish. Non powers of two are
refused, and the reason to cite is external rather than a preference: the
Standard MIDI File `dd` byte is a log, so a 4/3 meter has no byte, and
accepting it in the project would mean exporting a file that says something
else.

### What was rejected, or deliberately left for later

- **A full meter map.** The map is the next night's work and the interface is
  already shaped for it. Three things to decide before writing it, all from the
  research: whether a change may fall mid bar (Pro Tools refuses, Ableton allows
  and then offers to repair the "fragmentary bar"), that bar numbering is
  monotonic while BBT is not, and that the map wants `WarpMap.h`'s
  normalisation discipline rather than a second shape.
- **Logic's `Group` click layer**, the separate dotted quarter pulse in a
  compound meter. It is an additional click generator rather than a different
  click rate, which is the thing to get right, and it wants a preference and a
  second click voice.
- **Pro Tools' per meter click note value**, and Cubase's per beat accent
  levels. Both are real published controls and both want a click pattern editor
  rather than an arithmetic change.
- **Composite signatures**, Cubase's "3+3+2". Worth knowing before anybody
  reaches for it that in Cubase these are notation only: "This does not affect
  the metronome or anything else, only beams and ties."
- **Tempo referenced to anything but the quarter note**, which is Pro Tools'
  Tempo Resolution. Rejected rather than deferred: it changes what the number in
  the transport means, and the one thing every source here agrees on is that the
  stored time base is quarter notes.

### What was built

`Source/Meter.h`, no JUCE, with `Tests/MeterTest.cpp` over all 594 accepted
signatures. The signature reaches: both editors' bar lines, beat lines, rulers
and snap grids; the metronome's rate and accent; the play head's signature and
bar start, on the live path and in `renderOffline` both; the song loop end; the
count-in length; the punch lead in; a recorded clip's length and the three
places the piano roll grows one; the position readouts; the duplicate offset; a
modulator's rate labels; the MIDI file's meta event on the way out and its
signature on the way in; and the project file, at format version 9.

### The audits, and what they changed

Three rounds, each by a session that had seen neither the change nor any
previous round's fixes. None could break the central claim: the denominator
reaches no conversion to seconds or samples, enumerated over all ninety call
sites that read the signature.

The first round found that the feature had changed what a bar is and that three
things downstream of a bar had not been followed through, and that the test did
not touch the `Map` layer that every call site in the studio goes through:
nine mutations to it survived, including one that would put every bar line in
the studio on the eighth note in 6/8 with the suite green.

The second round found that the fix for the worst of the first round's findings
was itself wrong in three ways.

The third round reviewed the second round's fixes, which nobody had, and that
is where the live risk was. It found the same gap as round one put back by
round two's fix: the commit that moved the grid spacing into a tested free
function added `Map::gridStepQuartersAt` beside the nine accessors and outside
the loop that checks them, and three mutations of its one line survived.
Handing the free function `kDefault` rather than the signature draws a 7/8
project's grid on the even quarters at four pixels a quarter, so bar lines sit
at 0, 2, 4, 6 against bars at 0, 3.5, 7 and every bar after the first has no
line on it. It also found that the new signature field was blank on every
launch because nothing ever wrote to it, and that the click's burst had been
shortened to prevent a buzz the oscillator cannot produce: it is written with
`=` and a retrigger resets its phase and level, so a fast click replaces the
last rather than summing with it, and capping the burst instead stopped the
decay partway and put a step where the old code had none.

The fourth round reviewed the third's fixes, which had gone in unreviewed, and
the pattern held a third time: the arithmetic was right and the comments
claimed more than the code did. The paragraph the third round rewrote to stop
claiming a test that does not exist went on to name the metronome's interval to
the next click as one of two legitimate exceptions, and the same commit had
deleted that line, so one of the two did not exist. The metronome's own new
comment had the gap wrong, 9.4 ms being the burst length the deleted code chose
rather than the 18.75 ms between clicks, and claimed the fixed burst puts no
step where the truncating one put a step, when it puts one three times quieter.
And the pinned grid values claimed one band of 4/4 zoom had moved and that it
was the only one: the piano roll's fallback was a flat quarter of a beat at
every zoom, not the playlist's beat-or-bar, so a sixteen pixel wide band of its
zoom lost the step lines, which is the larger change and the one somebody would
have reported. It also found five surviving mutations, four of them in the
minimum spacing argument that the sweep passed as a literal six in every single
case, and one that drops `validated` from the grid function, where the only
check asked whether the answer was positive and finite while unvalidated inputs
give a NaN that draws nothing and a zero that loops forever on the message
thread.

**The lesson these four rounds are really recording is about where the faults
were, not how many there were.** Every round found the arithmetic in the tested
header correct, and every fault in all four rounds was one of two things: in a
file JUCE stops this sandbox from compiling, or in a line of a tested header
that the test did not reach. Two shapes are worth carrying forward:

- **A new accessor beside a tested one gets no attention.** Rounds one, three
  and four all found this in `Meter::Map`: the free function gets the sweep and
  the delegating line gets none. Worth a look whenever `Map` grows a method.
- **The argument a sweep never varies is the one that can be ignored without
  the suite noticing.** Four of round four's five surviving mutations were in
  the minimum pixel spacing, which every call passed as a literal six, so
  hardcoding six inside the function was invisible. Two swept values on the
  same side of a default cannot see a clamp to it either, and a threshold
  relaxed by a thousandth is invisible unless something lands within a
  thousandth of a rung boundary, which is now swept deliberately rather than
  hoped for.

And one piece of method, because it cost a round to learn: `MeterTest.cpp`
includes `Meter.h` with quotes, so a stale copy of the header left beside the
test is found before the one on the include path, the mutant is silently
ignored, and every mutation reports as surviving. Build a mutation harness in
an empty directory and prove it bites on a deliberate break before trusting a
run of it. The fourth audit hit this and said so, and it very nearly produced a
fifth round chasing mutations that were never applied.

A fourth thing round three found is a comment fault of the kind this project
keeps meeting. The header said `MeterTest.cpp` sweeps every accepted signature
asserting that the denominator reaches no conversion to seconds. It does not
and it cannot, because there is no seconds conversion in `Meter.h` to sweep.
The real guarantee is structural, that the header holds no time base at all,
plus the one pinned number the feature turns on. The rule was also written as
"any conversion to seconds", which two sites this feature added break in letter
while being perfectly right: the metronome's interval to the next click and the
playlist's tempo guess from a length in bars both multiply a denominator
derived number of quarters by sixty over the tempo. The rule now names the
factor it is about, because one stated with unmarked exceptions on the day it
is written is one the next person routes around.

### Deliberately left for later, with the reproductions

**The channel rack does not follow the signature.** It is still in bars of four
quarters. Making it follow reaches three things at once and getting any of them
wrong loses a pattern, which is why it was attempted, reverted and written down
rather than attempted twice:

- `Project::rackClip` finds its clip by an exact length match, so a window that
  moves with the signature makes the rack find nothing: the grid repaints empty
  with the pattern still on the playlist and still playing, and the next click
  adds a second clip over the first. Loosening the match to the same start on
  the same channel adopts clips the rack must not touch. Every automation clip
  carries `channel == 0` and no pattern, so a project with automation at bar 1
  had its first rack row silently refuse to program, and `rackClipFor` then
  lengthened that automation clip with no undo step, no dirty flag and no
  `pushArrangement`. A clip trimmed from the left carries an `offset` that the
  rack does not write for, so every step drawn into one is a note
  `pushArrangement` drops while the rack paints it lit.
- A bar that is not a whole number of steps makes the window longer than the
  bars it covers. 175 of the signature and resolution pairs the controls can
  reach are such a bar, 3/16 and 7/32 among them. `<` and `>` then move by a
  bar while the window is longer, so consecutive rack patterns overlap and
  their notes collide.
- `Groove::place` counts its swing pairs from the clip's own origin, so a bar
  holding an odd number of steps, which 7/8 and 5/8 do at an eighth note,
  swings the steps the next bar leaves straight. Landing on the groove grid and
  landing on the right parity of it are different claims and only the first was
  checked.

The shape of the fix is named rather than guessed: `rackStepBeats`,
`rackStepsInBar`, `rackStepCount` and `rackLengthBeats` are pure functions of
the signature, the step resolution and the bar count, and belong in a JUCE-free
`RackGrid.h` beside `SongLength.h` with a test asserting 4/4 agreement with
today's formulas, that the window tiles, and the groove parity from the song's
origin rather than the clip's.

Two adjacent things found on the way and not introduced by any of this:
`Groove::base` is only written in the rack's swing box handler, so changing the
step resolution afterwards leaves a stale base and the swing silently stops
doing anything; and `rackClip`'s exact length match already orphaned a pattern
when the bar count changed, for one rack setting, before tonight.

**A full meter map.** Three things to decide first, all from the research:
whether a change may fall mid bar (Pro Tools refuses, Ableton allows and then
offers to repair the "fragmentary bar"), that bar numbering is monotonic while
BBT is not, and that the map wants `WarpMap.h`'s normalisation discipline
rather than a second shape. Plus the audio thread handoff above.

**Logic's `Group` click layer**, the separate dotted quarter pulse in a
compound meter. It is an additional click generator rather than a different
click rate. Worth knowing before building it: `Meter::midiClocksForQuarters`
clamps to a byte, and a click longer than a dotted whole note would be clamped
into a lie rather than refused, because `FF 58`'s `cc` byte cannot say it.

**PAN One's own sync divisions.** `PanOneParams.h` has the same table a
modulator had, with "1bar" as four quarters. The instrument receives the
signature on the play head now and ignores it. The same relabel the modulator
panel got would do, and it is 240 controls away from anything else tonight
touched.

**Two things round three found, both reachable and neither worth a fix in this
change.** A multi-file MIDI import sizes a clip with the bar the project is in
when the loop reaches that file, and the signature is adopted from the first
file that carries one, so dropping a 4/4 file and a 7/8 file in together rounds
the 4/4 file's clips to multiples of four quarters while the project ends up in
7/8 and they sit across bar lines. The tempo in the same loop has always
behaved this way, so it is pre-existing in shape and the comment on those lines
is honest about reading "the signature the project is about to be in"; the fix
is two passes, one to settle the signature and one to size the clips. And the
playlist's ruler and bar shading iterate once per bar across the visible range,
which a 1/32 project makes about 1100 `fillRect` calls a repaint instead of 35,
with the bar numbers overlapping because the label thinning tops out at 16.
Both are exotic, neither is a correctness fault, and both are reachable because
the signature is accepted.

**A bar|beat position field somebody can type into.** `Meter::quartersAt` and
`Map::quartersAt` exist and are tested and have no caller: the readouts are one
way today. The inverse is written so that the field can be built without
anybody having to work out what "2|1" means in 7/8 again.

---

## 2026-11-07: punch recording, and the crossfade that must not touch the punch

### Status: merged

Pull request **#73**, squash merged as `fdb3d1e` on 2026-11-07. The `tests` job,
`ubuntu-latest` and `windows-latest` were all green on the head that merged, and
macOS was still building, which is the case the nightly rule allows for. The
release notes went in behind it.

Punch in and punch out recording has been deferred on eight separate nights:
10-08, 10-13, 10-15, 10-21, 10-22, 10-27, 10-28 and 11-06. Every entry says
the same thing in slightly different words, and the 10-21 entry says it
best: the thing it actually needs is a published answer to what happens to
the audio already on the track, because recording here finds an empty track
rather than punching into an occupied one, so a punch take would sum with
the performance it was meant to replace. That entry named the two things to
read before choosing, Pro Tools' playlists and Reaper's "trim content behind
media items", and asked for a night of its own. This is that night.

### What was looked at

The `dsp-researcher` agent was sent at the published specifications rather
than at anybody's recollection of them. It came back with Avid, Steinberg,
Apple, PreSonus, Ardour, Cockos, Magix and Audacity, and with a list of what
it could not retrieve, which is below and matters as much.

### The blocking question, answered

**No shipping studio sums a punch take with the material underneath. Not
one.** Summing is not one of the three candidate models the earlier entries
named; it is a fourth thing that nobody ships. The three real models all
exist, in different studios:

| Studio | What happens to the audio underneath |
|---|---|
| Logic Pro | A take folder. `Overlapping Track Recordings > Audio > Cycle Off` offers exactly Create Take Folder, Create Track, Create Track Alternative |
| Pro Tools | A playlist lane, plus a continuous parent file. "Recording with QuickPunch is nondestructive" |
| Ardour | `Layered` by default, where the new region is opaque and only the top layer plays; `Non-Layered` trims the regions underneath |
| Cubase and Nuendo | A project wide choice of `Keep History`, `Cycle History + Replace` and `Replace`, where replacing is of overlapped *events* and not of files |
| Studio One | Non destructive, and auto crossfaded at its edges with the existing event |
| Reaper | Layered takes by default; trimming is the opt in named "tape mode" |

The decisive quote for the trim model is Ardour's rather than Reaper's, and
that is a correction to what the 10-21 entry assumed. Ardour publishes the
model completely, including the reversibility: existing regions are trimmed
"so that there are no overlaps", and this "does not affect the previously
recorded audio data, and trimmed regions can be expanded again at will."
(The Ardour Manual, *Track Modes*.) Reaper's own user guide chapters on
punch recording are unreachable: the PDF's text extraction stops inside
chapter 1, the Cockos wiki now serves a content free stub, and the forums
are behind a script gate. So Reaper is cited here only for the fact that
trimming is called "tape mode" and is opt in, which comes from Cockos' own
Quick Start Guide. The backlog named the less authoritative of its two
sources, and the research found the better one.

Worth keeping from Apple, because it is the strongest single statement:
Logic's **MIDI** list carries `Merge`, `Overlap` and a whole `Replace`
submenu, and its **audio** list carries none of them. The studio that models
overlapping recordings most thoroughly offers merge semantics for MIDI and
deliberately does not expose them for audio.

Three things the studios agree on, which are therefore standard rather than
a choice:

1. The punch must not sum with what is underneath.
2. The audio file underneath is not modified. Every default is non
   destructive, and where destruction exists it is a separately named mode
   documented as irreversible: Pro Tools `DestructivePunch`, Reaper's tape
   mode, Audacity's punch and roll. Ardour has no destructive mode at all.
3. The join wants a crossfade, and the studios that automate it do it
   without asking.

### What was chosen, and why

**Candidate (b), the take folder, through the comp that is already here.**
`CompModel.h` is already "which take is heard where, and the equal-power
crossfade at each join", already in seconds rather than beats, and already
survives a tempo change. A punch is exactly a three segment comp: the
original up to the punch in, the new take across the punch, the original
after the punch out. `Clip::compSpans` already turns that into reads and
`pushArrangement` already turns those into `AudioClipRT`, so **the export
gets the punch for free**, which is the same argument `CLAUDE.md` already
records for comping, and the reason this is the cheap model here rather than
merely the popular one.

The other two were rejected on the sources. Candidate (a), a destructive
trim, is what every manual warns about, and Avid's own documentation of
`DestructivePunch` is the best argument against it: it needs every file to
start at sample 0, needs each file to be at least as long as a preference
setting, and needs a `PREPARE DPE TRACKS` consolidation pass first, because
writing in place into an existing file requires the file to already
physically cover the punch range. Candidate (c), the non destructive trim,
is well specified by Ardour and would need a second parallel mechanism here
alongside the comp, for a result the comp already produces.

### The detail that would have been got wrong, and is the point of the night

**The crossfade lies entirely outside the punch range, in the old material.**
From the Pro Tools Reference Guide v6, Chapter 14: QuickPunch "writes a
pre-crossfade at the punch-in point (which occurs up to but not into the
punched region boundary)" and "a post-crossfade at the punch-out point
(which occurs after the punched region)".

So the geometry is neither of the two obvious readings. The pre-crossfade
*ends* at the punch in, the post-crossfade *starts* at the punch out, and
the punched region is left intact end to end:

```
      pre-crossfade              punched region             post-crossfade
  |<---- length ---->|                                  |<---- length ---->|
  ====================+==================================+====================
                   punch in                           punch out
   (old material)                (new material)              (old material)
```

`CompModel.h` centres its crossfade on the join: `CompSpan::fadeIn` and
`fadeOut` are half widths either side of a boundary, which is right for a
comp between two takes of the same performance and wrong for a punch. A
centred fade attenuates the first and last few milliseconds of the take that
was just punched in, and the attack is usually the reason somebody punched.
Avid's own advice warns against exactly this: set a crossfade "to prevent
clicks and pops without removing essential audio".

The fix needs no change to the comp model at all. **Put the comp boundary
half a crossfade before the punch in, and half a crossfade after the punch
out.** The centred window then lands in [punch in minus a width, punch in],
which is the published geometry, and the new take is at full gain for every
sample of the punch. It is also robust to the comp model narrowing a join
where there is no room for it: narrowing only shortens the fade and finishes
it earlier, so the take is still at full gain across the whole punch, and
what gets consumed is old material before the punch in, which is what Avid
describes anyway.

### Capture the whole pass, present only the punched span

Unanimous, and it is what makes the geometry above possible at all. Avid:
"Pro Tools begins recording a new file when playback begins, automatically
generating clips in that file at each punch in/out point", and "the complete
audio file appears in the Clips List along with the QuickPunch created
clips". Logic captures "approximately one bar before the punch-in locator"
and says why: "This allows the start point of the region to be adjusted
later, enabling you to hear the lead-in, if desired."

Three published behaviours depend on it and none is available without it:
the pre-crossfade needs new take material in a span the user did not punch;
dragging the punch open afterwards needs something to reveal; and not
starting or stopping the recorder mid pass is what gives Pro Tools
"instantaneous monitor switching on punch-out" with no dropout. That last
one maps straight onto this project's rule that the audio thread must not
allocate: open the file when the transport rolls, never at the punch point.

The happy consequence is that **the engine needs no change**. The recorder
here already writes the whole pass, and `RecordAlign.h` already lands it. A
punch is entirely a question of where the take goes and what the comp
selects, which is why this lands as arithmetic plus one branch in
`finishAudioRecording` rather than as a new record mode in the device
callback.

### The crossfade length: two published figures, and a choice between them

The 10-15 entry's note that Avid "suggests 10 ms for its punch crossfade" is
correct, and the source is now pinned. It is not the Auto Region Fade
preference: it is `Quick Punch/Track Punch Crossfade Length`, under Setup >
Preferences > Editing, Fades. Avid's current user guide says "10ms is a good
starting point". The Pro Tools Reference Guide v6 said "A good
general-purpose crossfade length for punches is 4 milliseconds". Audacity's
punch and roll publishes 10 ms as its actual default. Avid publishes no
default and no range for the preference itself, which was looked for and not
found.

So 10 ms is a choice between two published suggestions rather than a
specification, and it is recorded as such in the header. It is used as the
folder's `crossfadeMs` for a punch, where the existing comp default would
otherwise apply.

One more figure from the same v6 page, kept because it is a specification in
its own right and is deliberately not implemented tonight: with the written
crossfade set to zero, "Pro Tools always executes a 4 millisecond 'monitor
only' crossfade (which is not written to disk)". That is a real published
floor on the monitor path and this studio's monitor path is the one with the
compensation exemption on it. Noted below as left for later.

### The punch range: locked to the loop locators, which is a published default

Two camps. Cubase, Logic, Ardour and Sequoia all have a dedicated punch
locator pair. Pro Tools, Studio One and Reaper use the ordinary timeline or
loop selection: Reaper's record mode is literally named `Time selection auto
punch`, and Studio One's Auto Punch procedure sets "the Left Locator" and
"the Right Locator", which are the same two locators its loop recording
uses.

Cubase has both, and its default is the one taken here: "The punch in
position is locked to the left locator position and the punch out position
to the right locator position", with a `Lock Punch Points to Locators`
toggle that makes them independent. So **the punch range is the loop range**
for now, which is Studio One's behaviour exactly and Cubase's out of the
box, and it means no new persisted range, no new ruler lane and no new
dragging. Unlocking it is the obvious next step and is recorded below rather
than half built.

Ardour's one sided punch is worth having and is cheap: "In only" records
"from the In marker on, without an end boundary" and "Out only" records
"until the Out marker, without a beginning boundary". Both are in the
arithmetic tonight.

### Loop and punch together

Allowed, following the two studios that publish a behaviour and agree on it.
Cubase in cycle mode: "recording is stopped at the punch out position and
resumed at the punch in position", and under `Cycle History + Replace` "all
takes from the current cycle recording are kept". Logic: on each pass "only
events or audio that falls within the area defined by the autopunch locators
is recorded", and cycle mode "allows you to practice as many times as you
like before performing the final take". Pro Tools forbids the combination,
and its courseware lists "Loop playback not available" as a QuickPunch
disadvantage, but that is one against two and the two agree on the meaning:
every pass punches the same span and the passes become takes. That is what
the take folder here already does with loop passes.

### What was rejected, and why

- **Summing the punch with what is underneath.** Nobody ships it. It is the
  current behaviour by accident rather than by choice, and it is what this
  night exists to replace.
- **A destructive punch.** Rejected on Avid's own documentation of what it
  costs, above. No studio makes it the default and Ardour has removed it.
- **Candidate (c), the non destructive trim.** Well specified by Ardour and
  genuinely good, but it needs a second mechanism parallel to the comp for a
  result the comp already gives, and it would not get the export for free.
- **A dedicated punch locator pair, tonight.** The majority of the
  professional tools have one and it is the better end state, but Cubase's
  default and Studio One's only behaviour are both "the loop locators", so
  shipping that first is following a published default rather than cutting a
  corner. Deferred deliberately, with the unlock named.
- **Centring the crossfade on the punch point.** The intuitive reading, and
  it is wrong against the only published statement of the geometry. Recorded
  as rejected because it is what a later night would otherwise "simplify"
  the shifted boundaries into.
- **A Pro Tools style parent clip in a clip list.** The whole pass file is
  written and adopted, which is what matters, but exposing the parent file as
  a separate browsable object is a different feature and not one anybody is
  short of here.
- **Reaper as a source for anything but two option names.** Its punch
  chapters, its trim behind section and its overlapping items section are all
  unreachable, and the wiki is gone. Flagged so a later night does not spend
  the time again: Reaper's user guide PDF truncates after chapter 1 through
  the fetch tool, not merely before the MIDI editor chapter as the 11-05
  entry found.

### What could not be sourced, named as such

- A published default or range for `Quick Punch/Track Punch Crossfade
  Length`. Looked for in four Avid documents.
- Pro Tools' default pre-roll and post-roll values, and whether they default
  to enabled.
- Which `Overlapping Track Recordings > Audio` option Logic defaults to.
- Cubase's pre-roll and post-roll *units*, which two versions of the manual
  decline to state.
- Studio One's punch crossfade length, which the manual says is "very small"
  and does not quantify.
- What happens when a loop range and a punch range are both active, in
  Studio One, Ardour and Reaper.
- The audio version of Avid's "Punch Recording Over a Specified Range"
  topic. Only the MIDI one was reachable, so the rule that nothing is
  recorded before the punch in point is quoted from the MIDI page and is
  unverified for audio. It does not matter here, because this design captures
  the whole pass deliberately, but it is not to be cited as an audio source.

### What the audit found, and it was the whole value of the night

The `auditor` agent was sent at the crossfade geometry, which is the load
bearing claim. It found the geometry sound and found the fault one level
below it: **the geometry was being handed material measured from the wrong
place, so the ordinary punch produced silence where the line used to be.**

A pass's position inside a folder is seconds from the folder's start, and a
folder's start is its clip's start. The window measured it from where the
transport rolled, which is right for an ordinary recording because the clip
is created at the first pass's own position, and wrong for a punch because
the clip is already somewhere else and the transport rolls in a bar before
the punch. The take was placed along the folder by the distance between the
two origins. `buildCompSpans` then clamped its read to nothing, and the
punched bars went silent in both playback and the bounce, while the window
reported "Punched in over bars 5 to 7. The rest of the take is untouched."
Where the pass was long enough to cover the region anyway, it played three
bars of the wrong part of the performance at full level with a clean 10 ms
crossfade either side of it.

**The lesson is about where the line was, not what it said.** The branch had
462 lines of tested header and 710 lines of test either side of one untested
line in `MainComponent.cpp`, and that line was the only one that was wrong.
`Punch.h` was right and `PunchTest.cpp` was right, and the test encoded the
correct model of where a take sits, so it could not see the window disagreeing
with it. The arithmetic is now `Punch::placePass`, in the header, and the test
states the property rather than the algebra: a sample played at a beat ends up
at that beat. The algebra is what was wrong.

Five more, all of them ordinary things a player does.

- **Stop halfway through a punch** and the rest of it was handed to a take
  with no audio in it, so the second half of the phrase was replaced with
  silence rather than kept. The punch now reaches only where the clip is and
  where the pass is.
- **The punch range was not latched** when recording started. The ruler is
  live while the transport rolls, so dragging the loop during a take decided
  what the performance replaced, and switching Punch off mid take laid the
  pass over the old one and summed with it, which is the fault the night
  exists to remove. `CLAUDE.md` already states this discipline for the record
  alignment figure, "the way Ardour refuses an alignment change while a
  `DiskWriter` is running".
- **A looped punch gave every pass after the first no lead in**, because that
  is where the transport wraps to, so the join in front of the punch could
  only be a butt join, and `punchTake` punches the last pass. A punch
  therefore does not loop, which is the call Pro Tools makes the same way
  round. See below for what allowing it properly needs.
- **Punching into an already comped folder changed joins the producer had
  made.** A folder carries one crossfade width for all of its joins and a
  punch needs that width to be the one its boundaries were shifted by.
  Measured on a three pass folder set to 40 ms, an untouched join came back
  at 2 ms. Refused now, and the reason is in `Punch.h`.
- **`TakeFolder::longestSeconds` counted how long each take is, not where it
  sits**, which its own comment has always claimed it did. The two agree for
  a loop recording, where every pass starts at the folder's start, which is
  why nothing had noticed. A punch is made of passes that start later than
  the folder, so the tail of one sat past the end of the folder where the comp
  cannot reach it.
- **The Punch button lied after File > New and after opening a project.** Both
  paths latch the loop range without going through the branch that refreshed
  the button, so punch could be on with the button dark and the record button
  punching unannounced.

The audit also found two stale claims in this very entry, which were written
before the branch had finished and had stopped being true. They are corrected
in place above and below. That is the pattern `CLAUDE.md` names twice, and a
decision record is as able to drift as a comment.

### Mutation testing

Thirty three deliberate breakages of `Punch.h`, each compiled with the
sanitizers exactly as `Tests/run.sh` has them, because a harness weaker than
the real test run has already misled an audit on this project.

**Thirty two caught, one survived**, and the survivor is established as a
genuine no-op rather than a gap. Among those caught: the real fault above,
reproduced deliberately as "measure from the roll in rather than from the
clip"; the centred crossfade, which is the intuitive reading of the geometry;
the shift in the wrong direction at each end; both ends of the reach clamping;
`applyTo` not setting the folder's width, and setting it in seconds instead of
milliseconds.

The survivor is the `std::isfinite` guard on the requested crossfade width.
Removing it changes nothing, because a NaN reaches `std::max (0.0, x)` as
nought (the comparison is false and the first argument comes back, which is
the subtlety `normaliseCompSegments` already has a paragraph about) and an
infinity is caught by the first `std::min` after it. It is kept because it
says what it means, and it is marked in the header as a deliberate no-op.

An earlier run had four survivors. Two were the `std::max (0.0, ...)` floors
on the width caps, which the reach clamping had made unreachable three lines
further up: they were deleted rather than defended, since two no-ops guarding
an invariant that is stated directly above them are worse than neither. The
fourth was the folder's start being dropped from the reach, which needed a
punch beginning before the clip, played by a pass that began 5 ms before that:
measured from the wrong one, the only width the folder has comes back at 5 ms
instead of 10. There is a test for it now.

### Deliberately left for later

- **Unlocking the punch range from the loop locators**, which is Cubase's
  `Lock Punch Points to Locators`. `Punch::Range` already takes a punch as
  two numbers and carries Ardour's one sided cases, so this is a persisted
  pair and a ruler lane and nothing else. `Project::punchRange` is the only
  thing that assumes the pair.
- **A lead in for every pass of a looped punch**, which is what allowing loop
  and punch together needs. Cubase and Logic both allow the pair and agree on
  the meaning, each pass punching the same span into a folder of takes, so
  this is the better end state and the research is already done. What it needs
  is in the recorder rather than in the punch: a pass after the first begins
  where the transport wrapped, and the audio in front of it is the tail of the
  pass before, which `RecordAlign.h` deliberately leaves in that pass's own
  file rather than duplicating. Until that changes, a punch does not loop.
- **The 4 ms monitor only crossfade** at the punch boundaries, from the v6
  Reference Guide: with the written crossfade set to zero, "Pro Tools always
  executes a 4 millisecond 'monitor only' crossfade (which is not written to
  disk)". It belongs on the monitoring path, which is the one with the delay
  compensation exemption on it, and it is a real published behaviour rather
  than a nicety.
- **Post-roll, and Cubase's prerequisite for it.** Post-roll has no meaning
  unless the transport stops by itself, which is why Cubase's own procedure
  begins "Activate Stop after Automatic Punch Out". Worth keeping together
  when either is built. Note that the lead in built tonight is the roll back
  half of pre-roll and not the whole feature: there is no pre-roll amount to
  set, and Cubase treats "roll the transport back" and "keep a buffer of input
  before the record point" as two separate published features.
- **Punching into a clip that is already comped**, which is refused tonight
  for the reason above. It wants a crossfade width per join rather than one
  per folder, which is a change to `CompModel.h` and wants its own night.
- **A width per join would also make the punch's guarantee permanent.** It
  holds at the moment of punching rather than for ever: `Project` already has
  a `setCompCrossfadeMs`, with no caller outside itself today, and the day
  anything wires a control to it, widening a punched folder takes the fade
  back into the punch. Measured at 1.8 dB off the attack at 50 ms where 10 was
  asked for.
- **Punching more than one input at once.** `finishAudioRecording` is called
  per input, with the armed track for the first and a track found empty for
  each of the rest, so only the first player's part can be punched. Right for
  the case somebody is in, and worth knowing before tracking a band with
  Punch left on.

---

## 2026-11-06, later the same day: the question nine days of audits had not asked the tuner

The entry below records the tuner merging, and that its audits "cost more than
the building did". They did, and they were still missing two faults, which this
session found by picking the branch up to merge it and auditing it once more
before doing so. Both were already in `main` by the time the audit reported,
because another session merged #61 while this one was working on it. So this is
a fix on top rather than a change to an unmerged branch, which is the honest
framing and also a note about two sessions working one branch.

The question neither earlier audit asked, and it opens both faults: **what is
the real interval between readings, and what happens if the pitch is moving
periodically rather than monotonically.** Every signal in the test was steady
or moving one way.

### Fault one: the gate's criterion is a rate, and it divided by a constant

`Analyser` shows a number once the pitch is moving slower than 1.3 cents a
second. The span it divided by was `(frames - 1) * frameSeconds`, configured by
the caller, and the header was emphatic: "this is the one figure in here the
caller has to get right".

The caller was getting it wrong. `TunerPanel` passed the nominal tenth of a
second at every sample rate, and the real interval is

    spent + max (nominal - spent, 3 * spent)

because above 48 kHz a reading costs more than the whole nominal interval and
the duty cycle takes over. Against the reading costs already recorded below,
the real interval is 100 ms at 44.1 and 48 kHz, **192 ms at 96 kHz** and
**788 ms at 192 kHz**. So the gate was told 0.1 when the truth was 0.192 and
then 0.788, and every rate it reported, `movingCentsPerSecond` included, was
1.92 and then 7.88 times too large.

Three things worth keeping:

- **The direction was the safe one**, which is why two audits passed it. An
  overstated rate makes the gate stricter, so the cost was a player waiting
  0.4 s longer at 96 kHz and 0.8 s at 192, and nothing read wrong. It is still
  a fault, because the sign was all that protected it: anything that ever made
  the real interval shorter than the nominal, a more responsive needle or a
  faster machine, opens the gate early and reads sharp, which is the exact
  failure the gate exists to prevent.
- **The test could not see it.** It set `frameSeconds = 1 / fps` and then
  advanced the signal by `frameSeconds * sampleRate`, so the configured figure
  and the real one agreed by construction in every case it swept. A test that
  derives its input from the parameter it sweeps is sweeping nothing.
- The pacing lived in the window, where nothing tests it, which is the shape
  `CLAUDE.md` already records twice for the record alignment.

`process` now takes the elapsed seconds per call and sums the intervals in its
window, so the span is measured instead of assumed.

### Fault two: a sampling of the pitch cannot see a modulation at its own rate

The gate reads the spread of the last four readings. Those readings are a
sampling of the pitch, and a sampling at a fixed interval is blind to any
modulation whose period divides that interval: every reading lands at the same
phase, the four agree to a hundredth of a cent, and the display opens bright and
settled on a note moving by tens of them.

Measured on what shipped, a 220.000 Hz note with a 20 cent vibrato at the
reading rate: **19.6 cents sharp**. A singer would flatten a correct note by a
fifth of a semitone on the strength of it. The turning points of a vibrato are a
second way in, because there the pitch really is momentarily still.

And the reading rate is where it should not be, because of the duty cycle:
8.5 a second at 44.1 and 48 kHz, which is the top of the vibrato band, 4.5 at
96 kHz, which is the middle of it, and 1.1 at 192 kHz.

**What was tried, with the measurements, so nobody re-derives it.** The sweep is
the vibrato band at depths of 2, 5 and 20 cents; worst displayed error and how
many readings were shown at all:

| | worst shown | readings shown |
|---|---|---|
| fixed interval, one agreement (what shipped) | 15.7 cents | 336 |
| dithered interval, one agreement | 19.4 cents | 49 |
| fixed interval, three agreements | 15.7 cents | 312 |
| dithered, three agreements (the fix) | 4.9 cents | 14 |
| dithered, two agreements | 4.9 cents | 23 |
| a fixed `1 + jitter/2` multiplier instead of a draw | 16.5 cents | 252 |
| a twelve times weaker dither, three agreements | 4.8 cents | 86 |

The lesson is the first two rows. **Dithering the interval alone makes the
worst reading worse**, which was not the expectation: it shows far fewer
readings and the one it eventually finds is a worse one, because the gate is
re-evaluated on every reading and only has to be fooled once. And asking for
three agreements alone does nothing at a fixed interval, because the
coincidence repeats by construction. Neither half is worth anything without the
other, and knowing that needed all four corners measured rather than two.

The wider sweep, three seeds, three phases, twenty one rates and six seconds a
run, which is too slow for a suite that runs on every push:

| reading cost | device it corresponds to | worst shown |
|---|---|---|
| 9 ms | 44.1 kHz | 4.9 cents |
| 48 ms | 96 kHz | 5.0 cents |
| 197 ms | 192 kHz | **18.5 cents** |

**So it is not fixed, and the headers say so in those words.** What is shipped
is a tuner accurate to a fraction of a cent on a note held steady, which is how
a tuner is used, and foolable by a deliberate vibrato, more easily the higher
the sample rate is set.

The real fix is the decimation the entry below already wants for a different
reason. This is a second and larger reason for it: a fixed analysis rate well
above the vibrato band is the one thing that makes the sampling unable to alias
with a vibrato at all, at any device setting. The filter specification is still
the first piece of work.

### What was built

- **`Tuner::Pacing`**: the duty cycle, the dither, and the cost table they were
  measured from. Two lines in `TunerPanel.h` before, where nothing could test
  them, which is what produced fault one.
- **`GateSettings::holdFrames`**, three, with the table above as its whole
  argument. Nearly free on what the gate is for: on a settling pluck the rate
  falls monotonically, so once satisfied it stays satisfied and the cost is two
  more readings. The display opens at 1.70 s instead of 1.50 at ten readings a
  second, and the reading when it opens is better rather than worse, 0.168
  cents sharp instead of 0.284.
- **`GateSettings::stallFrames`**, which throws a window away rather than
  measuring across a gap far longer than the caller's pacing.
- **`Tuner::requiredRingCapacity` and `studioRingCapacity`**, so the ring's
  capacity requirement is arithmetic rather than prose. The two numbers it
  relates used to meet in `AudioEngine.cpp`, where no test can compile them
  together, so halving the constant to a figure that still looked generous
  would have started accepting torn snapshots silently.
- A pass with no new audio no longer re-analyses the buffer it already
  analysed, which mattered once several readings had to agree: two of the three
  could have been re-reads of one buffer.

### What the audit of this work found

A fresh auditor over this session's own commits, per the rule that the auditor
must not be the author, and it earned its keep immediately: **the bound added
for the stall case did nothing at all.**

The panel computed one interval and handed it to both sides of the comparison,
`setFrameSeconds (hop)` and then `process (..., hop)`, against
`gap > stallFrames * frameSeconds`. With both equal to `h` and `stallFrames`
clamped at two or more, the test is `h > 4h`: false for every positive `h`. The
one line meant to protect a window was the line disabling it, and the comment
above it claimed the opposite. Measured by the auditor: four readings on a
steady note, a ten second gap, and two readings later the display opens settled
on a string being turned at five cents a second, reporting the movement as one.
`setFrameSeconds` is called after `process` now, so the bound is scaled by the
previous hop.

Three more from the same audit:

- **The bound was tested against the clamped gap.** The clamp caps a gap at ten
  seconds, so once the bound passed ten, which four times a three second
  nominal does and a loaded 192 kHz machine reaches, no gap of any length could
  cross it. It reads the raw figure now, written `! (gap <= bound)` so a gap of
  NaN counts as a stall rather than as no time at all.
- **`Pacing::expectedHop` was dead code and a trap.** A caller using it and
  then sleeping for `nextWait` takes two draws from the generator and tells the
  gate an interval it never waited. Removed rather than documented.
- **Eleven quoted figures in the new headers were not figures the repository
  produced.** Most came from the wider sweep rather than the one the test runs,
  one was a 192 kHz measurement labelled as 96 kHz, one comment claimed the
  printed output showed the opposite of what it showed, and the ring comment
  still named the constant the same commit had replaced. All corrected against
  the test's own output. This is the fault `CLAUDE.md` names and not a tidiness
  matter: a header with a plausible wrong number in it is how somebody spends a
  night tuning the wrong parameter.

### Mutation testing

**Sixty two deliberate breakages across three runs**, each compiled with the
sanitizers `Tests/run.sh` uses, because a `-O2` harness reports gaps that are
not there and hides the ones that are.

The first run was 34, of which 25 died. Four survivors were real gaps, each
closed and each closure confirmed by re-running the mutation:

- **Replacing the spread across the window with the difference between its
  ends** survived, as it had survived the branch's own audit. It needed a check
  of its own and could not be left to the vibrato sweep: the two criteria are
  identical on any pitch that only goes one way, and every other signal in the
  file is monotone or steady. A vibrato whose period divides the window puts
  both ends on the same phase while the readings between them are twenty cents
  away, which reaches it deterministically.
- **Removing the floor that keeps a wait positive** survived, because nothing
  fed it the one combination that drives the base negative: no duty multiple
  and a reading costing more than the nominal.
- **Tightening the nominal's clamp from ten seconds to one** survived, because
  nothing tested a nominal above a second, which is the 192 kHz case.
- **Lowering the largest-block bound** survived, because the requirement is
  recomputed from the same constant and the check stayed self-consistently
  satisfied. A check whose bound is computed from the constant it is checking
  is not a check, which this file already records from the 10-29 night. Both
  hardware bounds are pinned with their reasons now, which is the only thing a
  test can do about a constant that describes the world.

The two faults the audit found were then written as mutations as well, and both
die: the bound against the clamped gap, and the bound written `>` so NaN slips
through.

**One shape is worth keeping from the third run.** The hold counter is zeroed
in four places, and they are not four independent guards: each is followed by a
push onto an empty history, so the clear that happens while the window is
filling zeroes it again on the next reading. Remove any single one and nothing
changes. Remove the filling one together with either the silence or the stall
one and the counter survives the clear, so the first full window after any
silence or stall already satisfies the hold and the hold becomes one agreement
for every note after the first: only the first note of a session behaves as
documented. A sweep cannot see that, which is why the sweep added for fault two
did not: a sweep measures how often something wrong is displayed, and this
changes how soon something right is. The check that catches it counts the
readings a second note needs. The header now says which of the four clears is
load bearing, so that tidying three away cannot leave the wrong one.

Remaining survivors, each a provable no-op and recorded as one: any single
clear; the silence and stall clears together while the filling one stays; the
clear in `reset`; `stallFrames = 1`, which `configure` clamps to two; and
`holdFrames` clamped to zero rather than one, which is identical behaviour
because a counter is never below zero.

### Deliberately left for later

- **Decimating the tap to a fixed analysis rate.** Wanted for two reasons now,
  and the single thing that would most improve this tuner. The filter
  specification is the first piece of work, as the entry below says.
- **The reading cost table and the tear rate figures are still not reproducible
  from anything checked in.** `CLAUDE.md` names `*Probe.cpp` as the mechanism
  for exactly this and there is no `TunerProbe.cpp`. These figures are load
  bearing: they set the duty cycle, which sets the reading rate, which decides
  the whole vibrato result.
- **Two agreements against three.** The suite's sweep cannot tell them apart,
  4.9 cents and 23 readings against 4.9 and 14. Three comes from the wider
  sweep. If waiting ever matters more than those 9 extra readings, two is
  defensible and the measurement is above.
- **Six readings before anything is displayed is 5.4 s at 192 kHz**, which is
  the reading cost rather than the gate. Decimation fixes this too.

---

## 2026-11-06: the tuner merged

Pull request **#61** is squash merged as `2745fcd`, and the release notes are in
behind it as **#69**. All four checks were green on a head that was up to date
with `main`: the tests job and all three platform builds.

Two things about how it got there are worth keeping.

**It took two sessions and a week of wall clock, because one of them was cut
off twice.** The first was cut off after the arithmetic landed, and the branch
sat as a draft overnight; the second finished the wiring and then stopped
against a spend limit with the audit of its own fixes still running, and
resumed a week later to find later nights had carried the branch forward,
merged `main` into it, and run a second audit over it. Nothing was lost,
because every milestone was pushed. That is the whole reason the "save as you
go" rule is in the prompt, and this is the clearest case of it paying so far.

**The audits cost more than the building did, and were worth it.** Between
them they found an estimator that reported a confident octave down above its
search ceiling, a gate whose accuracy depended on how often the display asked
it for a reading, a constant naming B6 that was below B6 so no sweep ever
tested that note, a display that would hold a dead note for ever after an
interface was unplugged, a modal window that would have taken the transport and
the mixer with it, a thread that would have spun a core at 192 kHz, and a
dozen comments that said more than the code did. Eighty eight deliberate
breakages were run against the test, eleven of which it did not catch at first.
None of the faults was in the arithmetic of the paper. Almost all of them were
in the half nobody had thought to doubt.

### Not released

A release was not cut. The change is user visible and all three platforms
built, so it could have been, but what is waiting is now three nights of
features and several hardening passes, and the standing question at the top of
this file asks for the `release-manager` agent over the whole span rather than
over one change. A session resuming into a spend limit is not the session to
do that. It is the next obvious piece of work on this repository and it is
worth more than another feature.

---

## 2026-11-05: selecting more than one note, and what a group drag must not deform

### Status: merged

Pull request **#67**, squash merged as `6ec29af` on 2026-11-05. All four CI
jobs green on the merged head: `tests`, `ubuntu-latest`, `windows-latest` and
`macos-latest`. The release notes went in with it rather than being written
afterwards.

The merge went through the API first time, which is worth recording next to
the 11-03 entry's warning that it took six attempts and gave six wrong
reasons. Nothing was done differently: `main` still has no branch protection
and no rulesets, so that entry's advice stands, which is to check the refs
before believing a failure.

One note for whoever picks the next piece of this up. The platform builds only
start after the `tests` job finishes, and a new push cancels the whole run, so
pushing again while the builds are in flight leaves the component code
uncompiled on all three platforms with the run still showing green for
`tests`. That happened twice tonight and both times the cancelled jobs read as
"cancelled" rather than as failures, which is easy to mistake for a pass. The
builds that matter are the ones on the head that is being merged.

### What was looked at

The lane this night was the piano roll and the data model. Off limits by open
pull request: `Source/AudioEngine.{h,cpp}`, `Source/MainComponent.{h,cpp}`,
`Source/InputSource.h`, `Source/Tuner.h`, `Source/TunerPanel.h` and
`Tests/run.sh` (#61, the tuner), `Source/Fx/Svf.h` (#55),
`Source/Fx/BellMatch.h` (#66) and `Source/Envelope.h` (#65). `Source/Synth/`
and `Source/Fx/` are being built by hand and were left alone.

That ruled out most of what the backlog has been deferring. A time signature,
the biggest single gap in the studio, wants the engine for the play head and
the metronome accent and so is still waiting for a night when #61 has landed.
Stem export, clip gain and the render bounds question all live in
`renderOffline` or `renderAudioClips`. Punch recording reaches the engine too.

What was left is the thing the 11-03 entry already named as "the next thing
worth doing here": the piano roll edits exactly one note at a time. There is
`dragNote`, singular, and drag modes for moving, resizing and erasing one
note. There is no way to pick up a chord, no way to transpose a riff, no way
to move eight notes a sixteenth later, and no way to quantise part of a
pattern rather than all of it. A musician who builds patterns does those
things constantly, and every studio checked has done them for twenty years.
So this is the third of the three kinds of candidate the brief asks for at
once: missing, standard everywhere else, and a workflow step that takes more
actions here than anywhere else. Eight notes transposed an octave is eight
drags here and one gesture in every other studio.

The 11-03 entry deferred it as "almost entirely untestable UI work". That
turns out to be wrong, and it is worth saying why, because it is the reason
this was buildable tonight. The hit testing and the mouse plumbing are
untestable UI. The part that will be silently wrong is not: it is the
arithmetic of moving a set of notes as a set, and it has exactly the shape
this project keeps getting bitten by. A group drag that clamps each note
individually at the top of the keyboard does not error, does not crash and
does not look broken. It flattens the top of a chord into a unison, and the
person who did it finds out later, by ear, with no idea which gesture did it.
That belongs in a header with no JUCE in it and a randomised test over
thousands of generated selections, and then the component is thin.

### What the research found

Full report from `dsp-researcher`, from the manufacturers' own manuals. Ten
questions were asked. Six have a published answer, four do not, and the four
are recorded below as this project's own choices rather than borrowed
authority, which is what `CLAUDE.md` asks for.

Published, with quotes:

- **A marquee selects by touching, not by containing.** Apple's own general
  selection chapter, Logic Pro 9 User Manual chapter 8: "All elements touched,
  or enclosed, by the selection rectangle (shaded area) are selected." Avid
  says the same of the Grabber tool: "if any portion of the rectangle touches
  a note (either its start or end point), the note is included in the
  selection." No manual anywhere says a note must be fully contained. Two more
  require one point inside: Avid's Selector tool wants the start point, and
  Steinberg's Score editor wants the notehead. Intersection is the only
  convention with explicit support.
- **Shift adds, and the same Shift removes.** Unanimous but for one studio.
  Live 12: "You can add the Shift modifier to add more notes to your current
  selection", and "You can also remove a single note from your selection by
  holding down Shift and clicking on it." Logic 9 for the marquee case: with
  Shift held, "the active selection status of the elements is reversed", which
  is a toggle over the rectangle rather than an add. Nobody documents a second
  modifier for toggling, so none was invented. FL Studio is the exception and
  uses Ctrl+Shift.
- **A group keeps its relative positions.** Steinberg, Moving and Transposing
  Note Events: "All selected note events are moved, maintaining their relative
  positions. Snap is taken into account."
- **At a limit the whole group stops, and breaking the shape is opt in.**
  Apple documents this exactly, for velocity: "If the velocity value of any of
  the selected notes reaches the minimum or maximum value (0 or 127), none of
  the notes can be adjusted further. You can override this behavior by
  pressing and holding Option while dragging", and then, naming the
  consequence rather than hiding it, "By overriding, the velocity relationship
  of this note to the other notes is altered." Ardour corroborates it from the
  other side: its shortcut list carries a separate "(allow mush)" variant of
  every transpose and velocity command, so the plain command does not mush.
- **Velocity on a group is additive, not scaling.** Apple: "When you edit the
  velocity of multiple notes, the relative differences in their velocity
  values are retained." Nobody documents multiplicative scaling as the default
  drag behaviour anywhere. Absolute, every note to one value, is a separate
  documented gesture: Apple's Option-Shift, FL's Shift and drag, Studio One's
  inspector.
- **Length on a group is relative too, with two distinct absolute variants.**
  Apple: "The relative differences between the lengths of the selected notes
  are maintained", then Shift for "the same end point for the selected notes"
  and Option-Shift to "make them all the same length". Those two diverge the
  moment the notes have different starts, and both are useful, so both are
  here. Studio One publishes the same three with different keys.
- **A duplicate lands immediately after the selection and becomes the
  selection.** Studio One: "The duplicated Event is always placed after the
  original Event, and it is automatically selected once duplicated", and
  explicitly not at the playhead. FL Studio's Ctrl+B: "The selection, or all
  notes if nothing is selected, will be duplicated to the right of the
  original selection." The second half matters: the copy becoming the
  selection is what makes three duplicates in a row build a chain rather than
  a pile.
- **A moved note wins over what it lands on.** Live 12: "If the new note
  overlaps with the beginning of the original note, the original note will be
  overwritten. If the new note overlaps with the end of the original, the
  original note will be shortened." The asymmetry is the rule: it turns on
  whether the covered note's start survives.

Not published anywhere, so chosen here and said so:

- **Whether clicking a note that is already selected keeps the selection.**
  Not one of the eight manuals states it, and it is the behaviour a group drag
  depends on entirely. It is forced by documented procedures that are
  otherwise impossible (Apple: "Select the notes, then drag either edge of one
  selected note", with the relative lengths maintained, which needs the other
  notes still to be there), so the selection is preserved. It is also not
  collapsed on mouse up, because a click to audition a note should not destroy
  a selection somebody spent a minute building.
- **Which note anchors the snap on a group drag.** Nobody publishes it. The
  grabbed note, because it is the only choice that puts the snap under the
  mouse, and because the clicked note is the documented reference in every
  other group operation. Earliest-in-selection is published by nobody and
  would make the same drag behave differently depending on which note was
  grabbed.
- **Whether a group drag snaps absolutely or relatively.** Both are named,
  first class modes, and there is no majority: Apple's "Snap Regions to
  Absolute Value", "When you move or edit an item, it snaps exactly to the
  nearest grid position", against "Snap Regions to Relative Value", which
  keeps "the same relative distance from their original grid positions";
  Steinberg's "Grid" against "Grid Relative", where "a moved event keeps its
  original position relative to the grid". Absolute is Apple's and
  Steinberg's default; relative is Ableton's: "Note movements also snap to an
  'offset,' based on each note's original placement relative to the grid."

  **Absolute is the default here**, and the reasoning is worth recording
  because this entry first said the opposite and said it for a reason that
  does not survive reading what absolute actually does to a group. Neither
  mode quantises a performance. In both, one delta moves every note and the
  group keeps its internal timing exactly; the modes differ only in where the
  GRABBED note ends up. Absolute puts it on a grid line and carries the rest
  along by the same amount, relative moves the whole group by a whole number
  of steps and leaves every note at its own distance from the grid. So the
  choice is between placing a group precisely and nudging it without touching
  its relationship to the bar, not between keeping a feel and destroying one.

  Absolute wins the default on two counts relative does not answer: it is
  what dragging a single note in this roll has always done, so no existing
  gesture changes under somebody's hands, and it is what Apple and Steinberg
  both ship. Relative is offered rather than dropped because it is the right
  answer for moving something played and left off the grid on purpose, which
  is the case absolute handles least well. It is on the Selection menu.

  The first version of this entry claimed relative was the default and
  justified it with "moving a played riff a sixteenth later should not also
  quantise it", which is true of both modes. The audit caught the entry still
  saying it after the code had been changed, which is exactly what these
  entries are for.
- **What a group at a pitch limit does on a drag.** Published for velocity by
  Apple, not for pitch by anybody. The same rule is used for both, which is
  the answer the velocity text and Ardour's command names both point at.

### What was rejected, and why

- **Ableton's one dimensional timespan selection model.** Live's structural
  selection is a time range: "Clicking and dragging in the MIDI Note Editor
  selects a timespan", and notes inside it come along. It is a real divergence
  and it is deliberately not followed: every other studio checked selects with
  a two dimensional rectangle, and a pitch axis is half of what a piano roll
  is for. Picking three notes out of a chord is impossible in a timespan.
- **A second modifier for toggling, separate from adding.** Documented by
  nobody. One modifier that does both is the published convention and
  inventing a second would be a key nobody coming from another studio would
  guess.
- **Ardour's select the range between two notes.** The only studio with it,
  and the modifier is not published in any readable form: the Ardour manual
  renders with its modifier key macros empty and the source is behind a
  sign in. Implementing it would mean choosing the key myself and implying
  Ardour's authority for it. Left out rather than half sourced.
- **Multiplicative velocity scaling, and compressing a selection toward the
  drag.** Nobody documents either as a drag behaviour. Scaling also fails to
  round trip through integers, so +20 then -20 would not return a pattern to
  where it started, which is the kind of quiet damage this project is supposed
  to refuse.
- **Steinberg's offline Transpose Setup and its "Keep Notes in Range".** It
  octave folds notes that would leave the range rather than clamping, which is
  worth knowing and is not support for a clamp. It is a dialog over a
  selection, not a drag, so it is a different feature and should not be cited
  for this one.
- **Reaper's behaviour, in all of it.** Deliberately absent. The Reaper user
  guide PDFs truncate before the MIDI editor chapter through the fetch tool
  and the wiki serves a stub, so nothing here is sourced from Reaper. Worth
  flagging for later nights: Reaper is the one studio where marquee and
  selection behaviour is configurable in preferences, so anything remembered
  about it is likely to be somebody's remembered configuration rather than a
  default.
- **Legato, deferred rather than rejected.** It is well specified and cheap
  once this lands: Live 12 extends or shortens each note to the next and "The
  last note gets extended to the end of the loop", and Bitwig's Make Legato
  treats a chord as a unit, which is the detail that stops a chord being
  chained into a scale. It is a named command in its own right rather than
  part of selecting, and Steinberg's own Legato topic could not be retrieved,
  so it wants its own entry. The group length arithmetic built tonight is what
  it will sit on.
- **Keyboard shortcuts, deferred by file lock.** Select all, arrow key nudge,
  arrow key transpose (Up and Down for a semitone, Shift for an octave, which
  is the strongest consensus in the whole research: Steinberg, Bitwig, Live
  and Ardour all publish it and agree) and Delete all need key handling, and
  the roll sets `setWantsKeyboardFocus (false)` so that typing plays notes.
  Routing keys to the focused view is `MainComponent`'s job and that file is
  open in #61. Everything tonight is therefore reachable by mouse, and the
  transpose and nudge amounts are in the header ready for the keys to call.
  That is a real limitation and it is written into the pull request rather
  than left for somebody to discover.

### What was built

`Source/NoteSelection.h`, no JUCE, holding the arithmetic: the marquee test,
the selection algebra, and every group edit as a transform over a note list
and a set of selected indices. `Tests/NoteSelectionTest.cpp` over it. Then the
piano roll grew a Select tool, a marquee, a group drag, a group resize, a
group velocity drag, and a Selection menu for the operations that are not
gestures.

### One rule runs through all of it

Every limit in the header is turned into a limit on the DELTA, once, over the
whole selection, and then one delta moves every note. Pitch, time, velocity
and length all work that way, and all four take their bounds against zero, so
a limit stops an edit and never forces one.

That phrasing was arrived at twice, both times by something failing. Writing
the test found that bounds taken from the group alone make a selection whose
top note sits above the ceiling come out transposed down by however far it is
over, as the answer to a request to move it sideways. Then the audit found the
same shape again in two places that had been left clamping each note on the
way out: a note arriving from a file shorter than a tick made a request to
shorten the group lengthen it, and a velocity arriving below the floor was
lifted on its own while the rest of the group stood still, which breaks the
one thing those modes exist to keep. The invariant is now the same sentence in
four places: a note that was inside its limits stays inside them, a note that
was already outside is never pushed further out, and nothing is clamped per
note on the way out.

### What the audit found

Nine findings, all fixed or recorded. The one that mattered:

**A single click on a note destroyed notes.** A press on a note begins a group
move from the moment the button goes down, and a bare click sends a mouse up
with no drag in between, so overlap resolution ran on a gesture in which
nothing had moved. Clicking a long note deleted a short one underneath it;
clicking the short one cut the long one back to meet it; with eight notes
selected, one click could delete unselected notes at eight pitches. Reachable
in two ordinary Draw gestures, because drawing a note over another deliberately
leaves the overlap. It was undoable, which was the only mercy. Resolution is
now gated on the pattern actually having changed, read off the notes rather
than off the pointer, so a two pixel drag that snaps to no change is a click
as far as the pattern is concerned.

**A selection survived an undo and pointed at different notes.** The first
`validateSelection` only truncated out of range indices, which is a range
check wearing an identity check's comment: an undo rebuilds the clips from
deep copies, so every index can still be in range and every one of them point
at a different note. Transpose then moved notes nobody had picked. The
selected notes themselves are remembered now and anything that does not match
drops the selection, because guessing which note somebody meant is worse than
losing a selection. The channel rack reaches a shared pattern the same way.

**`Move::beatsLimited` was wrong in 42 per cent of clamped moves**, measured.
It tested whether the answer landed near a bound, but a snapped answer sits up
to a whole grid step inside the bound, so real clamps went unreported and
plain snapping was reported as a clamp. It is computed against what the same
request does with the limits removed now, which is the only thing that tells
snapping and clamping apart, and the test pins it both ways.

The rest: the Selection menu captured a raw `this` where the quantise menu
beside it uses a `SafePointer`; `duplicate` tested indices against a list it
was appending to, so a stale index could come alive and the copies start being
copied; duplicating no longer resolves overlaps, because a duplicate is a
create rather than a move and resolving let it shorten one of the notes it had
just copied; the Select tooltip said Command on two platforms that have Ctrl;
and the snap submenu is named for moving, because a group resize snaps its end
absolutely the way the single note resize always did and does not read the
choice.

### Mutation testing

61 mutations in the first pass, 51 caught. Of the ten survivors, three are
genuine no-ops and seven were real gaps in the test, every one of them a
branch the generators could not reach:

- Clamping each note inside `applyMove` is a no-op, which is worth writing
  down because it is the headline fault the header exists to prevent. The
  delta is already guaranteed to keep every in-range member in range, so the
  per note clamp cannot bite. The meaningful versions of that mutation live in
  `planMove` and are killed hard: dropping the pitch ceiling's bound against
  zero fails over twenty thousand checks.
- `lower_bound` to `upper_bound` in `remapAfter` is a no-op, because indices
  present in the erased set are skipped one line above and the two bounds
  agree for every index that reaches it.
- Dropping the correction on the quotient's rounding in `snappedDeltaWithin`
  is very nearly a no-op: measured, it fires zero times in three million
  realistic cases and seven times in five million adversarial ones, with the
  phase pushed to a billion and the grid to two to the minus twenty. It is a
  real guard that nothing reachable from the roll can trip, and it stays
  rather than being deleted because the arithmetic that would have to be
  trusted instead is a rounded quotient.

The seven gaps, all now closed, are the more useful list, because each one is
a property the test claimed and did not have: that a move does not change a
note's length or velocity; that snapping takes the NEAREST step rather than
merely a feasible one; that absolute velocity clamps a value handed in from
outside; that the velocity floor is the one a file can carry, checked through
`midiVelocityToByte` rather than against the constant itself, so setting the
constant to zero now fails; that the two absolute length modes floor what they
are given; that no unselected note is left overlapping a selected one at the
same pitch, which is the post-condition the whole of `resolveOverlaps` exists
to produce and which nothing had asserted; and the two cases its generator
could never produce, two notes sharing a start and two movers inside one
victim.

The generators now plant what they could not reach: zero length notes, lengths
and velocities below their floors, and notes that start together. Each one of
those was a surviving mutation before it was planted.

Second pass after the fixes: 70 mutations, 63 caught. Five of those seven
survivors were real gaps and are closed, and the recheck confirms them caught,
so **68 of 70**. The five were: planting zero length notes did not pin the
branch that handles them, because inside a rectangle the span test and the
point test agree and come apart only at an exact edge, which random doubles
never land on, so the distinguishing cases are written out by hand instead;
the claim that nothing is clamped per note on the way out was untested for
time and pitch, because a per note clamp can only be seen through a note
already outside the clamp's own range and every note the generator made was
inside it; the velocity floor was checked through `midiVelocityToByte`, which
clamps, so the check could never fail and setting the floor to zero passed;
and a group velocity edit was not required to be monotonic, so a bound not
taken against zero went unnoticed.

The last of those is the lesson worth carrying: a check written against the
header's own constant cannot catch the constant being wrong. The floor is
checked against `midiVelocityFromByte (1)` now, which is `MidiTimebase.h`'s
own figure computed without reference to this header at all.

---

## 2026-11-03: quantise, and what a strength percentage is a percentage of

### Status: merged

Pull request **#64**, squash merged as `7ae88d9` on 2026-11-04. The `tests`
job, `ubuntu-latest` and `windows-latest` were green on the head;
`macos-latest` was still building, which is routine here and has not failed.
The release notes went in with it rather than being written afterwards.

Built across two nights: 11-03 did the research, the header, the test, the
mutation pass, the piano roll and the first two audit rounds, and was cut off
before finishing. 11-04 picked the draft up, ran the third audit round, fixed
what it found, wrote the notes and merged.

One note for whoever reads this next to the API rather than the web interface.
The merge took six attempts and the reasons GitHub gave were all wrong: the
pull request's record was stuck with `mergeable: null` and `mergeable_state:
"unknown"` for twenty minutes and never settled, and the endpoint refused with
"head branch is out of date" when the branch was strictly ahead of `main` and
`main` was the merge base, "head branch was modified" when the ref had not
moved for minutes, then 500 and finally 502. The 502 was returned **after the
merge had already been performed**, so the state to trust is the pull request
itself and the ref, not the response. There was never a review gate: `main`
has no branch protection and no rulesets. An earlier version of this entry
said the session was not permitted to merge, by analogy with #59, and that was
wrong. Check the refs before believing a failure here.

### What was looked at

The lane this night was editing and the data model: the engine and the window
were both off limits, because pull request #61 (the tuner) has
`AudioEngine.{h,cpp}`, `MainComponent.{h,cpp}` and `InputSource.h` open, and
`Source/Fx` is not clear either because #55 has `Svf.h` open. So anything
whose work is in the audio path waited.

| Candidate | Verdict |
|---|---|
| **Destructive note quantise** | **Chosen.** The studio has no way to move a played note onto the grid. `Groove.h` is the opposite job: it swings notes that are already on the grid, at playback, and leaves anything played off the grid where the performance put it. So a part played in live cannot be tidied at all, and that is one keystroke in every other studio. |
| A time signature | Deferred, and it is the biggest single gap found tonight. The studio is 4/4 everywhere: `SongLength.h` has `kBeatsPerBar = 4.0` as a constant, `MidiFileIO` writes a fixed 4/4 meta event, and the play head handed to plugins is a default-constructed `juce::AudioPlayHead::TimeSignature`. Nothing stores a numerator at all. Fixing it reaches the ruler, the metronome's accent, the loop end, the play head and the file format at once, and two of those files are in #61. It wants a night where the engine is free. |
| Multi-note selection in the piano roll | Deferred. The roll has draw and erase and no selection, so notes are edited one at a time, and that is worse than it sounds: there is no way to move or transpose eight notes together. But it is almost entirely untestable UI work, and quantise is the thing that needs the selection least, since every studio applies it to the whole clip when nothing is selected. Worth a night, and the quantiser built tonight takes a plain vector so it will slot straight in. |
| Stem export | Deferred: the render loop is `AudioEngine::renderOffline`, which #61 has open. |
| Clip gain on audio clips | Deferred for the same reason: it is read in `renderAudioClips`. |
| Destructive randomise, as part of quantise | **Rejected, deliberately.** Avid publishes a quantified definition and it would have been cheap, but `Groove.h` already humanises at playback, where it can be dialled while listening and turned off without having lost anything. A second, destructive humaniser would be two controls meaning nearly the same thing, and the destructive one is the worse of the two. |
| Logic's Q-Length and Q-Velocity | **Rejected**, and worth recording as a near miss. They read like "quantise the note end" and "quantise the velocity" and they are neither: both are percentages toward a **template region's** lengths and velocities, which is Logic's groove template feature. Building them under those names would have shipped Apple's name on a different feature. |
| Logic's Q-Flam | Rejected for tonight: it spreads the notes of a chord into an arpeggio, which is an arrangement idea rather than a timing fix, and Apple publishes no unit or range for it. |

### What was chosen

`Source/Quantise.h`: destructive quantise of stored notes, as an editing
action on a MIDI clip, with the grid, a strength, swing, a range gate, and a
choice of what moves. No JUCE, so all of it is tested.

### Where the behaviour came from

The `dsp-researcher` agent went to the manufacturers' own manuals. The single
most important finding is a negative one: **no manufacturer publishes an
equation for quantise.** Four publish the behaviour in words, and two open
source projects publish a numeric definition that agrees with them. So the
header says in its own comment which parts are quoted and which are this
project's decision, rather than implying an authority that is not there.

**Strength** is linear interpolation between where the note was played and the
grid, `new = old + strength * (grid - old)`. Nobody writes that equation, and
four sources describe exactly it:

- Avid, Pro Tools help, Additional Grid Quantize Options: notes are "moved a
  percentage toward the Quantize Grid", range 0 to 100%.
- Apple, Logic Pro User Guide, Quantize parameters (lgcp35029a2b): Q-Strength
  "determines how far a note or transient marker is shifted toward the nearest
  grid position", "100% results in full quantization, and 0% leaves the note
  ... at its recorded position".
- Steinberg, Cubase Plug-in Reference, Quantizer: Strength "determines how
  close the notes should be moved to the quantize grid", and at 100% "all
  notes are forced to the closest grid position".
- Rosegarden's manual is the most explicit of any source: each note "will only
  be moved that percentage of the distance toward its nearest grid line".
  Ardour's says "as a percentage of the nominal distance".

Ableton is the one that does not fit: Live's manual says Amount moves notes
"only by a percentage of the set quantization value", which read literally is
a percentage of the **step** rather than of the distance, and would overshoot
the grid. Taken as loose prose for the same thing, since the literal reading
is not a quantiser.

Steinberg's iterative quantize page states a property that falls out of
interpolation for free and is the best single discriminator against a "snap if
close enough" shortcut: "Repeated use moves them progressively closer to the
grid." Applying strength `s` twice leaves exactly `(1 - s)^2` of the original
offset, which is smaller than `(1 - s)` and never zero below 1. The test
asserts it.

**Swing** is the position of the offbeat within its pair, 0.5 straight,
0.6667 the third triplet, which is the convention `Groove.h` already uses, so
an edit and a playback setting cannot disagree about what a swing number
means. Apple's Q-Swing is on that scale and is quoted for it: it "alters the
position of every second point in the current quantization grid", "values over
50% delay the beats; values under 50% pre-delay (advance) them". Apple's own
named presets give six exact points on the scale, 50, 54, 58, 62, 66 and 71
per cent, and those six are in the test as fixed cases.

Pro Tools and Rosegarden use the other published scale, 0% straight and 100%
a triplet feel, with Avid's maximum of 300% putting the offbeat on the next
grid point. The two convert exactly, `p = 50 + S/6`, pinned at three published
points rather than one, and the header says so, because somebody reading an
Avid number into this control would otherwise be four times out. Cubase's
swing is a percentage whose numeric meaning Steinberg never states, so it
cannot be matched from the documentation, and the header says that too.

**The range gate** is the one every manual warns about by the way it is built,
and Avid is the only source that quantifies it. Apple's Q-Range uses a sign:
"a value of 0 means that every note ... is quantized", and "negative Q-Range
values move only notes ... that fall outside the set range", leaving the ones
near the grid alone. Apple documents only the negative case. Avid splits the
same thing into two separately named options so the sign cannot be misread:
**Include Within**, "only quantized if located within the specified percentage
of the Quantize Grid", and **Exclude Within**, "not quantized if located
within". Cubase has the same pair as Catch Range and Non-Quantize.

This header follows Avid and names the two rather than signing one, because
the sign is the documented trap: implemented backwards it is a control that
visibly does something, to the wrong half of the notes. The window's width
comes from Avid's two worked examples, which are the only quantified
definition of a quantise gate in any primary source: a quarter note grid with
Include at 50% gives "an eighth note area around each beat", and at 25% gives
"a sixteenth note area", so the window is `range * grid` wide, centred, and a
tolerance of `range * grid / 2` either side. At 100% the window is a whole
step wide, which on a straight grid reaches every note, because nothing there
is further than half a step from a grid point. Under swing it does not: the
gap from a downbeat to a swung offbeat is up to one and a half steps, so a note
in the middle of that gap is three quarters of a step from either end and
stays outside even a full window. That is what Avid's definition says rather
than something to correct, and the test pins it.

**What moves** follows Avid's rule, which is the clearest published statement
of the note length question and the one the other manuals agree with
structurally. Note On and Note Off are separate choices; "Preserve Note
Duration" is **unavailable** when both are selected, because the two requests
contradict each other and Avid removes the option rather than silently picking
one. Cubase splits the job into three differently named commands, Quantize
("quantizes audio or MIDI event starts"), Quantize MIDI Event Ends and
Quantize MIDI Event Lengths, rather than one command with a checkbox. Ableton
says what end quantise costs: it "will stretch the note". Logic's Smart
Quantize is described by what it refuses to break, keeping "the relative
position of note on, note off, and CC events".

So: starts only, length carried along, is the default, and anything else is an
explicit choice. `preserveLengthApplies` returns false when both ends are
being quantised, and the test asserts that the request is refused rather than
quietly ignored, which is Avid's design copied deliberately.

### What is a decision rather than a standard, stated as one

- **Collisions, and only the ones quantise caused.** No manufacturer documents
  what happens when two notes of the same pitch land on top of each other, and
  quantise is the operation that causes it, since two notes a sixteenth apart
  quantised to a quarter grid become one. This project already has a rule, in
  `MidiTimebase.h`, written for the MIDI file round trip: the earlier note is
  shortened to where the later one starts, and of two that begin together the
  longer is kept and the other is counted as dropped. Quantise follows it, so
  a quantised pattern exports as itself, which is what the cross-check in the
  test measures.
  **A pair that already overlapped is left alone**, and that restriction is
  the whole of it: a held note re-struck before it is released is ordinary
  material, and a pass that tidied one would be deleting part of a performance
  nobody asked it to touch. The first version asked a weaker question, whether
  either note had moved, and the audit showed what that costs. See the audit
  section below.
- **The minimum length** is one export tick, 1/960 of a beat, from
  `MidiTimebase.h`'s existing rule that "a note on and a note off at the same
  tick is a note that some studios draw and none of them play".
- **Swing is clamped to 0.25 .. 0.75.** The top of that is Apple's own:
  "The most practical settings are between 50% and 75%, which give a swing
  feel to strictly quantized (or tightly played) regions." The bottom is this
  project's, made symmetric so the pre-delay Apple documents has the same room
  as the delay. It also keeps the grid usable: at 0 or 1 the offbeat lands on
  a downbeat, the grid has half as many distinct points, and "the nearest grid
  point" becomes a coin toss between two identical positions. Apple's whole
  preset table, 50 to 71, is inside it.
- **Pairs are counted from the clip's own origin**, which is what `Groove.h`
  already does. No manufacturer says whether swing pairs count from the bar,
  the clip or the project, so the two features here agree with each other
  instead.
- **Automation lanes are left alone.** Cubase has a MIDI CC option that moves
  controllers with their notes, which needs a note-to-controller association
  this project does not have: its lanes are curves rather than events
  belonging to a note. Moving a curve under a quantised note would be
  guesswork.

### What the mutation pass and the audit found

Both are worth recording, because the two faults that mattered were both the
same shape: a rule that was *nearly* the right rule, with a comment claiming
the right one.

**Mutation testing**: 41 deliberate breakages compiled with the sanitizers,
21 caught by the test as first written, 9 real gaps closed, 6 established as
no-ops by an equivalence dump rather than by argument. The gaps worth naming
are the gate's boundary being made strict, which leaves a note sitting exactly
on the window's edge outside it (against a quarter note grid with Avid's fifty
per cent window that is every eighth in a programmed part), and swapping the
drop and trim branches, which deletes the later note instead of shortening the
earlier one and still leaves a pattern a file can hold.

**The audit** found two faults that would have lost somebody's work.

The first is the one above: **a pre-existing overlap was resolved whenever
either of its two notes moved at all.** A held eight beat note whose start was
a thousandth of a beat off the grid lost half its length, and in the worst
version the note that lost its tail had not moved at all. Sustained piano, a
re-triggered pad and a roll on one drum all produce exactly that material. The
fix is to ask whether the pair overlapped before the pass rather than whether
either note moved, which needs the before picture and so changed
`resolveOverlaps`'s signature. It also removed a cascade: under the old rule a
gated pass could take one more pass per note to settle, twenty five for a line
of twenty four, because each trim brought another end inside the gate's
window. That case is kept in the test as a regression.

The second: **quantise could push a note past its clip's own end**, where the
engine and the export both skip it, so it sits in the roll looking normal and
makes no sound. One bar of sixteenths quantised to a beat grid left five notes
of which one was silent.

The first fix for that grew the clip to cover the note, copying what drawing
and dragging do, and a second round of the audit showed why that is wrong: a
clip is a window onto its pattern and is often deliberately shorter than it,
which is how one bar of a longer pattern gets looped. Growing it expanded a
one bar clip to eight bars, un-hid every note the trim was hiding and moved
over whatever was next on the track, on any press, which is far easier to hit
than the silent note it was fixing. So the window is a quantise option now,
and a note whose onset is inside it is never moved out of it: it stays where
it was played, which is visible, instead of becoming silent, which is not. The
same rule covers the front edge, which the second round also showed is
reachable in two gestures after a clip's left edge has been dragged, and which
the growing fix could not have helped with at all.

The second round found one more fault of the same family, and it is the reason
to run an audit twice. Resolving only self-caused collisions by comparing each
note with the one before it is not enough: an inherited overlap is left in
place, so it can sit between two notes the pass has just brought into
collision, and that pair is then never compared. Half a per cent of passes
over ordinary material came out with an overlap the pass had created, and an
overlap of one pitch plays differently from the way it bounces, because the
engine sends one note off per pitch while the export resolves the pair. Every
note of a pitch already kept is compared now, not just the last one. The
missing assertion, which is the one the invariant always needed, is that no
pair may overlap after a pass that did not overlap before it.

Also fixed from the audit, none of them data loss: the counts reported work
that had been attempted rather than done, so a pass on a settled pattern
claimed to have moved notes it had left alone; a position far enough out
overflowed the signed arithmetic the grid search counts pairs with, which is
undefined behaviour rather than a wrong answer; the tuplet formula in the
comment was the reciprocal of the one Avid publishes, in the sentence directly
after quoting Avid's own worked answer; the claim that a full window reaches
everything is only true on a straight grid; the tooltip called a note lost to
a collision "merged", which sounds like nothing was lost; and the last pass's
report was not cleared when another clip or another project was opened, which
is the leak `CLAUDE.md` says is the one that survives testing.

Two claims in the header were also wrong rather than the code: the convergence
figure cited a measurement that was not in the test, and Apple's swing preset
table was quoted from research the audit could not reach. Both were checked
again: the measurement is now in the test and prints its own worst case, and
Apple's table was re-read at two of Apple's own pages, which give 50, 54, 58,
62, 66 and 71 and no 75.

### A third audit round, on the night of 2026-11-04

The branch was picked up unfinished and the remaining work was the audit and
the notes. A third round was run rather than trusting the second, for one
specific reason: the second round found two faults **in the first round's own
fixes**, and its own fixes had then never been read by anybody who had not
just written them. That reasoning paid for itself.

**It found one more data loss fault, and it was in the second round's fix.**
The sub-tick merge, which turns two onsets closer than an export tick into
one note, dropped whichever of the pair was sorted later. The sort puts the
longer note first only where two starts are **exactly** equal, and that
branch fires on starts that are unequal and under a tick apart, so the
length had no say in it at all. The second round widened the branch to fire
on pairs that were already overlapping, which is what made it reachable from
ordinary material.

What it cost, measured rather than imagined: a sixty-fourth of a beat
artefact at velocity 0.10 struck a tick and a half before a two beat bass
note at 0.95, quantised to the beat at the eighty per cent the piano roll
offers as the setting that keeps the feel. The artefact is drawn to within a
third of a tick of the bass note, the two become one onset, and the pass
deleted the bass note and kept the artefact. A double triggered pad, a noisy
input or a controller sending a stray note on all produce exactly that.

It was also a disagreement between two code paths over the same material,
which is the fault shape `CLAUDE.md` says is the worst this studio can have.
`MidiTimebase.h` resolves the identical pair by keeping the longer, so the
destructive edit and the bounce disagreed about which of the two was the
note, and the edit was the one throwing the performance away. The header had
already promised the project's own rule, "of two beginning together the
longer is kept", in the paragraph directly above the code that did not do
it: a comment claiming the opposite of the code, for the third time in this
repository's history.

The rule is now the export's rule, the longer of the two at its own onset,
and of two equally long the earlier.

**And it found that the assertion the second round credits with catching its
own fault has almost no power.** The check that no pass may create an
overlap of one pitch asked whether *any* pair in the before picture
overlapped, not whether the pair in hand did, while the comment directly
above it described matching an output pair back to the input pair it came
from. Measured: 19749 of its 20000 rounds contain some inherited overlap, so
it passed without looking at the pair in question 98.7 per cent of the time.
Restoring the neighbours-only scan it was written to catch produced **zero**
failures from the randomised sweep; only the one hand-picked three note case
failed. It could not tell the fixed code from the broken code.

Each note now carries a tag in its velocity, which `apply` leaves untouched
and which compares exactly at powers of two over 128, so an overlapping
output pair is matched back to the exact pair it came from. The same mutation
now fails it 1390 times, which is the figure the second round's entry claimed
and did not have a check for.

Two lessons worth keeping, both about this project's own habits rather than
about quantise:

- **The entry below claimed two measurements that were not in the test.** The
  second round removed an earlier pair of unchecked figures for exactly that
  reason and then introduced another one in the same commit. A figure in a
  commit message or a backlog entry is not a check, and the only cure that
  has worked here is putting the measurement in the test and letting it print
  its own worst case.
- **An audit round that fixes something needs an audit round after it.** Two
  rounds in a row found their predecessor's fix wrong, in the same part of
  the same function. Rounds one and two each found faults that were
  introduced by the round before, which says the stopping rule should be a
  clean round and not a fixed number of them. This third round's own fixes
  were mutation tested, eight mutations with the sanitizers and seven caught,
  with the survivor established as a true no-op by an ordering argument
  written into the header rather than by assertion.

Also from this round, none of it behaviour: the claim that quantise leaves a
pattern the export never has to repair had one uncovered case, a pair struck
within a tick before the pass where one of the two is itself shorter than a
tick, which nothing in the studio can make and which the header now states
and sources instead of implying away; `preserveLengthApplies` is false for
two targets for two different reasons and the comment gave only Avid's; and
the tooltip rounded swing to whole per cent, so the menu item labelled
66.67% reported back as 67%, a setting nothing in the menu can reach.

### Still to do

A keyboard shortcut for it, which
needs `MainComponent`'s key handling and so wants a night when that file is
not open in somebody else's pull request. Quantising a selection rather than
the whole clip wants a selection to exist in the piano roll first, which is
its own night's work and is listed above as the next thing worth doing here.

---

## 2026-10-29: whether the loudness histogram's ceiling should move

Handed on rather than taken, because it changes a design constant and costs
work in the device callback, and the night that found it was a hardening run.

`LoudnessMeter.h` stores its block distribution as a histogram from -70 to +30
LUFS at a hundredth of an LU per bin, which is 10000 bins and about 160 KB. The
ceiling was chosen because +30 LUFS is thirty decibels past anything a
converter can pass, so nothing can reach it without a gain mistake upstream.
The night of 2026-10-29 fixed the part of that which was a fault: a programme
above +29.995 LUFS used to report no integrated figure at all, because the
relative gate landed in the catch all top bin and the rule that decides the
gate's own bin by its centre then discarded the only bin with anything in it.

What is left is a degradation rather than a fault. Above the ceiling every
block shares one bin, so the relative gate cannot separate them and the figure
is the ungated mean of everything up there. Measured: 5 s at +60 then 50 s at
+31 reads +49.540 where the exact gated figure is +59.875, and over four
hundred thousand randomised programmes the worst case is 9.5 LU low. The
loudness range collapses to 0.0 LU up there for the same reason, which the mix
report prints in its warning colour.

The question is whether that is worth removing. Raising `highestLufs` to +150
makes the measured case exact: it was tried and it reads +59.875. The costs are
that `numBins` goes from 10000 to 22000, so the histogram grows from about
160 KB to about 350 KB, which is nothing, and that `updateIntegrated` scans
`numBins - from` bins once per 100 ms block in the device callback, which
roughly doubles. That is still a small number against a 100 ms budget, but it
is audio thread work added to buy accuracy in a band that only a mistake
reaches.

Three things worth weighing, written down so the decision is made on them
rather than remade from scratch:

- Any finite histogram has a top, so raising it narrows the band this happens
  in rather than removing it. +150 LUFS is 150 dB past full scale, which is
  past anything a float mixer reaches without something diverging.
- The reading up there is already finite and already says the master is tens of
  decibels too loud, which is the only thing anybody needs from a meter at that
  point. Getting it exact buys precision in a reading nobody will act on
  precisely.
- Against that: the ceiling's original justification was that nothing could
  reach it, and that reasoning is what produced the fault. A constant chosen
  because a case is unreachable is the shape of thing this project keeps having
  to fix.

Not urgent either way. The fault is fixed and the limit is documented in the
header and pinned by a test that requires the figure to stay finite and above
+30.

---

## 2026-10-28 and 2026-10-29: a tuner, and the pitch detector it is built on

### Status: built, tested, mutation tested, audited

The night of 10-28 was cut off after the arithmetic and its test had landed.
The night of 10-29 finished it rather than starting anything new: the engine's
input tap, the window and the readout, then a mutation run and an audit, both
of which found real work. What they found and what was done about it is at the
end of this entry.

### What was looked at

| Candidate | Verdict |
|---|---|
| **A tuner** | **Chosen.** Deferred on 10-21, 10-22 and 10-27, every time with the same one line reason: "still wants a published pitch detector and a window". That is a research problem rather than a design problem, which makes it exactly the thing to send a researcher at, and the answer came back complete. The owner records guitar, every studio and every pedal ships a tuner, and the studio has none, so tuning means reaching for something that is not this studio. |
| MIDI record alignment | Deferred a seventh time, same reason: the figure is easy and knowing whether the keyboard is being played live or a pattern is being bounced off the grid is not. |
| Punch in and punch out recording | Deferred, same reason as 10-21, 10-22 and 10-27. Still wants a published answer to what happens to the audio already on the track, and still reaches `Project`, `ProjectIO`, `CompModel`, the playlist and the engine at once. |
| Noise shaping on export | Deferred, not re-rejected. Still "worth a night of its own, from the paper itself, with the filter designed at the running rate". |

### What was chosen, and why

YIN, implemented from the paper, with the note and cents arithmetic over it and
a gate in front of the display.

The reason for choosing a time domain estimator rather than looking for the
tallest peak in a spectrum is the one fault that matters most here, and it is
sourced. A plucked string's fundamental can be weak or missing and the pitch
is still at the fundamental: Wolfe, "Musical sounds and musical signals",
"If the fundamental is removed, the combined wave still has a period 1/f1, and
still has the same pitch." A spectral peak picker reads the loudest partial
and lands an octave up. The difference function dips at the period whether or
not there is energy at that frequency. Worse, the McLeod thesis records that
for complex tones below 200 Hz "the pitch is mainly determined by the fourth
and fifth harmonics", and every note on a bass and the bottom four strings of
a guitar is in that band.

### Where the behaviour came from

Alain de Cheveigne and Hideki Kawahara, "YIN, a fundamental frequency
estimator for speech and music", JASA 111(4), April 2002, pp. 1917-1930,
DOI 10.1121/1.1458024. The JASA original is paywalled; a full text copy was
read at cagnazzo.wp.imt.fr, whose text layer has OCR damage, so every equation
and every constant below was obtained twice in independent requests and
cross-checked. One disagreement was found and is recorded under the traps.

The six steps, as the paper defines them:

- Eq. (6), the difference function: `d_t(tau) = sum_{j=1..W} (x_j - x_{j+tau})^2`.
  Gross error rate 1.95 per cent, against 10.0 for the plain autocorrelation
  of step 1.
- Eq. (8), the cumulative mean normalised difference function: `d'_t(0) = 1`,
  and otherwise `d_t(tau)` over the running mean of `d_t(1..tau)`. The paper
  says it "starts at 1 rather than 0". Error rate 1.69 per cent.
- The absolute threshold, **0.1**: "choose the smallest value of tau that gives
  a minimum of d' deeper than that threshold. If none is found, the global
  minimum is chosen instead." Error rate 0.78 per cent.
- Parabolic interpolation over each local minimum and its two immediate
  neighbours. Error rate 0.77 per cent.
- The best local estimate, which takes it to 0.5 per cent and is not built
  here. It is a time continuity heuristic for a speech corpus where F0 moves
  continuously, and a tuner has a better conditioned version of the same idea
  available, because the note it is looking at is meant to be steady. The
  stability gate below is that version.

### The two corrections the research made to the premise it was given

Both worth recording, because either one taken the wrong way round leaves
somebody tuning the parameter that cannot fix what they are looking at.

- **The cumulative mean normalisation guards against reading too high, not too
  low.** The paper: replacing d by d' "reduces 'too high' errors", and lets you
  "do away with the upper frequency limit of the search range". The mechanism,
  from the authors' own later paper, is that it "avoids 'too high' F0
  estimation errors that arise if the algorithm incorrectly chooses the
  zero-lag dip", which `d'_t(0) = 1` is what prevents.
- **The guard against reading an octave down is the absolute threshold with the
  first dip rule, and nothing else.** The paper's motivation for that step is
  the case where "one of the higher-order dips of the difference function is
  deeper than the period dip", and the higher order dips sit at multiples of
  the period. So the rule is the smallest lag below the threshold, not the
  deepest dip, and an implementation that takes the global minimum passes every
  obvious test and reports an octave down on exactly the signal a tuner sees.

### The one detail in step 5 that decides whether it was implemented or read

The paper is explicit that the interpolation's two outputs come from two
different functions, and this is the part that gets dropped. Quoting: "the
ordinate of the interpolated minimum is used in the dip-selection process",
and then "the estimate obtained in this way is slightly biased. To avoid this
bias, the abscissa of the corresponding minimum of the raw difference function
d(t) is used instead."

| quantity | taken from |
|---|---|
| the depth, for the threshold test | the interpolated minimum of `d'` |
| the lag, for the period | the interpolated minimum of the raw `d` |

The paper reports the bias and does not state its cause, so the comment in the
header says that rather than inventing a mechanism.

### Why the interpolation is the whole accuracy budget rather than a refinement

Computed from the equal tempered frequencies, and the reason the test tolerance
is what it is:

| note | sample rate | period, samples | one cent, in samples of lag |
|---|---|---|---|
| B0 30.8677 Hz | 44100 | 1428.68 | 0.825 |
| B0 30.8677 Hz | 48000 | 1555.02 | 0.898 |
| E2 82.4069 Hz | 44100 | 535.15 | 0.309 |
| E2 82.4069 Hz | 48000 | 582.48 | 0.336 |

Without sub-sample interpolation the lag quantisation alone is 1.2 cents at the
bottom of the range and 3.2 cents at guitar low E, which is worse than every
shipping tuner. With it, the interpolator only has to be good to about a third
of a sample, which a three point parabola comfortably is.

### The window, which is the half of the question that had been deferred

The buffer the estimator has to hold is `W + tau_max`, not `W`, because
`d_t(tau)` at the longest lag reads `x` up to `t + W + tau_max`. The paper's
own `W = T_max = 25 ms` is that: two periods of the lowest note. Three sources
agree on the floor and they reconcile exactly:

- The paper: "the integration window must be no shorter than the largest
  expected period", and "a larger window leads to fewer errors at the expense
  of reduced temporal resolution".
- de Cheveigne and Baskind, Eurospeech 2003: "time resolution is optimal (one
  can't go below 2T)".
- Boersma 1993: at least three periods of the minimum pitch per window.

Allocating only `W` and computing `d` out to `tau_max` is an off-by-`tau_max`
read past the end of the buffer. This project has already shipped the
analogous fault once, in a delay line that read one sample past its buffer, so
the bound is asserted rather than assumed.

The range **searched** runs from 23.1247 Hz to C8, and the range the one cent
tier is **claimed** over runs from B0, 30.8677 Hz, to B6. Those are four
numbers rather than two, and each of the two gaps is there because of a
measured failure rather than for headroom.

The floor is five semitones below B0, which is Korg's own design target: the
GA-50 manual gives its bass range as B0 to B5 and prints the low end as
23.12 Hz, being B0 taken down the five semitones its flat tuning feature
offers (30.8677 times 2^(-5/12) is 23.1247, matching Korg's figure). Measured,
with the floor at B0 exactly, a B0 that is **one cent flat** already cannot be
read, because its period is already longer than the longest lag computed: the
reading saturates at the floor and says nearly in tune while the string is
out. So the floor is what lets the tuner read the lowest note it covers at the
only moment anybody looks at it.

The ceiling is C8, the top of the detection range Boss print for the TU-3 and
Korg for the CA-50. It is above B6 because a note above the ceiling has no
period inside the lags searched, so the first dip that is inside the range is
the one at twice the period, and the estimator reports an exact octave down
with the threshold satisfied and nothing to say it is wrong. Measured with the
ceiling at B6, a 2.5 kHz tone read 1250 Hz as a confident reading, which a
pinch harmonic or a whistle would produce. Moving the ceiling to C8 does not
remove that, it moves it above the top note of a piano.

`W = 2 tau_max` gives Boersma's three periods in the buffer, which is 130 ms at
44.1 kHz. Latency is free in a tuner and every source says a longer window
means fewer errors.

### The reference pitch, and what shipping products offer

ISO 16, "Acoustics: Standard tuning frequency", specifies A = 440 Hz and was
last confirmed in 2022. Its full text is paywalled; two catalogue entries agree
on the value and on the half hertz tolerance it allows, which is itself about
2 cents at A4.

| product | range | step | source |
|---|---|---|---|
| Logic Pro Tuner | 410 to 470 Hz | 0.1 Hz | Apple's own help page |
| Korg CA-50 | 410 to 480 Hz | 1 Hz | Korg's specification page |
| Peterson StroboStomp HD | 390 to 490 Hz | 0.1 Hz | Peterson's own manual |
| Boss TU-3 | 436 to 445 Hz | 1 Hz | Roland's own manual |
| Korg Pitchblack X | 436 to 445 Hz | 1 Hz | Korg's specification page |

410 to 480 in 0.1 Hz steps is taken: the widest range among the pure tuners and
the finest step among all of them. There is no standard for the adjustable
range, only for the 440, and the header says so.

One discrepancy found and reported rather than resolved: the Boss TU-3 manual's
specification table says 436 to 445 while its own body text says 438 to 445.
The table is treated as primary, and the TU-3W table independently agrees with
it.

### What accuracy is worth claiming

| product | claimed accuracy |
|---|---|
| Boss TU-3 and TU-3W | plus or minus 1 cent |
| Korg CA-50 | plus or minus 1 cent, specified on a sine wave |
| Korg GA-1 | plus or minus 1 cent or better, for guitar and bass sounds |
| Korg Pitchblack X | plus or minus 0.1 cent, in strobe display mode only |
| Peterson StroboStomp HD | 0.1 cent, true strobe |

So the industry answer is two tiers, 1 cent for a chromatic tuner and 0.1 for a
strobe, and the honest part of those specifications is the qualifications: a
sine wave, or strobe mode only. Neither claims the figure on an arbitrary
instrument signal. The test asserts better than 1 cent on synthetic signals
whose answer is known exactly, and deliberately asserts no cents figure on
anything resembling a recorded note, for the reason in the next section.

Perceptual anchor, from the McLeod thesis: "humans can hear a pitch change of 8
cents in a pure tone". One cent is well inside that.

### The trap that decides whether this is right or merely present

**A plucked steel string is sharp when it is struck and falls by twelve times a
tuner's entire error budget while it rings.** Hodgkinson, Timoney and
Lazzarini, DAFx-10, fit the fundamental of an acoustic guitar's open low E to
`f0(t) = (f0_0 - f0_inf) exp(-t/tau) + f0_inf` and measured
**f0_0 = 83.4 Hz, f0_inf = 82.8 Hz, tau = 0.38 s**. That is a fall of
**12.5 cents** with a 0.38 second time constant, and 0.6 cents of it is still
left a second after the pluck. The mechanism is tension modulation: transverse
vibration raises the tension and so the pitch.

So any test that plucks a string and asserts a cents figure without saying when
it reads is measuring the string rather than the estimator, and a tuner with no
gate in front of it reads sharp on every note and disagrees with the pedal on
the floor.

No manufacturer documents what to do about it. The Boss, Korg, Peterson, Apple
and Cockos manuals were all read and none states a level gate, a hold time or a
stability criterion. The only acknowledgements are indirect: Peterson tells the
player to pluck with a thumb rather than a plectrum, and that "it's OK if the
strobe image doesn't completely stop"; Korg specifies one tuner's range on a
sine wave and another's "for guitar and bass sounds"; Apple says only "play a
single note". So `CLAUDE.md`'s rule for where no standard exists applies: the
gate is a decision, it is written down as one, and the arithmetic behind each
figure is in the header.

What the gate is made of, and why each part is there rather than invented:

- **The periodicity test comes free from the paper.** The threshold is readable
  as "the proportion of aperiodic power" the estimator will tolerate, so during
  an attack nothing falls below 0.1 and the estimator is in its global minimum
  fallback. That fallback exists so the estimator always returns something; a
  tuner does not have to show it. Nothing below the threshold is therefore
  reported as "not a note yet" rather than as a number.
- **A rate limit on how fast the pitch is still moving**, which is the tuner's
  better conditioned substitute for the step the paper adds and this does not.
- **A level floor**, because an open string ringing down ends in noise. Boersma
  has a silence threshold for the same job, at 0.05 in his worked example, but
  that is a speech analysis constant and is not presented here as a tuner one.

The criterion is a **rate**, in cents per second, and that is the single
biggest thing the audit changed. The first version asked that the last four
readings lie within a quarter of a cent of their mean, which is the obvious
thing to write and has no notion of time: the spread across four frames
depends entirely on how often the display asks. The audit measured what that
cost by varying nothing but the frame rate, on this very glide:

| frames per second | gate opens at | sharp when it opens |
|---|---|---|
| 10 | 1.40 s | +0.37 cents |
| 15 | 1.23 s | +0.57 cents |
| 20 | 1.05 s | +0.93 cents |
| 30 | 0.86 s | +1.50 cents |
| 60 | 0.56 s | +3.32 cents |

So the whole design, built around the one cent tier, came apart on a choice of
timer interval that nobody had been told was load bearing, and a readout on an
ordinary thirty hertz timer would have shipped a tuner reading one and a half
cents sharp on every plucked note. That is the fault the gate exists to
prevent, arriving through the gate itself, and the test could not see it
because it fixed the frame interval at a tenth of a second.

Measuring the rate instead fixes it, and the arithmetic is simpler than what it
replaced. On an exponential settle `dR/dt = -R/tau`, so releasing once the rate
falls below `r` cents per second leaves `R = r tau` still to come, and `tau`
belongs to the string rather than to the display: the frame rate drops out.
With the measured `tau` of 0.38 s, `r` has to be under about 2.6 to land inside
a cent, and 1.3 is taken, which now measures between **0.17 and 0.46 cents**
remaining across every frame rate from 5 to 60 per second.

What it costs is about a second and a half of waiting. That is not a defect to
be tuned out: it is how long the string takes, and it is about how long a
tuning pedal appears to take. A tighter figure does not make the tuner faster,
it makes it read sharp.

### What was deliberately not sourced, and is marked as such in the header

- **No published gross error figure for YIN on guitar or bass.** The paper's own
  words: it "has been only informally evaluated on music". The error rates
  above are speech corpora and are not quoted as instrument figures anywhere in
  the code or the test.
- **The cause of step 5's interpolation bias.** The paper states the bias and
  the remedy and not the reason.
- **No measurement of how far a plucked string's second harmonic exceeds its
  fundamental.** The CCRMA, UNSW and Penn State sources were read and none gives
  a formula for plucked harmonic amplitudes against pluck position. So no
  numeric claim about harmonic amplitudes is made. The general argument for a
  time domain method stands on the missing fundamental and middle harmonic
  sources quoted above, which are sourced.
- **The McLeod Pitch Method could not be obtained.** The ICMC 2005 paper is
  linked from the authors' own page but the href is stripped in conversion, a
  constructed URL was refused, and it is indexed nowhere else reachable. The
  author's thesis gives the SNAC function, but its chapter 6, which holds the
  peak picking rule, is past the text extraction cap. The threshold 0.93 that
  circulates for it is available only from a third party's API documentation
  reporting what the paper uses, so it is not written down anywhere here. This
  is the reason YIN was chosen over MPM and not a judgement about which is
  better: YIN could be had complete, and this project cannot cite a constant it
  only has second hand.
- **ISO 16 and the MIDI specifications** are paywalled or behind a login. The
  equal temperament formula is cited to Wolfe's page at the University of New
  South Wales rather than implying a MIDI document that was not read.

### What finishing it on 10-29 found

The JUCE half is small: a tap in the device callback, a thread that runs the
estimator, and a readout. The work was in what the mutation run and the audit
said about the half that had already landed.

**Seven mutations of `Tuner.h` survived the test as it stood**, and not one of
them was a fault in the estimator. Every one was a check that could not see the
thing it was written for, and two of them are worth remembering as shapes
rather than as incidents:

- **A check whose own bound is computed from the constant it is checking is not
  a check.** The glide test bounded how far a reading could be from the settled
  pitch by `stabilityCents * stabilityFrames / (1 - exp(-dt/tau))`, read
  straight out of the constant under test. Loosen the constant twelve times and
  the bound loosens twelve times with it, so a gate that opened at 3.95 cents
  out, four times the tier this tuner claims, passed. The same shape killed the
  level floor check: the quiet test signal was computed from the floor, so a
  floor of -200 dB, which is a tuner chasing a closed input's own noise floor,
  passed too. Both now use absolute figures and a bound derived from the
  window's permitted spread rather than from the constant.
- **A check can test the wrong half of the thing it names.** The check written
  for "the stability history does not carry across notes" played 220 Hz and
  then 330 Hz, and a fifth disagrees with every stale frame, so the stability
  test holds the display back whether or not the history was cleared. Removing
  the clear entirely passed it. The same note either side of the silence is
  what tests it, and the fault it guards against is narrow and real: a plucked
  string is flattened by roughly the twelve cents of its own attack glide, so
  its first sharp reading can land within a third of a cent of the previous
  note's settled pitch, and the tuner then says "in tune" on a string that is
  twelve cents flat.

The other five: a silent buffer reporting perfect clarity, which is a display
reading "rock solid" on an unplugged socket; step 5's interpolated depth, the
half the header singles out as the detail that decides whether the paper was
implemented or read, invisible at a threshold of 0.1 and caught by tightening
the threshold instead; Eq. (8)'s cumulative mean taken over one term too many,
which is a bias towards reading high at short lags and changes no reading on
anything the suite generates, caught against the **exact** closed form of a
sinusoid's difference function (the asymptotic form agrees only to five per
cent, so the measurement's own floor would have been larger than the fault);
and the ring's tear check, where removing it, loosening it fourfold and
replacing it with a did-anything-arrive test all passed, because single
threaded the two counter reads inside `readLatest` have nothing between them.
That one now has a writer behind it, which is why `Tests/run.sh` gains
`-pthread`.

**Three breakages are deliberately not caught**, and are named in the test so
nobody hunts for the check that should have caught them: the tear bound
loosened by a factor of four rather than removed, which would need a reader
starved for between two and eight seconds inside a copy of a few tens of
microseconds, and the two memory orders, which only a ThreadSanitizer build
could see and `run.sh` builds with AddressSanitizer.

**The audit found two faults in the new code and a pile of overclaimed
comments.**

- **The display held a dead note for ever.** The ring's write counter is
  monotonic and nothing resets it, so "enough audio has arrived" latches true
  the first time it does, and the ring goes on holding the last tenth of a
  second of whatever was played. An estimator handed the same buffer every pass
  reads it as perfectly periodic. So an interface unplugged mid session, or a
  machine that slept, left a bright settled note on screen for the rest of the
  session with nothing to say it was not live. Whether audio is still arriving
  is a question about the counter **moving**, not about its value.
- **The estimator's cost grows as the square of the sample rate**, and five
  places stated nine milliseconds a reading as though it were a property of the
  code. Measured: 9 ms at 44.1 kHz, 11 at 48, 48 at 96 and 197 at 192. At 192
  kHz, asking for a reading every hundred milliseconds spins a core for as long
  as the window is open, in a process that is also running a device callback.
  The thread now sleeps for three times whatever the reading cost, which holds
  it under a quarter of a core at every rate the studio runs at, and a slower
  reading rate makes the gate stricter rather than wrong.
- **The window was modal**, copied from `showPreferencesWindow`, where modality
  is right. A tuner is used while a session is live, and a modal one takes the
  transport, the mixer and every input gain with it.

Plus: the test covered 44.1 and 48 kHz only, where every other arithmetic test
here covers 96 and 192, so the longest buffer the estimator ever handles had
never been exercised; and several comments said more than the code did, which
is the failure this project keeps meeting. The gate's own figure was derived
for one step rather than for four frames agreeing, understating its own 1.40
second wait as nine tenths of a second; the ring's slack was quoted from a
search floor that was later lowered five semitones; the operation count was out
by a factor of seven; `norm[0] = 1.0` is a dead store whose comment credited it
with a guard that belongs to the normalisation as a whole; and the reference
range was called the widest documented when this very file tabulates a wider
one.

### What a second audit found, after the wiring had landed

A separate auditor and a separate mutation harness went over the arithmetic
while the wiring was being written, between them 88 deliberate breakages, each
compiled with the sanitizers `Tests/run.sh` uses. Six of the breakages are
caught by AddressSanitizer alone and produce no failing check at all, so a
plain `-O2` harness would have called them survivors, which is the thing
`CLAUDE.md` warns about and is now twice demonstrated on this project.

Four findings, worst first.

**The gate's accuracy depended on how often the caller asked it for a
reading**, and this is the one worth remembering. It asked that the last four
readings lie within a quarter of a cent of their mean: the obvious thing to
write, and it has no notion of time, so the spread it measures is a function
of the frame rate. Measured on the glide, varying nothing else:

| readings per second | gate opens at | sharp when it opens |
|---|---|---|
| 10 | 1.40 s | +0.37 cents |
| 15 | 1.23 s | +0.57 cents |
| 20 | 1.05 s | +0.93 cents |
| 30 | 0.86 s | +1.50 cents |
| 60 | 0.56 s | +3.32 cents |

As wired it was not broken. The readout analyses on its own thread paced at a
hundred milliseconds and leaves the thirty hertz timer to repaint, and that
pacing was chosen deliberately and commented. But it held together only
because a constant in the window matched an assumption in `Tuner.h` with
nothing checking that it did, which is exactly the arrangement this file
already records going wrong: the record of the recording alignment says "the
fourth thing wrong with it is why: the figure was in the window, where nothing
tests it". A tuner reading one and a half cents sharp on every plucked note
was one timer interval away, and the test could not have seen it because it
fixed the hop.

The criterion is a rate now, and the arithmetic is simpler than what it
replaced. On an exponential settle `dR/dt = -R/tau`, so releasing once the
rate falls below `r` cents per second leaves `R = r tau` to come, and `tau`
belongs to the string rather than to the display: the frame rate drops out.
The readout passes its own pacing figure as `GateSettings::frameSeconds`
rather than agreeing with anything. Measured, the first reading shown now sits
between 0.17 and 0.46 cents from where the string settles across every rate
from 5 to 60 a second, and the test sweeps the rate rather than fixing it.

**Above the search ceiling it reported an exact octave down, confidently.** A
note above the ceiling has no period inside the lags computed, so the first dip
that is inside the range is the one at twice the period. With the ceiling at B6
a 2.5 kHz tone read 1250 Hz and a 3.5 kHz tone read 1750 Hz, both steady, with
the threshold satisfied and nothing to say they were wrong. That is a pinch
harmonic, a whistle or a squeal, and a musician would believe it.

The ceiling is C8 now, the top of the detection range Boss print for the TU-3
and Korg for the CA-50, and the top note of a piano. It does not make the
failure impossible, it moves it above anything an instrument plays. The range
the one cent tier is claimed over stays at B6 and is a separate number, because
the low pass is designed from it: design the filter at the ceiling and almost
no filtering is left, which is measurably the difference between inside the
tier and outside it.

Lowering the shortest lag to reach C8 exposed one new limit, measured rather
than left to be found: a note with no fundamental at all reads an octave **up**
in the top semitone of the claimed range, because the lag at half its period
has come inside the searched range. Over sixty random amplitude and phase draws
per case it is clean at 200, 400, 700, 1000, 1300, 1600 and 1800 Hz, once in
sixty at 1900, and five to ten in sixty at B6. It is the first dip rule seen
from the other side, so it is structural rather than a bug, and it is a signal
no instrument makes: a note at 1900 Hz with no energy at 1900 Hz.

**B6 was never tested, by any sweep in the file**, because the constant naming
it was `1975.533205` and B6 is `1975.5332050245`. A literal rounded down is
below the note it names, so every sweep that stopped there dropped the one note
the header calls the top of the range, and a breakage that made the highest
note read an octave down went unnoticed through a whole run. Worth filing next
to the other faults here that were a digit rather than a decision.

**No test signal decayed**, which is what a plucked string does and what this
tuner exists to read. There is one now, and it answered the open question the
mutation run had raised about the clamp on the interpolated shift. A decaying
signal makes the difference function rise with lag, because the two windows
being compared no longer hold the same energy, so the dip is pulled off the
true period and the clamp can be the less accurate of the two options. But
where that costs more than a cent, the note is dying fast enough that the
buffer is not periodic any more and the threshold has already thrown the
reading away: the error never reaches the display. Every note with a T60 from
ten seconds down to seven tenths reads inside a third of a cent; below that the
readings run to several cents and every one of them is rejected.

Also found and fixed: the glide's derived bound was loose by a factor of eleven
and would have accepted a gate showing the string 5.16 cents out; three
comments said the opposite of the code, the filter consuming its extra samples
at the newest end rather than the oldest, the stability history being in
absolute cents rather than note space, and the value at lag zero being written
but never read; and the required ring capacity is a correctness requirement
rather than a performance tip, `capacity >= snapshot + 2 * largest block`,
written as one now with the measured tearing rates behind it.

### What is left, and is the next night's work

**Decimate the tuner's tap to a fixed analysis rate.** This is the proper fix
for the cost above, and it is a research job rather than a design one, which is
why it was not done tonight. The highest note the one cent tier is claimed to
is B6 at 1975 Hz and the search ceiling is C8 at 4186, so the analysis needs
nothing like 192 kHz, and running at a fixed rate would make the cost constant
at every device setting. What it needs first is the decimation filter's
specification: the square window already in front of the estimator is designed
for 1 dB of droop at the top of the claimed range and has 13 dB sidelobes,
which is nowhere near enough stopband to decimate through, so whatever folds
would land in the band the estimator is reading. A night should go to the
filter, with a stated stopband and a measurement, rather than to dropping
samples and hoping.

**That paragraph used to end by saying the frame spacing was no longer part of
this, on the grounds that the gate's criterion is a rate and the readout hands
it its own pacing figure. Both halves of that were wrong**, and the entry at the
top of this file dated 2026-11-06 "later the same day" says how. The readout
handed it a constant rather than its own figure, and the spacing turned out to
decide something the rate criterion cannot see at all, which is a second and
larger reason to want the decimation described here.

Two smaller things, recorded rather than done:

- **`AudioEngine::sampleRate` is a plain `double`** written by the device
  thread and now read by the analysis thread as well as the message thread.
  Formally a data race, harmless in practice on an aligned double, and not
  introduced here: the message thread already read it that way. Worth making an
  atomic on a night that is touching the engine's state anyway.
- **The ring's samples are plain `float` loads and stores** across two threads
  by design, which is the usual tear and detect pattern and is benign on every
  target this builds for, but is undefined behaviour by the standard and would
  be flagged by ThreadSanitizer. `std::atomic_ref<float>` with relaxed ordering
  is the formal spelling.

### Rejected

- **Plain autocorrelation.** Rejected on the research rather than on taste, and
  rejected precisely where a bass needs it: McGonegal, Rabiner and Rosenberg,
  IEEE Trans. ASSP 25(3), 1977, found "the AUTOC method performed worst on
  low-pitched speakers and best on high-pitched speakers", and that it needs
  contour smoothing to be usable at all.
- **Porting an existing implementation.** aubio is GPL and TarsosDSP is GPL
  family, and while GPL-3.0 and AGPL-3.0 may be combined through section 13 of
  each, neither is the paper. The equations above are the whole algorithm and
  implementing a published algorithm from its description depends on nobody's
  code. librosa's `yin` is ISC licensed and cites the same paper, and the right
  use of it is offline, to generate expected values to check against, which is
  what was done rather than porting it.
- **A fixed 1 kHz low pass, as the paper used.** The paper low passes by
  "convolution with a 1-kHz square window" and that is kept, but not at 1 kHz.
  A square window of length `sr/1000` has its first null at 1 kHz, and measured
  against its own response that puts a note at the top of a tuner's range 28 dB
  down, which is throwing away the signal the tuner is there to read. The length
  is chosen from the highest note being searched instead, by a stated droop
  criterion, and the header says that this is a departure from the paper and
  why. The paper's own warning in the other direction is respected: the cutoff
  is never set from the detected pitch, which would be a feedback path.

---
## 2026-10-27: the fader law, and where unity sits on the travel

### Status: built, tested, audited, and waiting on a human to merge it

Pull request **#59**, marked ready for review. The tests job, `ubuntu-latest`
and `windows-latest` are all green; `macos-latest` was still building, which is
routine here and has not failed. The release notes are on the branch rather
than written after the merge, so they go in with it.

The session that built it was **not permitted to merge without review**, so the
merge is the owner's to make. Nothing is left to do on the branch. A later
night should not pick the fader law up again: if #59 is still open, it needs a
click and not more work, and if it has been merged then this entry is the
record of it.

### What was looked at

| Candidate | Verdict |
|---|---|
| **The fader law** | **Chosen.** Deferred on 2026-10-08, 10-13, 10-15, 10-21 and 10-22, each time as a real gap that wanted a night of its own because it changes the meaning of every stored `volume` in every saved project. This is that night, and the night of 10-22 had already narrowed what is actually wrong, which is what makes it buildable in one sitting. |
| MIDI record alignment | Deferred a sixth time, same reason and no new one: the figure is easy and knowing whether the keyboard is being played live or a pattern is being bounced off the grid is not. |
| Punch in and punch out recording | Deferred, same reason as 10-21 and 10-22. Still wants a published answer to what happens to the audio already on the track, and still reaches `Project`, `ProjectIO`, `CompModel`, the playlist and the engine at once. |
| A tuner | Deferred. Still wants a published pitch detector and a window. |
| Noise shaping on export | Deferred, not re-rejected. The 10-22 entry left it as "worth a night of its own, from the paper itself, with the filter designed at the running rate", and nothing about tonight changes that. |

### A correction to the 2026-10-22 entry

That entry says the fader's ceiling is **+3.88 dB**. It is **+7.75 dB**. The
law is `(v / 0.8)^2`, so the ceiling is `(1.25 / 0.8)^2 = 2.4414` as an
amplitude, and the entry converted `1.25 / 0.8 = 1.5625` to decibels without
squaring it first. The 2026-10-13 entry had it right at "about +7.75 dB".
Recorded rather than quietly fixed, because the wrong figure is half as far out
as the right one and either would have read as plausible.

Everything else in that entry survives measurement, including the part that
matters most: **the taper is not the problem.** `(v / 0.8)^2` gives the -20 dB
to -6 dB region 25.07 per cent of the travel, against 28.17 for Ardour and
22.50 for the X32. Three nights in a row wrote down "the taper is wrong" as the
reason to do this work, and it was not the reason.

### What was chosen, and why

What is genuinely wrong is three things, none of them the curve's shape:

- **Unity sits at 0.640 of the travel**, where every reference puts it between
  0.75 and 0.782. A fader whose 0 dB point is almost two thirds of the way up
  has a third of its travel spent on boost nobody uses.
- **The ceiling is +7.75 dB**, which is `1.25` divided by `0.8` and then
  squared. Nobody chose that number, and it is the same category of accident
  as a magic constant.
- **There is no defined floor.** The bottom of the travel is gain 0 by
  arithmetic rather than by decision, and no part of the scale is written down,
  so the number next to the fader cannot be checked against anything.

The law adopted is the **Behringer X32's**: piecewise linear in decibels in
four segments, unity at exactly 0.75 of the travel, ceiling +10 dB, and exact
silence at the bottom. Three reasons, in order of weight:

1. **Its inverse is exact and cheap.** A fader position has to round trip
   through a saved project file and through automation curves without drifting,
   and the old stored positions have to be translated by converting the old
   gain to the new position. Within a segment the law is affine in decibels, so
   it inverts to a floating point unit by construction: measured max position
   round trip error 1.11e-16 against Ardour's 1.33e-15. Ardour's law needs
   `pow(x, 8)` against `pow(x, 1/8)`, a matched pair of transcendentals.
2. **Unity lands on a number that can be printed and typed.** Exactly 0.75,
   and every labelled tick lands on a dyadic fraction of the travel: 1/16, 1/8,
   3/16, 1/4, 3/8, 1/2, 5/8, 3/4, 7/8, 1. Ardour's unity is `(32/33)^8 =
   0.7817867535191608`, which cannot be drawn as a tick without writing that
   expression into the layout code, and which **moves to 0.6616 the moment the
   ceiling is raised past +6 dB**, because Ardour rescales the gain rather than
   the position. The one virtue Ardour's law has does not survive asking it for
   a different ceiling.
3. **The owner records through a Behringer UMC1820.** Behringer's own fader
   convention is the one he is most likely to already have in his hands, and it
   is the one reference here whose scale can be held against a photograph of
   real hardware rather than against another program.

The ceiling being a number somebody chose is the point of it. Ardour's
+6.0206 dB is the decibel value of the coefficient 2.0, which is the same kind
of artefact as the +7.75 dB being replaced; Behringer printed **+10** on the
strip.

### Where the behaviour came from

**The law itself could not be obtained from Behringer.** Said plainly, because
this project keeps a record of the shape of failure where a number is present,
plausible and unsourced. What was obtained:

- **Behringer's own printed fader scale**, from the X32-TP operation manual's
  channel strip artwork: the ticks are **+10, +5, 0, -5, -10, -20, -30, -40,
  -50, -60, -inf**, on a 100 mm motorised fader. That is the manufacturer
  stating the ceiling, the floor and the intermediate scale.
- **Two independent open source implementations that agree to the digit**:
  `jtsage/x32_osc_state` (`src/enums/mod.rs`, `level_to_string` and
  `level_from_string`) and `bitfocus/companion-module-behringer-x32`
  (`src/util.ts`, `floatToDB` and `dbToFloat`). Both write the same four
  affine segments with the same breakpoints.
- **A fourth corroboration** from Behringer's X32 MIDI table: "Faders - Value
  95 = 0db" for 7 bit fader controllers, and `0.75 * 127 = 95.25`, which
  rounds to 95.

The strongest part of that evidence is the printed scale itself: within each
segment Behringer's ticks are **equally spaced in decibels**, 5 dB apart in the
top segment and 10 dB apart in the two below it. That is what a piecewise
linear in decibels law predicts and is not what any smooth law gives, so the
four segments are derived from the manufacturer's own artwork rather than taken
on the implementations' word. The segments were derived from the eleven row
tick table rather than transcribed from either implementation's code.

| Segment | Position | Decibels | Forward | Inverse |
|---|---|---|---|---|
| 4 | 0.5 .. 1.0 | -10 .. +10 | `dB = 40p - 30` | `p = (dB + 30) / 40` |
| 3 | 0.25 .. 0.5 | -30 .. -10 | `dB = 80p - 50` | `p = (dB + 50) / 80` |
| 2 | 0.0625 .. 0.25 | -60 .. -30 | `dB = 160p - 70` | `p = (dB + 70) / 160` |
| 1 | 0 .. 0.0625 | -90 .. -60 | `dB = 480p - 90` | `p = (dB + 90) / 480` |
| - | p = 0 | -inf | gain = 0 exactly | - |

The eleven row tick table, which is what the test asserts:

| dB | Position | As a fraction | Gain |
|---|---|---|---|
| +10 | 1.0000 | 1 | 3.16227766017 |
| +5 | 0.8750 | 7/8 | 1.77827941004 |
| **0** | **0.7500** | **3/4** | **1.0** |
| -5 | 0.6250 | 5/8 | 0.562341325190 |
| -10 | 0.5000 | 1/2 | 0.316227766017 |
| -20 | 0.3750 | 3/8 | 0.1 |
| -30 | 0.2500 | 1/4 | 0.0316227766017 |
| -40 | 0.1875 | 3/16 | 0.01 |
| -50 | 0.1250 | 1/8 | 0.00316227766017 |
| -60 | 0.0625 | 1/16 | 0.001 |
| -inf | 0.0000 | 0 | 0.0 exactly |

**Ardour's law, read from its own source** and rejected rather than guessed at.
It is `gain_to_position` and `position_to_gain` in `libs/pbd/pbd/control_math.h`
lines 28 to 46, not in `utils.cc` where it is usually said to be:
`p = ((6 log2(g) + 192) / 198)^8`, with unity at `(32/33)^8` and a ceiling of
exactly gain 2.0, which is +6.0206 dB. Its ceiling is the config file only
variable `max-gain`, not exposed in Ardour's preferences, and
`gain_to_slider_position_with_max` rescales the **gain**, which is why its
unity point moves when the ceiling does.

**On the authority of any of this**, from Ardour's own author, Paul Davis, on
linux-audio-dev in May 2009: Ardour's mapping is "rather arbitrary but
definitely comfortable", and "the specs for various standard meters and for
various standard faders do not use the same scale". Nothing standardises a
fader law, and the backlog should stop implying one exists.

### What was confirmed as a trap rather than a source

**`iec_scale` is not a fader law and must never be used as one.** It is
`log_meter` in Ardour's `libs/ardour/ardour/logmeter.h`, sitting literally next
to `meter_deflect_vu`, `_ppm`, `_din`, `_nordic` and `_k`. It is a **meter
deflection** function: unity at `100/115 = 0.8696` of the scale, and a hard
floor that returns 0 below -70 dB. It is the single most widely copied function
in amateur audio code and copying it here would implement a VU meter's needle
as a fader's travel. Checked: it appears nowhere in this repository.

**IEC 60268-17 is the standard volume indicator and IEC TR 60268-18 is the
digital peak programme meter.** Neither is a fader law, and the AES standards
list has nothing on faders either. Anybody who reaches for a standard number
here will find a meter and implement the wrong thing.

### The ceilings other studios ship, and what could not be sourced

| Studio | Ceiling | Source |
|---|---|---|
| Cubase and Nuendo | **+12 dB**, and +6 dB for projects made before Cubase 5.5 | **Primary.** Steinberg's own Project Setup documentation, "Volume Max" |
| Ardour | **+6.0206 dB** (`max-gain = 2.0`), config file only | **Primary.** Its own source, and its author in writing |
| Behringer X32 | **+10 dB** | **Primary.** Behringer's own printed fader scale |
| Harrison Mixbus | Presumed Ardour's, being Ardour derived | **Inferred, not sourced.** Harrison's manual states no range |
| Reaper, Pro Tools, Logic, Studio One | **Could not be obtained** | Nothing. Reaper's user guide PDF truncates before the page, and no Avid, Apple or PreSonus hosted document reachable from here states a fader range |

The widely repeated figures for those last four, +12 for Pro Tools and Reaper,
+6 for Logic, +10 for Studio One, are **recorded here as unsourced** so that no
later night supplies them from memory. There is no consensus ceiling: +6, +10
and +12 are all shipping in programs whose documentation says so.

Logic does document the gesture rather than the range, which is worth having:
"Option-click the Volume fader to return it to a neutral level (0 dB gain)".
Ardour does the same through `gain_slider->set_default_value`, and **neither
has a detent or a snap on the fader**. Checked in Ardour's tree: the only
detents are on the panner and two monitor section knobs. A snap at unity would
make -0.3 dB unreachable, so there is none here either, and a double click
returns to exactly unity.

### The decisions taken without a primary source, recorded as decisions

**The jump to silence at the very bottom.** The continuous part of the law
reaches -90 dB at the bottom of the travel and position 0 is exact silence, so
there is a discontinuity of -90 dB at one point. That is what both references
do: Ardour special cases `pos == 0.0` to return 0.0 and its continuous part
only reaches -192.66 dB, and Behringer prints -inf below a scale that stops at
-60. The argument for it is that the step is **about one least significant bit of a
16 bit file**: -90 dB is an amplitude of 3.1623e-5 and 1/32768 is 3.0518e-5,
which is -90.31 dB, so it is 1.036 of one bit.

An earlier version of this paragraph, and of the header's, said the step was
**below** a 16 bit bit, which is false by 0.31 dB in the direction that
flattered it. Found by the test refusing to assert it, and worth leaving the
record of rather than quietly correcting, because it is the one number this
decision rests on and the plausible wrong version of it read perfectly well.
One bit at the bottom of a 16 bit file is still below what any converter
resolves, so the argument survives being stated correctly.

The alternative, making the bottom segment approach -inf continuously, was
rejected: the gain would never reach zero, and a mixer summing sixteen inserts
at -70 dB each is not silent. A fader pulled all the way down has to give
nothing.

**The slope is discontinuous at the three breakpoints**, jumping from 40 to 80
to 160 to 480 decibels per full travel. This is the real console's behaviour and
is why Behringer's printed ticks change spacing at -10 and -30, so it is a
modelled behaviour rather than a defect, but it means an automation ramp
crossing a breakpoint has a kink in its fade rate. Written into the header so
the next person does not read the kink as a bug and smooth it out.

**Automation curves keep storing the fader position**, so a line drawn straight
in the lane is straight in decibels within a segment, which is what a fade is
supposed to be. The alternative, storing gain, would make a drawn straight line
a fade that is fast at the start and slow at the end.

**No 1024 step quantisation.** The X32 quantises its fader to 1024 steps
because its fader is a physical component behind an analogue to digital
converter. These positions are floating point numbers. The figure is recorded
in case a hardware control surface ever arrives: the finest step would be
40/1023 = 0.0391 dB at the top and 480/1023 = 0.469 dB at the bottom.

### The migration, which is the dangerous half

Every existing project stores a fader position in 0 .. 1.25 under the old law,
and every existing automation curve stores a value in 0 .. 1 that was multiplied
by 1.25 to reach that same travel. Both have to be translated, and **the
translation goes through gain, not through the fraction of the travel**.

Translating the travel fraction instead is the trap, and it is worth writing
down because it looks right: old unity is at 0.640 of the travel and new unity
is at 0.75, so a fader stored at 0.8 would come back at a position of 0.64,
which is **-4 dB**. Every track of every existing project would come back
quieter, by an amount that depends where its fader was, and it would present as
"my old mixes all sound wrong and the balance has moved" with nothing anywhere
in the audio path to blame for it.

Every old gain fits inside the new range, because the old ceiling of +7.75 dB
is below the new +10 dB, so no existing project loses anything at the top.

### What the migration cannot do, found by the audit

Translating a curve translates its points and **not the line between two of
them**, because the two laws interpolate differently: a straight legacy segment
was linear in position under `(v / 0.8)^2`, and a straight segment now is
linear in decibels. So a migrated fade keeps both ends exactly and changes
shape in between, by an amount that depends on how far it travels:

| The fade | Worst departure from its old shape |
|---|---|
| 0 dB to -3 dB | 0.065 dB |
| 0 dB to -10 dB | 0.716 dB |
| 0 dB to -20 dB | 0.570 dB |
| 0 dB to -60 dB | 13.600 dB, worst at 87 per cent through |
| 0 dB to silence | 7.959 dB at the midpoint, 15.918 at three quarters |

So a short fade is untouched and a long fade out drops away noticeably quicker
than it did. `point.bend` is carried across untranslated as well, so a bent
legacy segment is reshaped twice.

Worth being clear that the new shape is the better one: a fade linear in
decibels is what a fade is supposed to be, which is the same argument
`AutomationCurve.h` already makes about its own bend. That is a reason the
change is acceptable and it is not a reason to leave it unsaid, which is why it
is in the header, here, and in the release notes.

**Subdivision, deferred to a night of its own.** Holding the old path means
sampling the legacy curve and emitting straight pieces in the new space, which
turns somebody's two point fade into a nine or seventeen point one: the gesture
they drew stops being editable as the gesture they drew. It also needs its own
care at the tail of a fade to silence, where the old path runs to minus
infinity and the new one stops at -90 dB, so a naive subdivision measures worse
than no subdivision at all there. That is a feature with a test, not a line
inside a loader. Whoever takes it should decide first whether preserving the
drawn path is worth the point count, because it may well not be.

`FaderLawTest.cpp` asserts the table above, so the gap cannot quietly become
something else.

### Where the arithmetic lives

`Source/FaderLaw.h`, with no JUCE in it, so the whole law and the whole
migration are testable under sanitizers. The engine keeps only the load and the
one multiply. This is the same split `PanLaw.h` already uses and for the same
reason: a fader law a decibel out does not error, does not crackle, and looks
entirely normal on a meter.

---

## 2026-10-22: a bit depth to export at, and the dither that makes it honest

### What was looked at

| Candidate | Verdict |
|---|---|
| **A bit depth choice on export, and dither on the fixed point conversion** | **Chosen.** Export was hard coded to 24 bit (`ExportJob.h`, `.withBitsPerSample (24)`) with no choice anywhere, and the word "dither" appeared nowhere in the repository. Rejected on 2026-10-08 with an explicit precondition: "there is nothing for it to fix until a 16 bit export option exists". This is the night that builds the option and the dither together, because either alone is half a feature. |
| Fader law | Deferred a fourth time, and the research changed what the next night should actually fix. The premise written down on the last three nights, that the taper is wrong, does not survive measurement: `(v / 0.8)^2` over a travel of 0..1.25 gives the -20 dB to -6 dB region 25.1 per cent of the fader, against 28.2 for Ardour's law and 22.5 for the X32's, and it is slightly finer than Ardour at unity (0.271 against 0.308 dB per one per cent of travel). What is genuinely wrong is narrower and should be written down as such: **unity sits at 0.640 of the travel** where every reference puts it at 0.75 (Behringer X32, exactly) to 0.782 (Ardour, `(32/33)^8`), and **the ceiling is +3.88 dB**, which is an artefact of 1.25 divided by 0.8 rather than a number anybody chose. Nothing in the audio world specifies a fader law: IEC 60268-17 is the VU meter and 60268-18 is the digital peak meter, and the widely copied `iec_scale` piecewise function is a **meter deflection** function that lives in Ardour's `logmeter.h` next to `meter_deflect_vu`, puts unity at 0.87 of travel and has a hard floor at -70 dB. Anybody reaching for it as a fader law would be implementing the wrong thing, which is why it is recorded here. |
| Punch in and punch out recording | Deferred, same reason as 2026-10-21 and no new one. |
| MIDI record alignment | Deferred again, same reason as the last four nights. |
| A tuner | Deferred. Still wants a published pitch detector and a window. |
| Noise shaping | **Rejected, and the reason is this project's own history rather than taste.** The citation is real: Lipshitz, Vanderkooy and Wannamaker, "Minimally Audible Noise Shaping", JAES vol 39, pp 836 to 852 (1991), whose abstract claims a second order shaper is worth 10.9 dB of perceived noise against Fielder's modified E-weighting, within 0.6 dB of the information theory limit. The five tap set in circulation, `{ 2.033, -2.165, 1.959, -1.590, 0.6149 }`, could **not** be verified against the paper: it reaches us through SoX into FFmpeg's `noise_shaping_data.c` and separately through Steve Harris into Ardour's gdither, both secondary, and **the two disagree about which sample rate it is for**, gdither's own comment saying "only really works for 46kHz-ish signals" against FFmpeg filing it under 44100. Shipping five coefficients of unverifiable provenance, specified at one rate, in a studio that runs at five, is exactly the failure `Fx/Tilt.h` exists to avoid. It is also the wrong trade to make first: shaping buys perceived quiet by making the file measurably noisier. Worth a night of its own, from the paper itself, with the filter designed at the running rate. |
| High pass (first order shaped) TPDF | **Rejected for tonight, with its figures recorded because they are worth having.** Differencing successive uniform draws rather than summing two fresh ones leaves the marginal density triangular, so Theorem 8 still holds and the moments are still flat, but the error spectrum follows `q^2/12 + 4 sin^2(pi f / fs) q^2/12`: measured 4.8 dB quieter below 1 kHz and 2.2 dB louder near Nyquist, for **identical total power**. That is a real win at no cost in level, and it is what Ardour ships under the name "Triangular". It was not chosen because the primary source, Lipshitz and Vanderkooy, "High-Pass Dither", AES 4th Regional Convention, Tokyo (1989 June), pp 72 to 75, **could not be obtained**, so the construction here would rest on derivation and measurement rather than on the paper. Flat TPDF is the one the definitive survey recommends by name. |
| Rectangular dither | **Rejected on the research.** It is in every implementation's menu and it is a worse answer, not a cheaper one. The 1992 survey, section 5.3: 1 LSB rectangular dither makes the first error moment zero for every input, and then "The error variance, on the other hand, is clearly signal dependent. This is sometimes referred to as noise modulation and is audibly undesirable." Measured over a DC sweep across one step, its error variance swings from **0 to q^2/4 and back, following the signal**: the whole noise floor rises and falls with the waveform. Offering it would be offering a mode whose only distinguishing property is a fault. |
| Dither on the recorder | Rejected as a non-problem, which is worth saying so nobody adds it. A take is captured from the interface and written at the device's own word length, so there is no word length reduction on that path and nothing to linearise. Dither belongs where a float mix becomes a fixed point file, which is the export and only the export. |

### What was chosen, and why

**There was no way to produce a 16 bit file, and no dither to produce one honestly with.**

Every export was 24 bit whether it was a working master or something to be sent
somewhere that wanted 16 bit, so getting a 16 bit file meant converting it in
another program, which is both an extra step and a conversion this studio then
knows nothing about.

The dither is the half that is not obvious, and it is the reason this is a
night's work rather than a combo box. Reducing a 32 bit float mix to 16 bit
quantises it, and an undithered quantiser's error is a deterministic function
of the signal rather than noise: it is correlated with the waveform and it
arrives as distortion rather than hiss. Measured at 16 bit and swept across
amplitude, the worst harmonic of a low level sine stands at least **36.6 dB**
clear of the record's own noise floor undithered and at most **4.1 dB** clear
of it dithered, which is to say nothing stands out of the noise at all.
It is also where the noise floor goes when the music gets quiet: the error
variance of an undithered 16 bit quantiser wanders over 3.5 dB as a sine fades,
so reverb tails and fade outs get grainy in a way that follows the music. That
is the shape of fault this file keeps meeting. The file plays, the meters look
right, and the tails are wrong.

Both halves had to land together. A 16 bit option without dither would be a
new way to produce a worse file, and dither without a 16 bit option fixes
nothing, which is precisely why it was rejected in October.

### Where the behaviour came from

Primary sources, with what each is actually load bearing for.

**The dither itself.** S. P. Lipshitz, R. A. Wannamaker and J. Vanderkooy,
"Quantization and Dither: A Theoretical Survey", JAES vol 40, no 5, pp 355 to
375 (1992 May), read as full text. Its section 5 covers nonsubtractive dither,
which is what this is: the dither is added before the quantiser and nothing is
subtracted afterwards. What was taken from it:

- **Theorem 8.** Dither formed by summing `n` independent zero mean rectangular
  processes each 1 LSB peak to peak "renders the first n moments of the total
  error independent of the system input", with "a total error power of
  (n + 1)D^2/12" for n at least 2. So two summed draws, which is triangular on
  plus or minus 1 LSB, flattens both the mean and the variance, and the total
  error power is `q^2/4`.
- **Why two and not one, and not three.** After equation (108) the survey calls
  2 LSB peak to peak triangular dither "unique and optimal in the sense that it
  renders the first and second moments of the total error input independent,
  while minimizing the second moment", and section 5.4 item (5) adds that it
  "incurs the least increase in the rms total error level". Note the proof of
  that uniqueness is **not** in this paper: it is deferred to reference [3],
  which was then unpublished and is now Wannamaker, Lipshitz, Vanderkooy and
  Wright, "A Theory of Non-Subtractive Dither", IEEE Trans. Signal Process.,
  vol 48, no 2, pp 499 to 516 (2000). That paper was not read (paywalled), so
  the uniqueness claim here rests on the survey asserting it.
- **The quantiser the theory requires**, which is the part that would have
  silently defeated the whole thing. Section 2: "Quantizers of the midtread
  variety will be assumed", built on the floor operator, with the quantisation
  error having "a maximum magnitude of 0.5 LSB" and a period of 1 LSB. That is
  `floor(w/q + 1/2)`, which is round to nearest, and the paper never discusses
  truncation at all.
- **The recommendation, in the authors' own words**, section 6: "We recommend
  the use of nonsubtractive, triangular-pdf dither of 2-LSB peak-to-peak
  amplitude for most audio applications requiring multibit quantization or
  requantization operations."
- **What it does not do**, which matters for how the comments are worded.
  Section 5.4 item (1): nonsubtractive dither **cannot** make the total error
  independent of the input, only chosen conditional moments of it. So the
  claim in the header is that the first and second moments are independent of
  the signal, not that the error is independent of it, and not that the error
  is noise uncorrelated with the signal. Item (4) names the price: a total
  error variance greater than `q^2/12`, which here is the 4.77 dB the survey
  itself quotes as 4.8 dB when comparing its figures 10(d) and 6(d).

Also cited for existence and for the general argument that audio should be
redithered whenever it is requantised: J. Vanderkooy and S. P. Lipshitz,
"Dither in Digital Audio", JAES vol 35, no 12, pp 966 to 975 (1987 Dec). Only
its abstract was reachable, so no number in this studio comes from it.

**Which depths get dithered.** Ardour is the clearest and it is in the source
rather than the manual: `HasSampleFormat::update_sample_format_selection` in
`libs/ardour/export_formats.cc` force selects `D_None` and marks every other
dither type incompatible for 24 bit, 32 bit, float and double, so dither is
selectable only at 8 and 16 bit, and `SampleFormatConverter<float>::init` hard
codes `GDitherNone` so a float export cannot be dithered at all. Ardour's
tracker 0007428, asking for dither on 24 bit exports, is closed won't fix with
the reasoning that 24 bit covers about 144 dB and thermal and analogue noise
sit above that floor. Steinberg says the same from the other end: the Cubase
Export Audio Mixdown page recommends dither for the 16 bit case specifically,
and its Dither Effects page puts the audible range of the problem at "16 bit
or below". Apple's Logic bounce page: "Dithering is recommended when bouncing
24-bit recordings into 16-bit files."

So: dither at 16 bit, none at 24 bit, and structurally none at 32 bit float,
where no word length reduction happens.

Avid is the one source that contradicts itself and it is recorded rather than
reconciled. Its "When to Use a Dither Plug-In" page says to use one "when
exporting to a 16-bit or 24-bit audio file", while its own DigiRack Dither page
says to use it whenever "your destination bit depth is lower than 24-bit".
Avid also applies no dither on export at all: it is a plug-in the user inserts.

**Nothing was sourced for Reaper or Studio One.** Reaper's user guide is a PDF
on hosts the sandbox cannot reach, and the current Studio One manual, now
Fender Studio Pro 8.2, does not mention dither anywhere. No claim here rests
on either.

### The hazard found while reading JUCE, which was a live fault

This is the part worth reading before touching the export path again.

**JUCE's `writeFromFloatArrays` does not round to nearest when it narrows to 16
or 24 bit. It floor truncates with an arithmetic shift.** Read from the real
9.0.3 headers rather than from memory, as this project's build section
requires, because JUCE cannot be compiled here:

- `AudioFormatWriter::writeFromFloatArrays` (`juce_AudioFormatWriter.cpp`) hands
  the floats to the file static `convertFloatsToInts`, which is round to
  nearest **to int32**, clamped, and then calls `write (const int**, n)`.
- `juce_WavAudioFormat.cpp` dispatches that to
  `WriteHelper<AudioData::Int16, AudioData::Int32, ...>` at 16 bit and
  `AudioData::Int24` at 24.
- Those take the integer path in `juce_AudioDataConverters.h`, whose
  `Int16::setAsInt32LE` is `(uint16) (newValue >> 16)` and whose
  `Int24::setAsInt32LE` is `littleEndian24BitToChars (newValue >> 8, data)`.

An arithmetic right shift on a signed integer is floor division, not rounding.
So the effective quantiser behind every export this studio has ever written is
a floor, with a **mean error of -0.4997 LSB** and an error range of (-1, 0]:
measured, `-0.5/32768` comes back as code -1 and `+0.5/32768` as code 0. At 24
bit that offset is at -144 dBFS and inaudible, which is why nothing ever said
so, but it is a half LSB of DC in every file, and at 16 bit it would have been
at -96 dBFS.

It also would have quietly defeated the dither. Floor is still a uniform
quantiser, so Theorem 8 survives it and the noise modulation would still have
been fixed, but the constant first moment becomes -0.5 LSB instead of zero, so
the dither would have bought a flat noise floor and a DC offset with it.

The fix is not to add half an LSB and hope. The quantiser is now computed in
`Dither.h`, which is tested, and the integer code is handed to
`write (const int**, n)` shifted up by 16 or 8 so that JUCE's own shift puts
it back exactly: `(code << 16) >> 16` is `code` for every code in range, with
no float arithmetic anywhere in between. The float path is used only for the
32 bit float export, where `isFloatingPoint()` makes `writeFromFloatArrays`
pass the floats straight through without converting at all.

Worth knowing for the shape of it: three different float to integer
conversions live in that one JUCE header, and they disagree.
`Int16::setAsFloatLE` **does** round to nearest, but clamps to -32767 and can
never emit -32768, so switching paths would move the negative rail by one LSB.
Which one runs is decided by the destination type's `copyFrom`, not by
anything at the call site.

### The decisions taken without a primary source, recorded as decisions

**Clipping.** The theory excludes it by assumption. The survey's footnote 1:
"For practical purposes, this simply means that the signal is never clipped by
saturation of the quantizer", and the main text assumes "infinite quantizers".
Every theorem in it is about a quantiser with infinitely many levels, and no
manufacturer documentation read addresses overload either. The decision here is
to **clamp to the extreme code**, which is what both reference implementations
do (Ardour's gdither clamps after `lrintf` to 32767 and -32768; JUCE clamps the
float to plus or minus one before scaling, so an export clamps twice over
whatever this code does). No headroom is reserved: the dither can push a sample
past full scale by at most 1 LSB, which at 16 bit is 0.00027 dB, and reserving
room for it would make a bounce quieter than what was heard, which is the class
of fault `renderOffline` exists to prevent. The honest qualifier, which is in
the header rather than implied away: a clamped sample is not a uniform
quantiser, so the moment independence does not hold at the rails. That is
unavoidable in any finite word length and is exactly why the paper assumes an
infinite one.

**Rounding at ties.** `floor(x + 0.5)` in double, which sends ties upward,
rather than `lrint`, which follows the current FPU rounding mode and so ties to
even by default. The paper's mid tread quantiser is the floor form, and a
quantiser whose behaviour depends on a floating point mode would make an export
differ between the three platforms this studio is built for. With dither
present a tie has measure zero, so this only decides the undithered case.

**The random number generator.** The paper specifies the dither's distribution
and says nothing about how to generate it. This uses a 64 bit SplitMix64 step
per draw, which is fast, has no state to warm up and passes the distribution
tests that matter here, and the test checks the generated density rather than
trusting the generator. Each channel of each file gets its own stream from its
own seed, because two channels sharing a dither stream would put correlated
noise on both and image it in the centre of the stereo field rather than
spreading it. Ardour keeps per channel state for the same reason but draws all
channels from one global generator, which is adequate and is not the same
thing.

**Where the choice lives.** In Preferences rather than in a dialog on every
export, which is not where the studios put it: the bit depth is in the render
dialog in every one of them. It is in Preferences here because the export flow
is a file chooser launched asynchronously and threading a modal choice in front
of it is a second thing to get right, and because `Preferences.h` already has
the validation discipline and the tests for a stored choice. What makes that
safe rather than merely cheaper is that the status bar names the depth and the
dither, in words, from before the file appears until after it has, so a wrong
setting is visible at the moment it matters rather than discoverable
afterwards. It has to be on the progress line and not only on the message
before it: the audit found that message is replaced by the first tick of the
60 Hz timer, so on its own it was on screen for a sixtieth of a second.

### What the test asserts

Properties, measured, against the published constants rather than against the
implementation's own formulas. `Tests/DitherTest.cpp`.

`Tests/DitherProbe.cpp` is the sweep the quoted figures come from. It exists
because of what the audit found, which is worth keeping as a warning rather
than just fixing: the draft of this entry, of `Dither.h` and of the test all
quoted three numbers for the undithered distortion, **-26 dB**, **-31 dB** and
a **-74 dB** measurement floor, and nothing in the repository produced any of
them. All three were wrong. The real worst harmonic at that amplitude is the
third at -39.5 dB and the dithered floor of that measurement is -63 dB. The
figures look like a measurement taken at a different amplitude than the one
written down, in the one feature whose own header is about numbers that are
present, plausible and wrong.

The sweep is the other half of the lesson. Undithered distortion is not
monotonic in amplitude and is nowhere near it: it depends on where the sine's
peaks fall relative to the codes and swings by up to 14.1 dB between
neighbouring half steps, -25.4 dB at three and a half, -39.5 at four, -28.6 at
four and a half. The draft called four steps "where it is worst" and it is a
local best case, which left its fixed threshold 0.55 dB from failing. Moving
the amplitude to the more representative five would have turned the suite red
with every line of `Dither.h` correct. Sweeping twelve amplitudes and asserting
clearance over the record's own noise floor has 16 dB in hand at the tightest
point and does not depend on the record length.

### Mutation testing

**40 deliberate breakages, each compiled with address and undefined behaviour
sanitizers exactly as `Tests/run.sh` has them, 38 caught.** A plain `-O2`
harness would have reported the wrong answer for at least three of them, which
is why CLAUDE.md insists on the sanitizers.

30 over `Dither.h`, 28 caught: one draw, three draws, the same draw twice,
an uncentred draw, half and double amplitude, a generator that never advances,
real high pass dither with persistent state, floor instead of round, truncation
toward zero, ties rounding down, dither added after the rounding, no clamp, a
least significant bit of reserved headroom, no guard on a non finite sample,
the scale off by a factor of two, both extreme codes off by one, two wrong
shifts in `leftJustified`, 24 bit declared as 23, four breakages of the dither
policy, two of the stored id bounds, a broken round trip, and collapsing the
two channel seeds into one.

The two survivors were each established as genuine no-ops rather than gaps:

- **Differencing two fresh uniform draws instead of summing them.** They have
  the same distribution, because the draws are independent and the density is
  symmetric, and successive results are still independent, so it is white. The
  mutation that is not a no-op is *high pass* dither, which keeps the previous
  draw and differences against it, and that one is caught: the spectrum check
  and only the spectrum check fires, reading 1.10 in the bottom band rising to
  4.96 at the top against an expected flat 3.00. That is the header's central
  claim about why the spectrum check exists, and it is true.
- **The bound in `modeFromStored`.** With exactly two modes whose default is
  the ternary's else branch, an out of range id that fell through the guard
  lands on the default anyway, so removing the guard changes no answer for any
  input. It stops being a no-op the moment a third mode is added or the default
  moves to `Mode::none`, so two static assertions in the test now fail on that
  day and point at the comment explaining why.

10 over `Preferences.h`, all 10 caught, and this file had **no coverage at all**
until the audit found it. Dropping the `- 1` from `exportDepthFor` passed the
entire suite while giving somebody who chose 16 bit for a delivery a 24 bit
file, somebody who never opened the tab a 32 bit float file where they used to
get 24, and a status line that honestly reported the wrong depth. The same
mutation on `exportDitherFor` turned the default dither off on every 16 bit
export, which is the whole feature silently doing nothing.

Worth recording for whoever meets it next: clamping with `choiceId` **before**
taking one off is not interchangeable with doing it after. It gives the same
answer for every input but the most negative int, where the subtraction is
signed overflow rather than a wrong answer, and a settings file is plain text
that can hold exactly that. The test passes the two integer extremes for that
reason, and without them both orderings pass.

### What the second audit found

The fixes were audited again rather than taken on trust, and that pass found
six more, one of which is worth recording because it is the same fault the
first pass had just removed.

**The replacement text introduced its own wrong number.** The corrected
comment said the distortion "swings more than twenty decibels between
neighbouring half steps" and then cited three figures of its own that show
14.1 dB. The probe said twenty decibels between neighbouring *tenths*, where
the real figure is 7.2. Correcting a wrong number by writing a different
wrong number is easier to do than it sounds, and the only thing that caught
it was somebody re-measuring a sentence that already looked fixed.

**A loaded trap in the harmonic measurement.** `worstHarmonic` maximised over
every bin that passed `k != bin && k / bin <= 7`, which includes the
fundamental's four neighbour bins, because `k / bin` is 0 or 1 for all of
them. The comment directly above said those bins were leakage and not
distortion. With the sine on an exact bin they hold ordinary noise and the
measured margins do not move at all, which is why it survived. Move the sine
half a bin off the grid, which is the obvious way to make the test more
realistic, and the dithered check fails at -0.04 dB while the dither is
working perfectly and the real harmonics sit 5 dB below the noise. Whoever
did that would go looking at `Dither.h`.

**Two comments claiming more generality than the measurement carries.**
Asserting clearance over the record's own noise floor is less sensitive to
the record length than a fixed threshold, not independent of it: the
distortion sits still and the floor moves, so the worst clearance is 13.3 dB
at n = 2^13 and 36.6 at 2^17. Halving n twice to speed the section up turns
it red. The same holds at the top of the amplitude sweep, where clearance
crosses the threshold between 96 and 128 steps. Both are written down now
rather than left for somebody to discover.

**The dithered check has a seed tail nothing mentioned.** Its margin is set
by the exponential tail of one noise bin's power, not by the bin count the
comment blamed. Measured over 700 seeds against all twelve amplitudes, four
of 8400 draws cleared more than 10 dB, so about one seed in 175 would redden
it. The seed is fixed so it cannot flake in CI, but changing the seed is not
the free edit it looks like, and the comment now says so.

Also: `DitherProbe.cpp` used `std::numeric_limits` without including
`<limits>`, which compiles on libstdc++ by transitive include and nothing in
CI compiles a probe at all, so it would have been found by whoever next tried
to recheck the decision on another compiler. And a divide by zero guard had
been dropped from the floor average.


### What the first audit found

Five findings, all fixed, plus the figures above. The one worth keeping in mind
is the shape of the other two: a comment claiming the opposite of what the code
does (`// four steps, where it is worst`) and a comment claiming a test that
does not exist (`a function with a test on it`). Both read as reassurance and
both were load bearing in the reader's head and nowhere else. The fourth was
the status line being overwritten within one frame, which did not break the
feature but made the stated argument for the design untrue. The audit also
verified every JUCE 9.0.3 signature the change uses against a real sparse
checkout, which is the only compile check available here.

### Noticed while merging main, and deliberately not fixed here

**A bounce is now shorter than a loop pass, and it is a length rather than a
mixing difference.** The playlist loop change that merged while this branch was
open moved the engine snapshot to `Project::songLoopEndBeats()`, which rounds
up to the end of the bar, while `MainComponent::exportAudio` still takes
`project.songEndBeats()`, which is the end of the last clip. So a song whose
last clip ends mid bar plays to the end of that bar and exports to the clip.

Not fixed on this branch, for two reasons rather than one. It is not this
change's divergence, so fixing it here would widen a pull request about word
length into one about song length. And the right answer is not obvious: every
studio exposes a choice of render bounds, the whole project against a time
selection, so it wants the treatment the pan law and the solo questions got,
which is finding out what the convention actually is before picking one.

The mild reading is that it is harmless, because `renderOffline` is given a
four second tail so nothing decaying is cut off. The reason it is still worth a
night is that two numbers that used to be one now disagree with nothing to say
why, which is how three separate faults in the old record alignment code
survived for releases.

### A second line of work on this branch, and what came of it

This night ran twice, because the first run was cut off partway through the
audit fixes and the second picked the draft up, which is what the standing
instructions say to do with an unfinished draft. Both runs then did the audit
fixes independently and arrived at most of the same ones from the same
findings, which is worth recording for two reasons.

The duplicated work was not wasted in one specific way: the second run's audit
caught a trap in the harmonic measurement that the first run's fix would have
**introduced**. Lifting the cap on the harmonic search to "every harmonic
rather than the first seven" also lifts it onto the fundamental's own
neighbouring bins, which the comment directly above calls leakage rather than
distortion. With the sine on an exact bin those bins hold ordinary noise and
nothing moves, so it survives; move the sine half a bin off the grid, which is
the obvious way to make the check more realistic, and the dithered check fails
while the dither is working perfectly. The second run's version is the one
kept.

What the first run had that the second did not, and which is now merged in: the
32 bit float path having no non finite guard and that being deliberate, the
export being bit identical across the three platforms, `emplace` not
overwriting a duplicate target, why dither being export only is not the
divergence CLAUDE.md warns about, and two figures in the note shown to the
user. The quantisation noise of a 24 bit file is -149 dBFS; -144 dBFS is the
peak error, half a least significant bit, which is the figure `Dither.h` uses
correctly elsewhere for the DC offset this change removes. And only Ardour
enforces the 16 bit only rule in code: Cubase and Logic recommend it, which is
a weaker claim and the one their documentation actually makes.


### Where the arithmetic lives

`Source/Dither.h`. No JUCE, so the quantiser, the density and the policy are
all compiled and run under sanitizers on their own. `ExportJob.h` keeps only
what needs JUCE: opening the writer at the chosen depth and handing over
integers or floats.

---

## 2026-10-21: solo, and what has to stay audible when something is soloed

### What was looked at

| Candidate | Verdict |
|---|---|
| **Solo** | **Chosen.** There was no solo anywhere in the studio: not in the engine, not in the mixer, not in the project file. `InsertControls` carried a mute and nothing else. |
| Fader law | Deferred again, third time, and still a real gap: `processInsert` turns the fader position into gain with `(v / 0.8)^2` where every studio tapers in decibels. Still wants a night with the version translation as its subject, and solo was chosen over it because solo is missing entirely rather than merely wrong. |
| Punch in and punch out recording | Deferred, and the reason is now specific rather than general. The crossfade machinery it needs landed on 2026-10-15, but the thing it actually needs is a published answer to what happens to the audio already on the track: recording currently finds an empty track rather than punching into an occupied one, so a punch take would sum with the performance it was meant to replace. Making it replace instead means either a destructive trim of the clip underneath or turning that clip into a take folder whose comp selects the punch, and the second reaches `Project`, `ProjectIO`, `CompModel`, the playlist and the engine at once. Worth a night of its own, and worth researching how Pro Tools' playlists and Reaper's "trim content behind media items" each model it before choosing. |
| MIDI record alignment | Deferred again, same reason as the last three nights: the figure is easy and knowing whether the keyboard is being played live or a pattern is being bounced off the grid is not. |
| A tuner | Deferred. Still wants a published pitch detector and a window. |
| AFL and PFL listening | **Rejected, on the research, and not on taste.** Ardour's own monitor section page defines both as routing the listened signal to a second monitoring output while leaving the master untouched: "Listen disconnects the monitor bus from the master, so it receives only listened signals... the master is unaffected". This engine has exactly one output path. Building AFL or PFL means a second bus, a second set of device output channels to assign it to, and a monitor section to control it, which is a monitor section feature rather than a solo feature. Solo in place is the default in every studio looked at: Ardour ships `solo-control-is-listen-control = false` and `use-monitor-bus = false`, and the option editor forces the first false while the second is. |
| Solo lock, Ardour's `SoloSafeControl` | Rejected. It freezes an insert's solo state against clicks and against propagation alike, which means a guard at the top of every state transition for a control nobody asked for. Note for whoever meets it: **Ardour's internal "solo safe" is not Pro Tools' Solo Safe.** Pro Tools' Solo Safe is Ardour's Solo Isolate, which is what was built. Reading Ardour's source with Pro Tools habits implements the wrong feature. |
| Dim, and solo boost | Rejected. Both are monitor section controls in Ardour (`monitor_processor.cc`), applied after the mix rather than inside the solo arithmetic, and a dim that attenuated the master output would be changing the mix rather than the monitoring, which is the opposite of what the word means. Their figures are recorded here so nobody has to look them up again: dim defaults to -12 dB over a -20 to 0 dB range, solo boost to 0 dB over 0 to +10 dB. |
| Momentary solo | Rejected for tonight, with the mechanism recorded because it is the part that is easy to get wrong. Ardour's `Session::prepare_momentary_solo` partitions every route into those currently soloed and those not, and the release sets each list back to where it was. It restores a **snapshot** rather than toggling, so a momentary solo cannot leave the session in a state it was not in before. If it is ever built, build it that way. |
| Saving the propagation counters the way Ardour does | Rejected deliberately. `SoloControl::get_state` writes `self-solo`, `soloed-by-upstream` and `soloed-by-downstream`, and restoring a derived quantity means a file can be internally inconsistent with its own routing: the project would load audibly wrong with nothing to say why. Only the user's two instructions are saved, and the closure is recomputed after load. That is the same discipline `WarpMap.h` already encodes by normalising on load. Ardour itself argues for this from the other end: it ships `SoloControl::clear_all_solo_state`, a repair path with user visible logging for leaked counters, which is the clearest possible statement that incremental counters leak in practice. |

### What was chosen, and why

**There was no way to hear one thing on its own.**

To listen to the vocal, the only route was to mute the other fifteen inserts by
hand and then remember which of them had already been muted before starting.
That is a daily mixing action everywhere else and it was one click elsewhere
against fifteen here, plus a state nobody can reliably restore. It is the
clearest case of the three the standing brief asks for at once: standard
everywhere, missing entirely, and far more actions here than anywhere else.

The reason it is a night's work rather than a button is the part nobody sees
until it is wrong. Muting everything that is not soloed also mutes the reverb
the soloed vocal is sending to, so soloing a vocal gives a dry vocal, and
soloing the reverb gives a reverb with nothing going into it. Every studio has
an answer to that and the answers differ.

### Where the behaviour came from

Primary sources throughout: Ardour's own git tree at `d66bd6ce` read directly,
Ardour's published manual, Avid's own Pro Tools user guide pages, Apple's own
Logic Pro manual, and Cockos' own wiki. Four of the eight questions asked have
a complete primary answer from Ardour only, and each gap is named below rather
than filled in with a plausible guess.

- **Propagation through sends, which is the whole difficulty.** Ardour is the
  only one of the four that publishes an algorithm, and it is complete.
  `Session::route_solo_changed` keeps two counters per route,
  `_soloed_by_others_upstream` and `_soloed_by_others_downstream`, and for every
  other route asks `i->feeds (route)` and `route->feeds (i)`, incrementing the
  downstream counter on things that feed the soloed route and the upstream
  counter on things it feeds. `Route::feeds` delegates to `GraphEdges::feeds`,
  which is recursive and does **not** filter on its own `via_sends_only` flag,
  so a send edge propagates exactly like a main output edge and propagation is
  over the transitive closure rather than immediate neighbours. **Both
  directions propagate, automatically, with no preference to turn it off.**
  Read the counter names twice: on route R, `_soloed_by_others_upstream` means
  something upstream of R is soloed. The counter is named for where the soloed
  route sits, not where R sits.
- **What that produces here.** Solo the vocal on insert 3 which sends to the
  reverb on insert 9, and 9 is soloed-by-upstream and stays audible, so the
  vocal is heard with its reverb. Solo the reverb instead and the vocal is
  soloed-by-downstream and stays audible, so the dry vocal is heard as well:
  Ardour's manual states that one outright, "Soloing a bus will also solo any
  tracks or busses which feed that bus". It surprises people and it is still
  the published rule.
- **The hardest case, which a naive implementation fails.** Vocal on 3 and
  guitar on 4 both send to the reverb on 9. Solo 9: all of 3, 4 and 9 are
  audible. Now also solo 3, and the guitar must go silent while the vocal and
  the reverb stay. Ardour gets there through `push_solo_upstream`, with its own
  comment: "When we solo 1 track out of N that feed a bus, that track will
  cause mod_solo_by_upstream (+1) to be called on the bus. The bus then needs
  to call mod_solo_by_downstream (-1) on all tracks that feed it." Computed as
  a closure rather than as counters, the same answer falls out of one rule: an
  insert is audible when it is soloed itself, or it is upstream of something
  soloed, or it is downstream of something soloed **and nothing soloed sits
  between them**. The test asserts the case directly.
- **Where the gain is applied, which is the half that is easy to miss.**
  Ardour applies it per output point rather than per route, in
  `Delivery::run`, and with its shipped defaults (`mute-affects-main-outs` and
  `mute-affects-post-fader` both true) an insert silenced by somebody else's
  solo has **both its main output and its post-fader sends** cut. Without the
  second half, a guitar silenced by a vocal solo still feeds the reverb bus,
  the reverb bus is audible because the vocal soloed it upstream, and the
  guitar is heard through the reverb. The sends here are post fader and are
  copied out of the insert's buffer after `processInsert` has applied the
  fader, so folding the solo gain into that one multiply cuts both at once,
  which is Ardour's default behaviour and not a shortcut. The test measures it
  rather than trusting it.
- **Solo isolate: three studios, one meaning, three names.** Ardour's manual:
  "When tracks or busses are soloed the isolated ones will not mute." Avid's
  own Solo Safe page: it "keeps a track audible when other tracks are soloed",
  and is "especially useful" on "Aux tracks, busses, and effects returns, so
  shared effects like reverb or delay aren't cut off when you solo a related
  track". Apple: "The channel strip does not mute when you solo another channel
  strip." All three mean exempt from being muted by somebody else's solo, and
  none of them means unsoloable. Avid's own caution is worth repeating in the
  tooltip: "Don't apply Solo Safe to every track, since that defeats the
  purpose of soloing." Called Solo Isolate here, following Ardour and Logic's
  description, with "solo safe" in the tooltip because that is the word two
  thirds of users will arrive with.
  That Pro Tools and Logic both need this control at all is the evidence that
  neither propagates: a studio that propagated upstream would not have to tell
  people to solo-safe their reverb returns.
- **The master needs no isolate of its own.** Every insert feeds insert 0, so
  insert 0 is downstream of everything and is soloed-by-upstream whenever
  anything is soloed at all. It falls out of the rule, and the test asserts it
  for every send matrix and every solo set, because the failure if it ever
  stops being true is that soloing produces silence.
- **Mute against solo, where Ardour's code and Ardour's manual contradict each
  other.** `MuteMaster::mute_gain_at` has two branches on
  `Config->get_solo_mute_override()`, which ships `false`, and in that default
  branch an explicit mute is tested first and wins: **a track that is both
  muted and soloed is silent.** Ardour's own mixer strip page says the
  opposite, "by default, Solo overrides Mute, i.e. if a track is both Soloed
  and Muted, it will play". The source is primary for behaviour and the config
  default and the arithmetic agree with each other, so the manual sentence is
  treated as stale. No primary source was reachable for Pro Tools, Logic or
  Reaper on this question, so **there is no majority to follow and the default
  here is a choice**: explicit mute wins, because a mute somebody set by hand
  is an instruction and a solo elsewhere is a temporary audition. It is a
  preference, and the arithmetic of both branches is implemented exactly,
  including the asymmetry that is the first thing a paraphrase loses: in the
  override branch the test is `_soloed_by_self`, not `soloed()`, so self solo
  beats an explicit mute and being soloed by propagation does not.
- **The solo mute gain.** Ardour's `solo-mute-gain` is a linear coefficient
  defaulting to `0.0`, full mute, presented as a fader labelled "Solo-in-place
  mute cut (dB)". Its manual: "Setting this level to -inf dB will mean that
  other tracks will not be heard at all". Full mute is the default here too,
  and the setting is in decibels with silence at the bottom of the range, the
  way the metronome level already is.
- **Additive, not exclusive.** Ardour ships `exclusive-solo = false` and Logic
  documents additive solo with Option-click for exclusive. Additive is the
  default here, exclusive is a preference, and a modifier click does the
  opposite of whatever the preference says, through the same code path so the
  two cannot drift apart. Following Logic, a modifier click on a solo that is
  already on clears every solo, which is the cheapest possible way out.
- **The three state solo button is not cosmetic.** Ardour's
  `RouteUI::solo_active_state` returns explicit, implicit or off, from
  `self_soloed()` and `soloed_by_others()`. Without it, soloing a vocal lights
  nothing on the reverb bus and there is no way to tell why the reverb is
  still audible. Ardour also draws the mute button outlined on anything muted
  by somebody else's solo (`show-solo-mutes`, defaulting on) and Logic flashes
  it; both are the same idea and both are built here.
- **The indicator that lights when anything is soloed, and clears it.**
  Ardour's is internally called "rude solo", bound to `Main/cancel-solo`, with
  the tooltip "When active, something is soloed. Click to de-solo
  everything". It is the cheapest defence against the commonest error with
  solo, which is leaving one on and then wondering where the mix went.

### The two decisions taken without a primary source, recorded as decisions

**Whether a bounce honours solo. Nobody's reachable documentation says.** The
pages that would have answered it were refused or unreachable: Avid's
"Bouncing a Mix", Ardour's export dialog page, and the bodies of both the
Reaper and Pro Tools reference guides, whose relevant page numbers are written
into the research record so a later night can go straight to them. What could
be established is from Ardour's source rather than its prose: there is not one
occurrence of "solo" anywhere in its export path, and the solo gain lives in
`Delivery::run` which is on the graph the export runs, so an Ardour export
taken while something is soloed exports the soloed material.

Solo is honoured in `renderOffline` here, identically to playback, for the
reason `CLAUDE.md` gives: two code paths over one graph, and anything added to
one and not the other makes a bounce sound different from what was heard. The
precedent for diverging exists and is narrow, `exportingFullyCompensated`, and
it diverges because the live behaviour is a monitoring convenience with a named
reason; the difference is that honouring solo in a render cannot produce a
wrong file, only a short one, and it is audible immediately. Printing a stem by
soloing it is also an ordinary thing to want. What makes the choice safe either
way is that the export says so in words before it starts, the way the solo
indicator does for playback.

**That solo is not undoable.** It follows the mixer state that is already
there rather than being decided afresh: volume, pan and mute all live in the
engine and are saved and loaded by `ProjectIO`, and none of them is in
`Project::capture`. Solo is a listening state, and an undo history with
fourteen solo clicks in it is an undo history nobody can use. So of
`CLAUDE.md`'s four things it needs three: saved in `save`, restored in `load`,
reset in `clearAll`.

### What could not be sourced, named as such

- **Pro Tools' solo latch modes** (Latch, X-OR, Momentary), their default, and
  what Bounce To Disk respects. Everything reported about Pro Tools comes from
  two short Avid web pages. The Digidesign 6.4 guide that was reachable is 22
  years old and truncated before the relevant chapters; the places to look are
  "Soloing and Muting Tracks" p.100, "Bounce to Disk" p.482 and "Bounce
  Options" p.483.
- **Logic's behaviour when a soloed track's send feeds an aux.** No Apple page
  found says.
- **Reaper**, on almost everything. Its user guide body was unreachable and the
  one Cockos wiki page that was readable shows that its vocabulary is inverted
  relative to everybody else's: in Reaper, "in-place" solo means the track's
  own fader output with its sends **excluded**, and the Alt variant is the one
  that keeps the reverb. That is the opposite of what solo in place means in
  Ardour and Pro Tools. **Reaper's wording was deliberately not borrowed.** The
  sections to read are 5.2 "Track Control Modifiers" p.92, 5.3 "Mute/Solo In
  Front" p.93, and 21.3 "Rendering A Project" p.403.

### What the audit changed, and what it did not

A separate agent audited the whole change on the assumption it was wrong. The
arithmetic survived: it mutation tested `SoloGraph.h` independently, got the
same six survivors the header documents, and could not break the closure. Every
fault it found was in the engine, the interface or the comments, which is worth
recording because that is where the author had stopped looking.

Two were real behaviour:

- **Solo stepped the gain instead of ramping it.** One press moves up to
  fifteen inserts from unity to zero, and a flat multiply puts the step at
  whatever the signal happened to be on each of them. A step falls at only
  6 dB per octave, so a mix at -10 dBFS gives a broadband click at -10 dBFS
  into the master chain, on every press and every release, and worst of all on
  an exclusive solo where one gain rises as fourteen fall. **The research
  recorded where Ardour applies its figure and never asked how it gets
  there:** `Delivery::run` interpolates towards it across the buffer, and that
  interpolation is what keeps Ardour's mute and solo quiet. Ramped over five
  milliseconds now, which is the figure and the argument `mixMonitorInput`
  already had. Mute is de-clicked by the same change, having been a flat
  `? 0.0f :` since long before this.
  The ramps are latched to their target rather than ramped at the start of a
  render and when a device opens: solo cannot change during a bounce, so the
  only thing a ramp could do there is put a five millisecond fade on the front
  of the file.
- **A send turned all the way down still counted as a route, and the header
  claimed the opposite rule two screens earlier.** `isLegalSendTarget`'s
  comment said it had to agree exactly with `routeSends`, which skips a send
  whose level is at or below zero, and `levelAffectsRouting = false` then
  declared that it did not. The stated failure was live and the audit measured
  it: a vocal whose send is pointed at a reverb with the amount knob turned
  down to nothing, which is the ordinary way to take the reverb off that
  vocal, made soloing the reverb play the full level dry vocal, with the
  vocal's own strip lighting its solo button by propagation to explain why.
  The level is part of the closure now.
  **This is a departure from Ardour and is recorded as one.** Its
  `Route::feeds` is about connections and takes no account of a send's gain,
  so an Ardour send turned down is still a propagation edge. Its mixer is
  built differently: a send there is a processor that is present or absent,
  where here a send is a destination and an amount and the amount at nothing
  is how somebody switches it off. The price is that the closure now depends
  on a continuous control, which `setSend` already recomputes on.
  The test could not see it: every generated send had a destination and a
  level that agreed about whether it existed, so one legal send in eight is
  now turned all the way down on purpose.

Three were the interface:

- The mute button's new colour **fired on the opposite state.** That button's
  toggle state is inverted, true meaning not muted, so setting its off colour
  from `mutedByOthersSoloing` lit a hand muted strip whenever anything
  anywhere was soloed and never lit the strip the colour was for. The outline
  in `paint` was doing the job correctly all along, so the colour is gone and
  the outline now also requires that the strip is not muted by hand, the way
  Ardour's `update_mute_display` lets an explicit mute win.
- **Mute and solo side by side left each of them 13 pixels of text.** A strip
  is 66 pixels wide and 56 after its margins, and JUCE indents button text by
  half the corner size at each end, so a 27 pixel button at a 12 pixel font is
  a smear. Stacked now, full width each, with the strip 20 pixels taller so it
  did not come out of the fader's travel.
- **"Reset volume and pan" cleared solo isolate without saying so.** That is
  the one setting here whose loss is silent and deferred: reset a reverb
  return's fader and the next time somebody solos a vocal the return is cut
  and the vocal is dry. The item says "Reset this strip" now.

Two were comments that said something other than what the code did, which is
the fault `CLAUDE.md` records twice for `updateLatency` and which this change
managed twice more:

- The header's note on its own redundant guards **named the wrong pair and
  gave the wrong failure.** It claimed `soloedAt`'s guard and the propagation
  scan's bound were the dangerous pair and that removing both would silence
  the mixer. The audit removed them and measured the opposite: every solo
  becomes a no-op. The dangerous pair is `soloedAt`'s guard with the
  `anySoloed` loop's bound, which does silence the mixer. Both are written out
  now, with what each actually does.
- `PreferencesActions::setSoloSettings` **listed its two bools in the wrong
  order.** A `std::function`'s parameters have no names, so the comment was
  the only documentation a second caller would have, and following it swaps
  two flags silently: exclusive solo stops clearing the other strips and a
  strip that is both muted and soloed becomes audible, with nothing erroring.

And one smaller thing fixed on the way: a right click on the solo button both
soloed the strip and opened its menu, because `juce::Button` does not filter on
which mouse button. Pre-existing for the mute and arm buttons, but the solo
tooltip sends people there to right click for Solo isolate, so it is now on a
path the feature advertises.

### Found by the audit and deliberately not fixed

Each of these is real, each is recorded so a later night does not have to
rediscover it, and none of them is this change's to fix.

- **A mute or solo click during a bounce freezes the interface.** All six of
  the new setters take the graph lock, and `renderOffline` holds it from before
  the first block to after the last. `juce::SpinLock` spins and then yields, so
  one click during a ten minute stem export is a ten minute "not responding"
  window burning a core against the render thread. This is a pre-existing
  hazard reaching one more control: `setSend`, `setFx` and `setInsertInput`
  already block the same way, and `renderOffline`'s own comment names it as
  the reason `setPanLaw` does not take the lock. Mute was lock free before
  this change, so that one is a regression, and it is the control somebody is
  most likely to touch.
  The fix that would cover the whole family is for the render to drop and
  retake the lock between blocks, and that is not small: the reason it holds
  the lock throughout is so that one bounce is mixed under one graph and one
  pan law, which is the guarantee this studio exists to keep. A night of its
  own, and the answer may be to publish each instruction and recompute on the
  message thread's next turn rather than to loosen the render.
- **The top bar was already over subscribed before solo was added.** The
  audit measured it: at the default window of 1500 pixels the left hand chain
  needs more room than it has, the tabs are already clipped, and the Mix
  report tab is the one with no keyboard shortcut to reach it instead. Solo's
  indicator was moved into the right hand chain, which is laid out first and
  therefore cannot be the thing that falls off the end, and made narrower, but
  40 pixels is still 40 pixels off a bar that did not have them. The bar wants
  a real answer: a smaller set of always visible controls, an overflow menu,
  or the view tabs moved somewhere else.
- **Solo silences live input monitoring, and the meters with it.** Four
  microphones on four inserts with monitoring on, solo a guide part on a fifth,
  and all four players lose their headphone feed. Nothing is lost from the
  take, because the recorders tap the input before the mixer, but the players
  stop hearing themselves. This is what solo in place means and Ardour does the
  same, so it is modelled rather than overlooked, and the documented escape is
  solo isolate, which is exactly what Avid describes Solo Safe being for.
  Recorded rather than fixed because exempting a monitored insert would make
  solo useless while tracking, which is when a studio is most likely to have
  several of them: soloing the guide would leave all four microphones in.
  `LatencyGraph::Insert::monitored` exists for the compensation exemption and
  is deliberately not reused here. The meters going dead with it is a separate
  consequence of the same cause: this studio measures peak after the fader and
  Ardour's meter point sits before the delivery that applies the solo gain.
- **The partial solo mute cut is applied twice on a path through a send.** At
  the default the cut is exactly zero and the question does not arise. Set it
  to something in between and a signal reaching the master through a send is
  cut at its source and again at the bus, so it arrives at the square of the
  cut while the dry path arrives at the cut: at -12 dB the reverb returns of
  the held material are 12 dB below where they sit in the full mix, so they
  collapse rather than coming down with it. Ardour does the same for the same
  structural reason, its gain being per output point too. Fixing it means a
  second figure per insert, one for its own output and one for what passes
  through it, which is a feature rather than a tidy up. The test measures the
  number now rather than leaving it to be discovered.
- **The check against Ardour's algorithm is not independent of this project's
  reading of it.** The model in `SoloGraphTest.cpp` is a transcription of the
  quotes in this entry, which came from a sparse clone of Ardour at `d66bd6ce`.
  If that reading of `route_solo_changed` is wrong then the closure and the
  model are wrong together, and ten thousand agreeing solo sets prove only that
  they agree. The audit tried to re-verify it from the web and the fetch was
  refused. Worth doing from a fresh clone on a night that has one.

### Where the arithmetic lives

`SoloGraph.h`, no JUCE, so the whole closure is tested. It takes the send
matrix, each insert's mute, self solo and isolate, and the three settings, and
returns one gain per insert. The engine keeps only what needs JUCE: reading the
routing out of the atomics and multiplying one number into the fader gain that
`processInsert` already applies, which is also what carries it into the sends
and into the export without a second implementation.

Recomputed from scratch on every change rather than kept as counters. Ardour
maintains counters incrementally because its graph is arbitrary and its routes
come and go; this one is sixteen fixed inserts with an acyclic send matrix, so
a whole recompute is trivial and it makes the hardest bug in the feature, a
leaked counter, structurally impossible. The recompute hangs off the end of
`updateLatency`, which is the one function every path that changes a signal
route already has to call under the graph lock. A second list of call sites to
keep in step is a list that will fall out of step.

---

## 2026-10-15: clip fades, and the de-click fade every edge should already have had

### What was looked at

| Candidate | Verdict |
|---|---|
| **Clip fade in and fade out, crossfades by overlap, and an automatic de-click fade at every clip edge** | **Chosen.** Deferred on 2026-10-08 and twice on 2026-10-13, each time as "the largest real gap". This is the night that does only that. |
| Fader law | Deferred again, and still a real gap: `processInsert` turns the fader position into gain with `(v / 0.8)^2`, where every studio tapers in decibels. Not chosen because it changes the meaning of every stored `volume` in every saved project, so it wants a night with the version translation as its main subject rather than as a side effect of something else. |
| MIDI record alignment | Deferred again, for the reason the last two nights gave rather than a new one: the figure is easy and knowing whether the keyboard is being played live or a pattern is being bounced off the grid is not. |
| A tuner | Deferred. Still wants a published pitch detector and a window. |
| Punch in and punch out recording | Deferred, and note that it now has a dependency worth having: Pro Tools' punch recording works by auto crossfading at the drop-in and drop-out points, which is exactly the machinery this night builds. Cheaper after tonight than before it. |
| A separate crossfade object, the way Pro Tools models one | Rejected, on the research. Reaper and Ableton both make a crossfade an overlap of two clips' own fades, and `renderAudioClips` already sums overlapping clips on a track into the same insert, so a fade out meeting a fade in **is** a crossfade with no new object, no new render path and no new file format entity. Ardour makes the same point from the other direction: its manual says "It is important to understand that region fades *are* crossfades." |
| Ardour's `FadeFast` and `FadeSlow` shapes (decibel-linear) | Rejected for tonight and worth recording. Both are real and Ardour recommends them as general-purpose fades, but each needs a floor convention to exist at all (Ardour's are built by dropping 60 dB and 80 dB over the fade and then jumping to -140 dB at the end), and that floor is an arbitrary constant rather than a specification. Their crossfade partners are built as `sqrt(1 - g^2)` and are therefore non-symmetric, which Ardour's own manual says limits their use. Three shapes with exact closed forms beat five where two carry a made-up number. |
| Ableton's signal-dependent edge fade length | Rejected as unimplementable from the documentation. Live documents the fade as "signal-dependent" and "ranges from 0-4 milliseconds" but does not publish how the length is chosen from the signal. A guess at it would be precisely the plausible-and-wrong failure this project keeps a record of, so the figure is used as a fixed length and the fact that Live varies it is recorded here instead. |
| Reaper's v7.81 continuous curvature and S parameters | Rejected: no published mapping to a curve. Reaper's seven numbered shapes have no published formulas and no published names either, beyond `0 = linear`. Anything giving formulas for them is reverse engineering. |

### What was chosen, and why

**Cutting a clip anywhere but at a zero crossing clicks, and there was nothing
at all to stop it.**

`Clip` carried `gainDb` and `muted` and no fade of any kind. The only per-clip
gain shape in the engine was `CompFade`, which exists for the joins *inside* a
take folder, so a comp was crossfaded and the clip's own two edges were a hard
cut. Every studio researched applies a short fade at a clip boundary for exactly
this reason, and all four of them give the user handles to make it a long one.

For somebody recording guitar and vocals this is daily, three times over:

- A take trimmed to its first note starts on whatever sample the trim landed on.
  Full scale on the first sample is a step, and a step's spectrum falls at only
  6 dB per octave, so it puts energy right across the audible band. That is the
  click.
- Splicing the good half of one take onto the good half of another means two
  edges meeting, and nothing was ramping either of them.
- Fading out the end of a song had to be drawn as an automation curve on the
  insert, which is four or five actions where every other studio is one drag.

### Where the behaviour came from

Read from the primary source in every case: Ardour's own git tree at
`1d826f3`, Cockos' own extension SDK header, Ableton's own manual, Avid's own
help pages, Apple's own Logic manual, and Harris 1978 for the one piece of
arithmetic that is actually published.

- **The two crossfade laws, and which material each is for.** Avid states the
  rule in both directions on its Fades Dialog Link Settings page: **Equal
  Power** is "Recommended for material that is not phase coherent", and **Equal
  Gain** is "Recommended for material that is phase-coherent or nearly
  phase-coherent", each with the other's failure named (equal gain dips on
  uncorrelated material, equal power clips on correlated material). The
  criterion Avid uses is **phase coherence**, not "same file", which is the
  right criterion and is what the header's comment says. Ardour's manual states
  the same rule with the numbers: linear is "the correct crossfade to use with
  highly-correlated signals" and its sides are "each -6dB attenuated at the
  midpoint", while constant power is "the correct crossfade to use when splicing
  audio in the general (uncorrelated) case" and its sides "each reach -3dB at
  the midpoint". Apple is the third independent statement, naming **EqP (Equal
  Power Crossfade)** and giving the reason as minimising "volume dips between
  audio regions".
- **The arithmetic of each.** Equal gain is `g_in = x`, `g_out = 1 - x`, which
  is Ardour's `FadeLinear`: two breakpoints and, for the layer underneath,
  literally `1 - gain` (`libs/ardour/audioregion.cc`). Equal power is
  `g_in = sin(x*pi/2)`, `g_out = cos(x*pi/2)`, which is Ardour's
  `FadeConstantPower`, whose own source comment reads "constant-power fades use
  a sin/cos relationship". Midpoints are 0.5 and 0.5 summing to unity gain, and
  0.70710678 and 0.70710678 summing to unity power. Nothing here was fitted.
- **The default shape is equal power**, following Ardour's
  `default-fade-shape`, which is `FadeConstantPower` in
  `rc_configuration_vars.inc.h` and is what both its region fades and its
  crossfades get. Recorded as a disagreement rather than a consensus: Pro
  Tools' documented default is Preset Curve 4, which Avid says "fades in with a
  linear fade curve. This is the default curve", and Avid's user guide calls its
  Default Fade Out "standard equal gain". Reaper's shipped default is not
  documented at all.
- **The de-click length.** Ableton documents 4 ms, twice and in two places: the
  Clip View section says the automatic edge fade "ranges from 0-4 milliseconds",
  and the Arrangement View section says a deleted fade handle resets to "a
  default length of 4 ms" and that with **Create Fades on Clip Edges** enabled
  "adjacent audio clips will automatically get 4 ms crossfades". Ardour's is 64
  samples, a bare literal appearing four times in its tree with no named
  constant, which is 1.45 ms at 44.1 kHz. Avid suggests 10 ms for its punch
  crossfade. 4 ms is the middle of that range, is the one figure a manufacturer
  publishes as a number of milliseconds rather than a number of samples, and is
  the default here.
- **Ardour's 64 samples is deliberately not copied**, and the reason is the one
  `CLAUDE.md` already records for the K-weighting filters. A fixed sample count
  gets shorter in time as the sample rate rises: 1.45 ms at 44.1 kHz and
  0.33 ms at 192 kHz, which is backwards, because what the fade has to do is
  set by the audible band and not by the converter. The length here is a time.
- **The de-click shape is the raised cosine, and this is the one piece of
  arithmetic in the feature that is derived rather than quoted.** The published
  part is Harris, "On the Use of Windows for Harmonic Analysis with the Discrete
  Fourier Transform", Proc. IEEE 66(1), January 1978, whose Table I gives the
  sidelobe fall off against the order of the boundary discontinuity: -6 dB per
  octave for the rectangle, -12 for the triangle, "reflecting the discontinuity
  of the window residing in the first derivative", and -18 for Hann, where "the
  discontinuity of this window resides in the second derivative". Nuttall, NUSC
  TR 6239, 1980, states the same as an asymptotic expansion. Applying that to a
  fade's two joins separately, which is the step that is easy to get wrong
  because the two joins are not the same: a linear ramp leaves a slope
  discontinuity at both ends and so decays at 12 dB per octave at both;
  `sin(x*pi/2)` has zero slope where it meets unity but not where it meets
  silence, so it is 18 dB per octave at one end and 12 at the other; the raised
  cosine `(1 - cos(x*pi))/2` has zero slope at both ends and is 18 dB per
  octave at both. So the shape a de-click fade wants is the raised cosine, and
  the project default shape is only half as good as it at the end that matters
  most. **Ardour uses its default shape for its de-click and therefore gets
  12 dB per octave at the silent end.** The test measures the decay rather than
  asserting the citation.
- **The raised cosine is an equal gain law, which is the second reason to use
  it for the de-click and was not obvious.** `g(x) + g(1-x) = 1` exactly, by
  the cosine's own symmetry. So when two clips of the same performance abut and
  their automatic fades overlap, the join is phase coherent material through an
  equal gain crossfade, which is exactly what Avid's rule asks for. Both
  arguments point at the same shape, from different directions.
- **There is no established default for a fade from silence**, and the comment
  says so rather than implying an authority. Ardour uses constant power and
  publishes a reason, but the reason is about Ardour's data model rather than
  about sound: in a layered model every region fade is a crossfade against
  whatever is beneath, and "If a region doesn't have any region(s) under it,
  then the region is crossfaded to silence". Pro Tools uses linear and publishes
  no reason. Logic treats equal power as belonging to crossfades specifically.
  The theoretical argument does not transfer either: equal power exists to hold
  the sum of two uncorrelated powers constant, and against silence there is no
  second term to hold anything constant with. Recorded as a genuine gap.
- **A fade length is a time, anchored to its edge, and is never rescaled.**
  Every studio checked stores it in absolute time and not one stores it as a
  fraction of the clip: Ardour's fade is an `Evoral::ControlList` built with
  `Temporal::AudioTime` so it does not move with tempo, and Reaper's
  `D_FADEINLEN` is documented as "item manual fadein length in seconds". A
  fraction is the plausible-and-wrong choice, and wrong in a way that would be
  hard to diagnose: trimming a clip would change how its fade sounds, and
  stretching one would change its de-click length.
- **Reaper's data model is copied for the one thing it does better than the
  others.** Its SDK header carries `D_FADEINLEN` and `D_FADEOUTLEN` for the
  user's fade and **separately** `D_FADEINLEN_AUTO` and `D_FADEOUTLEN_AUTO`,
  "in seconds, 0 means no auto-fadein". Two quantities per end rather than one,
  so the studio's de-click fade and the user's fade coexist instead of one
  overwriting the other. Here that is a stored length per end which is zero
  until somebody drags it, and a project-wide automatic length that fills in
  every edge that is still zero. Setting the automatic length to zero disables
  it, which is Reaper's own convention for the same field.
- **Overlapping fades are refused, not allowed to double up.** Ableton's manual
  states it flatly: "A clip's start and end fades cannot overlap each other."
  Worth copying deliberately, because Ardour's library layer clamps each fade
  independently and then lets `read_from_sources` apply both to the same samples
  when they meet, which is an implementation gap rather than a behaviour.

### What was built

`Source/ClipFade.h`, with no JUCE in it: the three shapes as closed forms, the
resolution of what a clip asks for into what its length can actually carry, and
the gain at a beat. The falling half of every shape is the rising half read
backwards rather than a second formula, which is what makes the crossfade
identities exact instead of approximate: `sin((1-u)*pi/2)` is `cos(u*pi/2)` by
the identity and not by rounding.

`Clip` gains four fields, `fadeIn`, `fadeOut` and a shape for each. `Project`
gains `autoFadeSeconds`. The engine's `AudioClipRT` gains the window, built
once per clip in `pushArrangement` and copied into every entry a clip produces,
so a take folder's outer edges fade while its internal comp joins keep the
crossfades they already had, and the two multiply rather than fight. The one
line in `renderAudioClips` that applies `compFadeGain` now applies both, which
is the whole of the engine change: `renderOffline` calls `renderAudioClips`
over the same snapshot, so the export gets fades for free and cannot disagree
with what was heard.

`Project::split` clears the fade at each new inner edge, so the two halves of a
cut are de-clicked by the automatic fade while keeping whatever the user had
drawn at the two outer edges. That is Ardour's behaviour on a split, where a
newly created inner edge always gets a default fade.

### Deliberately left for later

- **Fade handles require the clip to be selected**, the same rule the warp
  markers and the automation handles already follow, because the top of an
  unselected clip is the grab handle for moving it. Reaper and Ardour both show
  fade handles on hover without a selection. One extra click, and worth
  revisiting when there is a reason to touch the playlist's hit testing again.
- **A curve amount, rather than a choice of three shapes.** Reaper from 7.81
  and Logic both expose a continuous curvature, which is a better control than
  a menu. Neither publishes how the number maps to a curve, so doing it here
  means inventing a mapping, which is worth doing deliberately and saying so,
  not as a side effect of this.
- **Ardour's second trim mode**, where dragging from the fade area keeps the
  timeline position at which the fade reaches unity fixed and changes the
  fade's length to suit, rather than moving the fade with the edge. Ardour
  ships both and picks between them by where the drag started. The one built
  here is move-with-the-edge, which is the common case.
- **Refusing a crossfade that has no source material behind the join.** Avid
  states the rule, that "a crossfade cannot be performed on clips that do not
  contain audio material beyond their clip boundaries", and Ardour implements it
  in `verify_xfade_bounds`. It does not arise here yet, because a crossfade is
  an overlap of two clips that are each already only as long as their own
  audio, so there is nothing to fake. It becomes real the moment there is a
  gesture that creates an overlap by dragging a clip's edge out past its source.
- **A fade on a MIDI clip.** Not a thing in any studio checked, and the
  arithmetic would have to act on velocity rather than on gain.
- **The automatic fade is not in the undo history.** It is saved, loaded and
  reset by `clearAll`, but a de-click length is a property of how the studio
  joins audio rather than of the arrangement, and nobody pressing Ctrl+Z after
  drawing a note expects it to move. Recorded because `CLAUDE.md` asks for four
  things and this field deliberately takes three.
- **The automatic de-click length has no home of its own.** It is on the fade
  handle's own menu, marked as applying to the whole project, because that is
  the only place a control for it could go without building a page for it.
  Reaper keeps the same figure in its project defaults and that is where it
  belongs eventually.
- **A real crossfade still has to be made by overlapping two clips.** Dragging
  a fade at an exact join makes a dip rather than a crossfade, because the two
  ramps are consecutive rather than simultaneous, which is inherent to clips
  that do not overlap. Overlapping them works, and the renderer sums them
  correctly, so the gesture exists; what is missing is the one that does it for
  you. Ableton's "adjacent audio clips will automatically get 4 ms crossfades"
  is that gesture, and it works by extending the material rather than by
  shaping it. Doing the same here means a clip's played span reaching past its
  own edges in the snapshot, which touches the warp and stretch geometry, and
  is a night of its own.

### What the audit found

Mutation testing of `ClipFade.h` tried 61 deliberate breakages and the test
caught 54. Eleven survived the first round: six were real gaps and the test was
strengthened until each was caught, and five were argued as no-ops. Eleven
further mutations aimed at the parts that round left thin found one more real
gap and two more no-ops. The seven survivors are all genuine no-ops and the
arguments are in the mutation report; two are worth having in the header and
are now there.

Three of the real gaps are worth recording because of their shape rather than
their fix:

1. **A wrong curve could pass.** `sqrt(x)` is monotone from nothing to one,
   sits exactly at one over root two at its midpoint, and satisfies
   `g(x)^2 + g(1-x)^2 = 1` **exactly**, because `x + (1 - x) = 1`. So it
   answered every property the test asserted about equal power, and was caught
   only by the comparison against the closed form, which is a restatement of
   the implementation. That is precisely the fault `CLAUDE.md` records for
   `PanLaw`'s first test. The test now checks the thing the header's table is
   actually about: which join of each ramp is flat and which is not, measured
   as a one sided difference at each end. `sqrt`'s unity end reads 0.5 whatever
   the step, so it fails on a property now rather than on a formula.
2. **`numShapes` could be changed from three to two and nothing failed**,
   because every identifier check was parameterised by it and was therefore
   checking the count against itself. Meanwhile `ProjectIO` writes the
   S-curve's id as 2 and reads it back through `shapeFromId`, which would no
   longer recognise it, so every saved S-curve fade would have loaded as
   linear: a fade that is quietly the wrong shape, which is the exact failure
   the named fallback exists to avoid.
3. **One clamp of a symmetric looking pair is load bearing and the other is
   provably dead.** `windowFor` raises the fade out's start to the fade in's
   end, and that line is not defensive: the engine reaches it through a
   division by the tempo and a multiplication back by it, and the pair lands
   one unit in the last place past the span on about five per cent of real
   positions, which is an overlap at ordinary places such as a four beat clip
   forty minutes into a session. Its sibling, the clamp of the same value to
   the clip's start, can never bind. Both are documented now, the way `PanLaw.h`
   documents its own survivor.

A separate agent then audited the whole change on the assumption it was wrong,
and found three things that would have shipped. The first two are ordinary
wiring faults; the third is a design error and is the useful one.

1. **A fade edit was invisible to the undo history and to the dirty flag.**
   `Project::sameClip` compares every field of a clip that counts as an edit,
   and the four new ones were not in it. `capture` copied them, so they would
   have ridden in the history, but `commit` never got that far: it saw no
   change, returned false, and `markDirty` was never called. So drawing a fade
   and closing the window lost it with no prompt and no asterisk, and a single
   Ctrl+Z afterwards removed the fade **and** undid the previous unrelated edit
   as one step, with the fade unrecoverable. This is the "captured for undo"
   leg of the four things `CLAUDE.md` asks of new state, failed in the one way
   that leaves everything looking right.
2. **Choosing a fade shape from the menu never reached the engine.** The menu's
   callback committed the edit and repainted, and `pushArrangement` is reached
   only from `project.changed()`. So the painted curve changed shape
   immediately and the engine carried on with the old one, and because of the
   fault above nothing marked the project dirty either, so there was no cue at
   all that the picture and the sound had parted company.
3. **An automatic fade at an abutting join is a hole, not a crossfade.** This
   is the one that matters and the research was quoted and then not followed.
   Clips here do not overlap unless somebody overlaps them, so two abutting
   clips' automatic fades are **consecutive rather than simultaneous**: the
   first ramps down to nothing across its last four milliseconds and the
   second ramps up from nothing across its first four, and the composite gain
   passes through exactly zero at the join. `Project::split` and
   `Project::duplicate` both produce exactly that join, and at a join where the
   waveform was continuous that is strictly worse than the hard cut it
   replaced. Measured by the audit at 48 kHz: up to 0.99 of full scale of
   error, 11 dB below the signal at 1 kHz, and three milliseconds of full scale
   silence removed at every cut. Slicing a drum loop on the grid put a hole on
   every slice; duplicating a one bar loop put one on every bar line.

   The equal gain identity the header leans on, `g(x) + g(1-x) = 1`, is a
   statement about two ramps across the **same** span. Abutting ramps are
   across adjacent spans and the identity says nothing about them. Ableton does
   get a crossfade at an abutting join, which is what its own "adjacent audio
   clips will automatically get 4 ms crossfades" describes, but it gets it by
   overlapping the material: the overlap does the work and the fades only shape
   it. Reading that line as licence to shape two abutting clips was the error.

   The fix is `ClipFade::Request::autoIn` and `autoOut`, set false by
   `Project::edgeIsJoined` wherever another clip on the same track meets this
   one to within a millionth of a beat, which at any sensible tempo is well
   under one sample. An exact join was made exact by the studio rather than by
   hand, so it is the only case where the audio either side is continuous; a
   clip dragged to within a millisecond of another has a real gap and a real
   step and still wants de-clicking. A **drawn** fade is never declined,
   because somebody who drags a handle at a join means it. `ClipFadeTest` now
   asserts the join both ways round: declined, the composite gain is bit for
   bit unity across it, and granted, it reaches zero. Asserting only the first
   would have been passed by a studio with no automatic fade at all.

The audit also found four comments that said something other than what the code
did, which is the fault `CLAUDE.md` records twice for `updateLatency`, and all
four are fixed: the claim that abutting clips' fades overlap, as above; the
claim that an overflowing pair is split in the ratio asked for, when it is
split in the ratio of the two clamped lengths, which is the better rule and now
has the comment that says so; the save side's reason for writing the automatic
length unconditionally, which cannot be the reason, because an older build
cannot write that attribute at all and it is the load side's default that makes
an old project open sensibly; and the test's reason for zero padding the
transform, which is about where the bins land rather than about periodicity.
`"only half as good"` was wrong arithmetic too: 12 against 18 decibels an
octave is a third worse, not half, and it is the order that halves rather than
the figure.

Four smaller things in the playlist, all fixed: the fade band had no minimum
clip width guard, so on a clip narrower than about ten pixels the whole top of
the body became the fade in handle and the trim gesture was unreachable; the
drag had no grab offset, so the fade jumped by up to the five pixel hit
tolerance at the first mouse move; `paintFades` measured its curve from the
clipped left edge rather than from the ramp's own start, so a clip scrolled
half off the left drew its fade in restarted at the viewport edge at the wrong
shape; and double clicking a fade handle dropped a warp marker underneath it.

Checked and found sound, so that nobody re-checks them: the export path (one
application site, `renderOffline` calls the same `renderAudioClips` over the
same snapshot, both `AudioClipRT` construction sites set the window, and an
export starting inside a fade reads the correct partial gain); the "no sample
is ever in both ramps" invariant, over four million random geometries under
sanitizers with lengths from 1e-300 to 1e6 beats; the audio thread, where
`gainAt` allocates nothing, every member of the window has a default
initialiser so an unfilled one reads unity, and a non-finite beat returns unity
before any arithmetic; the warped, stretched, mid-render and folder cases, where
`lengthBeats * 60 / bpm` is the output span in every one; and the de-click
derivation itself, re-derived independently and confirmed, with the measurement
shown not to be reading its own construction or a numeric floor (a deliberate
quantiser collapses the slope to -14.91 and the scatter to 5.56 dB, which is
why the scatter bound was tightened from 6 dB to 2.5).

One gap in the measurement is worth naming rather than fixing: `decayPerOctave`
ramps both ends of its block, so it can only see the worse of the two joins.
Swapping the two columns of the header's table leaves every printed number
unchanged. The join order is now asserted separately, as a one sided difference
at each end, which is what closes it.

---

## 2026-10-13: pan law, and the difference between panning and balancing

### What was looked at

| Candidate | Verdict |
|---|---|
| **Pan law, and a mono panner distinct from the stereo balance control** | **Chosen.** |
| MIDI record alignment, and the instrument tap with it | Deferred again, and the reason is the one the last night named rather than a new one: the figure is easy and the hard part is knowing whether the keyboard is being played live or a pattern is being bounced off the grid. Getting that wrong drags a bounce off the beat, which is worse than the few milliseconds it would fix. Still the right next thing once that distinction exists. |
| Clip fade in and fade out handles, and splice crossfades | Deferred again. Still the largest real gap, still reaches `Project`, `ProjectIO`, the playlist's drag handling and both render paths at once, and most of the work is in the window where nothing tests it. Worth a night that does only that. |
| A tuner | Deferred. Needs a published pitch detector, which is a night on its own, and the useful half is a window. |
| Punch in and punch out recording | Deferred. |
| Fader law | Noted as a real gap for a later night, not chosen. `processInsert` turns the fader position into gain with `(v / 0.8)^2`, so the travel is a squared taper with unity at 0.8 and about +7.75 dB at the top of the range. Every studio tapers a fader in decibels instead, so equal travel is equal decibels through the useful region and the number next to the fader means something. Smaller daily cost than panning, because a fader is ridden by ear anyway, and it changes the meaning of every stored `volume` in every saved project, which needs a version check. |
| A true stereo panner, with position and width | Rejected for tonight, recorded because it came out of the research. Ardour's `2in2out` panner treats each side of a stereo signal as its own mono source and panes both through the same law, which is what gives it a width control; Cubase calls the same idea the Stereo Combined Panner and warns in its own manual that collapsing the two positions to one point "increases the volume of the signal". It is a real feature and the groundwork below is what it would be built on, but it is of little use to somebody recording mono guitar and mono vocals, which is what this studio is for. |

### What was chosen, and why

**Panning a mono source off centre makes it quieter, and there is nothing to
set against that.**

`processInsert` turns the pan control into gain with `min(1, 1 - p)` and
`min(1, 1 + p)`. That is not an approximation of anything: it is exactly
Ardour's stereo balance panner, which does the same thing in
`Pannerbalance::update` (centre leaves both sides alone, and moving off centre
linearly attenuates the opposite side). As a balance control it is correct and
there is nothing wrong with it.

The problem is that it is the only thing here, and it is applied to every
insert whatever is on it. A guitar in one socket of a UMC1820 arrives as a
mono source, centred, which means the same signal in both halves of the
insert's buffer. Pan that hard left and the right half is multiplied by zero,
so the power halves: the guitar drops 3.01 dB the moment it is moved off
centre, and the fader has to be ridden back up to put it where it was. Every
mono track in the session has this, which for somebody who records guitar and
vocals is every track that carries a performance.

Every studio researched treats these as two different controls, chosen by what
is on the track:

- **Logic** gives a mono channel strip a Pan knob and a stereo strip a Balance
  knob by default, and says Balance "differs from Stereo Pan mode in that it
  controls the relative levels of two signals (Left and Right) at their
  outputs".
- **Ardour** ships three separate panners and lets the panner be chosen by
  right clicking it: `1in2out` for a mono source, `2in2out` for a stereo one,
  and `stereobalance` for the case where the content is arbitrary. Its manual
  recommends balance when the content cannot be trusted, because it "works
  with arbitrary content without danger of introducing comb filter artefacts".
- **Cubase** picks the panner per channel from its input and output
  configuration and lets it be changed from the pan control's context menu.
- **Reaper**'s default track pan mode is named for both halves at once,
  stereo balance for a stereo track and mono pan for a mono one.

So the gap is not a wrong formula, it is a missing control. What was built is
the mono panner, and the law it uses, with the balance control left exactly as
it is and still the default.

### Where the behaviour came from

- **The named laws and what each one means** come from Logic's own General
  Audio project settings page, which is the clearest published statement of
  the set and is where the word "compensated" is defined. It offers 0 dB,
  -3 dB, -3 dB Compensated, -4.5 dB, -4.5 dB Compensated, -6 dB and -6 dB
  Compensated, and defines them by the centre: -3 dB routes a centred signal
  "to the left and right output channels with a -3 dB level decrease" while
  the extremes pass "without any level change", and -3 dB Compensated routes a
  centred signal at "the same level" while the extremes get "a +3 dB level
  increase". So the number in a law's name is the gain applied to each side at
  centre, and "compensated" moves the whole curve up so that centre is unity
  instead.
- **The curves** come from Oland and Dannenberg's pan law reading for Carnegie
  Mellon's Introduction to Computer Music, which gives all three with their
  formulas: linear, `L = (pi/2 - theta)(2/pi)` and `R = theta(2/pi)`, half gain
  at centre and a "hole-in-the-middle"; constant power, `L = cos(theta)` and
  `R = sin(theta)`, about 0.71 at centre and total power flat at every
  position; and the -4.5 dB compromise, "the square root of the product of the
  linear and constant power laws", about 0.59 at centre. Those centre gains
  are 0.5, 0.707107 and 0.594604, which are -6.0206 dB, -3.0103 dB and
  -4.5154 dB, so each curve lands on the law Logic names it by without any
  fitting. Nothing here was chosen; the arithmetic was read and checked.
- **Logic's 0 dB law turns out to be the formula already here.** A centred
  signal passing at full level on both sides and an extreme passing at full
  level on one is `min(1, 1 - p)` and `min(1, 1 + p)` exactly. That is worth
  recording because it makes the change safe: the studio has been running
  Logic's 0 dB pan law all along, so keeping it as the default changes no
  existing mix, and Logic's own warning about it, that "a signal panned to the
  center position may sound louder than signals panned hard left or right", is
  a description of the complaint.
- **Constant power as the sensible default for the new mode** is derived here
  rather than copied, because the studios disagree about defaults. -3 dB
  Compensated is the only one of the seven that is both flat in power across
  the sweep, so moving a track does not change its loudness, and unity at
  centre, so switching an insert from balance to pan while it sits centred
  changes nothing at all and cannot click. Every other option fails one of
  those two.

### What was built

`Source/PanLaw.h`, with no JUCE in it: the two modes, the seven laws, the
stored round trip, and the gain pair for a position. `processInsert` keeps only
the load and the two `applyGain` calls, and because playback and `renderOffline`
both go through it, a bounce gets the law for free.

### Deliberately left for later

- **A true stereo panner with width**, as above.
- **Clip gain and the fader law**, both noted above.
- **A per-insert law, rather than one for the project.** Logic and Reaper both
  put the law in project settings, which is what was followed, and a law that
  varied per strip would make a session harder to reason about rather than
  easier.
- **Clipping at the extremes under a compensated law.** A compensated law is
  above unity everywhere but the centre, by up to +6.02 dB at the ends of the
  -6 dB law, which is inherent to what "compensated" means and is what Logic
  documents. Nothing warns about it. A meter already exists on every strip, so
  it is visible, but a strip that clips only when panned is worth a thought
  later.
- **Putting a strip fed from a mono socket into pan mode by itself.** Logic and
  Cubase both pick the panner from the channel's configuration, and
  `InputSource.h` already knows whether an input choice was mono, so the one
  case the studio could infer is exactly the case that matters most here. It
  was left out tonight because assigning an input would then change the level
  of a strip already panned off centre, with nothing to say so, which is the
  shape of fault this file keeps a record of. Worth doing with a visible
  notice, not silently.
- **Smoothing the pan gains.** `processInsert` applies one gain for the whole
  block, so changing the mode or the law during playback steps it at a block
  boundary. Under a compensated law or the 0 dB law a mode change at centre is
  silent, which is the case that matters, but an uncompensated law jumps by its
  own figure. The fader and the pan position already behave this way, so this
  is the mixer's existing habit rather than something new, and it should be
  fixed for all of them at once rather than for the pan law alone.
- **`MixerComponent.h` opens by naming another product to say what this mixer
  is.** Out of scope for a pan law change, and against this project's own rule
  about how to describe itself. One line, worth a tidy pass.

### What the audit found

Twenty five deliberate breakages of `PanLaw.h` were tried and twenty four
failed the test. The survivor is a genuine no-op and is now documented as one
in both the header and the test: taking the pan mode out of the compensation
condition changes nothing, because balance mode has already forced the flat
curve and the flat curve is unity at centre.

A separate agent audited the change against the real JUCE 9.0.3 headers and
found four things worth recording here, all fixed before merging:

1. **The test pinned the properties of every law and the shape of none of
   them.** Constant power could be replaced by a square root crossfade and
   every check still passed: same centre gain, same extremes, same flat power,
   same monotonicity, and 2.89 dB out at half pan. That is the exact failure
   `CLAUDE.md` describes as a number that is present, plausible and wrong, in
   the default law. The test now checks every law against its published curve
   at four thousand positions, which kills that and two more of the same kind.
2. **The law was read inside the insert loop**, so a change arriving mid block
   would have been applied to some inserts and not others, and an export, which
   runs on its own thread while the mixer stays live, could have been mixed
   under one law for its first half and another for its second. It is now read
   once per block and latched once per render, the way the record alignment
   figure is latched when recording starts.
3. **The master strip was offered a pan mode.** Meaningless by definition and
   actively harmful: an uncompensated law there would drop the whole mix by the
   law's figure into every bounce. The menu no longer offers it and the loader
   forces insert 0 to balance whatever the file says.
4. **Three comments described something other than what the code did**,
   including one above `centreGainDb` claiming it returns the figure in a
   law's name when for a compensated law it returns zero. That is the same
   fault `CLAUDE.md` records twice for `updateLatency`, so it is worth naming
   rather than quietly fixing.

The audit also raised the format version bump as a judgement call rather than a
defect: it is unconditional, so a project saved by this build is refused by the
previous release even when every insert is still a balance control, which will
be almost all of them for a while. Writing 3 in that case would keep those
files openable. It was left unconditional, matching versions 2 and 3, because a
format version that depends on the contents of the file is a rule that will be
got wrong by whoever adds the next piece of state.

---

## 2026-10-08: where a recorded take lands on the timeline

### What was looked at

Candidates, judged against daily recording, editing, arranging and mixing of
guitar and vocals through a UMC1820:

| Candidate | Verdict |
|---|---|
| **Record alignment: compensating a take for round trip latency** | **Chosen.** |
| Clip fade in and fade out handles, and splice crossfades | Deferred. Standard in every studio and a real daily gap, but it reaches Project, ProjectIO, the playlist's drag handling and both render paths at once. Worth a night of its own. Note that `CompModel.h` already owns an equal-power crossfade and `AudioClipRT::fade` already carries a per-clip gain shape through both playback and export, so the engine side is mostly built. |
| Pan law | Deferred, but confirmed as a real gap: `mixChannelOutput` pans with `min(1, 1 - p)` and `min(1, 1 + p)`, which is a balance control with a 0 dB law, so a mono source moved off centre loses 3 dB of power and the fader has to be re-ridden. Reaper, Logic and Cubase all expose a pan law choice and all distinguish panning a mono source from balancing a stereo one. Needs research into which laws to offer and how a stereo insert should behave. |
| A tuner | Deferred. Standard in Logic, Cubase, Studio One and Reaper, and daily for a guitarist. Needs a published pitch detector (YIN, de Cheveigne and Kawahara 2002) rather than a guess, and `RealFFT.h` is already here to build on. |
| Dither on export | Rejected for now. Well specified, but exports are already written at 24 bit, where the quantisation floor is below anything audible, so there is nothing for it to fix until a 16 bit export option exists. |
| Punch in and punch out recording | Deferred. Standard everywhere and cheap, but less valuable than alignment: a punch that drops in at the wrong place is only wrong by the same latency this night fixes. |

### What was chosen, and why

**A take does not land where it was played, and what put part of it back was
in the wrong place and wrong in three ways.**

First pass at the diagnosis, recorded here because it was wrong and the
correction is the useful part: the engine was searched for a record offset,
none was found, and the conclusion drawn was that there had never been one.
There had. `MainComponent::finishAudioRecording` read past the head of every
pass by `engine.getRoundTripLatencySamples()` and set the clip's offset to it.
The audit found it, after the first version of this change had been written
and would have applied the correction twice, putting every take early by a
whole round trip. **The lesson for later nights: grep the consumer, not only
the producer.** `Recorder::Take` is produced in the engine and consumed in the
window, and half the behaviour lived at the far end.

What was actually wrong, once that was straight:

1. **The studio's own compensation was left out.** The offset used only the
   device's reported round trip. Put a lookahead limiter on the master and
   every take lands late again by its whole lookahead, because what a player
   hears is the mix after that delay. Nothing says so.
2. **A loop recording lost audio.** The head of each pass was read past, but
   the split points stayed where the transport wrapped, so the last
   milliseconds of each performance were handed to the next pass and then
   trimmed off its head. The last note before the loop came round went in the
   bin.
3. **It was clamped to half a pass**, so a short take was quietly half
   corrected rather than corrected or refused.
4. **It had no test**, because it was in the window. The three above are each
   exactly the kind of silent arithmetic `CLAUDE.md` says to keep out of
   there.

And the thing it has no answer for at all: **a driver that reports nothing.**
JUCE's ASIO backend zeroes both figures when the driver's getLatencies call
fails, so the old offset was zero on exactly that hardware, and there was no
way for anybody to correct it. Every other studio offers one: Pro Tools has a
record offset, Cubase has "Adjust for Record Latency", Logic a recording
delay, Reaper a manual offset per direction, and Ardour its measured systemic
latency.

### Where the behaviour came from

- **JUCE's own contract for the two figures**, read from the 9.0.3 header
  rather than from memory. `juce_audio_devices/audio_io/juce_AudioIODevice.h`:
  `getOutputLatencyInSamples` is "the delay in samples between a callback
  getting a block of data, and that data actually getting played";
  `getInputLatencyInSamples` is "the delay in samples between some audio
  actually arriving at the soundcard, and the callback getting passed this
  block of data". Both are measured at the callback boundary, which is what
  makes them add to exactly the figure wanted here.
- **Ardour as the reference implementation**, read from source. `Route::update
  _signal_latency` sets each processor's `capture_offset` to the route's input
  latency and its `playback_offset` to `_signal_latency + _output_latency`.
  `DiskWriter::check_record_status` then does
  `_first_recordable_sample += _capture_offset + _playback_offset` whenever the
  alignment style is `ExistingMaterial`. So the total is input latency plus
  output latency plus the processing latency in the playback path, and the
  compensation is applied by starting the capture that many samples later in
  the incoming stream rather than by moving the clip.
- **Ardour's two alignment styles** settle the one case that should not be
  compensated. `Track::set_align_choice_from_io` chooses `ExistingMaterial`
  when a track is fed from a physical input and `CaptureTime` when it is not.
  The instrument recorder here taps a channel's own output inside the mixer,
  never a socket, so it is a `CaptureTime` capture and gets no offset.
- **Ardour on the figures being unknowable without measurement**: the manual
  says "the only way to accurately learn about the total (additional) latency
  is to measure it", which is the argument for the manual trim every other
  studio also offers.

### What was built

`Source/RecordAlign.h`, with no JUCE in it, holding two things: the offset
arithmetic, and the alignment of one continuous capture into the passes a loop
recording produces. `Recorder` keeps only the buffer copying.

### Deliberately left for later

- **MIDI record alignment, and the instrument tap with it.** This is the next
  thing to do here. The MIDI tap stamps `midiRecordStart` and every event beat
  straight from the transport, with no offset, and never had one. The figure
  is different and smaller than the audio one: a MIDI note never passes
  through the input converter, so it is the studio's own compensation plus the
  output latency and no input latency. Ardour does exactly that, setting
  `_accumulated_capture_offset = _playback_offset` on its MIDI path.

  Two consequences, derived rather than guessed:

  - **Rec: Audio and MIDI** captures a socket and a keyboard into one take.
    The audio half is now exact and the MIDI half is late by
    `engine + output`, so they sit `engine + output` apart. Before this
    change the audio half was late by `engine` and the MIDI half by
    `engine + output`, so they sat `output` apart. The gap grew, and it is
    never zero, because no device reports an output latency of zero.
  - **The instrument recorder** has the same open question and gets no offset
    for a reason that is a choice rather than a fact. It taps a channel's
    output inside the mixer, so there is nothing to put back on the converter
    side, but a player using the keyboard live is still following backing they
    hear `engine + output` late, so their performance lands that much late.
    When what is being bounced is a pattern off the arrangement there is
    nothing to correct and an offset would drag the bounce off the grid. The
    mode cannot tell a live performance from a bounce, and a bounce off the
    grid is the worse failure, so zero stands. Solving MIDI properly probably
    means knowing which of the two is happening, which is the real work here.
- **The last few milliseconds of a take.** Compensation is applied by starting
  the kept audio later in the capture, which means the tail now ends that much
  earlier, because the engine stops pushing the moment the transport stops.
  Ardour keeps its capture running past the stop point for the same reason
  (`_last_recordable_sample += _capture_offset + _playback_offset`). Doing that
  here means keeping the capture alive after the transport stops, which is
  transport surgery for the sake of five milliseconds of ring-out a second
  after the music ended.
- **Measuring the real round trip with a loopback cable**, the way
  `jack_iodelay` does. That is what makes the manual trim a number instead of
  a guess, and it is a night's work on its own: play a known impulse, record
  it, correlate, report the difference against what the driver claimed.
- **Tapping an instrument recording at the plugin's own reported latency.** The
  instrument recorder reads a channel's output at the playhead, so a latent
  instrument plugin bounces late by its own reported latency. Separate problem,
  separate figure.
