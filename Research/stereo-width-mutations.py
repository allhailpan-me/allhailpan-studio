#!/usr/bin/env python3
"""
Mutation set for the stereo width: Source/StereoWidth.h against
Tests/StereoWidthTest.cpp.

In the tree rather than quoted in a pull request, which is the precedent
Research/vca-mutations.py and Research/vca-audit-mutations.py set two commits
earlier, and for CLAUDE.md's reason: a figure that cannot be rechecked is a
figure taken on trust, and this project's recurring fault is a number that is
present, plausible and wrong. The first version of this feature reported
"25 of 25 caught" with no harness in the tree, and an audit then wrote three
mutations of isUnity that survived it. Both facts are in Research/BACKLOG.md
under 2026-12-22, and this file is so that the next person can produce the
figure instead of believing it.

The broken copies are compiled WITH THE SANITIZERS, with exactly the flags
Tests/run.sh uses, for the reason CLAUDE.md records: four deliberate breakages
elsewhere in this project looked like they survived and every one of them was
an out of bounds read that the sanitized suite catches and a plain -O2 build
does not.

THREE OF THESE ARE EXPECTED TO SURVIVE and are marked. The header's own
static_assert ties coefficients(minimum) to ControlRoom::foldPerLeg, so several
mutations never reach the test at all: a compile refusal is the strongest
possible catch and says nothing whatever about the test. Those are run twice,
once as they are and once with the assert stripped, and the second run is the
one that says anything. A mutation marked no-op is a claim the header makes
about something being redundant, and a confirmed no-op is how such a claim
stops being taken on trust.

WHAT THIS HARNESS CANNOT REACH, and the warning matters more than the score:
the engine, the loader and the mixer strip need JUCE and are not compiled here,
so every fault the 12-22 audit actually found, the dead knob in pan mode, the
loader reading a non numeric attribute as mono, the strip reset that left the
width behind, is invisible to it. A full score here says the matrix is sound
and says nothing about whether the studio applies it correctly.

    python3 Research/stereo-width-mutations.py            all of them
    python3 Research/stereo-width-mutations.py 4 11       just those two
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
HEADER = os.path.join("Source", "StereoWidth.h")
TEST = os.path.join(ROOT, "Tests", "StereoWidthTest.cpp")

# Exactly Tests/run.sh, which is the whole point of the paragraph above.
FLAGS = [
    "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-fno-sanitize-recover=undefined", "-D_GLIBCXX_ASSERTIONS", "-pthread",
]

# The static_assert that refuses several of these before the test can run.
ASSERT_BLOCK = """static_assert (coefficients (minimum).same  == ControlRoom::foldPerLeg
            && coefficients (minimum).cross == ControlRoom::foldPerLeg,
               "a width of nothing must be exactly the control room's mono fold");"""

# (name, old, new, expectation) where expectation is "caught" or "no-op".
MUTATIONS = [
    # The convention, which is the 3.01 dB this whole header is about.
    ("the orthonormal 1/sqrt(2) convention",
     "return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };",
     "return { 0.70710678118654752 * (1.0 + width), 0.70710678118654752 * (1.0 - width) };",
     "caught"),
    ("the halving dropped from both coefficients",
     "return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };",
     "return { (1.0 + width), (1.0 - width) };",
     "caught"),
    ("the halving dropped from the same coefficient only",
     "return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };",
     "return { (1.0 + width), 0.5 * (1.0 - width) };",
     "caught"),
    ("the halving dropped from the cross coefficient only",
     "return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };",
     "return { 0.5 * (1.0 + width), (1.0 - width) };",
     "caught"),
    ("the sign of the cross coefficient flipped",
     "return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };",
     "return { 0.5 * (1.0 + width), 0.5 * (width - 1.0) };",
     "caught"),
    ("same and cross exchanged",
     "return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };",
     "return { 0.5 * (1.0 - width), 0.5 * (1.0 + width) };",
     "caught"),

    # Ardour's mechanism, which is the one the research chose against. This is
    # the mutation the mono fold's invariance exists to catch.
    ("Ardour's mid boost added, which is the other mechanism entirely",
     "return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };",
     "const double mid = 1.415891569 - 0.415891569 * width * width;\n"
     "    return { 0.5 * (mid + width), 0.5 * (mid - width) };",
     "caught"),
    ("a mid bulge that is exact at nothing and at unity, so only a sweep sees it",
     "return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };",
     "const double mid = 1.0 + 0.025 * width * (1.0 - width);\n"
     "    return { 0.5 * (mid + width), 0.5 * (mid - width) };",
     "caught"),
    ("the side gain out by one per cent",
     "return { 0.5 * (1.0 + width), 0.5 * (1.0 - width) };",
     "return { 0.5 * (1.0 + 1.01 * width), 0.5 * (1.0 - 1.01 * width) };",
     "caught"),

    # apply, which is where a correct matrix can still be wired up wrongly.
    ("apply giving both legs the same output",
     "    return { c.same * left + c.cross * right,\n"
     "             c.cross * left + c.same * right };",
     "    return { c.same * left + c.cross * right,\n"
     "             c.same * left + c.cross * right };",
     "caught"),
    ("apply dropping the cross term from the right leg",
     "    return { c.same * left + c.cross * right,\n"
     "             c.cross * left + c.same * right };",
     "    return { c.same * left + c.cross * right,\n"
     "             c.same * right };",
     "caught"),
    ("apply reading the left leg twice on the right output",
     "    return { c.same * left + c.cross * right,\n"
     "             c.cross * left + c.same * right };",
     "    return { c.same * left + c.cross * right,\n"
     "             c.cross * left + c.same * left };",
     "caught"),
    ("apply short circuiting when the cross term is a half",
     "    return { c.same * left + c.cross * right,\n"
     "             c.cross * left + c.same * right };",
     "    if (c.cross == 0.5)\n"
     "        return { left, right };\n\n"
     "    return { c.same * left + c.cross * right,\n"
     "             c.cross * left + c.same * right };",
     "caught"),

    # isUnity, which is the predicate processInsert skips the whole matrix on.
    # The three fast paths below are the audit's, and they survived the first
    # version of this test: every sweep over it drew continuously and the hand
    # picked neighbours only bracketed unity, so no named width was ever asked.
    ("isUnity made approximate",
     "    return width == unity;",
     "    return std::abs (width - unity) < 1.0e-9;",
     "caught"),
    ("isUnity against the wrong constant",
     "    return width == unity;",
     "    return width == minimum;",
     "caught"),
    ("isUnity always false, so the matrix is never skipped",
     "    return width == unity;",
     "    return false;",
     "caught"),
    ("isUnity always true, so the matrix is never applied",
     "    return width == unity;",
     "    return true;",
     "caught"),
    ("isUnity with a fast path at the bottom of the range: 0 % stays wide",
     "    return width == unity;",
     "    return width == unity || width == minimum;",
     "caught"),
    ("isUnity with a fast path at the top of the range",
     "    return width == unity;",
     "    return width == unity || width == maximum;",
     "caught"),
    ("isUnity with a fast path at the channel swap",
     "    return width == unity;",
     "    return width == unity || width == -unity;",
     "caught"),

    # resolve, which is the only thing between a project file and the matrix.
    ("resolve handing a NaN back through the clamp",
     "    if (std::isnan (stored))\n        return unity;",
     "    if (false)\n        return unity;",
     "caught"),
    ("resolve defaulting a stored zero to unity, which loses a real setting",
     "    return std::clamp (stored, minimum, maximum);",
     "    return stored == minimum ? unity : std::clamp (stored, minimum, maximum);",
     "caught"),
    ("resolve clamped to Ardour's range, which cannot widen at all",
     "    return std::clamp (stored, minimum, maximum);",
     "    return std::clamp (stored, minimum, unity);",
     "caught"),
    ("resolve with no lower clamp",
     "    return std::clamp (stored, minimum, maximum);",
     "    return std::min (stored, maximum);",
     "caught"),
    ("resolve with no upper clamp",
     "    return std::clamp (stored, minimum, maximum);",
     "    return std::max (stored, minimum);",
     "caught"),

    # bound, which is the header's overflow claim written as arithmetic.
    ("bound summing the coefficients rather than their magnitudes",
     "    return std::abs (c.same) + std::abs (c.cross);",
     "    return c.same + c.cross;",
     "caught"),
    ("bound as the difference of the magnitudes",
     "    return std::abs (c.same) + std::abs (c.cross);",
     "    return std::abs (std::abs (c.same) - std::abs (c.cross));",
     "caught"),

    # The named widths themselves.
    ("maximum moved to 1.5, which shortens the half that widens",
     "inline constexpr double maximum = 2.0;",
     "inline constexpr double maximum = 1.5;",
     "caught"),
    ("minimum moved off mono",
     "inline constexpr double minimum = 0.0;",
     "inline constexpr double minimum = 0.1;",
     "caught"),
    ("unity moved, so a file written before widths existed changes the mix",
     "inline constexpr double unity = 1.0;",
     "inline constexpr double unity = 0.9;",
     "caught"),

    # The three the header says are redundant. A confirmed no-op is the point.
    ("the static_assert removed, which the header calls belt and braces",
     ASSERT_BLOCK,
     "",
     "no-op"),
    ("Pair's default member initialisers dropped",
     "    double left  = 0.0;\n    double right = 0.0;",
     "    double left;\n    double right;",
     "no-op"),
    ("Coefficients' default member initialisers dropped",
     "    double same  = 1.0;\n    double cross = 0.0;",
     "    double same;\n    double cross;",
     "no-op"),
]


def run_one(index, mutation, strip_assert):
    name, old, new, expectation = mutation
    work = tempfile.mkdtemp(prefix="swmut%d_" % index)

    try:
        source = os.path.join(work, "Source")
        shutil.copytree(os.path.join(ROOT, "Source"), source)

        path = os.path.join(work, HEADER)
        with open(path, encoding="utf-8") as f:
            text = f.read()

        if text.count(old) != 1:
            return (index, name, expectation, "ANCHOR",
                    "the anchor appears %d times, so the header has moved under this "
                    "harness and the mutation was not applied" % text.count(old))

        text = text.replace(old, new)

        # Stripping the assert is what makes a run say something about the
        # test rather than about the compiler.
        if strip_assert and ASSERT_BLOCK in text:
            text = text.replace(ASSERT_BLOCK, "")

        with open(path, "w", encoding="utf-8") as f:
            f.write(text)

        binary = os.path.join(work, "mutant")
        build = subprocess.run(
            ["g++"] + FLAGS + ["-I", os.path.join(ROOT, "Tests", "juce-stub"),
                               "-I", source, "-o", binary, TEST],
            capture_output=True, text=True)

        if build.returncode != 0:
            refused_by_assert = "mono fold" in build.stderr
            return (index, name, expectation,
                    "COMPILE" if refused_by_assert else "COMPILE?",
                    "refused by the header's own static_assert" if refused_by_assert
                    else "did not compile for some other reason:\n" + build.stderr[-700:])

        env = dict(os.environ,
                   ASAN_OPTIONS="detect_leaks=1:abort_on_error=0",
                   UBSAN_OPTIONS="print_stacktrace=1")
        ran = subprocess.run([binary], capture_output=True, text=True, env=env, timeout=900)

        if ran.returncode != 0:
            first = next((line.strip() for line in ran.stdout.splitlines()
                          if line.strip().startswith("FAIL")), "")
            return (index, name, expectation, "CAUGHT", first[:200])

        return (index, name, expectation, "SURVIVED", "")

    except subprocess.TimeoutExpired:
        return (index, name, expectation, "TIMEOUT", "")
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    wanted = [int(a) for a in sys.argv[1:]] or list(range(1, len(MUTATIONS) + 1))
    chosen = [(i, MUTATIONS[i - 1]) for i in wanted]

    for strip_assert in (False, True):
        print("=" * 78)
        print("WITH the header's static_assert" if not strip_assert
              else "WITHOUT it, which is the run that says anything about the test")
        print("=" * 78)

        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            results = sorted(pool.map(
                lambda c: run_one(c[0], c[1], strip_assert), chosen))

        caught = survived = noop = other = 0

        for index, name, expectation, verdict, detail in results:
            print("%2d  %-9s %s" % (index, verdict, name))
            if detail:
                print("      %s" % detail)

            if verdict in ("CAUGHT", "COMPILE"):
                caught += 1
            elif verdict == "SURVIVED" and expectation == "no-op":
                noop += 1
            elif verdict == "SURVIVED":
                survived += 1
            else:
                other += 1

        print("\n%d caught, %d survived as expected no-ops, %d SURVIVED unexpectedly"
              % (caught, noop, survived)
              + (", %d could not be run" % other if other else ""))
        print()

    return 0


if __name__ == "__main__":
    sys.exit(main())
