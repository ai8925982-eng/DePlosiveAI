// DSP sanity tests (no JUCE needed). Portable: GCC / Clang / MSVC.
// Plosive bursts must be attenuated, voiced speech-like material must not be,
// at several sample rates, in mono and stereo, and the output must always be finite.
#include "../Source/DePlosiveEngine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

static double FS = 48000.0;
static std::mt19937 rng (3);

using Sig = std::vector<float>;

static Sig vowel (int n, double f0, float amp)
{
    Sig y ((size_t) n, 0.f);
    for (int h = 1; h * f0 < 4500; ++h)
        for (int i = 0; i < n; ++i)
        {
            const double env = std::min (1.0, std::min (i / (0.02 * FS), (n - i) / (0.05 * FS)));
            y[(size_t) i] += (float) (env * amp / h * std::sin (2.0 * dpl::kPi * h * f0 * i / FS));
        }
    return y;
}

static Sig plosive (int n, float amp)
{
    std::normal_distribution<float> nd (0.f, 1.f);
    Sig y ((size_t) n, 0.f);
    auto lp = dpl::Biquad::lowpass (FS, 120.0);
    auto hpf = dpl::Biquad::highpass (FS, 15.0, 0.7);
    float pk = 1e-9f;
    for (int i = 0; i < n; ++i)
    {
        const double rise = std::min (1.0, i / (0.01 * FS));
        y[(size_t) i] = (float) (hpf.process (lp.process (nd (rng))) * rise * std::exp (-i / (0.03 * FS)));
        pk = std::max (pk, std::abs (y[(size_t) i]));
    }
    for (auto& v : y) v = v / pk * amp;
    return y;
}

static void addAt (Sig& dst, const Sig& src, double sec)
{
    const size_t o = (size_t) (sec * FS);
    for (size_t i = 0; i < src.size() && o + i < dst.size(); ++i) dst[o + i] += src[i];
}

static double rmsLow (const Sig& x, int a, int b)
{
    auto lp = dpl::Biquad::lowpass (FS, 150.0);
    double e = 0;
    for (int i = 0; i < b; ++i) { const double v = lp.process (x[(size_t) i]); if (i >= a) e += v * v; }
    return std::sqrt (e / (b - a));
}

static int failures = 0;

static void runCase (const char* name, const Sig& x, double a, double b, bool wantReduce)
{
    dpl::DePlosiveEngine e;
    e.prepare (FS);
    e.setParams (160.f, 0.5f, 18.f, 60.f, 1.f, false);

    Sig stereoR = x, out = x;           // left = out, right = copy (also tests the stereo path)
    float maxRed = 0.f;
    bool finite = true;
    for (size_t i = 0; i < out.size(); i += 256)
    {
        const int n = (int) std::min<size_t> (256, out.size() - i);
        e.process (out.data() + i, stereoR.data() + i, n);
        maxRed = std::max (maxRed, e.reductionDb());
    }
    for (size_t i = 0; i < out.size(); ++i)
        if (! std::isfinite (out[i]) || ! std::isfinite (stereoR[i])) finite = false;

    const int L = e.latencySamples(), ia = (int) (a * FS), ib = (int) (b * FS);
    const double change = 20.0 * std::log10 ((rmsLow (out, ia + L, ib + L) + 1e-12) / (rmsLow (x, ia, ib) + 1e-12));
    const bool lrMatch = std::abs (out[out.size() / 2] - stereoR[out.size() / 2]) < 1e-5f;
    const bool pass = finite && lrMatch && (wantReduce ? maxRed > 9.f : maxRed < 4.f);
    if (! pass) ++failures;
    std::printf ("  %-34s change %+6.1f dB  max reduction %4.1f dB  %s\n", name, change, maxRed, pass ? "PASS" : "FAIL");
}

static void robustness()
{
    dpl::DePlosiveEngine e;
    e.prepare (FS);
    e.setParams (160.f, 1.f, 36.f, 10.f, 0.5f, false);
    std::normal_distribution<float> nd (0.f, 1.f);
    Sig a (48000), b (48000);
    for (auto& v : a) v = std::max (-1.f, std::min (1.f, nd (rng)));         // full-scale noise
    b = a;
    e.process (a.data(), b.data(), (int) a.size());
    bool ok = true;
    for (size_t i = 0; i < a.size(); ++i) ok = ok && std::isfinite (a[i]) && std::isfinite (b[i]);

    Sig z (4800, 0.f);                                                          // silence stays silent
    e.reset(); e.process (z.data(), nullptr, (int) z.size());
    for (float v : z) ok = ok && std::abs (v) < 1e-9f;

    e.process (z.data(), nullptr, 0);                                           // zero-length block
    std::printf ("  %-34s %s\n", "noise / silence / empty block", ok ? "PASS" : "FAIL");
    if (! ok) ++failures;
}

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        FS = rate;
        std::printf ("Sample rate %.0f Hz\n", FS);
        const int N = (int) (1.2 * FS);

        { Sig x ((size_t) N, 0.f); addAt (x, plosive ((int) (0.1 * FS), 0.5f), 0.4);
          runCase ("plosive alone (pop on silence)", x, 0.4, 0.5, true); }

        { Sig x ((size_t) N, 0.f); addAt (x, vowel ((int) (0.5 * FS), 140, 0.08f), 0.45);
          addAt (x, plosive ((int) (0.1 * FS), 0.4f), 0.43);
          runCase ("plosive + vowel onset (pa)", x, 0.43, 0.53, true); }

        { Sig x ((size_t) N, 0.f); addAt (x, vowel ((int) (0.6 * FS), 95, 0.25f), 0.3);
          runCase ("deep male vowel 95 Hz, loud", x, 0.4, 0.8, false); }

        { Sig x ((size_t) N, 0.f); addAt (x, vowel ((int) (0.6 * FS), 220, 0.2f), 0.3);
          runCase ("female vowel 220 Hz", x, 0.4, 0.8, false); }

        robustness();
    }
    std::printf (failures ? "\n%d test(s) FAILED\n" : "\nAll tests passed\n", failures);
    return failures ? 1 : 0;
}
