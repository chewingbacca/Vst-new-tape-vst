// The two 16-step lanes of the PATTERN page: the note sequence (type + pitch offset per step)
// and the glitch lane (one edit type per step).
#pragma once
#include "Controls.h"
#include "../PluginProcessor.h"

namespace am::ui
{
/// Click a step to cycle rest / note / accent / tie, drag it vertically to set its pitch offset.
class StepEditor final : public juce::Component,
                         public AccentClient
{
public:
    explicit StepEditor (AmalgamProcessor&);

    void setPlayingStep (int step);
    void setAccent (juce::Colour c) override { accent = c; repaint(); }
    juce::StringArray getParameterIds() const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Step
    {
        juce::RangedAudioParameter* type = nullptr;
        juce::RangedAudioParameter* pitch = nullptr;
        std::unique_ptr<juce::ParameterAttachment> typeAttach, pitchAttach;
    };
    juce::Rectangle<float> stepArea (int i) const;
    int stepAt (juce::Point<float>) const;
    int typeOf (int i) const;
    int pitchOf (int i) const;
    void hintFor (int i);

    Step steps[kSteps];
    juce::RangedAudioParameter& lengthParam;
    juce::RangedAudioParameter& modeParam;
    juce::ParameterAttachment lengthAttach, modeAttach;
    juce::Colour accent { col::cobalt };
    int playing = -1, hoverStep = -1, pressed = -1, startPitch = 0;
    float wheelAccum = 0.0f;
    bool draggingPitch = false;
};

/// Click a cell to choose its edit from a list; the wheel steps through the types.
class GlitchLane final : public juce::Component,
                         public AccentClient
{
public:
    explicit GlitchLane (AmalgamProcessor&);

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
    juce::Colour accent { col::cobalt };
    int active = -1, activeType = 0, hoverCell = -1, pressed = -1;
    float wheelAccum = 0.0f;
};

} // namespace am::ui
