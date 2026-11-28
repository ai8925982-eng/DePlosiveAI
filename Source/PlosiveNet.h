#pragma once
#include "PlosiveFeatures.h"
#include "PlosiveNetWeights.h"
#include <cmath>

namespace dpl
{
// Tiny MLP (8 -> H1 -> H2 -> 1), tanh activations, returns a logit.
// Real-time safe: fixed-size stack arrays, no allocation.
struct PlosiveNet
{
    static float logit (const PlosiveFeatures::Vec& f)
    {
        using namespace weights;
        float x[8], h1[H1], h2[H2];
        for (int i = 0; i < 8; ++i) x[i] = (f[(size_t) i] - mean[i]) / stdv[i];
        for (int j = 0; j < H1; ++j)
        {
            float a = B1[j];
            for (int i = 0; i < 8; ++i) a += W1[j][i] * x[i];
            h1[j] = std::tanh (a);
        }
        for (int k = 0; k < H2; ++k)
        {
            float a = B2[k];
            for (int j = 0; j < H1; ++j) a += W2[k][j] * h1[j];
            h2[k] = std::tanh (a);
        }
        float o = B3;
        for (int k = 0; k < H2; ++k) o += W3[k] * h2[k];
        return o;
    }
};
}
