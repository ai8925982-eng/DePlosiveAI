// Sanity test: plosive bursts must be attenuated, voiced speech-like material must not be.
#include "../Source/DePlosiveEngine.h"
#include <cstdio>
#include <random>
#include <vector>

static const double FS = 48000.0;
static std::mt19937 rng (3);
static std::normal_distribution<float> nd (0.f, 1.f);

static std::vector<float> vowel (int n, double f0, float amp)
{
    std::vector<float> y ((size_t) n, 0.f);
    for (int h = 1; h * f0 < 4500; ++h)
        for (int i = 0; i < n; ++i)
        {
            const double env = std::min (1.0, std::min (i / (0.02 * FS), (n - i) / (0.05 * FS)));
            y[(size_t) i] += (float) (env * amp / h * std::sin (2 * M_PI * h * f0 * i / FS));
        }
    return y;
}

static std::vector<float> plosive (int n, float amp)
{
    std::vector<float> y ((size_t) n, 0.f), nz ((size_t) n);
    for (auto& v : nz) v = nd (rng);
    auto lp = dpl::Biquad::lowpass (FS, 120.0); auto hpf = dpl::Biquad::highpass (FS, 15.0, 0.7);
    float pk = 1e-9f;
    for (int i = 0; i < n; ++i)
    {
        const double rise = std::min (1.0, i / (0.01 * FS));
        y[(size_t) i] = (float) (hpf.process (lp.process (nz[(size_t) i])) * rise * std::exp (-i / (0.03 * FS)));
        pk = std::max (pk, std::abs (y[(size_t) i]));
    }
    for (auto& v : y) v = v / pk * amp;
    return y;
}

static double rmsLow (const std::vector<float>& x, int a, int b)
{
    auto lp = dpl::Biquad::lowpass (FS, 150.0); double e = 0;
    for (int i = 0; i < b; ++i) { double v = lp.process (x[(size_t) i]); if (i >= a) e += v * v; }
    return std::sqrt (e / (b - a));
}

static float runCase (const char* name, std::vector<float> x, int a, int b, bool wantReduce)
{
    dpl::DePlosiveEngine e; e.prepare (FS);
    e.setParams (160.f, 0.5f, 18.f, 60.f, 1.f, false);
    std::vector<float> in = x, out = x; float maxRed = 0;
    for (size_t i = 0; i < out.size(); i += 256)
    {
        int n = (int) std::min<size_t> (256, out.size() - i);
        e.process (out.data() + i, nullptr, n); maxRed = std::max (maxRed, e.reductionDb());
    }
    const int L = e.latencySamples();
    const double before = rmsLow (in, a, b), after = rmsLow (out, a + L, b + L);
    std::printf ("%-34s low-band change in region: %+6.1f dB   max reduction: %4.1f dB   %s\n", name,
                 20 * std::log10 (after / before), maxRed,
                 wantReduce ? (maxRed > 9 ? "PASS" : "FAIL") : (maxRed < 4 ? "PASS" : "FAIL"));
    return maxRed;
}

int main()
{
    const int N = (int) (1.2 * FS);
    int fails = 0;
    auto check = [&] (float r, bool want) { if (want ? r <= 9 : r >= 4) ++fails; };

    { auto x = std::vector<float> ((size_t) N, 0.f); auto p = plosive ((int) (0.1 * FS), 0.5f);
      for (size_t i = 0; i < p.size(); ++i) x[(size_t) (0.4 * FS) + i] += p[i];
      check (runCase ("plosive alone (pop on silence)", x, (int) (0.4 * FS), (int) (0.5 * FS), true), true); }

    { auto x = std::vector<float> ((size_t) N, 0.f); auto v = vowel ((int) (0.5 * FS), 140, 0.08f);
      auto p = plosive ((int) (0.1 * FS), 0.4f);
      for (size_t i = 0; i < v.size(); ++i) x[(size_t) (0.45 * FS) + i] += v[i];
      for (size_t i = 0; i < p.size(); ++i) x[(size_t) (0.43 * FS) + i] += p[i];
      check (runCase ("plosive + vowel onset (\xe0\xb8\x9e\xe0\xb8\xb2)", x, (int) (0.43 * FS), (int) (0.53 * FS), true), true); }

    { auto x = std::vector<float> ((size_t) N, 0.f); auto v = vowel ((int) (0.6 * FS), 95, 0.25f);
      for (size_t i = 0; i < v.size(); ++i) x[(size_t) (0.3 * FS) + i] += v[i];
      check (runCase ("deep male vowel 95 Hz, loud", x, (int) (0.4 * FS), (int) (0.8 * FS), false), false); }

    { auto x = std::vector<float> ((size_t) N, 0.f); auto v = vowel ((int) (0.6 * FS), 220, 0.2f);
      for (size_t i = 0; i < v.size(); ++i) x[(size_t) (0.3 * FS) + i] += v[i];
      check (runCase ("female vowel 220 Hz", x, (int) (0.4 * FS), (int) (0.8 * FS), false), false); }

    std::printf (fails ? "\n%d test(s) FAILED\n" : "\nAll tests passed\n", fails);
    return fails ? 1 : 0;
}
