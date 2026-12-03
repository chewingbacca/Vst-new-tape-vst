#include "Params.h"
#include "dsp/Clock.h"
#include "dsp/Scale.h"

namespace am
{
namespace
{
using T = ParamInfo::Type;
using namespace qs;

ParamInfo f (juce::String id, juce::String name, float mn, float mx, float def, juce::String unit = {}, float mid = 0.0f, juce::String group = {})
{
    ParamInfo p; p.id = std::move (id); p.name = std::move (name); p.type = T::Float;
    p.min = mn; p.max = mx; p.def = def; p.mid = mid; p.unit = std::move (unit); p.group = std::move (group);
    return p;
}
ParamInfo b (juce::String id, juce::String name, bool def, juce::String group = {})
{
    ParamInfo p; p.id = std::move (id); p.name = std::move (name); p.type = T::Bool;
    p.min = 0; p.max = 1; p.def = def ? 1.0f : 0.0f; p.group = std::move (group);
    return p;
}
ParamInfo c (juce::String id, juce::String name, juce::StringArray choices, int def, juce::String group = {})
{
    ParamInfo p; p.id = std::move (id); p.name = std::move (name); p.type = T::Choice;
    p.min = 0; p.max = (float) (choices.size() - 1); p.def = (float) def; p.choices = std::move (choices); p.group = std::move (group);
    return p;
}
ParamInfo n (juce::String id, juce::String name, int mn, int mx, int def, juce::String unit = {}, juce::String group = {})
{
    ParamInfo p; p.id = std::move (id); p.name = std::move (name); p.type = T::Int;
    p.min = (float) mn; p.max = (float) mx; p.def = (float) def; p.unit = std::move (unit); p.group = std::move (group);
    return p;
}

juce::StringArray divisionNames() { juce::StringArray a; for (auto& d : kDivisions) a.add (d.name); return a; }
juce::StringArray scaleNames()    { juce::StringArray a; for (auto& d : kScales) a.add (d.name); return a; }
juce::StringArray chordNames()    { juce::StringArray a; for (auto& d : kChords) a.add (d.name); return a; }
juce::StringArray splitCycleNames() { juce::StringArray a { "At note" }; for (auto& d : kPeriods) a.add (d.name); return a; }

const juce::StringArray kModSources { "Off", "Filter Env", "Mod Env", "LFO 1", "LFO 2", "Velocity", "Key Track", "Mod Wheel", "Aftertouch", "Tilt X", "Tilt Y", "Wobble", "Random", "Pulse" };
const juce::StringArray kModDests { "Off", "Pitch", "Shape A", "Shape B", "Metal", "Sheen", "Cutoff", "Resonance", "Filter Morph", "Level", "Pan", "Split", "Pitch B", "Noise" };

std::vector<ParamInfo> build()
{
    std::vector<ParamInfo> v;
    // ---- macros
    v.push_back (f ("macro_viscosity", "Viscosity", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_droplets", "Droplets", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_chrome", "Chrome", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_glitch", "Glitch", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_pulse", "Pulse", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_space", "Space", 0, 1, 0.5f, "%", 0, "macro"));

    // ---- global
    v.push_back (f ("out_gain", "Output", -24, 12, 0, "dB", 0, "global"));
    v.push_back (c ("key", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0, "global"));
    v.push_back (c ("scale", "Scale", scaleNames(), 1, "global"));
    v.push_back (c ("chord", "Chord", chordNames(), 0, "global"));
    v.push_back (c ("voice_mode", "Voice Mode", { "Poly", "Mono", "Legato" }, 0, "global"));
    v.push_back (n ("bend_range", "Bend Range", 0, 24, 2, "st", "global"));
    v.push_back (f ("master_tune", "Tune", -100, 100, 0, "ct", 0, "global"));
    v.push_back (f ("vel_sens", "Velocity", 0, 1, 0.6f, "%", 0, "global"));

    // ---- oscillators
    v.push_back (f ("osca_shape", "A Shape", 0, 4, 2, "", 0, "osc"));
    v.push_back (n ("osca_octave", "A Octave", -2, 2, 0, "", "osc"));
    v.push_back (f ("osca_level", "A Level", 0, 1, 1, "%", 0, "osc"));
    v.push_back (f ("oscb_shape", "B Shape", 0, 4, 0, "", 0, "osc"));
    v.push_back (f ("oscb_semi", "B Pitch", -24, 36, 0, "st", 0, "osc"));
    v.push_back (f ("oscb_fine", "B Fine", -100, 100, 0, "ct", 0, "osc"));
    v.push_back (f ("oscb_level", "B Level", 0, 1, 0, "%", 0, "osc"));
    v.push_back (f ("sub_level", "Sub", 0, 1, 0, "%", 0, "osc"));
    v.push_back (c ("sub_octave", "Sub Octave", { "-1", "-2" }, 0, "osc"));
    v.push_back (f ("noise_level", "Noise", 0, 1, 0, "%", 0, "osc"));
    v.push_back (f ("metal", "Metal", 0, 1, 0, "%", 0, "osc"));
    v.push_back (f ("sheen", "Sheen", 0, 1, 0, "%", 0, "osc"));

    // ---- filter
    v.push_back (f ("flt_cutoff", "Cutoff", 20, 20000, 2000, "Hz", 1000, "filter"));
    v.push_back (f ("flt_reso", "Resonance", 0, 1, 0.2f, "%", 0, "filter"));
    v.push_back (f ("flt_morph", "Morph", 0, 1, 0, "%", 0, "filter"));
    v.push_back (f ("flt_env", "Env Amount", -1, 1, 0.4f, "", 0, "filter"));
    v.push_back (f ("flt_key", "Key Track", 0, 1, 0.5f, "%", 0, "filter"));
    v.push_back (f ("flt_tube", "Tube", 0, 1, 0, "%", 0, "filter"));

    // ---- envelopes
    const char* envNames[3] = { "Amp", "Filter", "Mod" };
    const float envDef[3][4] = { { 0.005f, 0.3f, 0.7f, 0.3f }, { 0.005f, 0.25f, 0.2f, 0.3f }, { 0.005f, 0.5f, 0.0f, 0.5f } };
    for (int e = 0; e < 3; ++e)
    {
        const juce::String id = "env" + juce::String (e + 1) + "_", N = juce::String (envNames[e]) + " ";
        v.push_back (f (id + "a", N + "Attack", 0.001f, 8, envDef[e][0], "s", 0.2f, "env"));
        v.push_back (f (id + "d", N + "Decay", 0.005f, 10, envDef[e][1], "s", 0.5f, "env"));
        v.push_back (f (id + "s", N + "Sustain", 0, 1, envDef[e][2], "%", 0, "env"));
        v.push_back (f (id + "r", N + "Release", 0.005f, 10, envDef[e][3], "s", 0.5f, "env"));
    }

    // ---- LFOs
    for (int l = 0; l < 2; ++l)
    {
        const juce::String id = "lfo" + juce::String (l + 1) + "_", N = "LFO " + juce::String (l + 1) + " ";
        v.push_back (f (id + "rate", N + "Rate", 0.02f, 30, l == 0 ? 5.0f : 0.5f, "Hz", 2, "lfo"));
        v.push_back (b (id + "sync", N + "Sync", false, "lfo"));
        v.push_back (c (id + "div", N + "Division", divisionNames(), 4, "lfo"));
        v.push_back (c (id + "shape", N + "Shape", { "Sine", "Triangle", "Saw", "Square", "Random" }, 0, "lfo"));
    }

    // ---- modulation matrix
    for (int m = 0; m < kModSlots; ++m)
    {
        const juce::String id = "mod" + juce::String (m + 1) + "_", N = "Mod " + juce::String (m + 1) + " ";
        v.push_back (c (id + "src", N + "Source", kModSources, 0, "mod"));
        v.push_back (c (id + "dst", N + "Target", kModDests, 0, "mod"));
        v.push_back (f (id + "amt", N + "Amount", -1, 1, 0, "", 0, "mod"));
    }

    // ---- liquid behaviours
    v.push_back (n ("droplets", "Droplets", 1, kMaxDroplets, 1, "", "split"));
    v.push_back (f ("detune", "Detune", 0, 100, 12, "ct", 0, "split"));
    v.push_back (f ("spread", "Spread", 0, 1, 0.6f, "%", 0, "split"));
    v.push_back (f ("split_amount", "Split Amount", 0, 1, 0, "%", 0, "split"));
    v.push_back (c ("split_cycle", "Split Cycle", splitCycleNames(), 0, "split"));
    v.push_back (f ("split_time", "Merge Time", 0.02f, 4, 0.4f, "s", 0.4f, "split"));
    v.push_back (f ("glide", "Roll Glide", 0, 2, 0, "s", 0.25f, "roll"));
    v.push_back (f ("glide_curve", "Roll Curve", -1, 1, 0.5f, "", 0, "roll"));
    v.push_back (b ("bounce_on", "Bounce", false, "bounce"));
    v.push_back (n ("bounce_count", "Bounce Count", 1, 16, 5, "", "bounce"));
    v.push_back (c ("bounce_div", "Bounce Length", divisionNames(), 4, "bounce"));
    v.push_back (f ("bounce_accel", "Bounce Accel", -1, 1, 0.6f, "", 0, "bounce"));
    v.push_back (f ("bounce_decay", "Bounce Decay", 0.2f, 1.0f, 0.75f, "", 0, "bounce"));
    v.push_back (f ("wob_pitch", "Wobble Pitch", 0, 2, 0, "st", 0, "wobble"));
    v.push_back (f ("wob_filter", "Wobble Filter", 0, 1, 0, "%", 0, "wobble"));
    v.push_back (f ("wob_amp", "Wobble Amp", 0, 1, 0, "%", 0, "wobble"));
    v.push_back (f ("wob_rate", "Wobble Rate", 1, 16, 6, "Hz", 0, "wobble"));
    v.push_back (f ("wob_damp", "Wobble Damping", 0, 1, 0.35f, "%", 0, "wobble"));
    v.push_back (f ("tilt_x", "Tilt X", -1, 1, 0, "", 0, "tilt"));
    v.push_back (f ("tilt_y", "Tilt Y", -1, 1, 0, "", 0, "tilt"));
    v.push_back (f ("tilt_inertia", "Tilt Inertia", 0, 1, 0.5f, "%", 0, "tilt"));
    v.push_back (f ("tilt_slosh", "Tilt Slosh", 0, 1, 0.5f, "%", 0, "tilt"));
    v.push_back (f ("drift_rate", "Drift Rate", 0.02f, 4, 0.2f, "Hz", 0.3f, "tilt"));
    v.push_back (f ("drift_depth", "Drift Depth", 0, 1, 0, "%", 0, "tilt"));
    v.push_back (f ("tilt_shape", "Tilt X > Shape", -1, 1, 0.3f, "", 0, "tilt"));
    v.push_back (f ("tilt_cutoff", "Tilt Y > Cutoff", -1, 1, 0.5f, "", 0, "tilt"));
    v.push_back (f ("tilt_sheen", "Tilt Y > Sheen", -1, 1, 0.2f, "", 0, "tilt"));
    v.push_back (f ("tilt_pan", "Tilt X > Pan", 0, 1, 0.3f, "%", 0, "tilt"));

    // ---- pattern player
    v.push_back (c ("pat_mode", "Pattern", { "Off", "Arp Up", "Arp Down", "Arp Up-Down", "Arp Random", "Chord", "Sequence" }, 0, "pattern"));
    v.push_back (c ("pat_div", "Pattern Rate", divisionNames(), 10, "pattern"));
    v.push_back (n ("pat_octaves", "Pattern Octaves", 1, 4, 1, "", "pattern"));
    v.push_back (n ("pat_length", "Pattern Length", 1, kSteps, kSteps, "", "pattern"));
    v.push_back (f ("pat_swing", "Pattern Swing", 0, 1, 0, "%", 0, "pattern"));
    v.push_back (f ("pat_gate", "Pattern Gate", 0.05f, 1, 0.6f, "%", 0, "pattern"));
    v.push_back (f ("pat_prob", "Pattern Chance", 0, 1, 1, "%", 0, "pattern"));
    for (int s = 0; s < kSteps; ++s)
    {
        const juce::String id = "step" + juce::String (s + 1) + "_", N = "Step " + juce::String (s + 1) + " ";
        v.push_back (c (id + "type", N + "Type", { "Rest", "Note", "Accent", "Tie" }, s % 4 == 0 ? 2 : 1, "steps"));
        v.push_back (n (id + "pitch", N + "Pitch", -12, 12, 0, "", "steps"));
    }

    // ---- glitch lane
    v.push_back (b ("glitch_on", "Glitch On", false, "glitch"));
    v.push_back (c ("glitch_div", "Glitch Rate", divisionNames(), 10, "glitch"));
    v.push_back (f ("glitch_prob", "Glitch Chance", 0, 1, 0.6f, "%", 0, "glitch"));
    v.push_back (f ("glitch_mix", "Glitch Mix", 0, 1, 1, "%", 0, "glitch"));
    static constexpr int glitchDefault[kSteps] = { 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 6, 0, 0, 3, 4 };
    for (int s = 0; s < kSteps; ++s)
        v.push_back (c ("glitch" + juce::String (s + 1) + "_type", "Glitch " + juce::String (s + 1),
                        { "Off", "Repeat 1/8", "Repeat 1/16", "Repeat 1/32", "Reverse", "Tape Drop", "Gate" }, glitchDefault[s], "glitchsteps"));

    // ---- effects
    v.push_back (f ("drive", "Drive", 0, 1, 0, "%", 0, "fx"));
    v.push_back (b ("cho_on", "Chorus On", false, "chorus"));
    v.push_back (f ("cho_mix", "Chorus Mix", 0, 1, 0.4f, "%", 0, "chorus"));
    v.push_back (f ("cho_rate", "Chorus Rate", 0.05f, 5, 0.4f, "Hz", 0.6f, "chorus"));
    v.push_back (f ("cho_depth", "Chorus Depth", 0, 1, 0.4f, "%", 0, "chorus"));
    v.push_back (b ("dly_on", "Delay On", false, "delay"));
    v.push_back (f ("dly_mix", "Delay Mix", 0, 1, 0.25f, "%", 0, "delay"));
    v.push_back (c ("dly_time", "Delay Time", divisionNames(), 6, "delay"));
    v.push_back (f ("dly_feedback", "Delay Feedback", 0, 0.93f, 0.4f, "%", 0, "delay"));
    v.push_back (f ("dly_tone", "Delay Tone", 0, 1, 0.6f, "%", 0, "delay"));
    v.push_back (f ("dly_width", "Delay Ping-Pong", 0, 1, 1, "%", 0, "delay"));
    v.push_back (b ("rev_on", "Reverb On", false, "reverb"));
    v.push_back (c ("rev_mode", "Reverb Mode", { "Plate", "Space" }, 0, "reverb"));
    v.push_back (f ("rev_mix", "Reverb Mix", 0, 1, 0.25f, "%", 0, "reverb"));
    v.push_back (f ("rev_decay", "Reverb Decay", 0.2f, 20, 2, "s", 2.5f, "reverb"));
    v.push_back (f ("rev_size", "Reverb Size", 0, 1, 0.5f, "%", 0, "reverb"));
    v.push_back (f ("rev_bright", "Reverb Brightness", 0, 1, 0.7f, "%", 0, "reverb"));
    v.push_back (f ("rev_shimmer", "Reverb Shimmer", 0, 1, 0, "%", 0, "reverb"));
    v.push_back (b ("pulse_on", "Pulse On", false, "pulse"));
    v.push_back (f ("pulse_depth", "Pulse Depth", 0, 1, 0.5f, "%", 0, "pulse"));
    v.push_back (c ("pulse_rate", "Pulse Rate", divisionNames(), 4, "pulse"));
    v.push_back (f ("pulse_shape", "Pulse Shape", 0, 1, 0.5f, "%", 0, "pulse"));
    v.push_back (f ("pulse_filter", "Pulse > Filter", -1, 1, 0, "", 0, "pulse"));
    v.push_back (f ("eq_tilt", "Tilt EQ", -1, 1, 0, "", 0, "output"));
    v.push_back (f ("width", "Stereo Width", 0, 2, 1, "x", 0, "output"));
    v.push_back (b ("lim_on", "Limiter On", true, "output"));
    return v;
}

juce::NormalisableRange<float> rangeFor (const ParamInfo& p)
{
    juce::NormalisableRange<float> r (p.min, p.max);
    if (p.mid != 0.0f && p.mid > p.min && p.mid < p.max)
        r.setSkewForCentre (p.mid);
    return r;
}

juce::String formatValue (const ParamInfo& p, float v)
{
    if (p.unit == "%") return juce::String (juce::roundToInt (v * 100.0f)) + " %";
    if (p.unit == "s") return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s";
    if (p.unit == "Hz") return v >= 1000.0f ? juce::String (v * 0.001f, 2) + " kHz" : juce::String (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " Hz";
    if (p.unit == "dB") return juce::String (v, 1) + " dB";
    if (p.unit == "st") return (v > 0 ? "+" : "") + juce::String (v, 2) + " st";
    if (p.unit == "ct") return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " ct";
    if (p.unit == "x") return juce::String (v, 2) + "x";
    return juce::String (v, 2);
}
} // namespace

const std::vector<ParamInfo>& allParams()
{
    static const std::vector<ParamInfo> params = build();
    return params;
}

const ParamInfo* findParam (const juce::String& id)
{
    for (auto& p : allParams())
        if (p.id == id) return &p;
    return nullptr;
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

//==============================================================================
ParamReader::ParamReader (juce::AudioProcessorValueTreeState& s)
{
    auto g = [&s] (const juce::String& id)
    {
        auto* p = s.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };
    viscosity = g ("macro_viscosity"); dropletsMacro = g ("macro_droplets"); chrome = g ("macro_chrome");
    glitchMacro = g ("macro_glitch"); pulseMacro = g ("macro_pulse"); space = g ("macro_space");
    outGain = g ("out_gain"); key = g ("key"); scale = g ("scale"); chord = g ("chord"); voiceMode = g ("voice_mode");
    bendRange = g ("bend_range"); masterTune = g ("master_tune"); velSens = g ("vel_sens");
    shapeA = g ("osca_shape"); octaveA = g ("osca_octave"); levelA = g ("osca_level");
    shapeB = g ("oscb_shape"); semiB = g ("oscb_semi"); fineB = g ("oscb_fine"); levelB = g ("oscb_level");
    levelSub = g ("sub_level"); subOctave = g ("sub_octave"); levelNoise = g ("noise_level"); metal = g ("metal"); sheen = g ("sheen");
    cutoff = g ("flt_cutoff"); reso = g ("flt_reso"); morph = g ("flt_morph"); envAmount = g ("flt_env"); keyTrack = g ("flt_key"); tube = g ("flt_tube");
    for (int e = 0; e < 3; ++e)
    {
        const juce::String id = "env" + juce::String (e + 1) + "_";
        envA[e] = g (id + "a"); envD[e] = g (id + "d"); envS[e] = g (id + "s"); envR[e] = g (id + "r");
    }
    for (int l = 0; l < 2; ++l)
    {
        const juce::String id = "lfo" + juce::String (l + 1) + "_";
        lfoRate[l] = g (id + "rate"); lfoSync[l] = g (id + "sync"); lfoDiv[l] = g (id + "div"); lfoShape[l] = g (id + "shape");
    }
    for (int m = 0; m < kModSlots; ++m)
    {
        const juce::String id = "mod" + juce::String (m + 1) + "_";
        modSrc[m] = g (id + "src"); modDst[m] = g (id + "dst"); modAmt[m] = g (id + "amt");
    }
    droplets = g ("droplets"); detune = g ("detune"); spread = g ("spread"); splitAmount = g ("split_amount");
    splitCycle = g ("split_cycle"); splitTime = g ("split_time"); glide = g ("glide"); glideCurve = g ("glide_curve");
    bounceOn = g ("bounce_on"); bounceCount = g ("bounce_count"); bounceDiv = g ("bounce_div"); bounceAccel = g ("bounce_accel"); bounceDecay = g ("bounce_decay");
    wobPitch = g ("wob_pitch"); wobFilter = g ("wob_filter"); wobAmp = g ("wob_amp"); wobRate = g ("wob_rate"); wobDamp = g ("wob_damp");
    tiltX = g ("tilt_x"); tiltY = g ("tilt_y"); tiltInertia = g ("tilt_inertia"); tiltSlosh = g ("tilt_slosh");
    driftRate = g ("drift_rate"); driftDepth = g ("drift_depth");
    tiltShape = g ("tilt_shape"); tiltCutoff = g ("tilt_cutoff"); tiltSheen = g ("tilt_sheen"); tiltPan = g ("tilt_pan");
    patMode = g ("pat_mode"); patDiv = g ("pat_div"); patOctaves = g ("pat_octaves"); patLength = g ("pat_length");
    patSwing = g ("pat_swing"); patGate = g ("pat_gate"); patProb = g ("pat_prob");
    for (int i = 0; i < kSteps; ++i)
    {
        stepType[i] = g ("step" + juce::String (i + 1) + "_type");
        stepPitch[i] = g ("step" + juce::String (i + 1) + "_pitch");
        glitchType[i] = g ("glitch" + juce::String (i + 1) + "_type");
    }
    glitchOn = g ("glitch_on"); glitchDiv = g ("glitch_div"); glitchProb = g ("glitch_prob"); glitchMix = g ("glitch_mix");
    drive = g ("drive");
    choOn = g ("cho_on"); choMix = g ("cho_mix"); choRate = g ("cho_rate"); choDepth = g ("cho_depth");
    dlyOn = g ("dly_on"); dlyMix = g ("dly_mix"); dlyTime = g ("dly_time"); dlyFeedback = g ("dly_feedback"); dlyTone = g ("dly_tone"); dlyWidth = g ("dly_width");
    revOn = g ("rev_on"); revMode = g ("rev_mode"); revMix = g ("rev_mix"); revDecay = g ("rev_decay"); revSize = g ("rev_size"); revBright = g ("rev_bright"); revShimmer = g ("rev_shimmer");
    pulseOn = g ("pulse_on"); pulseDepth = g ("pulse_depth"); pulseRate = g ("pulse_rate"); pulseShape = g ("pulse_shape"); pulseFilter = g ("pulse_filter");
    eqTilt = g ("eq_tilt"); width = g ("width"); limOn = g ("lim_on");
}

void ParamReader::read (AmParams& e) const noexcept
{
    auto v = [] (const std::atomic<float>* p) { return p->load (std::memory_order_relaxed); };
    auto on = [] (const std::atomic<float>* p) { return p->load (std::memory_order_relaxed) > 0.5f; };
    auto idx = [] (const std::atomic<float>* p) { return (int) std::lround (p->load (std::memory_order_relaxed)); };

    // Macros are bipolar around their centre: -0.5 .. +0.5
    const float V = v (viscosity) - 0.5f, D = v (dropletsMacro) - 0.5f, C = v (chrome) - 0.5f;
    const float G = v (glitchMacro) - 0.5f, P = v (pulseMacro) - 0.5f, S = v (space) - 0.5f;
    const float Vp = std::max (0.0f, V), Dp = std::max (0.0f, D), Cp = std::max (0.0f, C);
    const float Gp = std::max (0.0f, G), Pp = std::max (0.0f, P), Sp = std::max (0.0f, S);
    auto amount = [] (float m) { return 1.0f + 2.0f * m; };   // 0 at minimum, 1 at centre, 2 at maximum

    e.outGain = dbToGain (v (outGain));
    e.key = idx (key); e.scale = idx (scale); e.chord = idx (chord);
    e.voiceMode = idx (voiceMode);
    e.bendRange = v (bendRange); e.masterTune = v (masterTune); e.velSens = v (velSens);

    e.shapeA = v (shapeA); e.octaveA = idx (octaveA); e.levelA = v (levelA);
    e.shapeB = v (shapeB); e.semiB = v (semiB); e.fineB = v (fineB); e.levelB = v (levelB);
    e.levelSub = v (levelSub); e.subOctave = idx (subOctave) + 1; e.levelNoise = v (levelNoise);
    e.metal = clampv (v (metal) + Cp * 0.5f, 0.0f, 1.0f);
    e.sheen = clampv (v (sheen) + C * 0.7f, 0.0f, 1.0f);

    e.cutoff = clampv (v (cutoff) * std::exp2 (C * 2.5f - V * 1.0f), 20.0f, 20000.0f);
    e.reso = v (reso); e.morph = v (morph); e.envAmount = v (envAmount); e.keyTrack = v (keyTrack);
    e.tube = v (tube);

    EnvParams* envs[3] = { &e.env1, &e.env2, &e.env3 };
    for (int i = 0; i < 3; ++i)
    {
        envs[i]->a = v (envA[i]); envs[i]->d = v (envD[i]); envs[i]->s = v (envS[i]); envs[i]->r = v (envR[i]);
    }
    e.env1.a = clampv (e.env1.a * std::exp2 (V * 5.0f) + Vp * 0.04f, 0.001f, 10.0f);
    e.env1.r = clampv (e.env1.r * std::exp2 (V * 2.5f), 0.005f, 12.0f);
    e.env2.a = clampv (e.env2.a * std::exp2 (V * 4.0f), 0.001f, 10.0f);
    e.env2.d = clampv (e.env2.d * std::exp2 (V * 1.5f), 0.005f, 12.0f);

    for (int i = 0; i < 2; ++i)
    {
        e.lfo[i].rate = v (lfoRate[i]); e.lfo[i].sync = on (lfoSync[i]); e.lfo[i].division = idx (lfoDiv[i]); e.lfo[i].shape = idx (lfoShape[i]);
    }
    for (int i = 0; i < kModSlots; ++i)
    {
        e.mod[i].src = idx (modSrc[i]); e.mod[i].dst = idx (modDst[i]); e.mod[i].amount = v (modAmt[i]);
    }

    e.droplets = clampv (idx (droplets) + (int) std::lround (D * 6.0f), 1, kMaxDroplets);
    e.detune = clampv (v (detune) * (D < 0.0f ? amount (D) : 1.0f) + Dp * 24.0f, 0.0f, 100.0f);
    e.spread = clampv (v (spread) + Dp * 0.6f, 0.0f, 1.0f);
    e.splitAmount = clampv (v (splitAmount) * (D < 0.0f ? amount (D) : 1.0f) + Dp * 1.2f, 0.0f, 1.0f);
    e.splitCycle = idx (splitCycle);
    e.splitTime = clampv (v (splitTime) * std::exp2 (V * 2.0f), 0.02f, 8.0f);
    e.glide = clampv (v (glide) * std::exp2 (V * 3.0f) + Vp * 0.2f, 0.0f, 4.0f);
    e.glideCurve = v (glideCurve);
    e.bounceOn = on (bounceOn) || D > 0.3f;
    e.bounceCount = idx (bounceCount); e.bounceDivision = idx (bounceDiv);
    e.bounceAccel = v (bounceAccel); e.bounceDecay = v (bounceDecay);
    e.wobPitch = v (wobPitch); e.wobFilter = v (wobFilter); e.wobAmp = v (wobAmp);
    e.wobRate = clampv (v (wobRate) * std::exp2 (-V * 1.5f), 0.5f, 20.0f);
    e.wobDamp = clampv (v (wobDamp) - V * 0.3f, 0.0f, 1.0f);
    e.tiltX = v (tiltX); e.tiltY = v (tiltY);
    e.tiltInertia = clampv (v (tiltInertia) + V * 0.5f, 0.0f, 1.0f);
    e.tiltSlosh = v (tiltSlosh); e.driftRate = v (driftRate); e.driftDepth = v (driftDepth);
    e.tiltToShape = v (tiltShape); e.tiltToCutoff = v (tiltCutoff); e.tiltToSheen = v (tiltSheen); e.tiltToPan = v (tiltPan);

    e.patMode = idx (patMode); e.patDivision = idx (patDiv); e.patOctaves = idx (patOctaves); e.patLength = idx (patLength);
    e.patSwing = v (patSwing); e.patGate = v (patGate); e.patProb = v (patProb);
    for (int i = 0; i < kSteps; ++i)
    {
        e.stepType[i] = idx (stepType[i]); e.stepPitch[i] = idx (stepPitch[i]); e.glitchType[i] = idx (glitchType[i]);
    }

    // Glitch macro: below centre thins the lane out, above centre forces more steps to fire
    // (and switches the lane on by itself).
    const float gBase = on (glitchOn) ? v (glitchProb) : 0.0f;
    e.glitchProb = clampv (G < 0.0f ? gBase * amount (G) : gBase + (1.0f - gBase) * 2.0f * Gp, 0.0f, 1.0f);
    e.glitchOn = e.glitchProb > 0.001f;
    e.glitchDivision = idx (glitchDiv); e.glitchMix = v (glitchMix);

    e.drive = v (drive);
    e.choOn = on (choOn); e.choMix = v (choMix); e.choRate = v (choRate); e.choDepth = v (choDepth);

    const float dlyBase = on (dlyOn) ? v (dlyMix) : 0.0f;
    e.dlyMix = clampv (dlyBase * (S < 0.0f ? amount (S) : 1.0f) + Sp * 0.35f, 0.0f, 1.0f);
    e.dlyOn = e.dlyMix > 0.0005f;
    e.dlyDivision = idx (dlyTime);
    e.dlyFeedback = clampv (v (dlyFeedback) + S * 0.2f, 0.0f, 0.93f);
    e.dlyTone = clampv (v (dlyTone) + C * 0.3f, 0.0f, 1.0f);
    e.dlyWidth = v (dlyWidth);

    const float revBase = on (revOn) ? v (revMix) : 0.0f;
    e.revMix = clampv (revBase * (S < 0.0f ? amount (S) : 1.0f) + Sp * 0.7f, 0.0f, 1.0f);
    e.revOn = e.revMix > 0.0005f;
    e.revMode = idx (revMode);
    e.revDecay = clampv (v (revDecay) * std::exp2 (S * 2.0f), 0.1f, 30.0f);
    e.revSize = clampv (v (revSize) + S * 0.4f, 0.0f, 1.0f);
    e.revBright = clampv (v (revBright) + C * 0.3f, 0.0f, 1.0f);
    e.revShimmer = v (revShimmer);

    const float pulseBase = on (pulseOn) ? v (pulseDepth) : 0.0f;
    e.pulseDepth = clampv (pulseBase * (P < 0.0f ? amount (P) : 1.0f) + Pp * 1.6f, 0.0f, 1.0f);
    e.pulseOn = e.pulseDepth > 0.0005f;
    e.pulseDivision = idx (pulseRate); e.pulseShape = v (pulseShape);
    e.pulseFilter = v (pulseFilter) * (e.pulseOn ? e.pulseDepth : 0.0f);

    e.eqTilt = clampv (v (eqTilt) + C * 0.5f, -1.0f, 1.0f);
    e.width = v (width);
    e.limOn = on (limOn);
}

} // namespace am
