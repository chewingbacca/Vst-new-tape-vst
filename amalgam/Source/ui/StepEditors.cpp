#include "StepEditors.h"

namespace am::ui
{
namespace
{
constexpr float kNumberRow = 13.0f;
const char* const kStepTypeNames[4] = { "Rest", "Note", "Accent", "Tie" };
const char* const kGlitchShort[7] = { "", "1/8", "1/16", "1/32", "REV", "DROP", "GATE" };

/// Both lanes share their column geometry so the steps line up vertically.
juce::Rectangle<float> laneColumn (juce::Rectangle<float> b, int i)
{
    const float groupGap = 5.0f, gap = 3.0f;
    const float w = (b.getWidth() - 3.0f * groupGap - 12.0f * gap) / 16.0f;
    const float x = b.getX() + (float) i * w + (float) (i - i / 4) * gap + (float) (i / 4) * groupGap;
    return { x, b.getY(), w, b.getHeight() };
}

int columnAt (juce::Rectangle<float> b, juce::Point<float> p)
{
    if (! b.contains (p)) return -1;
    for (int i = 0; i < kSteps; ++i)
    {
        const auto c = laneColumn (b, i);
        if (p.x < c.getRight() + 1.5f) return i;
    }
    return kSteps - 1;
}

int plainInt (const juce::RangedAudioParameter& p)
{
    return juce::roundToInt (p.convertFrom0to1 (p.getValue()));
}

void drawStepNumber (juce::Graphics& g, juce::Rectangle<float> column, int i, bool strong, juce::Colour strongColour)
{
    g.setColour (strong ? strongColour : ((i % 4) == 0 ? col::inkSoft : col::inkFaint));
    g.setFont (font (8.5f, strong || (i % 4) == 0));
    g.drawText (juce::String (i + 1), column.withTop (column.getBottom() - kNumberRow + 2.0f), juce::Justification::centred, false);
}
} // namespace

//==============================================================================
StepEditor::StepEditor (AmalgamProcessor& p)
    : lengthParam (*p.apvts.getParameter ("pat_length")),
      modeParam (*p.apvts.getParameter ("pat_mode")),
      lengthAttach (lengthParam, [this] (float) { repaint(); }, nullptr),
      modeAttach (modeParam, [this] (float) { repaint(); }, nullptr)
{
    for (int i = 0; i < kSteps; ++i)
    {
        auto& s = steps[i];
        s.type = p.apvts.getParameter ("step" + juce::String (i + 1) + "_type");
        s.pitch = p.apvts.getParameter ("step" + juce::String (i + 1) + "_pitch");
        jassert (s.type != nullptr && s.pitch != nullptr);
        auto refresh = [this, i] (float) { repaint(); if (i == hoverStep || i == pressed) hintFor (i); };
        s.typeAttach = std::make_unique<juce::ParameterAttachment> (*s.type, refresh, nullptr);
        s.pitchAttach = std::make_unique<juce::ParameterAttachment> (*s.pitch, refresh, nullptr);
    }
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::StringArray StepEditor::getParameterIds() const
{
    juce::StringArray ids;
    for (int i = 0; i < kSteps; ++i)
    {
        ids.add ("step" + juce::String (i + 1) + "_type");
        ids.add ("step" + juce::String (i + 1) + "_pitch");
    }
    return ids;
}

void StepEditor::setPlayingStep (int step)
{
    if (step != playing) { playing = step; repaint(); }
}

juce::Rectangle<float> StepEditor::stepArea (int i) const { return laneColumn (getLocalBounds().toFloat(), i); }
int StepEditor::stepAt (juce::Point<float> p) const { return columnAt (getLocalBounds().toFloat(), p); }
int StepEditor::typeOf (int i) const { return juce::jlimit (0, 3, plainInt (*steps[i].type)); }
int StepEditor::pitchOf (int i) const { return juce::jlimit (-12, 12, plainInt (*steps[i].pitch)); }

void StepEditor::hintFor (int i)
{
    auto* h = PopupHost::find (*this);
    if (h == nullptr) return;
    if (i < 0) { h->setHint ({}, {}); return; }
    const int pitch = pitchOf (i);
    h->setHint ("Step " + juce::String (i + 1),
                juce::String (kStepTypeNames[typeOf (i)]) + "   " + (pitch > 0 ? "+" : "") + juce::String (pitch) + " scale steps   (click: type, drag: pitch)");
}

void StepEditor::paint (juce::Graphics& g)
{
    const int length = juce::jlimit (1, kSteps, plainInt (lengthParam));
    const bool sequence = plainInt (modeParam) == (int) PatMode::sequence;

    for (int i = 0; i < kSteps; ++i)
    {
        const auto column = stepArea (i);
        const auto lane = column.withTrimmedBottom (kNumberRow);
        const bool inRange = i < length, isPlaying = i == playing, hot = i == hoverStep || i == pressed;
        const int type = typeOf (i), pitch = pitchOf (i);
        const float fade = inRange ? 1.0f : 0.32f;

        g.setColour (isPlaying ? accent.withAlpha (0.16f) : (hot ? col::panelHi : col::well.withAlpha (inRange ? 1.0f : 0.5f)));
        g.fillRoundedRectangle (lane, 4.0f);
        g.setColour (isPlaying ? accent.withAlpha (0.8f) : (hot ? col::lineStrong : col::line.withAlpha (fade)));
        g.drawRoundedRectangle (lane.reduced (0.5f), 4.0f, 1.0f);

        // pitch 0 line
        g.setColour (col::lineStrong.withAlpha (0.55f * fade));
        g.fillRect (lane.getX() + 3.0f, lane.getCentreY() - 0.5f, lane.getWidth() - 6.0f, 1.0f);

        // the note block
        const float blockH = type == (int) StepType::accent ? 15.0f : 12.0f;
        const float travel = (lane.getHeight() - 16.0f) * 0.5f - 2.0f;
        const float cy = lane.getCentreY() - (float) pitch / 12.0f * travel;
        auto block = juce::Rectangle<float> (lane.getWidth() - 6.0f, blockH).withCentre ({ lane.getCentreX(), cy });
        const float pitchFade = (sequence || pitch == 0) ? 1.0f : 0.55f;
        if (type == (int) StepType::rest)
        {
            g.setColour (col::lineStrong.withAlpha (0.9f * fade));
            g.drawRoundedRectangle (block.reduced (0.5f), 3.0f, 1.0f);
        }
        else
        {
            if (type == (int) StepType::tie && i > 0)
                block = block.withLeft (stepArea (i - 1).getCentreX());
            const auto fill = type == (int) StepType::accent ? accent.darker (0.25f)
                            : (type == (int) StepType::tie ? accent.interpolatedWith (juce::Colours::white, 0.45f) : accent);
            g.setColour (fill.withAlpha (fade * pitchFade));
            g.fillRoundedRectangle (block, 3.0f);
            if (type == (int) StepType::accent)
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f * fade));
                g.fillRect (block.getX() + 2.0f, block.getY() + 2.0f, block.getWidth() - 4.0f, 1.5f);
            }
        }
        if (pitch != 0)
        {
            g.setColour ((type == (int) StepType::rest ? col::inkSoft : juce::Colours::white).withAlpha (fade));
            g.setFont (font (8.8f, true));
            g.drawText ((pitch > 0 ? "+" : "") + juce::String (pitch), block.withLeft (lane.getX()).withRight (lane.getRight()), juce::Justification::centred, false);
        }
        if (isPlaying)
        {
            g.setColour (accent);
            g.fillRoundedRectangle (lane.getX() + 3.0f, lane.getY() + 2.5f, lane.getWidth() - 6.0f, 2.5f, 1.2f);
        }
        drawStepNumber (g, column, i, isPlaying, accent.darker (0.2f));
    }
}

void StepEditor::mouseDown (const juce::MouseEvent& e)
{
    pressed = -1;
    const int i = stepAt (e.position);
    if (i < 0) return;
    if (e.mods.isPopupMenu())
    {
        showHostContextMenu (*this, *steps[i].type, e);
        return;
    }
    if (auto* h = PopupHost::find (*this)) h->dismissPopups();
    pressed = i;
    startPitch = pitchOf (i);
    draggingPitch = false;
    repaint();
}

void StepEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed < 0) return;
    const float dy = (float) e.getDistanceFromDragStartY();
    if (! draggingPitch)
    {
        if (std::abs (dy) < 4.0f) return;
        draggingPitch = true;
        steps[pressed].pitchAttach->beginGesture();
    }
    const int pitch = juce::jlimit (-12, 12, startPitch + juce::roundToInt (-dy / 4.0f));
    if (pitch != pitchOf (pressed))
        steps[pressed].pitchAttach->setValueAsPartOfGesture ((float) pitch);
}

void StepEditor::mouseUp (const juce::MouseEvent& e)
{
    if (pressed < 0) return;
    const int i = pressed;
    pressed = -1;
    if (draggingPitch)
    {
        draggingPitch = false;
        steps[i].pitchAttach->endGesture();
    }
    else if (stepAt (e.position) == i)
        steps[i].typeAttach->setValueAsCompleteGesture ((float) ((typeOf (i) + 1) % 4));
    repaint();
}

void StepEditor::mouseMove (const juce::MouseEvent& e)
{
    const int i = stepAt (e.position);
    if (i != hoverStep) { hoverStep = i; hintFor (i); repaint(); }
}

void StepEditor::mouseExit (const juce::MouseEvent&)
{
    if (hoverStep != -1) { hoverStep = -1; hintFor (-1); repaint(); }
}

void StepEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = stepAt (e.position);
    if (i < 0 || pressed >= 0) return;
    wheelAccum += (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    const float step = 0.08f;
    int delta = 0;
    while (wheelAccum > step) { wheelAccum -= step; ++delta; }
    while (wheelAccum < -step) { wheelAccum += step; --delta; }
    const int pitch = juce::jlimit (-12, 12, pitchOf (i) + delta);
    if (pitch != pitchOf (i)) steps[i].pitchAttach->setValueAsCompleteGesture ((float) pitch);
}

//==============================================================================
GlitchLane::GlitchLane (AmalgamProcessor& p)
    : onParam (*p.apvts.getParameter ("glitch_on")),
      onAttach (onParam, [this] (float) { repaint(); }, nullptr)
{
    for (int i = 0; i < kSteps; ++i)
    {
        params[i] = p.apvts.getParameter ("glitch" + juce::String (i + 1) + "_type");
        jassert (params[i] != nullptr);
        attach[i] = std::make_unique<juce::ParameterAttachment> (*params[i], [this, i] (float) { repaint(); if (i == hoverCell) hintFor (i); }, nullptr);
    }
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::StringArray GlitchLane::getParameterIds() const
{
    juce::StringArray ids;
    for (int i = 0; i < kSteps; ++i) ids.add ("glitch" + juce::String (i + 1) + "_type");
    return ids;
}

void GlitchLane::setActiveStep (int step, int type)
{
    if (step != active || type != activeType) { active = step; activeType = type; repaint(); }
}

juce::Rectangle<float> GlitchLane::cellArea (int i) const { return laneColumn (getLocalBounds().toFloat(), i); }
int GlitchLane::cellAt (juce::Point<float> p) const { return columnAt (getLocalBounds().toFloat(), p); }
int GlitchLane::typeOf (int i) const { return juce::jlimit (0, 6, plainInt (*params[i])); }

void GlitchLane::setType (int i, int type)
{
    type = juce::jlimit (0, 6, type);
    if (type != typeOf (i)) attach[i]->setValueAsCompleteGesture ((float) type);
}

void GlitchLane::hintFor (int i)
{
    auto* h = PopupHost::find (*this);
    if (h == nullptr) return;
    if (i < 0) h->setHint ({}, {});
    else h->setHint (params[i]->getName (64), params[i]->getCurrentValueAsText() + "   (click to choose, wheel to step)");
}

void GlitchLane::paint (juce::Graphics& g)
{
    const bool laneOn = onParam.getValue() > 0.5f;
    for (int i = 0; i < kSteps; ++i)
    {
        const auto column = cellArea (i);
        const auto cell = column.withTrimmedBottom (kNumberRow);
        const int type = typeOf (i);
        const bool isActive = i == active, hot = i == hoverCell, firing = isActive && activeType != 0;
        const auto colour = col::glitch (type);
        const float fade = laneOn ? 1.0f : 0.55f;

        if (type == 0)
        {
            g.setColour (hot ? col::panelHi : col::well);
            g.fillRoundedRectangle (cell, 4.0f);
            g.setColour (hot ? col::lineStrong : col::line);
            g.drawRoundedRectangle (cell.reduced (0.5f), 4.0f, 1.0f);
            g.setColour (col::lineStrong);
            g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (cell.getCentre()));
        }
        else
        {
            g.setColour (colour.withAlpha ((firing ? 1.0f : (hot ? 0.92f : 0.84f)) * fade));
            g.fillRoundedRectangle (cell, 4.0f);

            // glyph: what the edit does to the audio
            const auto fg = juce::Colours::white.withAlpha (0.95f);
            auto glyph = cell.reduced (4.0f, 5.0f).withTrimmedBottom (13.0f);
            g.setColour (fg);
            if (type >= (int) GlitchType::repeat8 && type <= (int) GlitchType::repeat32)
            {
                const int bars = type == (int) GlitchType::repeat8 ? 2 : (type == (int) GlitchType::repeat16 ? 4 : 7);
                const float bw = glyph.getWidth() / (float) bars;
                for (int k = 0; k < bars; ++k)
                    g.fillRoundedRectangle (glyph.getX() + (float) k * bw + 0.6f, glyph.getY(), juce::jmax (1.0f, bw - 1.4f), glyph.getHeight(), 1.0f);
            }
            else if (type == (int) GlitchType::reverse)
            {
                juce::Path p;
                p.addTriangle (glyph.getX(), glyph.getCentreY(), glyph.getRight(), glyph.getY(), glyph.getRight(), glyph.getBottom());
                g.fillPath (p);
            }
            else if (type == (int) GlitchType::drop)
            {
                juce::Path p;
                p.startNewSubPath (glyph.getX(), glyph.getY() + 1.0f);
                p.quadraticTo (glyph.getRight(), glyph.getY() + 1.0f, glyph.getRight(), glyph.getBottom());
                g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            else
            {
                const float bw = glyph.getWidth() / 3.0f;
                g.fillRoundedRectangle (glyph.getX(), glyph.getY(), bw - 1.0f, glyph.getHeight(), 1.0f);
                g.fillRoundedRectangle (glyph.getX() + 2.0f * bw + 1.0f, glyph.getY(), bw - 1.0f, glyph.getHeight(), 1.0f);
            }
            g.setFont (font (8.6f, true, 0.02f));
            drawFitted (g, kGlitchShort[type], cell.withTop (cell.getBottom() - 15.0f).reduced (1.0f, 1.0f), juce::Justification::centred, 0.6f);
        }
        if (isActive)
        {
            g.setColour (firing ? col::ink : accent);
            g.drawRoundedRectangle (cell.reduced (0.75f), 4.0f, 1.6f);
        }
        drawStepNumber (g, column, i, isActive, col::ink);
    }
}

void GlitchLane::openList (int i)
{
    auto* host = PopupHost::find (*this);
    if (host == nullptr || i < 0 || i >= kSteps) return;
    std::vector<ListItem> items;
    const int cur = typeOf (i);
    for (int t = 0; t < 7; ++t)
        items.push_back ({ params[i]->getText ((float) t / 6.0f, 64), t, false, t == cur, false });
    juce::Component::SafePointer<GlitchLane> safe (this);
    host->showList (*this, cellArea (i).withTrimmedBottom (kNumberRow).toNearestInt(), std::move (items),
                    [safe, i] (int id) { if (safe != nullptr) safe->setType (i, id); });
}

void GlitchLane::mouseDown (const juce::MouseEvent& e)
{
    pressed = -1;
    const int i = cellAt (e.position);
    if (i < 0) return;
    if (e.mods.isPopupMenu())
    {
        showHostContextMenu (*this, *params[i], e);
        return;
    }
    pressed = i;
}

void GlitchLane::mouseUp (const juce::MouseEvent& e)
{
    const int i = pressed;
    pressed = -1;
    if (i >= 0 && cellAt (e.position) == i) openList (i);
}

void GlitchLane::mouseMove (const juce::MouseEvent& e)
{
    const int i = cellAt (e.position);
    if (i != hoverCell) { hoverCell = i; hintFor (i); repaint(); }
}

void GlitchLane::mouseExit (const juce::MouseEvent&)
{
    if (hoverCell != -1) { hoverCell = -1; hintFor (-1); repaint(); }
}

void GlitchLane::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = cellAt (e.position);
    if (i < 0) return;
    wheelAccum += (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    const float step = 0.08f;
    int delta = 0;
    while (wheelAccum > step) { wheelAccum -= step; ++delta; }
    while (wheelAccum < -step) { wheelAccum += step; --delta; }
    if (delta != 0) setType (i, typeOf (i) + delta);
}

} // namespace am::ui
