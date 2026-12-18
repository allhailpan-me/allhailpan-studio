// Reproduces the measurements `Fx/WaveFolder.h` publishes and CLAUDE.md
// quotes, and which nothing in the repository reproduced until this file.
//
// Not run by run.sh. It sweeps notes against a discrete Fourier transform at
// several drives and takes a couple of minutes.
//
// Three questions.
//
// 1. The table behind `foldsCleanlyBelow`: the highest note whose stray
//    partials stay below -70 dB, per drive, at a 48 kHz base rate. The header
//    publishes
//
//        drive    1     2     3     4     6     8    12    16
//        hertz  4494  3199  2550  2033  1447  1153   821   655
//
//    and the fit `(rate / 48000) * 10500 / (1.6 + drive)` is said to be pulled
//    down from it so that the figure is pessimistic at every drive. Both
//    halves of that are checked here: the measurement, and the fit against it.
//
// 2. Whether the same claim holds on the voice's entry point. `Synth/Voice.h`
//    runs its own oversampler and calls `prepareAtRate` with the oversampled
//    rate, which makes `foldsCleanlyBelow` four times larger for a folder
//    doing identical arithmetic at an identical rate. `Tests/WaveFolderTest.cpp`
//    has the equality of the two paths; this file has what the figure is
//    worth on each of them.
//
// 3. What the aliasing actually measures across the range the header claims,
//    which is the "95 to 105 dB down" figure CLAUDE.md quotes.
//
// The input is a full scale sine, which is what `Tests/WaveFolderTest.cpp`
// feeds its own harness. That matters and the published table does not say it:
// a folder's clean range depends on the product of the input level and the
// drive, so the same table measured at 0.8 of full scale reads about a quarter
// higher at the top of the drive range. Anybody rechecking these numbers has
// to drive it as hard as this does or they will not get them.
//
//   g++ -std=c++20 -O2 -I Tests/juce-stub -I Source -o /tmp/wfprobe \
//       Tests/WaveFolderProbe.cpp && /tmp/wfprobe

#include "Fx/WaveFolder.h"
#include "Fx/Oversampler.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>

namespace
{

constexpr double pi = 3.14159265358979323846;
constexpr double base = 48000.0;

// A radix-2 transform, written here rather than taken from Source/RealFFT.h so
// that a fault in the thing being measured cannot be hidden by a fault in the
// instrument measuring it.
void fft (std::vector<std::complex<double>>& a)
{
    const std::size_t n = a.size();

    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;

        for (; j & bit; bit >>= 1)
            j ^= bit;

        j ^= bit;

        if (i < j)
            std::swap (a[i], a[j]);
    }

    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const double theta = -2.0 * pi / (double) len;

        for (std::size_t i = 0; i < n; i += len)
        {
            for (std::size_t k = 0; k < len / 2; ++k)
            {
                const std::complex<double> w (std::cos (theta * (double) k),
                                              std::sin (theta * (double) k));
                const auto u = a[i + k];
                const auto v = a[i + k + len / 2] * w;

                a[i + k]             = u + v;
                a[i + k + len / 2]   = u - v;
            }
        }
    }
}

/** How much of the output is not a harmonic of the note, in decibels.

    The note is kept off the bin grid on purpose: a signal that repeats
    exactly still repeats exactly after its harmonics have folded, so on the
    grid every folded partial would land on a harmonic and be invisible.

    The window is a four term Blackman-Harris, whose highest sidelobe is about
    -92 dB, and bins within eight of a harmonic are not counted, which puts the
    leakage well below that. That is this measurement's own floor and it is
    worth knowing before believing any number it prints: a reading at -92 dB
    may be the window rather than the folder.
*/
double aliasFloorDb (const std::vector<double>& rendered, double frequency)
{
    const std::size_t n = rendered.size();

    std::vector<std::complex<double>> spectrum (n);

    const double a0 = 0.35875, a1 = 0.48829, a2 = 0.14128, a3 = 0.01168;

    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = 2.0 * pi * (double) i / (double) (n - 1);

        spectrum[i] = rendered[i] * (a0 - a1 * std::cos (t)
                                        + a2 * std::cos (2.0 * t)
                                        - a3 * std::cos (3.0 * t));
    }

    fft (spectrum);

    const double binHz = base / (double) n;

    double loudest = 0.0, stray = 0.0;
    int strayBins = 0;

    for (std::size_t k = 10; k <= n / 2; ++k)
    {
        const double hz = (double) k * binHz;
        const double magnitude = std::abs (spectrum[k]);
        const double nearest = std::floor (hz / frequency + 0.5);

        if (nearest >= 1.0 && std::fabs (hz - nearest * frequency) / binHz <= 8.0)
        {
            loudest = std::max (loudest, magnitude);
            continue;
        }

        ++strayBins;
        stray = std::max (stray, magnitude);
    }

    if (strayBins < 30 || ! (loudest > 0.0))
        return -1000.0;

    return 20.0 * std::log10 (stray / loudest + 1e-300);
}

constexpr std::size_t window = 16384;
constexpr int settle = 4096;        // let the oversampler's filters fill

/** The folder's own path: it oversamples internally. */
std::vector<double> foldThroughProcess (double drive, double hz)
{
    Fx::WaveFolder folder;
    folder.prepare (base, 256);
    folder.setDrive (drive);

    std::vector<double> out;
    out.reserve (window);

    std::vector<double> block (256);
    long long index = 0;

    while (out.size() < window + (std::size_t) settle)
    {
        for (int i = 0; i < 256; ++i, ++index)
            block[(std::size_t) i] = std::sin (2.0 * pi * hz * (double) index / base);

        folder.process (block.data(), 256);

        for (double v : block)
            out.push_back (v);
    }

    return { out.begin() + settle, out.begin() + settle + (long) window };
}

/** The voice's path: an external oversampler, and `prepareAtRate`. */
std::vector<double> foldThroughVoiceWiring (double drive, double hz)
{
    Fx::Oversampler os;
    os.prepare (base, 4, 1);

    Fx::WaveFolder folder;
    folder.prepareAtRate (os.getOversampledRate());
    folder.setDrive (drive);

    std::vector<double> out;
    out.reserve (window + (std::size_t) settle);

    for (long long i = 0; out.size() < window + (std::size_t) settle; ++i)
    {
        double s = std::sin (2.0 * pi * hz * (double) i / base);

        double* high = os.upsample (&s, 1);

        for (int k = 0; k < os.ratio(); ++k)
            high[k] = folder.processOneAtCurrentRate (high[k]);

        os.downsample (&s, 1);
        out.push_back (s);
    }

    return { out.begin() + settle, out.begin() + settle + (long) window };
}

/** The highest note whose strays stay below `threshold`, to about one per
    cent, by bisection on a bracket found by a geometric scan.

    The note is nudged off the bin grid at every evaluation rather than once,
    because the bisection walks across frequencies and a round one would read
    as clean for the wrong reason.
*/
template <typename Render>
double highestCleanNote (Render render, double drive, double threshold)
{
    auto strays = [&] (double hz)
    {
        return aliasFloorDb (render (drive, hz + 0.37), hz + 0.37);
    };

    double good = 0.0, bad = 0.0;

    for (double hz = 110.0; hz <= 20000.0; hz *= 1.2)
    {
        if (strays (hz) < threshold)
            good = hz;
        else
        {
            bad = hz;
            break;
        }
    }

    if (good <= 0.0)
        return 0.0;

    if (bad <= 0.0)
        return good;

    while (bad / good > 1.01)
    {
        const double mid = std::sqrt (good * bad);

        if (strays (mid) < threshold)
            good = mid;
        else
            bad = mid;
    }

    return good;
}

/** The same fold with no antialiasing and no oversampling at all, which is
    what the whole of this header exists not to be. The measurement is run
    against it first: a measurement that cannot see a folder that is known to
    be dirty says nothing when it reports a clean one. */
std::vector<double> foldNaively (double drive, double hz)
{
    std::vector<double> out (window + (std::size_t) settle);

    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = Fx::WaveFolder::foldOnce (drive * std::sin (2.0 * pi * hz
                                                             * (double) i / base));

    return { out.begin() + settle, out.begin() + settle + (long) window };
}

} // namespace

int main()
{
    std::printf ("Fx::WaveFolder, measured at a %.0f Hz base rate,"
                 " %zu point window, full scale input\n\n", base, window);

    std::printf ("First, that the measurement can see a bad folder. The same"
                 " characteristic with\nno antialiasing and no oversampling,"
                 " at 1760 Hz, which the header says reads\n20 dB down at four"
                 " times drive:\n\n");

    for (double drive : { 1.0, 2.0, 4.0, 8.0 })
    {
        const double hz = 1760.37;
        const double naive = aliasFloorDb (foldNaively (drive, hz), hz);
        const double real  = aliasFloorDb (foldThroughProcess (drive, hz), hz);

        std::printf ("  drive %-5.0f naive %7.1f dB     this folder %7.1f dB\n",
                     drive, naive, real);
    }

    std::printf ("\n");

    std::printf ("The published table: the highest note whose strays stay"
                 " below -70 dB.\n\n");
    std::printf ("  drive   published   measured   foldsCleanlyBelow()"
                 "   verdict\n");

    struct Published { double drive, hertz; };

    const Published published[] = {
        { 1.0, 4494.0 }, { 2.0, 3199.0 }, { 3.0, 2550.0 }, { 4.0, 2033.0 },
        { 6.0, 1447.0 }, { 8.0, 1153.0 }, { 12.0, 821.0 }, { 16.0, 655.0 }
    };

    for (auto p : published)
    {
        const double measured = highestCleanNote (foldThroughProcess, p.drive, -70.0);

        Fx::WaveFolder folder;
        folder.prepare (base, 256);
        folder.setDrive (p.drive);

        const double claimed = folder.foldsCleanlyBelow();

        std::printf ("  %5.0f   %9.0f   %8.0f   %19.0f   %s\n",
                     p.drive, p.hertz, measured, claimed,
                     claimed <= measured ? "pessimistic" : "OPTIMISTIC");
    }

    std::printf ("\nThe same claim on the voice's entry point. The samples are"
                 " identical to the\nabove; only the figure differs.\n\n");
    std::printf ("  drive   measured   prepareAtRate(192000) says   verdict\n");

    for (double drive : { 1.0, 2.0, 4.0, 8.0, 16.0 })
    {
        const double measured = highestCleanNote (foldThroughVoiceWiring, drive, -70.0);

        Fx::Oversampler os;
        os.prepare (base, 4, 1);

        Fx::WaveFolder folder;
        folder.prepareAtRate (os.getOversampledRate());
        folder.setDrive (drive);

        const double claimed = folder.foldsCleanlyBelow();

        std::printf ("  %5.0f   %8.0f   %25.0f   %s (by %.1fx)\n",
                     drive, measured, claimed,
                     claimed <= measured ? "pessimistic" : "OPTIMISTIC",
                     claimed / measured);
    }

    std::printf ("\nWhat the aliasing measures inside the claimed range,"
                 " at nine tenths of it.\n");
    std::printf ("The window's own floor is about -92 dB.\n\n");
    std::printf ("  drive   note      strays\n");

    for (double drive : { 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0 })
    {
        Fx::WaveFolder folder;
        folder.prepare (base, 256);
        folder.setDrive (drive);

        const double hz = folder.foldsCleanlyBelow() * 0.9 + 0.37;
        const double db = aliasFloorDb (foldThroughProcess (drive, hz), hz);

        std::printf ("  %5.0f   %6.0f    %6.1f dB\n", drive, hz, db);
    }

    return 0;
}
