#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_core/juce_core.h>

#include "Note.h"
#include "NoteSegmenter.h"

#include <functional>

//==============================================================================
/** Audio pipeline:
      - Load file (WAV/AIFF/MP3/OGG)
      - Background YIN pitch analysis -> Note list
      - Maintains a correctedBuffer: copy of original, with RubberBand pitch
        shifts applied per-segment whenever a note is edited
      - Playback always reads from correctedBuffer (no export needed to audition)
      - Export correctedBuffer to WAV
*/
class AudioEngine  : public juce::AudioIODeviceCallback,
                     private juce::Thread
{
public:
    AudioEngine();
    ~AudioEngine() override;

    // File I/O
    bool loadFile (const juce::File& f);
    bool exportWav (const juce::File& dest);

    // Called from UI after user drags a note.
    // Synchronously re-renders that segment into correctedBuffer via RubberBand.
    // Fast for typical note lengths (<200ms = near-instant).
    void applyNoteCorrection (int noteIndex, float newDisplayY);

    // Transport
    void   play();
    void   pause();
    void   stop();
    void   setPosition (double seconds);
    bool   isPlaying()  const noexcept { return playing.load(); }
    double getPosition() const noexcept { return playheadPos.load(); }
    double getDuration() const noexcept;

    // Note access
    const std::vector<Note>& getNotes() const noexcept { return notes; }
    double getSampleRate() const noexcept { return fileSampleRate; }

    // Callbacks (always called on message thread)
    std::function<void(std::vector<Note>)>   onAnalysisComplete;
    std::function<void(double)>              onPlaybackPositionChanged;
    std::function<void(const juce::String&)> onError;

    // AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const*, int,
                                           float* const*, int, int,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart  (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;

private:
    void run() override;  // analysis thread

    // Render one note segment via RubberBand into correctedBuffer
    void renderSegment (const Note& note);

    // Helpers
    juce::AudioBuffer<float> loadToBuffer (const juce::File& f);
    juce::AudioBuffer<float> downmixToMono (const juce::AudioBuffer<float>& src);

    // State
    juce::AudioDeviceManager  deviceManager;
    juce::AudioFormatManager  formatManager;

    juce::AudioBuffer<float>  fileBuffer;       // original, never modified
    juce::AudioBuffer<float>  monoBuffer;       // mono copy for analysis
    juce::AudioBuffer<float>  correctedBuffer;  // what playback and export uses
    juce::CriticalSection     bufferLock;       // protects correctedBuffer writes

    double  fileSampleRate = 44100.0;
    int     deviceSampleRate = 44100;

    std::vector<Note>       notes;
    std::atomic<bool>       playing        { false };
    std::atomic<double>     playheadPos    { 0.0 };
    std::atomic<bool>       analysisRunning { false };
    juce::File              pendingFile;
};
