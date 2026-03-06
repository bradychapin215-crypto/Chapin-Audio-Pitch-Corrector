#include "PitchAnalyser.h"
#include <cmath>
#include <numeric>
#include <algorithm>

//==============================================================================
PitchAnalyser::Result PitchAnalyser::analyse (const float* samples, int numSamples) const
{
    const int W = std::min (numSamples / 2, windowSize() / 2);
    if (W < 64) return { 0.0f, 1.0f };

    std::vector<float> d (W, 0.0f);

    computeDifference (samples, W, d);
    computeCMND (d);

    int tau = absoluteThreshold (d);
    if (tau <= 0) return { 0.0f, 1.0f };

    float refinedTau = parabolicInterp (d, tau);
    float freq = static_cast<float> (sampleRate) / refinedTau;

    // Confidence: how much below threshold the minimum is (lower d' = better)
    float conf = d[tau];

    // Plausibility check: typical vocal range 50–1100 Hz
    if (freq < 50.0f || freq > 1100.0f) return { 0.0f, 1.0f };

    return { freq, conf };
}

//==============================================================================
void PitchAnalyser::computeDifference (const float* x, int W, std::vector<float>& d) const
{
    // d(τ) = Σ_{j=0}^{W-1} (x[j] - x[j+τ])²
    for (int tau = 1; tau < W; ++tau)
    {
        float sum = 0.0f;
        for (int j = 0; j < W; ++j)
        {
            float diff = x[j] - x[j + tau];
            sum += diff * diff;
        }
        d[tau] = sum;
    }
    d[0] = 1.0f; // Defined as 1 for CMND step
}

void PitchAnalyser::computeCMND (std::vector<float>& d) const
{
    // d'(τ) = 1 if τ=0, else d(τ) * τ / Σ_{j=1}^{τ} d(j)
    const int W = static_cast<int> (d.size());
    d[0] = 1.0f;

    double runningSum = 0.0;
    for (int tau = 1; tau < W; ++tau)
    {
        runningSum += static_cast<double> (d[tau]);
        if (runningSum == 0.0)
            d[tau] = 1.0f;
        else
            d[tau] = static_cast<float> (d[tau] * tau / runningSum);
    }
}

int PitchAnalyser::absoluteThreshold (const std::vector<float>& d) const
{
    const int W = static_cast<int> (d.size());

    // Find first τ where d'(τ) < threshold, then go to local minimum
    for (int tau = 2; tau < W - 1; ++tau)
    {
        if (d[tau] < kConfidenceThreshold)
        {
            // Slide to local minimum
            while (tau + 1 < W - 1 && d[tau + 1] < d[tau])
                ++tau;
            return tau;
        }
    }

    // No value below threshold — find global minimum anyway (less confident)
    int bestTau = 2;
    float bestVal = d[2];
    for (int tau = 3; tau < W - 1; ++tau)
    {
        if (d[tau] < bestVal) { bestVal = d[tau]; bestTau = tau; }
    }
    return bestTau;
}

float PitchAnalyser::parabolicInterp (const std::vector<float>& d, int tau) const
{
    const int W = static_cast<int> (d.size());
    if (tau <= 1 || tau >= W - 1) return static_cast<float> (tau);

    float s0 = d[tau - 1];
    float s1 = d[tau];
    float s2 = d[tau + 1];

    float denom = s0 - 2.0f * s1 + s2;
    if (std::abs (denom) < 1e-8f) return static_cast<float> (tau);

    float adjustment = 0.5f * (s0 - s2) / denom;
    return static_cast<float> (tau) + adjustment;
}
