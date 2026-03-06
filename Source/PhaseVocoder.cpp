#include "PhaseVocoder.h"
#include <cmath>
#include <algorithm>
#include <complex>
#include <numeric>

static constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

//==============================================================================
PhaseVocoder::PhaseVocoder (int order, double sr)
    : fftOrder  (order),
      fftSize   (1 << order),
      frameSize (1 << order),
      synthHop  ((1 << order) / 8),
      sampleRate (sr),
      fft       (order)
{
}

//==============================================================================
std::vector<float> PhaseVocoder::process (const std::vector<float>& input, float semitones)
{
    if (std::abs (semitones) < 0.01f)
        return input;

    float pitchRatio  = std::pow (2.0f, semitones / 12.0f);
    float stretchFactor = 1.0f / pitchRatio; // time-stretch to "slow down" before pitch-fix

    auto stretched = timeStretch (input, stretchFactor);

    // Resample back to original length → pitch is shifted, duration is preserved
    return resample (stretched, static_cast<int> (input.size()));
}

//==============================================================================
std::vector<float> PhaseVocoder::timeStretch (const std::vector<float>& input,
                                              float stretchFactor)
{
    const int inputLen = static_cast<int> (input.size());
    const int analysisHop = static_cast<int> (std::round (synthHop / stretchFactor));

    if (analysisHop < 1) return input;

    const int outputLen = static_cast<int> (inputLen * stretchFactor) + frameSize;
    std::vector<float> output (outputLen, 0.0f);
    std::vector<float> windowSum (outputLen, 0.0f);

    auto window = makeHann (frameSize);

    // Phase accumulator and previous phase per bin
    const int numBins = frameSize / 2 + 1;
    std::vector<float> prevPhase  (numBins, 0.0f);
    std::vector<float> phaseAccum (numBins, 0.0f);

    // Expected phase advance per analysis hop for each bin
    std::vector<float> omega (numBins);
    for (int k = 0; k < numBins; ++k)
        omega[k] = kTwoPi * k * analysisHop / frameSize;

    // Buffer for FFT (interleaved real/imag, must be 2*fftSize)
    std::vector<float> fftBuf (frameSize * 2, 0.0f);

    int outPos = 0;

    for (int inPos = 0; inPos + frameSize <= inputLen; inPos += analysisHop, outPos += synthHop)
    {
        // ── Analysis window ────────────────────────────────────────────────
        std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
        for (int i = 0; i < frameSize; ++i)
            fftBuf[i * 2] = input[inPos + i] * window[i]; // real part

        // JUCE FFT operates on interleaved complex data
        fft.performRealOnlyForwardTransform (fftBuf.data());

        // ── Phase processing ───────────────────────────────────────────────
        for (int k = 0; k < numBins; ++k)
        {
            float re  = fftBuf[k * 2];
            float im  = fftBuf[k * 2 + 1];
            float mag = std::sqrt (re * re + im * im);
            float phase = std::atan2 (im, re);

            // True frequency: deviation from expected phase advance
            float delta = phase - prevPhase[k] - omega[k];
            // Wrap to [-π, π]
            delta -= kTwoPi * std::round (delta / kTwoPi);
            float trueFreq = omega[k] + delta;

            // Accumulate synthesis phase with synthesis hop
            phaseAccum[k] += trueFreq * synthHop / analysisHop;
            prevPhase[k]   = phase;

            // Reconstruct bin
            fftBuf[k * 2]     = mag * std::cos (phaseAccum[k]);
            fftBuf[k * 2 + 1] = mag * std::sin (phaseAccum[k]);
        }

        // Mirror for JUCE's real inverse transform
        for (int k = numBins; k < frameSize; ++k)
        {
            int mirror = frameSize - k;
            if (mirror < numBins)
            {
                fftBuf[k * 2]     =  fftBuf[mirror * 2];
                fftBuf[k * 2 + 1] = -fftBuf[mirror * 2 + 1];
            }
        }

        // ── Inverse FFT ────────────────────────────────────────────────────
        fft.performRealOnlyInverseTransform (fftBuf.data());

        // ── Overlap-add into output ────────────────────────────────────────
        if (outPos + frameSize <= outputLen)
        {
            for (int i = 0; i < frameSize; ++i)
            {
                float w = window[i];
                output[outPos + i]    += fftBuf[i * 2] * w;
                windowSum[outPos + i] += w * w;
            }
        }
    }

    // Normalize by window sum to undo the Hann overlap-add scaling
    for (int i = 0; i < outputLen; ++i)
        if (windowSum[i] > 1e-8f)
            output[i] /= windowSum[i];

    return output;
}

//==============================================================================
std::vector<float> PhaseVocoder::resample (const std::vector<float>& src, int targetLength)
{
    if (src.empty() || targetLength <= 0) return {};

    const int srcLen = static_cast<int> (src.size());
    std::vector<float> out (targetLength);
    double ratio = static_cast<double> (srcLen - 1) / std::max (targetLength - 1, 1);

    for (int i = 0; i < targetLength; ++i)
    {
        double pos  = i * ratio;
        int    idx  = static_cast<int> (pos);
        float  frac = static_cast<float> (pos - idx);

        int idx1 = std::min (idx,     srcLen - 1);
        int idx2 = std::min (idx + 1, srcLen - 1);

        out[i] = src[idx1] * (1.0f - frac) + src[idx2] * frac;
    }

    return out;
}

//==============================================================================
std::vector<float> PhaseVocoder::makeHann (int size)
{
    std::vector<float> w (size);
    for (int i = 0; i < size; ++i)
        w[i] = 0.5f * (1.0f - std::cos (kTwoPi * i / (size - 1)));
    return w;
}
