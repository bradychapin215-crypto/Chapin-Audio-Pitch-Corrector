#include "NoteEditorComponent.h"
#include <cmath>

//==============================================================================
namespace Pal
{
    const juce::Colour bg          { 0xff0e0e1a };
    const juce::Colour gridLine    { 0xff252535 };
    const juce::Colour gridLineMid { 0xff1a1a2e };  // every 10 units
    const juce::Colour zeroLine    { 0xff4a4a7a };  // the y=0 centre line
    const juce::Colour axisLabel   { 0xff6666aa };
    const juce::Colour rulerBg     { 0xff0a0a14 };
    const juce::Colour rulerText   { 0xff7777aa };
    const juce::Colour divider     { 0xff333355 };

    // Note colours
    const juce::Colour noteDefault { 0xff3d5aff };  // blue -- unedited
    const juce::Colour noteEdited  { 0xffff7c2a };  // orange -- edited
    const juce::Colour noteDrag    { 0xffffff55 };  // yellow -- being dragged

    // Intonation indicator (how far detected pitch is from nearest note)
    juce::Colour intonationColor (float centsOff)
    {
        float abs = std::abs (centsOff);
        if (abs < 10.f) return juce::Colour (0xff44cc88); // green -- in tune
        if (abs < 30.f) return juce::Colour (0xffffcc44); // yellow
        return             juce::Colour (0xffff5555);     // red -- out of tune
    }

    const juce::Colour playhead    { 0xffffd700 };
}

//==============================================================================
NoteEditorComponent::NoteEditorComponent()
{
    addAndMakeVisible (hScrollBar);
    hScrollBar.addListener (this);
    setSize (800, 360);
}

void NoteEditorComponent::setNotes (const std::vector<Note>& n, double dur)
{
    notes         = n;
    audioDuration = dur;

    auto canvas = canvasArea();
    hScrollBar.setRangeLimits (0.0, (double) totalContentWidth());
    hScrollBar.setCurrentRange (0.0, canvas.getWidth());
    hScrollPos = 0.0;

    repaint();
}

void NoteEditorComponent::setPlayheadPosition (double s)
{
    playheadSecs = s;
    repaint();
}

//==============================================================================
void NoteEditorComponent::resized()
{
    hScrollBar.setBounds (kAxisW,
                          getHeight() - kScrollH,
                          getWidth() - kAxisW - kScrollW,
                          kScrollH);
    hScrollBar.setCurrentRange (hScrollPos, canvasArea().getWidth());
}

void NoteEditorComponent::scrollBarMoved (juce::ScrollBar*, double newPos)
{
    hScrollPos = newPos;
    repaint();
}

//==============================================================================
void NoteEditorComponent::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg);

    auto canvas = canvasArea();
    auto axis   = axisArea();
    auto ruler  = rulerArea();

    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (canvas);
        drawBackground (g, canvas);
        drawNotes      (g, canvas);
        drawPlayhead   (g, canvas);
    }
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (axis);
        drawAxisLabels (g, axis);
    }
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (ruler);
        drawRuler (g, ruler);
    }

    // Corner piece
    g.setColour (Pal::rulerBg);
    g.fillRect (0, 0, kAxisW, kRulerH);
}

//==============================================================================
void NoteEditorComponent::drawBackground (juce::Graphics& g, juce::Rectangle<int> canvas)
{
    // Horizontal grid lines every 10 display units
    for (float y = -kYRange; y <= kYRange; y += 10.0f)
    {
        float py = displayYToPixel (y, canvas);
        bool  isMajor  = (std::fmod (std::abs (y), 25.0f) < 0.5f);
        bool  isCenter = (std::abs (y) < 0.5f);

        g.setColour (isCenter ? Pal::zeroLine
                              : isMajor ? Pal::gridLine : Pal::gridLineMid);
        g.drawHorizontalLine ((int) py, (float) canvas.getX(), (float) canvas.getRight());
    }

    // Vertical beat lines (every second)
    g.setColour (Pal::gridLineMid);
    for (double t = 0.0; t <= audioDuration; t += 0.5)
    {
        float px = timeToX (t, canvas);
        if (px < canvas.getX() || px > canvas.getRight()) continue;
        bool isBeat = (std::fmod (t, 1.0) < 0.01);
        g.setColour (isBeat ? Pal::gridLine : Pal::gridLineMid);
        g.drawVerticalLine ((int) px, (float) canvas.getY(), (float) canvas.getBottom());
    }
}

void NoteEditorComponent::drawAxisLabels (juce::Graphics& g, juce::Rectangle<int> axis)
{
    g.setColour (Pal::bg.darker (0.2f));
    g.fillRect (axis);

    // Border line on right
    g.setColour (Pal::gridLine);
    g.drawVerticalLine (axis.getRight() - 1,
                        (float) axis.getY(), (float) axis.getBottom());

    g.setFont (juce::Font (10.0f));

    // Draw labels at -50, -25, 0, +25, +50
    auto canvas = canvasArea();
    for (float y : { -50.f, -25.f, 0.f, 25.f, 50.f })
    {
        float py = displayYToPixel (y, canvas);
        bool isCenter = (std::abs (y) < 0.5f);
        g.setColour (isCenter ? Pal::zeroLine.brighter (0.3f) : Pal::axisLabel);

        juce::String lbl;
        if (y > 0)      lbl = "+" + juce::String ((int)y);
        else if (y < 0) lbl = juce::String ((int)y);
        else            lbl = "0";

        g.drawText (lbl,
                    axis.getX(), (int) py - 8,
                    axis.getWidth() - 4, 16,
                    juce::Justification::centredRight);
    }

    // Unit annotation
    g.setColour (Pal::axisLabel.withAlpha (0.6f));
    g.setFont (juce::Font (9.0f));
    g.drawText ("x2c", axis.getX(), axis.getY() + 2,
                axis.getWidth() - 2, 14, juce::Justification::centredRight);
}

void NoteEditorComponent::drawRuler (juce::Graphics& g, juce::Rectangle<int> ruler)
{
    g.setColour (Pal::rulerBg);
    g.fillRect (ruler);
    g.setColour (Pal::gridLine);
    g.drawHorizontalLine (ruler.getBottom() - 1,
                          (float) ruler.getX(), (float) ruler.getRight());

    auto canvas = canvasArea();
    g.setFont (juce::Font (10.0f));

    for (double t = 0.0; t <= audioDuration; t += 0.5)
    {
        float px = timeToX (t, canvas);
        if (px < canvas.getX() || px > canvas.getRight()) continue;

        bool isBeat = (std::fmod (t, 1.0) < 0.01);
        g.setColour (isBeat ? Pal::rulerText : Pal::rulerText.withAlpha (0.4f));
        g.drawVerticalLine ((int) px,
                            isBeat ? (float) ruler.getY() : (float) ruler.getCentreY(),
                            (float) ruler.getBottom());

        if (isBeat)
        {
            g.setColour (Pal::rulerText);
            g.drawText (juce::String ((int) t) + "s",
                        (int) px + 2, ruler.getY(),
                        40, ruler.getHeight(),
                        juce::Justification::centredLeft);
        }
    }
}

void NoteEditorComponent::drawNotes (juce::Graphics& g, juce::Rectangle<int> canvas)
{
    const float kHalfH = kNoteH / 2.0f;

    for (int i = 0; i < (int) notes.size(); ++i)
    {
        const auto& note = notes[i];

        // Current display Y
        float displayY = (i == dragIndex) ? dragCurrentDisplayY : note.displayY();

        // Pixel positions
        float x  = timeToX (note.startTime, canvas);
        float x2 = timeToX (note.endTime,   canvas);
        float w  = std::max (6.0f, x2 - x);
        float cy = displayYToPixel (displayY, canvas); // centre of note blob

        // Clip to canvas X
        if (x > canvas.getRight() || x + w < canvas.getX()) continue;

        // Choose colour
        juce::Colour baseCol;
        if (i == dragIndex)
            baseCol = Pal::noteDrag;
        else if (note.isEdited())
            baseCol = Pal::noteEdited;
        else
            baseCol = Pal::noteDefault;

        // Note blob
        juce::Rectangle<float> blobRect (x, cy - kHalfH, w, (float) kNoteH);

        // Drop shadow
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (blobRect.translated (2, 2), 4.0f);

        // Body gradient
        g.setGradientFill (juce::ColourGradient (
            baseCol.brighter (0.15f), blobRect.getX(), blobRect.getY(),
            baseCol.darker  (0.15f), blobRect.getX(), blobRect.getBottom(),
            false));
        g.fillRoundedRectangle (blobRect, 4.0f);

        // Border
        g.setColour (baseCol.brighter (0.5f).withAlpha (0.7f));
        g.drawRoundedRectangle (blobRect, 4.0f, 1.0f);

        // Intonation dot (small coloured circle on left edge)
        float dotR = 4.0f;
        g.setColour (Pal::intonationColor (note.detectedCentsFromNearest()));
        g.fillEllipse (x + 5, cy - dotR, dotR * 2, dotR * 2);

        // Label: note name + raw deviation from nearest pitch
        if (w > 40)
        {
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.setFont (juce::Font (10.5f, juce::Font::bold));
            g.drawText (note.infoLabel(),
                        (int)(x + 14), (int)(cy - kHalfH),
                        (int)(w - 18), kNoteH,
                        juce::Justification::centredLeft, true);
        }

        // Vertical divider BEFORE this note (between previous and current)
        if (i > 0)
        {
            g.setColour (Pal::divider);
            g.drawVerticalLine ((int) x, (float) canvas.getY(), (float) canvas.getBottom());
        }

        // Current Y value display while dragging
        if (i == dragIndex)
        {
            g.setColour (Pal::noteDrag.withAlpha (0.85f));
            g.setFont (juce::Font (9.5f));
            float cents = dragCurrentDisplayY * Note::kCentsPerUnit;
            juce::String yStr = (cents >= 0 ? "+" : "") + juce::String ((int) cents) + "c";
            g.drawText (yStr,
                        (int)(x), (int)(cy - kHalfH - 16),
                        (int) w, 14,
                        juce::Justification::centred);
        }
    }
}

void NoteEditorComponent::drawPlayhead (juce::Graphics& g, juce::Rectangle<int> canvas)
{
    if (audioDuration <= 0.0) return;
    float px = timeToX (playheadSecs, canvas);
    if (px < canvas.getX() || px > canvas.getRight()) return;

    g.setColour (Pal::playhead.withAlpha (0.85f));
    g.drawVerticalLine ((int) px, (float) canvas.getY(), (float) canvas.getBottom());

    juce::Path tri;
    tri.addTriangle (px - 5, (float) canvas.getY(),
                     px + 5, (float) canvas.getY(),
                     px,     (float) canvas.getY() + 10);
    g.setColour (Pal::playhead);
    g.fillPath (tri);
}

//==============================================================================
void NoteEditorComponent::mouseDown (const juce::MouseEvent& e)
{
    dragIndex = noteAtPoint (e.position);
    if (dragIndex >= 0)
    {
        dragStartDisplayY   = notes[dragIndex].displayY();
        dragCurrentDisplayY = dragStartDisplayY;
        dragStartMouseY     = e.position.y;
    }
}

void NoteEditorComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (dragIndex < 0) return;

    auto canvas = canvasArea();
    float pixelsPerUnit = canvas.getHeight() / (kYRange * 2.0f);

    float deltaPx    = dragStartMouseY - e.position.y; // up = positive
    float deltaUnits = deltaPx / pixelsPerUnit;

    dragCurrentDisplayY = juce::jlimit (-kYRange, kYRange,
                                        dragStartDisplayY + deltaUnits);
    repaint();
}

void NoteEditorComponent::mouseUp (const juce::MouseEvent&)
{
    if (dragIndex >= 0)
    {
        notes[dragIndex].setDisplayY (dragCurrentDisplayY);

        if (onNoteChanged)
            onNoteChanged (dragIndex, dragCurrentDisplayY);

        repaint();
    }
    dragIndex = -1;
}

void NoteEditorComponent::mouseDoubleClick (const juce::MouseEvent& e)
{
    int idx = noteAtPoint (e.position);
    if (idx >= 0)
    {
        notes[idx].userCentsAdjust = 0.0f;
        if (onNoteChanged) onNoteChanged (idx, 0.0f);
        repaint();
    }
}

//==============================================================================
int NoteEditorComponent::noteAtPoint (juce::Point<float> pos) const
{
    auto canvas = canvasArea();
    if (! canvas.contains (pos.toInt())) return -1;

    const float kHalfH = kNoteH / 2.0f + 4.0f; // slightly generous hit area

    for (int i = (int) notes.size() - 1; i >= 0; --i)
    {
        const auto& n = notes[i];
        float x  = timeToX (n.startTime, canvas);
        float x2 = timeToX (n.endTime,   canvas);
        float cy = displayYToPixel (n.displayY(), canvas);

        if (pos.x >= x && pos.x <= x2 &&
            pos.y >= cy - kHalfH && pos.y <= cy + kHalfH)
            return i;
    }
    return -1;
}

//==============================================================================
juce::Rectangle<int> NoteEditorComponent::canvasArea() const
{
    return { kAxisW,
             kRulerH,
             getWidth()  - kAxisW - kScrollW,
             getHeight() - kRulerH - kScrollH };
}

juce::Rectangle<int> NoteEditorComponent::axisArea() const
{
    return { 0, kRulerH, kAxisW, getHeight() - kRulerH - kScrollH };
}

juce::Rectangle<int> NoteEditorComponent::rulerArea() const
{
    return { kAxisW, 0, getWidth() - kAxisW - kScrollW, kRulerH };
}

//==============================================================================
float NoteEditorComponent::displayYToPixel (float displayY, juce::Rectangle<int> canvas) const noexcept
{
    // +kYRange at top, -kYRange at bottom
    float centre = canvas.getY() + canvas.getHeight() * 0.5f;
    float scale  = canvas.getHeight() / (kYRange * 2.0f);
    return centre - displayY * scale;
}

float NoteEditorComponent::pixelToDisplayY (float py, juce::Rectangle<int> canvas) const noexcept
{
    float centre = canvas.getY() + canvas.getHeight() * 0.5f;
    float scale  = canvas.getHeight() / (kYRange * 2.0f);
    return (centre - py) / scale;
}

float NoteEditorComponent::timeToX (double t, juce::Rectangle<int> canvas) const noexcept
{
    return canvas.getX() + (float)(t * pixelsPerSecond - hScrollPos);
}

double NoteEditorComponent::xToTime (float x, juce::Rectangle<int> canvas) const noexcept
{
    return (x - canvas.getX() + hScrollPos) / pixelsPerSecond;
}

float NoteEditorComponent::totalContentWidth() const noexcept
{
    return (float)(audioDuration * pixelsPerSecond) + 80.0f;
}
