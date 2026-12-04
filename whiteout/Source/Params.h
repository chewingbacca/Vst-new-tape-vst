// Parameter definitions (generated from dsp/WoParams.def), APVTS layout and the reader that fills wo::Params.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/WoParams.h"

namespace wo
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

/// Every parameter, in host order. Lanes: "a_s1".."a_s16" (arp), "g_s1".."g_s16" (gate).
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
#define WO_F(id, name, mn, mx, def, unit, mid, group) P id = nullptr;
#define WO_C(id, name, choices, def, group) P id = nullptr;
#define WO_B(id, name, def, group) P id = nullptr;
#define WO_I(id, name, mn, mx, def, unit, group) P id = nullptr;
#include "dsp/WoParams.def"
#undef WO_F
#undef WO_C
#undef WO_B
#undef WO_I
    } p;
    P lane[kNumLanes][kSteps] {};
};

} // namespace wo
