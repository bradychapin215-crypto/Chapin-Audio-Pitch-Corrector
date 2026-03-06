#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Note.h"
#include <functional>
#include <vector>

//==============================================================================
/** Flat-line cents editor.
 
    Visual layout:
    - Y axis: +50 (top) to -50 (bottom) display units (1 unit = 2 cents)
    - Center horizontal line = y 0 (no adjustment)
    - Notes appear as horizontal blobs at their current Y position
    - Vertical dividers separate adjacent notes
    - Each blob shows nearest-note name + raw deviation, e.g. "D4 -10c"
    - Drag a blob up/down to adjust; releases fire onNoteChanged
    - Double-click resets a note to y=0
*/
class NoteEditorComponent  : public juce::Component,
                             public juce::ScrollBar::Listener
{
public:
    // Y axis constants
    static constexpr float kYRange     = 50.0f;  // axis goes -kYRange .. +kYRange
    static constexpr float kCentsPerUnit = 2.0f; // 1 display unit = 2 cents
    static constexpr int   kNoteH      = 22;     // fixed note blob height (px)
    static constexpr int   kAxisW      = 44;     // left strip for Y-axis labels
    static constexpr int   kRulerH     = 24;     // top strip for time ruler
    static constexpr int   kScrollH    = 12;
    static constexpr int   kScrollW    = 12;

    float pixelsPerSecond = 100.0f;

    NoteEditorComponent();

    void setNotes (const std::vector<Note>& notes, double audioDuration);
    const std::vector<Note>& getNotes() const noexcept { return notes; }

    void setPlayheadPosition (double seconds);

    /** Fired on mouseUp after a drag: (noteIndex, newDisplayY). */
    std::function<void(int, float)> onNoteChanged;

    void paint        (juce::Graphics&) override;
    void resized      () override;
    void mouseDown    (const juce::MouseEvent&) override;
    void mouseDrag    (const juce::MouseEvent&) override;
    void mouseUp      (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void scrollBarMoved (juce::ScrollBar*, double) override;

private:
    std::vector<Note> notes;
    double            audioDuration = 0.0;
    double            playheadSecs  = 0.0;

    juce::ScrollBar hScrollBar { false };
    double          hScrollPos = 0.0;

    // Drag state
    int   dragIndex       = -1;
    float dragStartDisplayY = 0.0f;
    float dragStartMouseY   = 0.0f;
    float dragCurrentDisplayY = 0.0f;

    // Layout
    juce::Rectangle<int> canvasArea() const;
    juce::Rectangle<int> axisArea()   const;
    juce::Rectangle<int> rulerArea()  const;

    // Drawing
    void drawBackground (juce::Graphics&, juce::Rectangle<int> canvas);
    void drawAxisLabels (juce::Graphics&, juce::Rectangle<int> axis);
    void drawRuler      (juce::Graphics&, juce::Rectangle<int> ruler);
    void drawNotes      (juce::Graphics&, juce::Rectangle<int> canvas);
    void drawPlayhead   (juce::Graphics&, juce::Rectangle<int> canvas);

    // Coordinate helpers (all relative to component origin)
    float displayYToPixel (float displayY, juce::Rectangle<int> canvas) const noexcept;
    float pixelToDisplayY (float py,       juce::Rectangle<int> canvas) const noexcept;
    float timeToX  (double t, juce::Rectangle<int> canvas) const noexcept;
    double xToTime (float x,  juce::Rectangle<int> canvas) const noexcept;

    // Hit testing
    int noteAtPoint (juce::Point<float> pos) const;

    float totalContentWidth() const noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoteEditorComponent)
};
