// Parameter definitions (generated from dsp/PbParams.def), APVTS layout and the reader that fills pbj::Params.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/PbParams.h"

namespace pbj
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

/// Every parameter, in host order. Lanes: "pb_s1".."pb_s16", "j_s1".., "c_s1"..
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
#define PBJ_F(id, name, mn, mx, def, unit, mid, group) P id = nullptr;
#define PBJ_C(id, name, choices, def, group) P id = nullptr;
#define PBJ_B(id, name, def, group) P id = nullptr;
#define PBJ_I(id, name, mn, mx, def, unit, group) P id = nullptr;
#include "dsp/PbParams.def"
#undef PBJ_F
#undef PBJ_C
#undef PBJ_B
#undef PBJ_I
    } p;
    P lane[kNumLanes][kSteps] {};
};

} // namespace pbj
