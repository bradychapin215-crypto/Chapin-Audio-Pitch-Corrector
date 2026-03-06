#include "MainComponent.h"

//==============================================================================
MainComponent::MainComponent()
{
    setSize (1100, 640);

    // ── Toolbar buttons ──────────────────────────────────────────────────────
    auto styleBtn = [](juce::TextButton& btn, juce::Colour bg)
    {
        btn.setColour (juce::TextButton::buttonColourId,   bg);
        btn.setColour (juce::TextButton::buttonOnColourId, bg.brighter (0.2f));
        btn.setColour (juce::TextButton::textColourOffId,  juce::Colours::white);
        btn.setColour (juce::TextButton::textColourOnId,   juce::Colours::white);
    };

    styleBtn (openButton,   juce::Colour (0xff5e81f4));
    styleBtn (playButton,   juce::Colour (0xff60d394));
    styleBtn (pauseButton,  juce::Colour (0xfff4a15e));
    styleBtn (exportButton, juce::Colour (0xfff45e8c));

    openButton  .onClick = [this] { handleOpenFile(); };
    playButton  .onClick = [this] { handlePlay(); };
    pauseButton .onClick = [this] { handleStop(); };
    exportButton.onClick = [this] { handleExport(); };

    addAndMakeVisible (openButton);
    addAndMakeVisible (playButton);
    addAndMakeVisible (pauseButton);
    addAndMakeVisible (exportButton);

    // ── Status / position labels ─────────────────────────────────────────────
    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xff9999bb));
    statusLabel.setFont (juce::Font (13.0f));
    statusLabel.setText ("Open an audio file to begin.", juce::dontSendNotification);
    addAndMakeVisible (statusLabel);

    positionLabel.setColour (juce::Label::textColourId, juce::Colour (0xffffd700));
    positionLabel.setFont (juce::Font (13.0f, juce::Font::bold));
    positionLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (positionLabel);

    // ── Zoom slider ──────────────────────────────────────────────────────────
    zoomSlider.setRange (40.0, 400.0, 10.0);
    zoomSlider.setValue (120.0, juce::dontSendNotification);
    zoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    zoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    zoomSlider.setColour (juce::Slider::thumbColourId,        juce::Colour (0xff5e81f4));
    zoomSlider.setColour (juce::Slider::trackColourId,        juce::Colour (0xff2e2e50));
    zoomSlider.setColour (juce::Slider::backgroundColourId,   juce::Colour (0xff1a1a2e));
    zoomSlider.onValueChange = [this]
    {
        noteEditor.pixelsPerSecond = (float) zoomSlider.getValue();
        noteEditor.repaint();
    };

    zoomLabel.setColour (juce::Label::textColourId, juce::Colour (0xff9999bb));
    zoomLabel.setFont (juce::Font (12.0f));

    addAndMakeVisible (zoomSlider);
    addAndMakeVisible (zoomLabel);

    // ── Note editor ──────────────────────────────────────────────────────────
    noteEditor.onNoteChanged = [this] (int idx, float newDisplayY)
    {
        // Re-render just this note segment via RubberBand into the corrected buffer.
        // Playback will use the updated buffer immediately on next play.
        engine.applyNoteCorrection (idx, newDisplayY);
        setStatus ("Note edited. Press play to audition the corrected audio.");
    };
    addAndMakeVisible (noteEditor);

    // ── Engine callbacks ─────────────────────────────────────────────────────
    engine.onAnalysisComplete = [this] (std::vector<Note> notes)
    {
        analysisComplete = true;
        noteEditor.setNotes (notes, engine.getDuration());

        juce::String msg;
        msg << "Analysis complete - " << notes.size()
            << " notes detected. Drag any note up/down to fine-tune (each unit = 2 cents).";
        setStatus (msg);
    };

    engine.onPlaybackPositionChanged = [this] (double pos)
    {
        noteEditor.setPlayheadPosition (pos);

        int mins = static_cast<int> (pos) / 60;
        double secs = pos - mins * 60;
        positionLabel.setText (juce::String::formatted ("%d:%05.2f", mins, secs),
                               juce::dontSendNotification);
    };

    engine.onError = [this] (const juce::String& msg)
    {
        setStatus (msg, true);
    };

    // Start playhead timer
    startTimerHz (30);

    // Drag-drop support
    setWantsKeyboardFocus (true);
}

MainComponent::~MainComponent()
{
    stopTimer();
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff12121f));

    // Toolbar background
    g.setColour (juce::Colour (0xff0f0f1c));
    g.fillRect (0, 0, getWidth(), 50);

    // Status bar background
    g.setColour (juce::Colour (0xff0a0a16));
    g.fillRect (0, getHeight() - 26, getWidth(), 26);
}

void MainComponent::resized()
{
    auto area = getLocalBounds();

    // ── Toolbar (top 50px) ───────────────────────────────────────────────────
    auto toolbar = area.removeFromTop (50);
    toolbar.reduce (6, 8);

    openButton  .setBounds (toolbar.removeFromLeft (100));
    toolbar.removeFromLeft (6);
    playButton  .setBounds (toolbar.removeFromLeft (40));
    toolbar.removeFromLeft (4);
    pauseButton .setBounds (toolbar.removeFromLeft (40));
    toolbar.removeFromLeft (6);
    exportButton.setBounds (toolbar.removeFromLeft (110));
    toolbar.removeFromLeft (12);

    zoomLabel .setBounds (toolbar.removeFromLeft (36));
    zoomSlider.setBounds (toolbar.removeFromLeft (120));

    positionLabel.setBounds (toolbar.removeFromRight (100));
    statusLabel  .setBounds (toolbar);

    // ── Status bar (bottom 26px) ─────────────────────────────────────────────
    area.removeFromBottom (26);

    // ── Note editor ──────────────────────────────────────────────────────────
    noteEditor.setBounds (area);
}

//==============================================================================
void MainComponent::handleOpenFile()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Open Audio File",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
        "*.wav;*.aiff;*.aif;*.mp3;*.ogg;*.flac");

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode |
                              juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            auto results = fc.getResults();
            if (results.isEmpty()) return;

            auto file = results[0];
            loadedFileName = file.getFileName();
            analysisComplete = false;
            noteEditor.setNotes ({}, 0.0);

            setStatus ("Loading " + loadedFileName + "...");

            if (! engine.loadFile (file))
                setStatus ("Failed to load file.", true);
            else
                setStatus ("Analysing " + loadedFileName + "...  (this may take a few seconds)");
        });
}

void MainComponent::handlePlay()
{
    if (! analysisComplete)
    {
        setStatus ("Waiting for analysis to finish…");
        return;
    }
    engine.play();
    setStatus ("Playing: " + loadedFileName);
}

void MainComponent::handleStop()
{
    engine.stop();
    setStatus ("Stopped.");
    noteEditor.setPlayheadPosition (0.0);
}

void MainComponent::handleExport()
{
    if (! analysisComplete)
    {
        setStatus ("No audio loaded / analysis not finished.", true);
        return;
    }

    fileChooser = std::make_unique<juce::FileChooser> (
        "Export Corrected WAV",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
            .getChildFile ("corrected.wav"),
        "*.wav");

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode |
                              juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            auto results = fc.getResults();
            if (results.isEmpty()) return;

            setStatus ("Rendering...  (this may take a few seconds)");

            auto dest  = results[0].withFileExtension ("wav");

            juce::Thread::launch ([this, dest]
            {
                bool ok = engine.exportWav (dest);
                juce::MessageManager::callAsync ([this, ok, dest]
                {
                    if (ok)
                        setStatus ("Exported: " + dest.getFileName());
                    else
                        setStatus ("Export failed.", true);
                });
            });
        });
}

//==============================================================================
void MainComponent::timerCallback()
{
    if (engine.isPlaying())
        noteEditor.setPlayheadPosition (engine.getPosition());
}

void MainComponent::setStatus (const juce::String& msg, bool isError)
{
    statusLabel.setColour (juce::Label::textColourId,
                           isError ? juce::Colour (0xffff6b6b)
                                   : juce::Colour (0xff9999bb));
    statusLabel.setText (msg, juce::dontSendNotification);
}
