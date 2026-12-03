// The 16-cell splice lane: one tape edit per beat-locked step.
#pragma once
#include "Controls.h"
#include "../PluginProcessor.h"

namespace sp::ui
{
/// Click a cell to choose its edit from a list; the wheel steps through the types.
class SpliceLane final : public juce::Component,
                         public AccentClient
{
public:
    explicit SpliceLane (SpoolProcessor&);

    void setActiveStep (int step, int type);
    void setAccent (juce::Colour c) override { accent = c; repaint(); }
    juce::StringArray getParameterIds() const;
    void openList (int step);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    juce::Rectangle<float> cellArea (int i) const;
    int cellAt (juce::Point<float>) const;
    int typeOf (int i) const;
    void setType (int i, int type);
    void hintFor (int i);

    juce::RangedAudioParameter* params[kSteps] {};
    std::unique_ptr<juce::ParameterAttachment> attach[kSteps];
    juce::RangedAudioParameter& onParam;
    juce::ParameterAttachment onAttach;
    juce::Colour accent { col::copper };
    int active = -1, activeType = 0, hoverCell = -1, pressed = -1;
    float wheelAccum = 0.0f;
};

} // namespace sp::ui
