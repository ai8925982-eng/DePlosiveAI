#pragma once
// JUCE-free De-Plosive DSP. Detection runs on the *undelayed* signal, the audio is
// delayed by a look-ahead, split with a Linkwitz-Riley 4th-order crossover, and only the
// low band is attenuated while a plosive is detected. The high band (the consonant /
// vowel detail) is never touched, so the word stays intelligible.
#include "PlosiveNet.h"
#include <atomic>
#include <vector>

namespace dpl
{
class DePlosiveEngine
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        look = (int) std::lround (fs * 0.008);                         // 8 ms look-ahead
        for (auto& d : delay) d.assign ((size_t) look + 1, 0.0f);
        feat.prepare (fs);
        updateCoeffs (cutHz);
        updateRelease();
        reset();
    }

    void reset()
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        wpos = 0;
        feat.reset();
        for (int c = 0; c < 2; ++c)
        {
            lp1[c].reset(); lp2[c].reset(); hp1[c].reset(); hp2[c].reset();
        }
        prob = 0.0f; redDb = 0.0f; targetRedDb = 0.0f; probOut = 0.0f; redOut = 0.0f;
    }

    // cut: crossover Hz (40..500). sens 0..1 (0.5 neutral). depth dB (0..36).
    void setParams (float cut, float sens, float depth, float releaseMs, float mixAmt, bool listenOnly)
    {
        cut = std::max (40.0f, std::min (500.0f, cut));
        if (std::abs (cut - cutHz) > 1e-3f) { cutHz = cut; updateCoeffs (cutHz); }
        bias    = (sens - 0.5f) * 8.0f;
        depthDb = depth;
        mix     = mixAmt;
        listen  = listenOnly;
        if (std::abs (releaseMs - relMs) > 1e-3f) { relMs = releaseMs; updateRelease(); }
    }

    int   latencySamples() const { return look; }
    float probability()    const { return probOut.load(); }
    float reductionDb()    const { return redOut.load(); }

    void process (float* l, float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float inL = l[i];
            const float inR = r ? r[i] : inL;

            // ---- detector (undelayed, mono) ----
            PlosiveFeatures::Vec f;
            if (feat.push (0.5f * (inL + inR), f))
            {
                float p = 0.0f;
                if (f[0] > -0.5f)                                       // below about -60 dB: ignore
                {
                    const float z = PlosiveNet::logit (f) + bias;
                    p = 1.0f / (1.0f + std::exp (-z));
                }
                prob = p;
                float s = std::max (0.0f, std::min (1.0f, (p - 0.55f) / 0.35f));
                s = s * s * (3.0f - 2.0f * s);
                targetRedDb = depthDb * s;
            }

            // ---- smooth gain reduction (fast attack, user release) ----
            const float c = targetRedDb > redDb ? atkCoef : relCoef;
            redDb = c * redDb + (1.0f - c) * targetRedDb;
            const float g = std::pow (10.0f, -redDb / 20.0f);

            // ---- delayed audio -> crossover -> attenuate low band ----
            const float dl = readDelayed (0, inL);
            const float dr = r ? readDelayed (1, inR) : dl;
            advance();

            float outs[2];
            const float ins[2] = { dl, dr };
            for (int ch = 0; ch < (r ? 2 : 1); ++ch)
            {
                const double lo = lp2[ch].process (lp1[ch].process (ins[ch]));
                const double hi = hp2[ch].process (hp1[ch].process (ins[ch]));
                const float wet = (float) (lo * g + hi);
                const float removed = (float) (lo * (1.0f - g));
                outs[ch] = listen ? removed : ins[ch] * (1.0f - mix) + wet * mix;
            }
            l[i] = outs[0];
            if (r) r[i] = outs[1];
        }
        probOut = prob;
        redOut  = redDb;
    }

private:
    float readDelayed (int ch, float in)
    {
        auto& d = delay[(size_t) ch];
        const size_t rp = (size_t) wpos;                                // oldest sample == write slot
        const float out = d[rp];
        d[rp] = in;
        return out;
    }
    void advance() { if (++wpos > look) wpos = 0; }

    void updateCoeffs (float f)
    {
        for (int c = 0; c < 2; ++c)
        {
            lp1[c] = Biquad::lowpass (fs, f);  lp2[c] = lp1[c];
            hp1[c] = Biquad::highpass (fs, f); hp2[c] = hp1[c];
        }
    }
    void updateRelease()
    {
        atkCoef = std::exp (-1.0f / (float (fs) * 0.0015f));
        relCoef = std::exp (-1.0f / (float (fs) * std::max (5.0f, relMs) * 0.001f));
    }

    double fs = 48000.0;
    int look = 384, wpos = 0;
    std::vector<float> delay[2];
    PlosiveFeatures feat;
    Biquad lp1[2], lp2[2], hp1[2], hp2[2];

    float cutHz = 160.0f, bias = 0.0f, depthDb = 18.0f, mix = 1.0f, relMs = 60.0f;
    bool listen = false;
    float prob = 0.0f, redDb = 0.0f, targetRedDb = 0.0f, atkCoef = 0.0f, relCoef = 0.0f;
    std::atomic<float> probOut { 0.0f }, redOut { 0.0f };
};
}
