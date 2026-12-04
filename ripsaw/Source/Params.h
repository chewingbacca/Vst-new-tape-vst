// Parameter definitions (generated from dsp/RsParams.def), APVTS layout and the reader that fills rs::Params.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/RsParams.h"

namespace rs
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

/// Every parameter, in host order. Lanes: "k_s1".."k_s16", "s_s1".., "h_s1".., "x_s1".., "g_s1"..
const std::vector<ParamInfo>& allParams();
const ParamInfo* findParam (const juce::String& id);
juce::String laneParamId (int lane, int step);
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
#define RS_F(id, name, mn, mx, def, unit, mid, group) P id = nullptr;
#define RS_C(id, name, choices, def, group) P id = nullptr;
#define RS_B(id, name, def, group) P id = nullptr;
#define RS_I(id, name, mn, mx, def, unit, group) P id = nullptr;
#include "dsp/RsParams.def"
#undef RS_F
#undef RS_C
#undef RS_B
#undef RS_I
    } p;
    P lane[kNumLanes][kSteps] {};
};

} // namespace rs
