#pragma once

#include "PitchAnalyser.h"
#include "Note.h"
#include <vector>

//==============================================================================
/** Converts a mono audio buffer into a list of discrete Note blobs.

    Uses a plateau-detection approach rather than jump-detection:
    1. Analyse every hop -> raw pitch track
    2. Median-filter the pitch track (removes octave errors / noise)
    3. Compute pitch velocity (semitones/sec) over a short window
    4. Mark frames as "stable" where velocity < kStableVelocity
    5. Group consecutive stable frames into note candidates
    6. Merge candidates that are close in pitch and time (handles brief instability)
    7. Discard notes shorter than kMinNoteDuration
*/
class NoteSegmenter
{
public:
    // A frame is "stable" if pitch is moving slower than this (semitones/sec)
    static constexpr float  kStableVelocityThresh = 8.0f;
    // Two adjacent stable regions are merged if same note and gap < this (sec)
    static constexpr double kMergeGapSecs = 0.08;
    // Two regions are "same note" if median pitches differ < this (semitones)
    static constexpr float  kMergeSemitones = 0.6f;
    static constexpr double kMinNoteDuration = 0.05;
    static constexpr float  kConfidenceCutoff = 0.25f;
    // Median filter half-width in frames (filters octave jumps / YIN errors)
    static constexpr int    kMedianHalfWidth = 3;

    NoteSegmenter() = default;

    std::vector<Note> segment(const float* monoSamples,
        int          numSamples,
        double       sampleRate);

private:
    struct Frame
    {
        double startTime = 0.0;
        float  freq = 0.0f;  // 0 = unvoiced
        float  smoothFreq = 0.0f;  // after median filter
        float  velocity = 0.0f;  // |semitones/sec| of smoothed pitch
        bool   stable = false;
    };

    std::vector<Frame> analyseFrames(const float* samples, int numSamples, double sampleRate);
    void               smoothAndVelocity(std::vector<Frame>& frames, double hopSecs);
    std::vector<Note>  buildNotes(const std::vector<Frame>& frames, double hopSecs);
    void               mergeNotes(std::vector<Note>& notes);

    static float medianOf(std::vector<float>& v);
    static float medianFreq(std::vector<float>& freqs);
};