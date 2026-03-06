#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include "AudioEngine.h"
#include "NoteEditorComponent.h"

//==============================================================================
/** Top-level component — toolbar + note editor + status bar. */
class MainComponent  : public juce::Component,
                       private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint   (juce::Graphics&) override;
    void resized () override;

private:
    // ── Audio engine ────────────────────────────────────────────────────────
    AudioEngine engine;

    // ── UI elements ─────────────────────────────────────────────────────────
    // Toolbar
    juce::TextButton openButton     { "Open File" };
    juce::TextButton playButton     { juce::CharPointer_UTF8 ("\xe2\x96\xb6") }; // ▶
    juce::TextButton pauseButton    { juce::CharPointer_UTF8 ("\xe2\x96\xa0") }; // ■ (stop)
    juce::TextButton exportButton   { "Export WAV" };
    juce::Label      statusLabel;
    juce::Label      positionLabel;

    // Zoom
    juce::Slider     zoomSlider;
    juce::Label      zoomLabel      { {}, "Zoom" };

    // Note editor
    NoteEditorComponent noteEditor;

    // ── State ────────────────────────────────────────────────────────────────
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::String loadedFileName;
    bool         analysisComplete = false;

    // ── Handlers ─────────────────────────────────────────────────────────────
    void handleOpenFile();
    void handlePlay();
    void handleStop();
    void handleExport();

    void setStatus (const juce::String& msg, bool isError = false);

    // juce::Timer — update playhead
    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
