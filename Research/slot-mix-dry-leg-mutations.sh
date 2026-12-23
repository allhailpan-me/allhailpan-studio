#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Mutation harness for Tests/SlotMixDryLegTest.cpp.
#
# The test covers the two headers AudioEngine::processInsert composes to make a
# slot's unprocessed leg: SlotMix.h decides whether the copy and the blend run,
# and LatencyDelay.h holds the copy while it waits. So this breaks both, one way
# at a time, and requires the test to notice.
#
# Compiled with the sanitizers exactly as Tests/run.sh has them, which is not
# optional on this project: four breakages of bounds checks in Source once
# looked like they survived and every one was an out of bounds read that a plain
# -O2 build does not see.
#
# Only SlotMixDryLegTest is run against each mutation. Several of these would
# also be caught by SlotMixTest or LatencyDelayTest, and that is not the
# question being asked here.
#
#   ./Research/slot-mix-dry-leg-mutations.sh
# ---------------------------------------------------------------------------

set -uo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$here/.."
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

CXX="${CXX:-g++}"
flags=(-std=c++20 -O1 -g -Wall -Wextra -Wno-unused-parameter
       -fsanitize=address,undefined -fno-omit-frame-pointer
       -fno-sanitize-recover=undefined -D_GLIBCXX_ASSERTIONS -pthread)
export ASAN_OPTIONS="detect_leaks=1:abort_on_error=0"
export UBSAN_OPTIONS="print_stacktrace=1"

caught=0
survived=0
survivors=()

# $1 name, $2 file, $3 from, $4 to
mutate()
{
    local name="$1" file="$2" from="$3" to="$4"
    local dir="$work/$RANDOM$RANDOM"
    mkdir -p "$dir"
    cp "$root/Source/SlotMix.h" "$root/Source/GainRamp.h" "$root/Source/LatencyDelay.h" "$dir/"

    if ! grep -qF -- "$from" "$dir/$file"; then
        echo "  SKIP  $name (pattern not found, the header has moved under it)"
        survivors+=("$name (pattern not found)")
        survived=$((survived + 1))
        return
    fi

    python3 - "$dir/$file" "$from" "$to" <<'PY'
import io, sys
path, frm, to = sys.argv[1], sys.argv[2], sys.argv[3]
s = io.open(path, encoding='utf-8').read()
assert s.count(frm) == 1, "%s occurs %d times" % (frm, s.count(frm))
io.open(path, 'w', encoding='utf-8').write(s.replace(frm, to, 1))
PY

    if ! "$CXX" "${flags[@]}" -I "$root/Tests/juce-stub" -I "$dir" -I "$root/Source" \
            -o "$dir/t" "$root/Tests/SlotMixDryLegTest.cpp" > "$dir/build.log" 2>&1
    then
        # A mutation that does not compile is caught: the suite would be red.
        echo "  caught (did not compile)  $name"
        caught=$((caught + 1))
        return
    fi

    if "$dir/t" > "$dir/run.log" 2>&1; then
        echo "  SURVIVED  $name"
        survivors+=("$name")
        survived=$((survived + 1))
    else
        echo "  caught  $name"
        caught=$((caught + 1))
    fi
}

echo "=== the gate on the blend loop ==="

mutate "1  blendIsIdentity ignores the ramp" SlotMix.h \
    'return clampDry (dry) == (double) noDry && ramp.settled ((double) noDry);' \
    'return clampDry (dry) == (double) noDry;'

mutate "2  blendIsIdentity ignores the control" SlotMix.h \
    'return clampDry (dry) == (double) noDry && ramp.settled ((double) noDry);' \
    'return ramp.settled ((double) noDry);'

mutate "3  blendIsIdentity inverted" SlotMix.h \
    'return clampDry (dry) == (double) noDry && ramp.settled ((double) noDry);' \
    'return ! (clampDry (dry) == (double) noDry && ramp.settled ((double) noDry));'

mutate "4  blendIsIdentity asks about the far end" SlotMix.h \
    'return clampDry (dry) == (double) noDry && ramp.settled ((double) noDry);' \
    'return clampDry (dry) == (double) allDry && ramp.settled ((double) allDry);'

mutate "5  blendIsIdentity true everywhere" SlotMix.h \
    'return clampDry (dry) == (double) noDry && ramp.settled ((double) noDry);' \
    'return true;'

mutate "6  blendIsIdentity never true" SlotMix.h \
    'return clampDry (dry) == (double) noDry && ramp.settled ((double) noDry);' \
    'return false;'

mutate "7  the identity is a tolerance rather than the position" SlotMix.h \
    'return clampDry (dry) == (double) noDry && ramp.settled ((double) noDry);' \
    'return clampDry (dry) < 1.0e-9 && ramp.settled ((double) noDry);'

echo "=== the gate on the unprocessed copy ==="

mutate "8  canSkipDryTap drops the latency test" SlotMix.h \
    'return delaySamples <= 0 && blendIsIdentity (dry, ramp);' \
    'return blendIsIdentity (dry, ramp);'

mutate "9  canSkipDryTap drops the blend test" SlotMix.h \
    'return delaySamples <= 0 && blendIsIdentity (dry, ramp);' \
    'return delaySamples <= 0;'

mutate "10 canSkipDryTap off by one on the latency" SlotMix.h \
    'return delaySamples <= 0 && blendIsIdentity (dry, ramp);' \
    'return delaySamples <= 1 && blendIsIdentity (dry, ramp);'

mutate "11 canSkipDryTap tests the wrong side of zero" SlotMix.h \
    'return delaySamples <= 0 && blendIsIdentity (dry, ramp);' \
    'return delaySamples >= 0 && blendIsIdentity (dry, ramp);'

echo "=== the blend itself, at the identity position ==="

mutate "12 the two gains swapped" SlotMix.h \
    'return { 1.0 - d, d };' \
    'return { d, 1.0 - d };'

mutate "13 the wet gain loses the position" SlotMix.h \
    'return { 1.0 - d, d };' \
    'return { 1.0, d };'

mutate "14 the dry gain is never quite nothing" SlotMix.h \
    'return { 1.0 - d, d };' \
    'return { 1.0 - d, d + 1.0e-9 };'

mutate "15 a non-finite target passes through clampDry" SlotMix.h \
    'if (! std::isfinite (dry))
            return (double) noDry;' \
    'if (false)
            return (double) noDry;'

mutate "16 clampDry lets the far end run past" SlotMix.h \
    'return std::clamp (dry, (double) noDry, (double) allDry);' \
    'return std::clamp (dry, (double) noDry, 2.0 * (double) allDry);'

echo "=== the line the copy waits in ==="

mutate "17 prepare resets only when it grew" LatencyDelay.h \
    '            ring.setSize (juce::jmax (numChannels, ring.getNumChannels()), size, false, true, true);
        }

        reset();' \
    '            ring.setSize (juce::jmax (numChannels, ring.getNumChannels()), size, false, true, true);
            reset();
        }'

mutate "18 prepare does not reset at all" LatencyDelay.h \
    '        reset();
    }

    void reset() noexcept' \
    '    }

    void reset() noexcept'

mutate "19 setDelay does not flush what is in flight" LatencyDelay.h \
    '        if (wanted != delay)
        {
            delay = wanted;
            reset();
        }' \
    '        if (wanted != delay)
        {
            delay = wanted;
        }'

mutate "20 the read wraps the wrong way" LatencyDelay.h \
    '                if (readPos < 0)
                    readPos += size;' \
    '                if (readPos < 0)
                    readPos += delay;'

mutate "21 the line reads one sample late" LatencyDelay.h \
    '                int readPos = w - delay;' \
    '                int readPos = w - delay - 1;'

mutate "22 the line reads one sample early" LatencyDelay.h \
    '                int readPos = w - delay;' \
    '                int readPos = w - delay + 1;'

mutate "23 the write and the read are the other way round" LatencyDelay.h \
    '                const float delayed = line[readPos];
                line[w] = data[i];
                data[i] = delayed;' \
    '                line[w] = data[i];
                data[i] = line[readPos];'

mutate "24 the write position does not advance across blocks" LatencyDelay.h \
    '        writePos += numSamples;' \
    '        writePos += 0;'

mutate "25 a delay of zero is still processed" LatencyDelay.h \
    '        if (delay <= 0 || size <= 0 || numSamples <= 0)' \
    '        if (size <= 0 || numSamples <= 0)'

mutate "26 the ring is one sample short" LatencyDelay.h \
    'const int wanted = juce::jmax (1, maxDelaySamples + maxBlockSamples + 1);' \
    'const int wanted = juce::jmax (1, maxDelaySamples + maxBlockSamples);'

mutate "27 the ring is sized to the block alone" LatencyDelay.h \
    'const int wanted = juce::jmax (1, maxDelaySamples + maxBlockSamples + 1);' \
    'const int wanted = juce::jmax (1, maxBlockSamples + 1);'

mutate "28 setDelay clamps to the block instead of the ring" LatencyDelay.h \
    'const int wanted = juce::jlimit (0, juce::jmax (0, size - 1), samples);' \
    'const int wanted = juce::jlimit (0, juce::jmax (0, 256), samples);'

echo
echo "=============================================================="
echo "caught $caught, survived $survived"
if [ ${#survivors[@]} -gt 0 ]; then
    echo "survivors:"
    for s in "${survivors[@]}"; do echo "  - $s"; done
fi
echo "=============================================================="
