#include "Params.h"
#include "dsp/Clock.h"
#include "dsp/Scale.h"

namespace sp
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

std::vector<ParamInfo> build()
{
    std::vector<ParamInfo> v;
    // ---- macros
    v.push_back (f ("macro_age", "Age", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_wobble", "Wobble", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_heads", "Heads", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_splice", "Splice", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_pulse", "Pulse", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_space", "Space", 0, 1, 0.5f, "%", 0, "macro"));

    // ---- global
    v.push_back (f ("out_gain", "Output", -24, 12, 0, "dB", 0, "output"));
    v.push_back (c ("key", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0, "play"));
    v.push_back (c ("scale", "Scale", scaleNames(), 1, "play"));
    v.push_back (c ("voice_mode", "Voices", { "Poly", "Mono (varispeed)" }, 0, "play"));
    v.push_back (f ("bend_range", "Bend Range", 0, 24, 2, "st", 0, "play"));
    v.push_back (f ("master_tune", "Tune", -100, 100, 0, "ct", 0, "play"));
    v.push_back (f ("vel_sens", "Velocity", 0, 1, 0.6f, "%", 0, "play"));
    v.push_back (f ("glide", "Varispeed Glide", 0, 2, 0.08f, "s", 0.25f, "play"));

    // ---- signal (what is printed to the tape)
    v.push_back (f ("osca_shape", "Osc A Shape", 0, 4, 1, "", 0, "signal"));
    v.push_back (n ("osca_octave", "Osc A Octave", -2, 2, 0, "", "signal"));
    v.push_back (f ("oscb_shape", "Osc B Shape", 0, 4, 0, "", 0, "signal"));
    v.push_back (f ("oscb_semi", "Osc B Pitch", -24, 36, 12, "st", 0, "signal"));
    v.push_back (f ("oscb_fine", "Osc B Fine", -100, 100, 0, "ct", 0, "signal"));
    v.push_back (f ("oscb_level", "Osc B Level", 0, 1, 0, "%", 0, "signal"));
    v.push_back (f ("sub_level", "Sub", 0, 1, 0, "%", 0, "signal"));
    v.push_back (f ("noise_level", "Noise", 0, 1, 0, "%", 0, "signal"));
    v.push_back (f ("metal", "Metal", 0, 1, 0, "%", 0, "signal"));
    v.push_back (f ("flt_cutoff", "Cutoff", 20, 20000, 3000, "Hz", 1000, "signal"));
    v.push_back (f ("flt_reso", "Resonance", 0, 1, 0.1f, "%", 0, "signal"));
    v.push_back (f ("flt_env", "Filter Env", -1, 1, 0.3f, "", 0, "signal"));
    v.push_back (f ("flt_key", "Key Track", 0, 1, 0.5f, "%", 0, "signal"));
    v.push_back (f ("print_a", "Print Attack", 0.001f, 2, 0.005f, "s", 0.1f, "signal"));
    v.push_back (f ("print_d", "Print Decay", 0.005f, 4, 0.4f, "s", 0.4f, "signal"));
    v.push_back (f ("print_s", "Print Sustain", 0, 1, 0.6f, "%", 0, "signal"));
    v.push_back (f ("flt_a", "Filter Attack", 0.001f, 2, 0.005f, "s", 0.1f, "signal"));
    v.push_back (f ("flt_d", "Filter Decay", 0.005f, 4, 0.3f, "s", 0.4f, "signal"));
    v.push_back (f ("flt_s", "Filter Sustain", 0, 1, 0.2f, "%", 0, "signal"));

    // ---- tape
    v.push_back (b ("loop_sync", "Loop Sync", true, "tape"));
    v.push_back (c ("loop_div", "Loop Length", divisionNames(), 4, "tape"));
    v.push_back (f ("loop_ms", "Loop Time", 30, 2000, 500, "ms", 300, "tape"));
    v.push_back (f ("rec_level", "Record Level", 0, 1, 0.3f, "%", 0, "tape"));
    v.push_back (f ("tape_tone", "Head Tone", 500, 20000, 9000, "Hz", 4000, "tape"));
    v.push_back (f ("wear", "Wear", 0, 1, 0.2f, "%", 0, "tape"));
    v.push_back (f ("fade", "Fade", 0, 1, 0.1f, "%", 0, "tape"));
    v.push_back (f ("dropouts", "Dropouts", 0, 1, 0, "%", 0, "tape"));
    v.push_back (f ("hiss", "Hiss", 0, 1, 0, "%", 0, "tape"));
    v.push_back (f ("wow", "Wow", 0, 1, 0.2f, "%", 0, "transport"));
    v.push_back (f ("wow_rate", "Wow Rate", 0.1f, 4, 0.7f, "Hz", 1, "transport"));
    v.push_back (f ("flutter", "Flutter", 0, 1, 0.1f, "%", 0, "transport"));
    v.push_back (f ("drift", "Drift Apart", 0, 1, 0.6f, "%", 0, "transport"));
    v.push_back (f ("attack", "Attack", 0.001f, 4, 0.003f, "s", 0.2f, "voice"));
    v.push_back (f ("release", "Release", 0.005f, 10, 0.4f, "s", 1, "voice"));

    // ---- heads
    v.push_back (n ("heads", "Heads", 1, kMaxHeads, 1, "", "heads"));
    v.push_back (f ("head_offset", "Head Spacing", 0, 0.5f, 0.25f, "%", 0, "heads"));
    v.push_back (f ("head_detune", "Head Detune", 0, 30, 4, "ct", 0, "heads"));
    v.push_back (f ("split_amount", "Split", 0, 1, 0, "%", 0, "heads"));
    v.push_back (f ("split_time", "Split Time", 0.02f, 8, 1, "s", 1, "heads"));
    v.push_back (f ("spread", "Spread", 0, 1, 0.6f, "%", 0, "heads"));

    // ---- liquid
    v.push_back (f ("wob_pitch", "Wobble Pitch", 0, 2, 0, "st", 0, "wobble"));
    v.push_back (f ("wob_rate", "Wobble Rate", 1, 16, 6, "Hz", 0, "wobble"));
    v.push_back (f ("wob_damp", "Wobble Damping", 0, 1, 0.35f, "%", 0, "wobble"));
    v.push_back (f ("tilt_x", "Tilt X", -1, 1, 0, "", 0, "tilt"));
    v.push_back (f ("tilt_y", "Tilt Y", -1, 1, 0, "", 0, "tilt"));
    v.push_back (f ("tilt_inertia", "Tilt Inertia", 0, 1, 0.5f, "%", 0, "tilt"));
    v.push_back (f ("tilt_slosh", "Tilt Slosh", 0, 1, 0.5f, "%", 0, "tilt"));
    v.push_back (f ("drift_rate", "Tilt Drift Rate", 0.02f, 4, 0.2f, "Hz", 0.4f, "tilt"));
    v.push_back (f ("drift_depth", "Tilt Drift", 0, 1, 0, "%", 0, "tilt"));
    v.push_back (f ("tilt_pan", "Tilt > Pan", 0, 1, 0.3f, "", 0, "tilt"));
    v.push_back (f ("tilt_tone", "Tilt > Tone", -1, 1, 0.5f, "", 0, "tilt"));
    v.push_back (f ("tilt_speed", "Tilt > Speed", -12, 12, 0, "st", 0, "tilt"));
    v.push_back (f ("lfo_rate", "LFO Rate", 0.02f, 30, 0.5f, "Hz", 2, "lfo"));
    v.push_back (b ("lfo_sync", "LFO Sync", false, "lfo"));
    v.push_back (c ("lfo_div", "LFO Division", divisionNames(), 4, "lfo"));
    v.push_back (c ("lfo_shape", "LFO Shape", { "Sine", "Triangle", "Saw", "Square", "Random" }, 0, "lfo"));
    v.push_back (f ("lfo_cutoff", "LFO > Cutoff", -1, 1, 0, "", 0, "lfo"));
    v.push_back (f ("lfo_speed", "LFO > Speed", -2, 2, 0, "st", 0, "lfo"));
    v.push_back (f ("lfo_level", "LFO > Level", -1, 1, 0, "", 0, "lfo"));

    // ---- splice lane
    v.push_back (b ("splice_on", "Splice On", false, "splice"));
    v.push_back (c ("splice_div", "Splice Rate", divisionNames(), 10, "splice"));
    v.push_back (f ("splice_prob", "Splice Chance", 0, 1, 0.6f, "%", 0, "splice"));
    v.push_back (f ("splice_mix", "Splice Mix", 0, 1, 1, "%", 0, "splice"));
    static constexpr int spliceDefault[kSteps] = { 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 5, 0, 0, 4 };
    for (int s = 0; s < kSteps; ++s)
        v.push_back (c ("splice" + juce::String (s + 1) + "_type", "Splice " + juce::String (s + 1),
                        { "Off", "Repeat 1/8", "Repeat 1/16", "Repeat 1/32", "Reverse", "Tape Stop", "Gate" }, spliceDefault[s], "splicesteps"));

    // ---- echo, reverb, pulse, output
    v.push_back (b ("echo_on", "Echo On", false, "echo"));
    v.push_back (f ("echo_mix", "Echo Mix", 0, 1, 0.3f, "%", 0, "echo"));
    v.push_back (c ("echo_time", "Echo Time", divisionNames(), 3, "echo"));
    v.push_back (f ("echo_feedback", "Echo Overdub", 0, 0.93f, 0.5f, "%", 0, "echo"));
    v.push_back (f ("echo_tone", "Echo Tone", 0, 1, 0.5f, "%", 0, "echo"));
    v.push_back (f ("echo_width", "Echo Ping-Pong", 0, 1, 1, "%", 0, "echo"));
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

ParamReader::ParamReader (juce::AudioProcessorValueTreeState& s)
{
    auto g = [&s] (const juce::String& id)
    {
        auto* p = s.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };
    p_macro_age = g ("macro_age");
    p_macro_wobble = g ("macro_wobble");
    p_macro_heads = g ("macro_heads");
    p_macro_splice = g ("macro_splice");
    p_macro_pulse = g ("macro_pulse");
    p_macro_space = g ("macro_space");
    p_out_gain = g ("out_gain");
    p_key = g ("key");
    p_scale = g ("scale");
    p_voice_mode = g ("voice_mode");
    p_bend_range = g ("bend_range");
    p_master_tune = g ("master_tune");
    p_vel_sens = g ("vel_sens");
    p_glide = g ("glide");
    p_osca_shape = g ("osca_shape");
    p_osca_octave = g ("osca_octave");
    p_oscb_shape = g ("oscb_shape");
    p_oscb_semi = g ("oscb_semi");
    p_oscb_fine = g ("oscb_fine");
    p_oscb_level = g ("oscb_level");
    p_sub_level = g ("sub_level");
    p_noise_level = g ("noise_level");
    p_metal = g ("metal");
    p_flt_cutoff = g ("flt_cutoff");
    p_flt_reso = g ("flt_reso");
    p_flt_env = g ("flt_env");
    p_flt_key = g ("flt_key");
    p_print_a = g ("print_a");
    p_print_d = g ("print_d");
    p_print_s = g ("print_s");
    p_flt_a = g ("flt_a");
    p_flt_d = g ("flt_d");
    p_flt_s = g ("flt_s");
    p_loop_sync = g ("loop_sync");
    p_loop_div = g ("loop_div");
    p_loop_ms = g ("loop_ms");
    p_rec_level = g ("rec_level");
    p_tape_tone = g ("tape_tone");
    p_wear = g ("wear");
    p_fade = g ("fade");
    p_dropouts = g ("dropouts");
    p_hiss = g ("hiss");
    p_wow = g ("wow");
    p_wow_rate = g ("wow_rate");
    p_flutter = g ("flutter");
    p_drift = g ("drift");
    p_attack = g ("attack");
    p_release = g ("release");
    p_heads = g ("heads");
    p_head_offset = g ("head_offset");
    p_head_detune = g ("head_detune");
    p_split_amount = g ("split_amount");
    p_split_time = g ("split_time");
    p_spread = g ("spread");
    p_wob_pitch = g ("wob_pitch");
    p_wob_rate = g ("wob_rate");
    p_wob_damp = g ("wob_damp");
    p_tilt_x = g ("tilt_x");
    p_tilt_y = g ("tilt_y");
    p_tilt_inertia = g ("tilt_inertia");
    p_tilt_slosh = g ("tilt_slosh");
    p_drift_rate = g ("drift_rate");
    p_drift_depth = g ("drift_depth");
    p_tilt_pan = g ("tilt_pan");
    p_tilt_tone = g ("tilt_tone");
    p_tilt_speed = g ("tilt_speed");
    p_lfo_rate = g ("lfo_rate");
    p_lfo_sync = g ("lfo_sync");
    p_lfo_div = g ("lfo_div");
    p_lfo_shape = g ("lfo_shape");
    p_lfo_cutoff = g ("lfo_cutoff");
    p_lfo_speed = g ("lfo_speed");
    p_lfo_level = g ("lfo_level");
    p_splice_on = g ("splice_on");
    p_splice_div = g ("splice_div");
    p_splice_prob = g ("splice_prob");
    p_splice_mix = g ("splice_mix");
    p_echo_on = g ("echo_on");
    p_echo_mix = g ("echo_mix");
    p_echo_time = g ("echo_time");
    p_echo_feedback = g ("echo_feedback");
    p_echo_tone = g ("echo_tone");
    p_echo_width = g ("echo_width");
    p_rev_on = g ("rev_on");
    p_rev_mode = g ("rev_mode");
    p_rev_mix = g ("rev_mix");
    p_rev_decay = g ("rev_decay");
    p_rev_size = g ("rev_size");
    p_rev_bright = g ("rev_bright");
    p_rev_shimmer = g ("rev_shimmer");
    p_pulse_on = g ("pulse_on");
    p_pulse_depth = g ("pulse_depth");
    p_pulse_rate = g ("pulse_rate");
    p_pulse_shape = g ("pulse_shape");
    p_eq_tilt = g ("eq_tilt");
    p_width = g ("width");
    p_lim_on = g ("lim_on");
    for (int i = 0; i < kSteps; ++i) spliceType[i] = g ("splice" + juce::String (i + 1) + "_type");
}

void ParamReader::read (SpParams& e) const noexcept
{
    auto v = [] (const std::atomic<float>* p) { return p->load (std::memory_order_relaxed); };
    auto on = [] (const std::atomic<float>* p) { return p->load (std::memory_order_relaxed) > 0.5f; };
    auto idx = [] (const std::atomic<float>* p) { return (int) std::lround (p->load (std::memory_order_relaxed)); };

    // Macros are bipolar around their centre: -0.5 .. +0.5
    const float A = v (p_macro_age) - 0.5f, W = v (p_macro_wobble) - 0.5f, H = v (p_macro_heads) - 0.5f;
    const float G = v (p_macro_splice) - 0.5f, P = v (p_macro_pulse) - 0.5f, S = v (p_macro_space) - 0.5f;
    const float Ap = std::max (0.0f, A), Wp = std::max (0.0f, W), Hp = std::max (0.0f, H);
    const float Gp = std::max (0.0f, G), Pp = std::max (0.0f, P), Sp = std::max (0.0f, S);
    auto amount = [] (float m) { return 1.0f + 2.0f * m; };   // 0 at minimum, 1 at centre, 2 at maximum
    auto scaled = [&] (float base, float m, float add) { return clampv (base * (m < 0.0f ? amount (m) : 1.0f) + std::max (0.0f, m) * add, 0.0f, 1.0f); };

    e.outGain = dbToGain (v (p_out_gain));
    e.key = idx (p_key); e.scale = idx (p_scale); e.voiceMode = idx (p_voice_mode);
    e.bendRange = v (p_bend_range); e.masterTune = v (p_master_tune); e.velSens = v (p_vel_sens); e.glide = v (p_glide);

    e.shapeA = v (p_osca_shape); e.octaveA = idx (p_osca_octave);
    e.shapeB = v (p_oscb_shape); e.semiB = v (p_oscb_semi); e.fineB = v (p_oscb_fine); e.levelB = v (p_oscb_level);
    e.levelSub = v (p_sub_level); e.levelNoise = v (p_noise_level); e.metal = v (p_metal);
    e.cutoff = v (p_flt_cutoff); e.reso = v (p_flt_reso); e.envAmount = v (p_flt_env); e.keyTrack = v (p_flt_key);
    e.printA = v (p_print_a); e.printD = v (p_print_d); e.printS = v (p_print_s);
    e.fltA = v (p_flt_a); e.fltD = v (p_flt_d); e.fltS = v (p_flt_s);

    e.loopSync = on (p_loop_sync); e.loopDivision = idx (p_loop_div); e.loopMs = v (p_loop_ms);
    e.recLevel = clampv (v (p_rec_level) + Ap * 0.6f, 0.0f, 1.0f);
    e.tone = clampv (v (p_tape_tone) * std::exp2 (-A * 3.0f), 500.0f, 20000.0f);
    e.wear = scaled (v (p_wear), A, 1.2f);
    e.fade = v (p_fade);
    e.dropouts = scaled (v (p_dropouts), A, 1.0f);
    e.hiss = scaled (v (p_hiss), A, 0.9f);
    e.wow = scaled (v (p_wow), W, 1.4f);
    e.wowRate = v (p_wow_rate);
    e.flutter = scaled (v (p_flutter), W, 1.4f);
    e.drift = clampv (v (p_drift) + W * 0.4f, 0.0f, 1.0f);
    e.attack = v (p_attack); e.release = v (p_release);

    e.heads = clampv (idx (p_heads) + (int) std::lround (H * 6.0f), 1, kMaxHeads);
    e.headOffset = v (p_head_offset); e.headDetune = clampv (v (p_head_detune) + Hp * 16.0f, 0.0f, 40.0f);
    e.splitAmount = scaled (v (p_split_amount), H, 1.4f);
    e.splitTime = v (p_split_time);
    e.spread = clampv (v (p_spread) + Hp * 0.6f, 0.0f, 1.0f);

    e.wobPitch = clampv (v (p_wob_pitch) * (W < 0.0f ? amount (W) : 1.0f) + Wp * 0.8f, 0.0f, 2.0f);
    e.wobRate = v (p_wob_rate); e.wobDamp = v (p_wob_damp);
    e.tiltX = v (p_tilt_x); e.tiltY = v (p_tilt_y); e.tiltInertia = v (p_tilt_inertia); e.tiltSlosh = v (p_tilt_slosh);
    e.driftRate = v (p_drift_rate); e.driftDepth = v (p_drift_depth);
    e.tiltToPan = v (p_tilt_pan); e.tiltToTone = v (p_tilt_tone); e.tiltToSpeed = v (p_tilt_speed);
    e.lfoRate = v (p_lfo_rate); e.lfoSync = on (p_lfo_sync); e.lfoDivision = idx (p_lfo_div); e.lfoShape = idx (p_lfo_shape);
    e.lfoToCutoff = v (p_lfo_cutoff); e.lfoToSpeed = v (p_lfo_speed); e.lfoToLevel = v (p_lfo_level);

    // Splice macro: below centre thins the lane out, above centre forces more steps to fire
    // (and switches the lane on by itself).
    const float gBase = on (p_splice_on) ? v (p_splice_prob) : 0.0f;
    e.spliceProb = clampv (G < 0.0f ? gBase * amount (G) : gBase + (1.0f - gBase) * 2.0f * Gp, 0.0f, 1.0f);
    e.spliceOn = e.spliceProb > 0.001f;
    e.spliceDivision = idx (p_splice_div); e.spliceMix = v (p_splice_mix);
    for (int i = 0; i < kSteps; ++i) e.spliceType[i] = idx (spliceType[i]);

    const float echoBase = on (p_echo_on) ? v (p_echo_mix) : 0.0f;
    e.echoMix = clampv (echoBase * (S < 0.0f ? amount (S) : 1.0f) + Sp * 0.4f, 0.0f, 1.0f);
    e.echoOn = e.echoMix > 0.0005f;
    e.echoDivision = idx (p_echo_time);
    e.echoFeedback = clampv (v (p_echo_feedback) + S * 0.3f, 0.0f, 0.93f);
    e.echoTone = clampv (v (p_echo_tone) - A * 0.3f, 0.0f, 1.0f);
    e.echoWidth = v (p_echo_width);

    const float revBase = on (p_rev_on) ? v (p_rev_mix) : 0.0f;
    e.revMix = clampv (revBase * (S < 0.0f ? amount (S) : 1.0f) + Sp * 0.7f, 0.0f, 1.0f);
    e.revOn = e.revMix > 0.0005f;
    e.revMode = idx (p_rev_mode);
    e.revDecay = clampv (v (p_rev_decay) * std::exp2 (S * 2.0f), 0.1f, 30.0f);
    e.revSize = clampv (v (p_rev_size) + S * 0.4f, 0.0f, 1.0f);
    e.revBright = clampv (v (p_rev_bright) - A * 0.3f, 0.0f, 1.0f);
    e.revShimmer = v (p_rev_shimmer);

    const float pulseBase = on (p_pulse_on) ? v (p_pulse_depth) : 0.0f;
    e.pulseDepth = clampv (pulseBase * (P < 0.0f ? amount (P) : 1.0f) + Pp * 1.6f, 0.0f, 1.0f);
    e.pulseOn = e.pulseDepth > 0.0005f;
    e.pulseDivision = idx (p_pulse_rate); e.pulseShape = v (p_pulse_shape);

    e.eqTilt = v (p_eq_tilt);
    e.width = v (p_width);
    e.limOn = on (p_lim_on);
}

} // namespace sp
