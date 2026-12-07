// Parameter definitions (generated from dsp/WfParams.def), APVTS layout and the reader that fills wf::Params.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/WfParams.h"

namespace wf
{
struct ParamInfo
{
    enum Type { Float, Bool, Choice, Int };
    juce::String id, name;
    Type type = Float;
    float min = 0.0f, max = 1.0f, def = 0.0f;
    float mid = 0.0f;              // value at the centre of the control (0 = linear)
    juce::String unit;
    juce::StringArray choices;
    juce::String group;
};

/// Every parameter, in host order.
const std::vector<ParamInfo>& allParams();
const ParamInfo* findParam (const juce::String& id);
juce::String formatValue (const ParamInfo&, float value);

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

class ParamReader
{
public:
    explicit ParamReader (juce::AudioProcessorValueTreeState&);
    void read (Params& out) const noexcept;

private:
    using P = std::atomic<float>*;
    struct Ptrs
    {
#define WF_F(id, name, mn, mx, def, unit, mid, group) P id = nullptr;
#define WF_C(id, name, choices, def, group) P id = nullptr;
#define WF_B(id, name, def, group) P id = nullptr;
#define WF_I(id, name, mn, mx, def, unit, group) P id = nullptr;
#include "dsp/WfParams.def"
#undef WF_F
#undef WF_C
#undef WF_B
#undef WF_I
    } p;
};

} // namespace wf
