#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

//==============================================================================
/** Implements the YIN algorithm for monophonic fundamental frequency estimation.
    Reference: de Cheveigné & Kawahara (2002), JASA 111(4).

    Usage:
        PitchAnalyser pa (sampleRate);
        auto [freq, confidence] = pa.analyse (frameBuffer, numSamples);
*/
class PitchAnalyser
{
public:
    static constexpr float kConfidenceThreshold = 0.15f; // YIN threshold τ*

    explicit PitchAnalyser (double sampleRate) noexcept : sampleRate (sampleRate) {}

    struct Result
    {
        float frequency   = 0.0f; // Hz — 0 means unvoiced
        float confidence  = 1.0f; // 0 = very confident, 1 = no pitch
    };

    /** Analyse a mono frame. Buffer must contain at least windowSize() samples. */
    Result analyse (const float* samples, int numSamples) const;

    /** Recommended analysis window (power-of-2, ~46 ms @ 44.1kHz). */
    int windowSize() const noexcept { return 2048; }

    /** Recommended hop size between frames. */
    int hopSize() const noexcept { return 512; }

private:
    double sampleRate = 44100.0;

    // YIN sub-steps
    void   computeDifference    (const float* x, int W, std::vector<float>& d) const;
    void   computeCMND          (std::vector<float>& d) const;
    int    absoluteThreshold    (const std::vector<float>& d) const;
    float  parabolicInterp      (const std::vector<float>& d, int tau) const;
};
