#!/usr/bin/env bash
# Mutation harness: breaks a copy of Source/SlotMix.h one way at a time and
# checks that Tests/SlotMixTest.cpp catches it, compiled with exactly the
# flags Tests/run.sh uses. A harness weaker than the real run reports gaps
# that are not there.
set -uo pipefail
repo="/home/claude/allhailpan-studio"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
flags=(-std=c++20 -O1 -g -Wall -Wextra -Wno-unused-parameter
       -fsanitize=address,undefined -fno-omit-frame-pointer
       -fno-sanitize-recover=undefined -D_GLIBCXX_ASSERTIONS -pthread)
export ASAN_OPTIONS="detect_leaks=1:abort_on_error=0"

run_one() {
    local name="$1"; shift
    rm -rf "$work/Source"; cp -r "$repo/Source" "$work/Source"
    python3 - "$work/Source/SlotMix.h" "$@" <<'PY'
import sys
path=sys.argv[1]; old=sys.argv[2]; new=sys.argv[3]
s=open(path,encoding='utf-8').read()
if s.count(old)!=1:
    print("MUTATION DID NOT APPLY:", old[:60]); sys.exit(3)
open(path,'w',encoding='utf-8').write(s.replace(old,new,1))
PY
    [ $? -eq 3 ] && { echo "$name: COULD NOT APPLY"; return; }
    if ! g++ "${flags[@]}" -I "$repo/Tests/juce-stub" -I "$work/Source" \
            -o "$work/t" "$repo/Tests/SlotMixTest.cpp" 2>/dev/null; then
        echo "$name: CAUGHT (did not compile)"
        return
    fi
    if "$work/t" > "$work/out" 2>&1; then
        echo "$name: SURVIVED"
    else
        echo "$name: CAUGHT ($(grep -c FAIL "$work/out") checks)"
    fi
}

# M1: the ramp advanced once per channel instead of once per sample pair
run_one "M1  ramp per channel" \
'        for (int i = 0; i < numSamples; ++i)
        {
            // Through gainsFor rather than written out again, so the law lives
            // in exactly one place and a test that exercises the pair is
            // exercising what the blend uses.
            const auto g = gainsFor (ramp.next (to, step));

            for (int c = 0; c < numChannels; ++c)
                wet[c][i] = (float) ((double) wet[c][i] * g.wet + (double) dry[c][i] * g.dry);
        }' \
'        for (int c = 0; c < numChannels; ++c)
            for (int i = 0; i < numSamples; ++i)
            {
                const auto g = gainsFor (ramp.next (to, step));
                wet[c][i] = (float) ((double) wet[c][i] * g.wet + (double) dry[c][i] * g.dry);
            }'

# M8: the blend stops clamping its own target
run_one "M8  no clamp in blendBlock" \
'        const double to = clampDry (target);' \
'        const double to = target;'

# M9: the blend takes a hundred times as long
run_one "M9  blendSeconds x100" \
'    inline constexpr double blendSeconds = GainRamp::levelSeconds;' \
'    inline constexpr double blendSeconds = 0.5;'

# M10: the blend ignores the ramp and jumps to its target
run_one "M10 ramp ignored" \
'            const auto g = gainsFor (ramp.next (to, step));' \
'            const auto g = gainsFor (to); ramp.next (to, step);'

# M2: equal power instead of linear, re-run as a control
run_one "M2  equal power law" \
'        const double d = clampDry (dry);
        return { 1.0 - d, d };' \
'        const double d = clampDry (dry);
        return { std::sqrt (1.0 - d), std::sqrt (d) };'

# M3: the dry tap skipped on a latent slot
run_one "M3  skip rule drops the delay condition" \
'        return delaySamples <= 0 && blendIsIdentity (dry, ramp);' \
'        return blendIsIdentity (dry, ramp);'

# M5: the non-finite guard removed
run_one "M5  clampDry drops the non-finite guard" \
'        if (! std::isfinite (dry))
            return (double) noDry;

        return std::clamp (dry, (double) noDry, (double) allDry);' \
'        return std::clamp (dry, (double) noDry, (double) allDry);'

# M13: the dry leg taken at the current block rather than the delayed one is
# not expressible in this header, so the nearest thing: the ceiling removed
run_one "M13 maxDryDelay removed as a bound" \
'    inline constexpr int maxDryDelay = 1 << 20;' \
'    inline constexpr int maxDryDelay = 8;'

# M14: the conversion between what is shown and what is stored, inverted
run_one "M14 mixFromDry not inverted" \
'    inline double mixFromDry (double dry) noexcept { return 1.0 - clampDry (dry); }' \
'    inline double mixFromDry (double dry) noexcept { return clampDry (dry); }'

# M15: the blend reads the dry from the wrong channel
run_one "M15 dry read from channel 0 always" \
'                wet[c][i] = (float) ((double) wet[c][i] * g.wet + (double) dry[c][i] * g.dry);' \
'                wet[c][i] = (float) ((double) wet[c][i] * g.wet + (double) dry[0][i] * g.dry);'

# M16: blendIsIdentity ignores whether the ramp has arrived
run_one "M16 blendIsIdentity drops ramp.settled" \
'        return clampDry (dry) == (double) noDry && ramp.settled ((double) noDry);' \
'        return clampDry (dry) == (double) noDry;'
