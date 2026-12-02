#include "Params.h"
#include "dsp/Clock.h"
#include "dsp/Scale.h"

namespace qs
{
namespace
{
using T = ParamInfo::Type;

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
juce::StringArray periodNames()   { juce::StringArray a; for (auto& d : kPeriods) a.add (d.name); return a; }
juce::StringArray scaleNames()    { juce::StringArray a; for (auto& d : kScales) a.add (d.name); return a; }
juce::StringArray chordNames()    { juce::StringArray a; for (auto& d : kChords) a.add (d.name); return a; }

std::vector<ParamInfo> build()
{
    std::vector<ParamInfo> v;
    // ---- macros
    v.push_back (f ("macro_viscosity", "Viscosity", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_droplets", "Droplets", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_flow", "Flow", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_chrome", "Chrome", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_pulse", "Pulse", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("macro_space", "Space", 0, 1, 0.5f, "%", 0, "macro"));
    v.push_back (f ("mix", "Mix", 0, 1, 0.5f, "%", 0, "macro"));
    // ---- global
    v.push_back (f ("in_gain", "Input", -24, 24, 0, "dB", 0, "global"));
    v.push_back (f ("out_gain", "Output", -24, 12, 0, "dB", 0, "global"));
    v.push_back (b ("freeze", "Freeze", false, "global"));
    v.push_back (f ("feedback", "Feedback", 0, 0.95f, 0, "%", 0, "global"));
    v.push_back (c ("key", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0, "global"));
    v.push_back (c ("scale", "Scale", scaleNames(), 1, "global"));
    v.push_back (c ("chord", "Chord", chordNames(), 0, "global"));
    // ---- wobble
    v.push_back (f ("wob_pitch", "Wobble Pitch", 0, 2, 0.0f, "st", 0.4f, "wobble"));
    v.push_back (f ("wob_amp", "Wobble Amp", 0, 1, 0.0f, "%", 0, "wobble"));
    v.push_back (f ("wob_rate", "Wobble Rate", 1, 16, 6, "Hz", 5, "wobble"));
    v.push_back (f ("wob_damp", "Wobble Damping", 0, 1, 0.35f, "%", 0, "wobble"));
    v.push_back (f ("wob_sens", "Wobble Sensitivity", 0, 1, 0.5f, "%", 0, "wobble"));
    // ---- tilt
    v.push_back (f ("tilt_x", "Tilt X", -1, 1, 0, "", 0, "tilt"));
    v.push_back (f ("tilt_y", "Tilt Y", -1, 1, 0, "", 0, "tilt"));
    v.push_back (f ("tilt_inertia", "Tilt Inertia", 0, 1, 0.5f, "%", 0, "tilt"));
    v.push_back (f ("tilt_slosh", "Tilt Slosh", 0, 1, 0.5f, "%", 0, "tilt"));
    v.push_back (f ("tilt_pos", "Tilt > Position", -1, 1, 0, "%", 0, "tilt"));
    v.push_back (f ("tilt_pitch", "Tilt > Pitch", -24, 24, 0, "st", 0, "tilt"));
    v.push_back (f ("tilt_pan", "Tilt > Pan", 0, 1, 0, "%", 0, "tilt"));
    v.push_back (f ("drift_rate", "Drift Rate", 0.02f, 4, 0.2f, "Hz", 0.4f, "tilt"));
    v.push_back (f ("drift_depth", "Drift Depth", 0, 1, 0, "%", 0, "tilt"));
    // ---- chrome resonator
    v.push_back (b ("res_on", "Resonator On", false, "res"));
    v.push_back (f ("res_mix", "Resonator Mix", 0, 1, 0.3f, "%", 0, "res"));
    v.push_back (f ("res_decay", "Resonator Decay", 0.05f, 10, 1.5f, "s", 1.2f, "res"));
    v.push_back (f ("res_bright", "Resonator Brightness", 0, 1, 0.7f, "%", 0, "res"));
    v.push_back (f ("res_structure", "Resonator Structure", 0, 1, 0.3f, "%", 0, "res"));
    v.push_back (f ("res_ping", "Resonator Ping", 0, 1, 0, "%", 0, "res"));
    v.push_back (n ("res_octave", "Resonator Octave", -2, 2, 1, "", "res"));
    // ---- chorus
    v.push_back (b ("cho_on", "Chorus On", false, "cho"));
    v.push_back (f ("cho_mix", "Chorus Mix", 0, 1, 0.4f, "%", 0, "cho"));
    v.push_back (f ("cho_rate", "Chorus Rate", 0.05f, 5, 0.4f, "Hz", 0.6f, "cho"));
    v.push_back (f ("cho_depth", "Chorus Depth", 0, 1, 0.4f, "%", 0, "cho"));
    // ---- delay
    v.push_back (b ("dly_on", "Delay On", false, "dly"));
    v.push_back (f ("dly_mix", "Delay Mix", 0, 1, 0.25f, "%", 0, "dly"));
    v.push_back (c ("dly_time", "Delay Time", divisionNames(), 6, "dly"));
    v.push_back (f ("dly_feedback", "Delay Feedback", 0, 0.93f, 0.4f, "%", 0, "dly"));
    v.push_back (f ("dly_tone", "Delay Tone", 0, 1, 0.6f, "%", 0, "dly"));
    v.push_back (f ("dly_width", "Delay Ping-Pong", 0, 1, 1.0f, "%", 0, "dly"));
    // ---- reverb
    v.push_back (b ("rev_on", "Reverb On", false, "rev"));
    v.push_back (c ("rev_mode", "Reverb Mode", { "Plate", "Space" }, 0, "rev"));
    v.push_back (f ("rev_mix", "Reverb Mix", 0, 1, 0.25f, "%", 0, "rev"));
    v.push_back (f ("rev_decay", "Reverb Decay", 0.2f, 20, 2.0f, "s", 2.5f, "rev"));
    v.push_back (f ("rev_size", "Reverb Size", 0, 1, 0.5f, "%", 0, "rev"));
    v.push_back (f ("rev_bright", "Reverb Brightness", 0, 1, 0.7f, "%", 0, "rev"));
    v.push_back (f ("rev_shimmer", "Reverb Shimmer", 0, 1, 0, "%", 0, "rev"));
    // ---- pulse
    v.push_back (b ("pulse_on", "Pulse On", false, "pulse"));
    v.push_back (f ("pulse_depth", "Pulse Depth", 0, 1, 0.5f, "%", 0, "pulse"));
    v.push_back (c ("pulse_rate", "Pulse Rate", divisionNames(), 4, "pulse"));
    v.push_back (f ("pulse_shape", "Pulse Shape", 0, 1, 0.5f, "%", 0, "pulse"));
    // ---- output
    v.push_back (b ("eq_on", "Tilt EQ On", true, "out"));
    v.push_back (f ("eq_tilt", "Tilt EQ", -1, 1, 0, "", 0, "out"));
    v.push_back (b ("width_on", "Width On", true, "out"));
    v.push_back (f ("width", "Stereo Width", 0, 2, 1, "x", 0, "out"));
    v.push_back (b ("lim_on", "Limiter On", true, "out"));

    // ---- streams
    const juce::StringArray pitchModes { "Free", "Scale", "Chord", "Arp Up", "Arp Down", "Arp Up-Down", "Arp Random" };
    for (int s = 0; s < kNumStreams; ++s)
    {
        const auto g = "stream" + juce::String (s + 1);
        const auto N = "S" + juce::String (s + 1) + " ";
        auto id = [s] (const char* suffix) { return streamId (s, suffix); };
        v.push_back (b (id ("on"), N + "On", s == 0, g));
        v.push_back (f (id ("level"), N + "Level", -60, 6, 0, "dB", -12, g));
        v.push_back (f (id ("pan"), N + "Pan", -1, 1, 0, "", 0, g));
        v.push_back (f (id ("size"), N + "Size", 1, 1000, 80, "ms", 60, g));
        v.push_back (f (id ("density"), N + "Density", 0.25f, 200, 12, "Hz", 10, g));
        v.push_back (f (id ("jitter"), N + "Jitter", 0, 1, 0.5f, "%", 0, g));
        v.push_back (f (id ("position"), N + "Position", 0, 9.5f, 0.12f, "s", 0.8f, g));
        v.push_back (f (id ("spray"), N + "Spray", 0, 1, 0.1f, "%", 0, g));
        v.push_back (f (id ("pitch"), N + "Pitch", -24, 24, 0, "st", 0, g));
        v.push_back (f (id ("scatter"), N + "Pitch Scatter", 0, 24, 0, "st", 0, g));
        v.push_back (f (id ("reverse"), N + "Reverse", 0, 1, 0, "%", 0, g));
        v.push_back (f (id ("spread"), N + "Stereo Spread", 0, 1, 0.5f, "%", 0, g));
        v.push_back (f (id ("shape"), N + "Window Shape", 0, 1, 0.25f, "%", 0, g));
        v.push_back (f (id ("bubble"), N + "Bubble", -1, 1, 0, "", 0, g));
        v.push_back (b (id ("sync"), N + "Sync", false, g));
        v.push_back (c (id ("division"), N + "Division", divisionNames(), 10, g));
        v.push_back (f (id ("swing"), N + "Swing", 0, 1, 0, "%", 0, g));
        v.push_back (f (id ("prob"), N + "Probability", 0, 1, 1, "%", 0, g));
        v.push_back (c (id ("pitch_mode"), N + "Pitch Mode", pitchModes, 0, g));
        v.push_back (f (id ("split_amount"), N + "Split Amount", 0, 1, 0, "%", 0, g));
        v.push_back (c (id ("split_rate"), N + "Split Rate", periodNames(), 3, g));
        v.push_back (n (id ("split_voices"), N + "Split Droplets", 2, 6, 3, "", g));
        v.push_back (f (id ("glide"), N + "Roll Glide", 0, 2000, 0, "ms", 200, g));
        v.push_back (f (id ("glide_curve"), N + "Roll Curve", -1, 1, 0.5f, "", 0, g));
        v.push_back (f (id ("bounce_prob"), N + "Bounce", 0, 1, 0, "%", 0, g));
        v.push_back (n (id ("bounce_count"), N + "Bounce Count", 1, 16, 6, "", g));
        v.push_back (f (id ("bounce_accel"), N + "Bounce Accel", -1, 1, 0.6f, "", 0, g));
        v.push_back (f (id ("bounce_decay"), N + "Bounce Decay", 0.2f, 0.95f, 0.75f, "", 0, g));
    }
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
    if (p.unit == "ms") return v < 10.0f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms";
    if (p.unit == "s") return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s";
    if (p.unit == "Hz") return juce::String (v, v < 10.0f ? 2 : 1) + " Hz";
    if (p.unit == "dB") return (v <= -59.9f && p.min <= -60.0f) ? juce::String ("-inf dB") : juce::String (v, 1) + " dB";
    if (p.unit == "st") return (v > 0 ? "+" : "") + juce::String (v, 2) + " st";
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
                            return v;
                        })));
                break;
            }
            case T::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (pid, p.name, p.def > 0.5f));
                break;
            case T::Choice:
                layout.add (std::make_unique<juce::AudioParameterChoice> (pid, p.name, p.choices, (int) p.def));
                break;
            case T::Int:
                layout.add (std::make_unique<juce::AudioParameterInt> (pid, p.name, (int) p.min, (int) p.max, (int) p.def));
                break;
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
    viscosity = g ("macro_viscosity"); droplets = g ("macro_droplets"); flow = g ("macro_flow");
    chrome = g ("macro_chrome"); pulseMacro = g ("macro_pulse"); space = g ("macro_space"); mix = g ("mix");
    inGain = g ("in_gain"); outGain = g ("out_gain"); freeze = g ("freeze"); feedback = g ("feedback");
    key = g ("key"); scale = g ("scale"); chord = g ("chord");
    wobPitch = g ("wob_pitch"); wobAmp = g ("wob_amp"); wobRate = g ("wob_rate"); wobDamp = g ("wob_damp"); wobSens = g ("wob_sens");
    tiltX = g ("tilt_x"); tiltY = g ("tilt_y"); tiltInertia = g ("tilt_inertia"); tiltSlosh = g ("tilt_slosh");
    tiltPos = g ("tilt_pos"); tiltPitch = g ("tilt_pitch"); tiltPan = g ("tilt_pan");
    driftRate = g ("drift_rate"); driftDepth = g ("drift_depth");
    resOn = g ("res_on"); resMix = g ("res_mix"); resDecay = g ("res_decay"); resBright = g ("res_bright");
    resStructure = g ("res_structure"); resPing = g ("res_ping"); resOctave = g ("res_octave");
    choOn = g ("cho_on"); choMix = g ("cho_mix"); choRate = g ("cho_rate"); choDepth = g ("cho_depth");
    dlyOn = g ("dly_on"); dlyMix = g ("dly_mix"); dlyTime = g ("dly_time"); dlyFeedback = g ("dly_feedback");
    dlyTone = g ("dly_tone"); dlyWidth = g ("dly_width");
    revOn = g ("rev_on"); revMode = g ("rev_mode"); revMix = g ("rev_mix"); revDecay = g ("rev_decay");
    revSize = g ("rev_size"); revBright = g ("rev_bright"); revShimmer = g ("rev_shimmer");
    pulseOn = g ("pulse_on"); pulseDepth = g ("pulse_depth"); pulseRate = g ("pulse_rate"); pulseShape = g ("pulse_shape");
    eqOn = g ("eq_on"); eqTilt = g ("eq_tilt"); widthOn = g ("width_on"); width = g ("width"); limOn = g ("lim_on");

    for (int i = 0; i < kNumStreams; ++i)
    {
        auto sg = [&g, i] (const char* suffix) { return g (streamId (i, suffix)); };
        auto& t = st[i];
        t.on = sg ("on"); t.level = sg ("level"); t.pan = sg ("pan"); t.size = sg ("size"); t.density = sg ("density");
        t.jitter = sg ("jitter"); t.position = sg ("position"); t.spray = sg ("spray"); t.pitch = sg ("pitch");
        t.scatter = sg ("scatter"); t.reverse = sg ("reverse"); t.spread = sg ("spread"); t.shape = sg ("shape");
        t.bubble = sg ("bubble"); t.sync = sg ("sync"); t.division = sg ("division"); t.swing = sg ("swing");
        t.prob = sg ("prob"); t.pitchMode = sg ("pitch_mode"); t.splitAmount = sg ("split_amount");
        t.splitRate = sg ("split_rate"); t.splitVoices = sg ("split_voices"); t.glide = sg ("glide");
        t.glideCurve = sg ("glide_curve"); t.bounceProb = sg ("bounce_prob"); t.bounceCount = sg ("bounce_count");
        t.bounceAccel = sg ("bounce_accel"); t.bounceDecay = sg ("bounce_decay");
    }
}

void ParamReader::read (EngineParams& e) const noexcept
{
    auto v = [] (const std::atomic<float>* p) { return p->load (std::memory_order_relaxed); };
    auto on = [] (const std::atomic<float>* p) { return p->load (std::memory_order_relaxed) > 0.5f; };
    auto idx = [] (const std::atomic<float>* p) { return (int) std::lround (p->load (std::memory_order_relaxed)); };

    // Macros are bipolar around their centre: -0.5 .. +0.5
    const float V = v (viscosity) - 0.5f, D = v (droplets) - 0.5f, F = v (flow) - 0.5f;
    const float C = v (chrome) - 0.5f, P = v (pulseMacro) - 0.5f, S = v (space) - 0.5f;
    const float Vp = std::max (0.0f, V), Dp = std::max (0.0f, D), Fp = std::max (0.0f, F);
    const float Cp = std::max (0.0f, C), Pp = std::max (0.0f, P), Sp = std::max (0.0f, S);
    // scale factor that reaches 0 at the macro's minimum, 1 at centre, 2 at maximum
    auto amount = [] (float m) { return 1.0f + 2.0f * m; };

    e.inGain = dbToGain (v (inGain));
    e.outGain = dbToGain (v (outGain));
    e.mix = v (mix);
    e.freeze = on (freeze);
    e.feedback = v (feedback);
    e.key = idx (key);
    e.scale = idx (scale);
    e.chord = idx (chord);

    for (int i = 0; i < kNumStreams; ++i)
    {
        const auto& t = st[i];
        auto& s = e.stream[i];
        s.on = on (t.on);
        const float db = v (t.level);
        s.level = db <= -59.9f ? 0.0f : dbToGain (db);
        s.pan = v (t.pan);
        s.sizeMs = clampv (v (t.size) * std::exp2 (V * 4.0f), 1.0f, 1000.0f);
        s.density = clampv (v (t.density) * std::exp2 (D * 4.0f), 0.1f, 300.0f);
        s.jitter = v (t.jitter);
        s.position = v (t.position);
        s.spray = clampv (v (t.spray) + Fp * 0.4f, 0.0f, 1.0f);
        s.pitch = v (t.pitch);
        s.scatter = v (t.scatter);
        s.reverse = v (t.reverse);
        s.spread = v (t.spread);
        s.shape = clampv (v (t.shape) - V * 0.5f, 0.0f, 1.0f);
        s.bubble = v (t.bubble);
        s.sync = on (t.sync);
        s.division = idx (t.division);
        s.swing = v (t.swing);
        s.prob = clampv (v (t.prob) * (D < 0.0f ? 1.0f + 1.6f * D : 1.0f) + Dp * 0.5f, 0.0f, 1.0f);
        s.pitchMode = idx (t.pitchMode);
        s.splitAmount = clampv (v (t.splitAmount) * (D < 0.0f ? amount (D) : 1.0f) + Dp * 1.2f, 0.0f, 1.0f);
        s.splitRate = idx (t.splitRate);
        s.splitVoices = idx (t.splitVoices);
        s.glideMs = clampv (v (t.glide) * std::exp2 (V * 3.0f) + Vp * 300.0f, 0.0f, 4000.0f);
        s.glideCurve = v (t.glideCurve);
        s.bounceProb = clampv (v (t.bounceProb) * (D < 0.0f ? amount (D) : 1.0f) + Dp * 0.5f, 0.0f, 1.0f);
        s.bounceCount = idx (t.bounceCount);
        s.bounceAccel = v (t.bounceAccel);
        s.bounceDecay = v (t.bounceDecay);
    }

    e.wobPitch = clampv (v (wobPitch) * amount (F * 0.6f), 0.0f, 2.5f);
    e.wobAmp = v (wobAmp);
    e.wobRate = clampv (v (wobRate) * std::exp2 (-V * 1.5f), 0.5f, 20.0f);
    e.wobDamp = clampv (v (wobDamp) - V * 0.3f, 0.0f, 1.0f);
    e.wobSens = v (wobSens);

    e.tiltX = v (tiltX);
    e.tiltY = v (tiltY);
    e.tiltInertia = clampv (v (tiltInertia) + V * 0.5f, 0.0f, 1.0f);
    e.tiltSlosh = v (tiltSlosh);
    e.tiltToPos = clampv (v (tiltPos) * amount (F) + Fp * 0.3f, -1.0f, 1.0f);
    e.tiltToPitch = clampv (v (tiltPitch) * amount (F), -36.0f, 36.0f);
    e.tiltToPan = clampv (v (tiltPan) * amount (F) + Fp * 1.2f, 0.0f, 1.0f);
    e.driftRate = v (driftRate) * std::exp2 (F * 2.0f);
    e.driftDepth = clampv (v (driftDepth) * amount (F) + Fp * 1.0f, 0.0f, 1.0f);

    // Chrome raises brightness and resonance, and can bring the resonator/chorus in on its own.
    const float resBase = on (resOn) ? v (resMix) : 0.0f;
    e.resMix = clampv (resBase * (C < 0.0f ? amount (C) : 1.0f) + Cp * 0.7f, 0.0f, 1.0f);
    e.resOn = e.resMix > 0.0005f;
    e.resDecay = clampv (v (resDecay) * std::exp2 (C * 1.5f), 0.03f, 20.0f);
    e.resBright = clampv (v (resBright) + C * 0.5f, 0.0f, 1.0f);
    e.resStructure = v (resStructure);
    e.resPing = v (resPing);
    e.resOctave = idx (resOctave);

    const float choBase = on (choOn) ? v (choMix) : 0.0f;
    e.choMix = clampv (choBase + Cp * 0.5f, 0.0f, 1.0f);
    e.choOn = e.choMix > 0.0005f;
    e.choRate = v (choRate);
    e.choDepth = v (choDepth);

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
    e.revShimmer = clampv (v (revShimmer) + Cp * 0.5f, 0.0f, 1.0f);

    const float pulseBase = on (pulseOn) ? v (pulseDepth) : 0.0f;
    e.pulseDepth = clampv (pulseBase * (P < 0.0f ? amount (P) : 1.0f) + Pp * 1.6f, 0.0f, 1.0f);
    e.pulseOn = e.pulseDepth > 0.0005f;
    e.pulseDivision = idx (pulseRate);
    e.pulseShape = v (pulseShape);

    e.eqOn = on (eqOn) || std::abs (C) > 0.001f;
    e.eqTilt = clampv ((on (eqOn) ? v (eqTilt) : 0.0f) + C * 1.2f, -1.5f, 1.5f);
    e.widthOn = on (widthOn);
    e.width = v (width);
    e.limOn = on (limOn);
}

} // namespace qs
