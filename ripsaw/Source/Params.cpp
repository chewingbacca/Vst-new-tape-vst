#include "Params.h"

namespace rs
{
namespace
{
using T = ParamInfo::Type;

juce::StringArray choicesFor (const char* spec)
{
    if (juce::String (spec) == "@div") { juce::StringArray a; for (auto& d : kDivisions) a.add (d.name); return a; }
    return juce::StringArray::fromTokens (spec, "|", "");
}

std::vector<ParamInfo> build()
{
    std::vector<ParamInfo> v;
    auto add = [&v] (T type, const char* id, const char* name, float mn, float mx, float def, const char* unit, float mid, const char* group, juce::StringArray choices = {})
    {
        ParamInfo p; p.id = id; p.name = name; p.type = type; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.mid = mid; p.group = group; p.choices = std::move (choices);
        if (type == T::Choice) p.max = (float) (p.choices.size() - 1);
        v.push_back (std::move (p));
    };
#define RS_F(id, name, mn, mx, def, unit, mid, group) add (T::Float, #id, name, (float) (mn), (float) (mx), (float) (def), unit, (float) (mid), group);
#define RS_C(id, name, choices, def, group) add (T::Choice, #id, name, 0, 1, (float) (def), "", 0, group, choicesFor (choices));
#define RS_B(id, name, def, group) add (T::Bool, #id, name, 0, 1, (def) ? 1.0f : 0.0f, "", 0, group);
#define RS_I(id, name, mn, mx, def, unit, group) add (T::Int, #id, name, (float) (mn), (float) (mx), (float) (def), unit, 0, group);
#include "dsp/RsParams.def"
#undef RS_F
#undef RS_C
#undef RS_B
#undef RS_I
    static const char* laneName[kNumLanes] = { "Kick Step ", "Snare Step ", "Hat Step ", "Chop Step ", "Glitch Step " };
    static const char* laneChoices[kNumLanes] = { "None|Kick|Hard Kick", "None|Snare|Ghost|Rim", "None|Closed|Open|Ride", "None|Roll x2|Roll x3|Roll x4|Buzz|Drop", "Off|Repeat 1/8|Repeat 1/16|Repeat 1/32|Reverse|Tape Drop|Gate" };
    const Params defaults;
    for (int l = 0; l < kNumLanes; ++l)
        for (int s = 0; s < kSteps; ++s)
        {
            ParamInfo p; p.id = laneParamId (l, s); p.name = juce::String (laneName[l]) + juce::String (s + 1); p.type = T::Choice;
            p.choices = choicesFor (laneChoices[l]); p.min = 0; p.max = (float) (p.choices.size() - 1); p.def = (float) defaults.lane[l][s]; p.group = "lane";
            v.push_back (std::move (p));
        }
    return v;
}

juce::NormalisableRange<float> rangeFor (const ParamInfo& p)
{
    juce::NormalisableRange<float> r (p.min, p.max);
    if (p.mid > p.min && p.mid < p.max) r.setSkewForCentre (p.mid);
    return r;
}
} // namespace

juce::String laneParamId (int lane, int step)
{
    static const char* prefix[kNumLanes] = { "k_s", "s_s", "h_s", "x_s", "g_s" };
    return juce::String (prefix[lane]) + juce::String (step + 1);
}

const std::vector<ParamInfo>& allParams() { static const std::vector<ParamInfo> v = build(); return v; }

const ParamInfo* findParam (const juce::String& id)
{
    for (auto& p : allParams()) if (p.id == id) return &p;
    return nullptr;
}

juce::String formatValue (const ParamInfo& p, float v)
{
    if (p.type == T::Choice) return p.choices[juce::jlimit (0, p.choices.size() - 1, (int) std::lround (v))];
    if (p.type == T::Bool) return v > 0.5f ? "On" : "Off";
    if (p.type == T::Int)
    {
        if (p.unit == "note") return juce::MidiMessage::getMidiNoteName ((int) std::lround (v), true, true, 3);
        return juce::String ((int) std::lround (v)) + (p.unit.isNotEmpty() ? " " + p.unit : juce::String());
    }
    if (p.unit == "%") return juce::String ((int) std::lround (v * 100.0f)) + " %";
    if (p.unit == "s") return v < 1.0f ? juce::String ((int) std::lround (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s";
    if (p.unit == "Hz") return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (v, v < 10.0f ? 2 : 0) + " Hz";
    if (p.unit == "dB") return juce::String (v, 1) + " dB";
    if (p.unit == "st") return juce::String (v, 1) + " st";
    if (p.unit == "ct") return juce::String ((int) std::lround (v)) + " ct";
    return juce::String (v, 2);
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& p : allParams())
    {
        const juce::ParameterID pid { p.id, 1 };
        switch (p.type)
        {
            case T::Float:
            {
                const ParamInfo info = p;
                layout.add (std::make_unique<juce::AudioParameterFloat> (
                    pid, p.name, rangeFor (p), p.def,
                    juce::AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([info] (float v, int) { return formatValue (info, v); })
                        .withValueFromStringFunction ([info] (const juce::String& t)
                        {
                            float v = t.retainCharacters ("0123456789.-+").getFloatValue();
                            if (info.unit == "%") v *= 0.01f;
                            if (info.unit == "s" && t.containsIgnoreCase ("ms")) v *= 0.001f;
                            if (info.unit == "Hz" && t.containsIgnoreCase ("k")) v *= 1000.0f;
                            return v;
                        })));
                break;
            }
            case T::Bool:   layout.add (std::make_unique<juce::AudioParameterBool> (pid, p.name, p.def > 0.5f)); break;
            case T::Choice: layout.add (std::make_unique<juce::AudioParameterChoice> (pid, p.name, p.choices, (int) p.def)); break;
            case T::Int:    layout.add (std::make_unique<juce::AudioParameterInt> (pid, p.name, (int) p.min, (int) p.max, (int) p.def)); break;
        }
    }
    return layout;
}

ParamReader::ParamReader (juce::AudioProcessorValueTreeState& s)
{
#define RS_F(id, name, mn, mx, def, unit, mid, group) p.id = s.getRawParameterValue (#id); jassert (p.id != nullptr);
#define RS_C(id, name, choices, def, group) p.id = s.getRawParameterValue (#id); jassert (p.id != nullptr);
#define RS_B(id, name, def, group) p.id = s.getRawParameterValue (#id); jassert (p.id != nullptr);
#define RS_I(id, name, mn, mx, def, unit, group) p.id = s.getRawParameterValue (#id); jassert (p.id != nullptr);
#include "dsp/RsParams.def"
#undef RS_F
#undef RS_C
#undef RS_B
#undef RS_I
    for (int l = 0; l < kNumLanes; ++l)
        for (int st = 0; st < kSteps; ++st)
            lane[l][st] = s.getRawParameterValue (laneParamId (l, st));
}

void ParamReader::read (Params& o) const noexcept
{
    const auto f = [] (P x) { return x->load (std::memory_order_relaxed); };
#define RS_F(id, name, mn, mx, def, unit, mid, group) o.id = f (p.id);
#define RS_C(id, name, choices, def, group) o.id = (int) std::lround (f (p.id));
#define RS_B(id, name, def, group) o.id = f (p.id) > 0.5f;
#define RS_I(id, name, mn, mx, def, unit, group) o.id = (int) std::lround (f (p.id));
#include "dsp/RsParams.def"
#undef RS_F
#undef RS_C
#undef RS_B
#undef RS_I
    for (int l = 0; l < kNumLanes; ++l)
        for (int st = 0; st < kSteps; ++st)
            o.lane[l][st] = clampv ((int) std::lround (f (lane[l][st])), 0, kLaneValues[l] - 1);
}

} // namespace rs
