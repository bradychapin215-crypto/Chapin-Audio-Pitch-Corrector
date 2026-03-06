#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

//==============================================================================
/** A detected vocal note in the new micro-adjustment model.
    
    The Y axis in the editor is -50 to +50 (display units).
    Each display unit = 2 cents, so the full range is +-100 cents = +-1 semitone.
    
    userCentsAdjust: how many cents to shift from the *detected* pitch.
    displayY:        userCentsAdjust / 2  (the -50..+50 editor position)
*/
struct Note
{
    double startTime     = 0.0;    // seconds from file start
    double endTime       = 0.0;    // seconds from file start
    double detectedPitch = 440.0;  // Hz -- what the analyser found
    float  userCentsAdjust = 0.0f; // user's fine-tune adjustment in cents (-100..+100)

    double duration() const noexcept { return endTime - startTime; }

    // Display Y conversion (editor axis = -50..+50)
    static constexpr float kCentsPerUnit = 2.0f;

    float displayY() const noexcept { return userCentsAdjust / kCentsPerUnit; }

    void setDisplayY (float y) noexcept
    {
        userCentsAdjust = juce::jlimit (-100.0f, 100.0f, y * kCentsPerUnit);
    }

    bool isEdited() const noexcept { return std::abs (userCentsAdjust) > 0.5f; }

    // Pitch helpers
    static int hzToMidi (double hz) noexcept
    {
        if (hz <= 0.0) return 0;
        return juce::roundToInt (69.0 + 12.0 * std::log2 (hz / 440.0));
    }

    static double midiToHz (int midi) noexcept
    {
        return 440.0 * std::pow (2.0, (midi - 69) / 12.0);
    }

    static juce::String midiToName (int midi)
    {
        const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
        int octave = (midi / 12) - 1;
        return juce::String (names[midi % 12]) + juce::String (octave);
    }

    // Nearest equal-temperament note for the detected pitch.
    int nearestMidi() const noexcept { return hzToMidi (detectedPitch); }

    // How many cents the raw detected pitch deviates from the nearest semitone.
    // Negative = flat, Positive = sharp. e.g. -10 = "10 cents below D4".
    float detectedCentsFromNearest() const noexcept
    {
        if (detectedPitch <= 0.0) return 0.0f;
        double nearestHz = midiToHz (nearestMidi());
        return static_cast<float> (1200.0 * std::log2 (detectedPitch / nearestHz));
    }

    // Human-readable label: e.g. "D4  -10c"
    juce::String infoLabel() const
    {
        int    midi    = nearestMidi();
        float  devCent = detectedCentsFromNearest();
        juce::String dev;
        if (std::abs (devCent) < 0.5f)
            dev = " 0c";
        else if (devCent >= 0)
            dev = " +" + juce::String ((int) std::round (devCent)) + "c";
        else
            dev = " " + juce::String ((int) std::round (devCent)) + "c";
        return midiToName (midi) + dev;
    }

    // Pitch-scale ratio to pass to RubberBand
    float pitchScaleRatio() const noexcept
    {
        return std::pow (2.0f, userCentsAdjust / 1200.0f);
    }
};
