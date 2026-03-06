#pragma once

#include <juce_dsp/juce_dsp.h>
#include <vector>

//==============================================================================
/** Time-domain pitch shifter using a phase vocoder + resampling.
    No external libraries required — uses juce::dsp::FFT internally.

    Algorithm:
      1. Time-stretch the input by factor (1/pitchRatio) via phase vocoder
         (analysis hop = synthHop / pitchRatio)
      2. Resample the stretched output back to the original duration using
         linear interpolation (restores tempo, keeps pitch change)

    Quality is good for small-to-moderate shifts (±6 semitones) which covers
    typical pitch correction use-cases. Transients are preserved reasonably well
    because we use a small hop size relative to the FFT window.
*/
class PhaseVocoder
{
public:
    /** @param fftOrder   log2(FFT size). 11 → 2048 pt FFT (recommended).
        @param sampleRate Audio sample rate in Hz. */
    PhaseVocoder (int fftOrder, double sampleRate);

    /** Pitch-shift a mono buffer by the given number of semitones.
        Returns a buffer of the same length as the input. */
    std::vector<float> process (const std::vector<float>& input, float semitones);

private:
    int    fftOrder;
    int    fftSize;          // 2^fftOrder
    int    frameSize;        // same as fftSize
    int    synthHop;         // synthesis hop = fftSize/8
    double sampleRate;

    juce::dsp::FFT fft;

    /** Phase vocoder time-stretch. stretchFactor > 1 → longer output. */
    std::vector<float> timeStretch (const std::vector<float>& input, float stretchFactor);

    /** Resample src to targetLength using linear interpolation. */
    static std::vector<float> resample (const std::vector<float>& src, int targetLength);

    // Build a Hann window
    static std::vector<float> makeHann (int size);
};
