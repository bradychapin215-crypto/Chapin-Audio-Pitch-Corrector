#include "NoteSegmenter.h"
#include <algorithm>
#include <cmath>
#include <numeric>

//==============================================================================
std::vector<Note> NoteSegmenter::segment(const float* monoSamples,
    int          numSamples,
    double       sampleRate)
{
    PitchAnalyser analyser(sampleRate);
    const double hopSecs = analyser.hopSize() / sampleRate;

    auto frames = analyseFrames(monoSamples, numSamples, sampleRate);
    smoothAndVelocity(frames, hopSecs);
    auto notes = buildNotes(frames, hopSecs);
    mergeNotes(notes);
    return notes;
}

//==============================================================================
std::vector<NoteSegmenter::Frame>
NoteSegmenter::analyseFrames(const float* samples, int numSamples, double sampleRate)
{
    PitchAnalyser analyser(sampleRate);
    const int windowSize = analyser.windowSize();
    const int hopSize = analyser.hopSize();

    std::vector<Frame> frames;
    frames.reserve(numSamples / hopSize + 1);

    for (int pos = 0; pos + windowSize <= numSamples; pos += hopSize)
    {
        auto result = analyser.analyse(samples + pos, windowSize);
        Frame f;
        f.startTime = (double)pos / sampleRate;
        f.freq = (result.confidence < kConfidenceCutoff && result.frequency > 0.0f)
            ? result.frequency : 0.0f;
        frames.push_back(f);
    }
    return frames;
}

//==============================================================================
void NoteSegmenter::smoothAndVelocity(std::vector<Frame>& frames, double hopSecs)
{
    const int N = (int)frames.size();

    // ?? Median filter the pitch track ?????????????????????????????????????
    // This kills octave-error spikes and YIN glitches.
    for (int i = 0; i < N; ++i)
    {
        std::vector<float> window;
        for (int k = -kMedianHalfWidth; k <= kMedianHalfWidth; ++k)
        {
            int idx = i + k;
            if (idx >= 0 && idx < N && frames[idx].freq > 0.0f)
                window.push_back(frames[idx].freq);
        }
        frames[i].smoothFreq = window.empty() ? 0.0f : medianOf(window);
    }

    // ?? Compute pitch velocity (semitones/sec) ?????????????????????????????
    // Use a 3-frame central difference on the smoothed track.
    for (int i = 0; i < N; ++i)
    {
        float vel = 0.0f;

        if (frames[i].smoothFreq > 0.0f)
        {
            int prev = -1, next = -1;
            for (int k = 1; k <= 3 && prev < 0; ++k)
                if (i - k >= 0 && frames[i - k].smoothFreq > 0.0f) prev = i - k;
            for (int k = 1; k <= 3 && next < 0; ++k)
                if (i + k < N && frames[i + k].smoothFreq > 0.0f) next = i + k;

            if (prev >= 0 && next >= 0)
            {
                float semDiff = 12.0f * std::log2(frames[next].smoothFreq /
                    frames[prev].smoothFreq);
                float dt = (float)((next - prev) * hopSecs);
                vel = std::abs(semDiff) / dt;
            }
            else if (prev >= 0)
            {
                float semDiff = 12.0f * std::abs(std::log2(frames[i].smoothFreq /
                    frames[prev].smoothFreq));
                vel = semDiff / (float)((i - prev) * hopSecs);
            }
            else if (next >= 0)
            {
                float semDiff = 12.0f * std::abs(std::log2(frames[next].smoothFreq /
                    frames[i].smoothFreq));
                vel = semDiff / (float)((next - i) * hopSecs);
            }
        }

        frames[i].velocity = vel;
        frames[i].stable = (frames[i].smoothFreq > 0.0f)
            && (vel < kStableVelocityThresh);
    }
}

//==============================================================================
std::vector<Note> NoteSegmenter::buildNotes(const std::vector<Frame>& frames,
    double hopSecs)
{
    std::vector<Note> notes;
    std::vector<float> pitchAccum;

    double noteStart = 0.0;
    bool   inNote = false;

    auto finishNote = [&](double endTime)
        {
            if (!pitchAccum.empty() && (endTime - noteStart) >= kMinNoteDuration)
            {
                Note n;
                n.startTime = noteStart;
                n.endTime = endTime;
                n.detectedPitch = medianFreq(pitchAccum);
                n.userCentsAdjust = 0.0f;
                notes.push_back(n);
            }
            pitchAccum.clear();
            inNote = false;
        };

    for (int i = 0; i < (int)frames.size(); ++i)
    {
        const auto& f = frames[i];

        if (!f.stable)
        {
            if (inNote) finishNote(f.startTime);
            continue;
        }

        if (!inNote)
        {
            noteStart = f.startTime;
            inNote = true;
        }

        pitchAccum.push_back(f.smoothFreq);
    }

    if (inNote && !frames.empty())
        finishNote(frames.back().startTime + hopSecs);

    return notes;
}

//==============================================================================
void NoteSegmenter::mergeNotes(std::vector<Note>& notes)
{
    bool merged = true;
    while (merged)
    {
        merged = false;
        for (int i = 0; i + 1 < (int)notes.size(); )
        {
            auto& a = notes[i];
            auto& b = notes[i + 1];

            double gap = b.startTime - a.endTime;
            if (gap < 0.0) gap = 0.0;

            float semDiff = 0.0f;
            if (a.detectedPitch > 0.0 && b.detectedPitch > 0.0)
                semDiff = std::abs(12.0f * (float)std::log2(b.detectedPitch /
                    a.detectedPitch));

            if (gap <= kMergeGapSecs && semDiff < kMergeSemitones)
            {
                double wa = a.duration(), wb = b.duration();
                a.endTime = b.endTime;
                a.detectedPitch = (a.detectedPitch * wa + b.detectedPitch * wb) / (wa + wb);
                notes.erase(notes.begin() + i + 1);
                merged = true;
            }
            else
            {
                ++i;
            }
        }
    }
}

//==============================================================================
float NoteSegmenter::medianOf(std::vector<float>& v)
{
    if (v.empty()) return 0.0f;
    std::sort(v.begin(), v.end());
    size_t m = v.size() / 2;
    return (v.size() % 2 == 1) ? v[m] : (v[m - 1] + v[m]) * 0.5f;
}

float NoteSegmenter::medianFreq(std::vector<float>& freqs)
{
    return medianOf(freqs);
}