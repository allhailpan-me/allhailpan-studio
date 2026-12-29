#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Builds and runs every standalone test in this directory.
#
# JUCE cannot be compiled in a few seconds, and most of the logic that would be
# silently wrong here is arithmetic that does not need it. So anything ending
# in Test.cpp is expected to build against the headers in Source/ alone, with
# no JUCE and no CMake, and to exit non-zero when it finds a problem. CI runs
# this script on every push, which is what keeps these honest: a test nothing
# executes is a comment that takes longer to write.
#
# Sanitizers are on because two of the bugs these caught were an out of bounds
# read and an unsequenced expression, neither of which shows up as a wrong
# answer until the day it does.
#
# Files named *Probe.cpp are deliberately not run. They are measurements that
# informed a design decision, kept so the decision can be rechecked, and they
# need third party sources and minutes rather than seconds.
#
#   ./Tests/run.sh            from anywhere in the repository
# ---------------------------------------------------------------------------

set -uo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$here/../Source"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

CXX="${CXX:-g++}"
# -pthread because one check cannot be written without a second thread. The
# tear check in Tuner.h's ring compares the write counter before and after a
# copy, and single threaded those two reads are the same read: three separate
# breakages of that line, including removing it entirely, passed the whole
# suite until a real writer was put behind it.
# -D_GLIBCXX_ASSERTIONS turns the subscript on std::array, std::vector and
# std::string into a checked one. The sanitizers do not cover this, and the
# reason is worth knowing rather than taking on trust: an array that is a
# member of an object lives inside that object's own allocation, so reading one
# past the end of it reads the next member and address sanitizer has nothing to
# complain about. Writing past the end of the whole object it does catch.
#
# So the two halves of the same mistake behave differently, which is exactly
# how it hides. VoiceAllocator.h has three loops of the form
# `for (int i = 0; i < NumVoices; ++i)`. Changing the one in findSilent to
# `i <=` makes noteOn write voices[NumVoices], past the end of the object, and
# the suite already caught it. Changing the one in findOldest, or the retrigger
# loop in noteOn, only reads voices[NumVoices].sounding, which lands inside the
# counter member sitting after the array, and both passed the whole sanitized
# suite. So did removing the bounds guard in voiceFinished. With this flag all
# three abort on the line that did it.
# float-cast-overflow is named separately because GCC does not put it in
# -fsanitize=undefined, and nor does -fno-sanitize-recover=undefined cover it.
# So converting a double outside the range of an int, or a NaN, to an int was
# undefined behaviour that the whole of this suite was blind to: it quietly
# yields the most negative int and nothing says a word.
#
# That is worth more than it sounds, because a compiler is also free to
# evaluate that conversion itself. SpectralEdit.h clamps a dragged position
# before converting it, for exactly this reason, and a mutation that moved the
# clamp to after the conversion survived the test that was written to catch
# it: the check passed literals, GCC folded the undefined conversion at
# compile time, saturated it, and arrived at the right answer. At run time the
# same code lands on bin zero instead of the last bin, which is a repair
# applied at the other end of the spectrum. So a check of this kind has to
# launder its inputs through a volatile as well, and the flag is what catches
# the cases nobody thought to launder.
flags=(-std=c++20 -O1 -g -Wall -Wextra -Wno-unused-parameter
       -fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer
       -fno-sanitize-recover=undefined,float-cast-overflow
       -D_GLIBCXX_ASSERTIONS -pthread)

# Halting on the first undefined behaviour rather than carrying on means the
# exit code is trustworthy. Leak detection stays on; these are small programs
# and a leak here is a real mistake.
export ASAN_OPTIONS="detect_leaks=1:abort_on_error=0"
export UBSAN_OPTIONS="print_stacktrace=1"

shopt -s nullglob
tests=("$here"/*Test.cpp)
shopt -u nullglob

if [ ${#tests[@]} -eq 0 ]; then
    echo "No tests found in $here"
    exit 1
fi

failed=0

for test_file in "${tests[@]}"; do
    name="$(basename "$test_file" .cpp)"
    echo "=============================================================="
    echo "$name"
    echo "=============================================================="

    # juce-stub comes first so a header under test can include its JUCE module
    # and get nothing, leaving the test to declare the few types it really
    # uses. See Tests/juce-stub/README.md.
    if ! "$CXX" "${flags[@]}" -I "$here/juce-stub" -I "$source_dir" \
            -o "$work/$name" "$test_file"; then
        echo "::error::$name failed to compile"
        failed=1
        continue
    fi

    if ! "$work/$name"; then
        echo "::error::$name failed"
        failed=1
    fi
    echo
done

if [ "$failed" -ne 0 ]; then
    echo "Some tests failed."
    exit 1
fi

echo "All ${#tests[@]} test program(s) passed."
