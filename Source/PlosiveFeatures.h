#pragma once
// Feature extractor for the plosive-detection network. JUCE-free so it can be
// compiled by tools/dump_features.cpp (used for training) and by the plugin.
#include <algorithm>
#include <array>
#include <cmath>

namespace dpl
{
constexpr double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    inline double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    static Biquad lowpass (double fs, double f, double q = 0.70710678)
    {
        Biquad b;
        const double w0 = 2.0 * kPi * std::min (f, fs * 0.45) / fs;
        const double c = std::cos (w0), al = std::sin (w0) / (2.0 * q), a0 = 1.0 + al;
        b.b0 = (1.0 - c) * 0.5 / a0; b.b1 = (1.0 - c) / a0; b.b2 = b.b0;
        b.a1 = -2.0 * c / a0;        b.a2 = (1.0 - al) / a0;
        return b;
    }

    static Biquad highpass (double fs, double f, double q = 0.70710678)
    {
        Biquad b;
        const double w0 = 2.0 * kPi * std::min (f, fs * 0.45) / fs;
        const double c = std::cos (w0), al = std::sin (w0) / (2.0 * q), a0 = 1.0 + al;
        b.b0 = (1.0 + c) * 0.5 / a0; b.b1 = -(1.0 + c) / a0; b.b2 = b.b0;
        b.a1 = -2.0 * c / a0;        b.a2 = (1.0 - al) / a0;
        return b;
    }
};

class PlosiveFeatures
{
public:
    static constexpr int kNumFeatures = 8;
    using Vec = std::array<float, kNumFeatures>;

    void prepare (double sampleRate)
    {
        fs   = sampleRate;
        hop  = std::max (1, (int) std::lround (fs * 0.002));          // 2 ms
        low  = Biquad::lowpass  (fs, 200.0);
        sub  = Biquad::lowpass  (fs, 70.0);
        infra = Biquad::lowpass (fs, 35.0);
        midH = Biquad::highpass (fs, 300.0);
        midL = Biquad::lowpass  (fs, 4000.0);
        alpha = std::exp (-1.0 / (fs * 0.004));                        // 4 ms energy smoothing
        reset();
    }

    void reset()
    {
        low.reset(); sub.reset(); infra.reset(); midH.reset(); midL.reset();
        eLow = eSub = eMid = eInfra = 0.0;
        midHist.fill (-100.0f);
        counter = 0;
        hist.fill (-100.0f);
        lastLowDb = -100.0f;
    }

    float lastLowDbValue() const { return lastLowDb; }

    // Push one (mono) sample. Returns true when a new feature vector is available.
    bool push (float x, Vec& out)
    {
        const double l = low.process (x);
        const double s = sub.process (x);
        const double inf = infra.process (x);
        const double m = midL.process (midH.process (x));
        eLow = alpha * eLow + (1.0 - alpha) * l * l;
        eSub = alpha * eSub + (1.0 - alpha) * s * s;
        eMid = alpha * eMid + (1.0 - alpha) * m * m;
        eInfra = alpha * eInfra + (1.0 - alpha) * inf * inf;

        if (++counter < hop) return false;
        counter = 0;

        const float lowDb = db (eLow), subDb = db (eSub), midDb = db (eMid);
        const float infraDb = db (eInfra);
        const float h1 = hist[0], h3 = hist[2], m3 = midHist[2];
        hist = { lowDb, hist[0], hist[1], hist[2] };
        midHist = { midDb, midHist[0], midHist[1], midHist[2] };
        lastLowDb = lowDb;

        out[0] = cl ((lowDb + 40.0f) / 40.0f);
        out[1] = cl ((lowDb - midDb) / 20.0f);
        out[2] = cl ((lowDb - h3) / 12.0f);
        out[3] = cl ((subDb - lowDb) / 10.0f);
        out[4] = cl ((midDb + 40.0f) / 40.0f);
        out[5] = cl ((lowDb - h1) / 6.0f);
        out[6] = cl ((infraDb - lowDb) / 10.0f);
        out[7] = cl ((midDb - m3) / 12.0f);
        return true;
    }

    int hopSize() const { return hop; }

private:
    static float db (double e) { return std::max (-100.0f, (float) (10.0 * std::log10 (e + 1e-10))); }
    static float cl (float v)  { return std::max (-3.0f, std::min (3.0f, v)); }

    double fs = 48000.0, alpha = 0.0, eLow = 0, eSub = 0, eMid = 0, eInfra = 0;
    int hop = 96, counter = 0;
    Biquad low, sub, infra, midH, midL;
    std::array<float, 4> hist {}, midHist {};
    float lastLowDb = -100.0f;
};
} // namespace dpl
