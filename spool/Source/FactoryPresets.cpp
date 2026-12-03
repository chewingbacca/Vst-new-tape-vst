// Factory presets. Values are plain parameter values; anything not listed is at its default.
// Loops and Splice presets play themselves from held notes (each note is a tempo-locked loop);
// the rest play like a synth whose notes happen to be made of tape.
#include "Presets.h"
#include "Params.h"

namespace sp
{
namespace
{
using KV = std::pair<const char*, float>;

enum Div { d1_1, d1_2, d1_2T, d1_4D, d1_4, d1_4T, d1_8D, d1_8, d1_8T, d1_16D, d1_16, d1_16T, d1_32, d1_32T, d1_64 };
enum Scl { Chromatic, Major, Minor, Dorian, Lydian, Mixolydian, Phrygian, HarmMinor, MajPent, MinPent, WholeTone, Fifths, Octaves };
enum Shape { Sine, Tri, Saw, Square, Pulse };
enum Rev { Plate, Space };

struct Builder
{
    FactoryPreset p;
    Builder (const char* name, const char* category) { p.name = name; p.category = category; }
    Builder& g (std::initializer_list<KV> kv)
    {
        for (auto& e : kv) p.values.emplace_back (e.first, e.second);
        return *this;
    }
    Builder& set (const juce::String& id, float v) { p.values.emplace_back (id, v); return *this; }
    /// What is printed: oscillator A shape, filter cutoff / resonance / envelope amount.
    Builder& src (float shape, float cutoff, float reso = 0.1f, float envAmt = 0.3f)
    { return g ({ { "osca_shape", shape }, { "flt_cutoff", cutoff }, { "flt_reso", reso }, { "flt_env", envAmt } }); }
    Builder& oscB (float shape, float semi, float level, float fine = 0.0f)
    { return g ({ { "oscb_shape", shape }, { "oscb_semi", semi }, { "oscb_level", level }, { "oscb_fine", fine } }); }
    /// Level over the printed pass, and the filter envelope.
    Builder& print (float a, float d, float s) { return g ({ { "print_a", a }, { "print_d", d }, { "print_s", s } }); }
    Builder& fenv (float a, float d, float s) { return g ({ { "flt_a", a }, { "flt_d", d }, { "flt_s", s } }); }
    Builder& tape (Div len, float rec, float tone, float wear, float fade)
    { return g ({ { "loop_div", (float) len }, { "rec_level", rec }, { "tape_tone", tone }, { "wear", wear }, { "fade", fade } }); }
    Builder& transport (float wow, float rate, float flutter, float drift = 0.6f)
    { return g ({ { "wow", wow }, { "wow_rate", rate }, { "flutter", flutter }, { "drift", drift } }); }
    Builder& heads (int n, float offset, float detune, float spread = 0.6f, float split = 0.0f, float splitTime = 1.0f)
    { return g ({ { "heads", (float) n }, { "head_offset", offset }, { "head_detune", detune }, { "spread", spread }, { "split_amount", split }, { "split_time", splitTime } }); }
    Builder& amp (float a, float r) { return g ({ { "attack", a }, { "release", r } }); }
    /// Splice lane: '.' off, '8' '6' '3' repeats (1/8, 1/16, 1/32), 'R' reverse, 'D' tape stop, 'G' gate.
    Builder& lane (const char* s, float prob, Div div = d1_16, float mix = 1.0f)
    {
        int n = 0;
        for (const char* c = s; *c != 0 && n < kSteps; ++c)
        {
            if (*c == ' ') continue;
            int t = 0;
            switch (*c) { case '8': t = 1; break; case '6': t = 2; break; case '3': t = 3; break; case 'R': t = 4; break; case 'D': t = 5; break; case 'G': t = 6; break; default: break; }
            set ("splice" + juce::String (++n) + "_type", (float) t);
        }
        return set ("splice_on", 1).set ("splice_prob", prob).set ("splice_div", (float) div).set ("splice_mix", mix);
    }
    Builder& echo (Div time, float mix, float fb, float tone = 0.5f, float pingPong = 1.0f)
    { return g ({ { "echo_on", 1 }, { "echo_time", (float) time }, { "echo_mix", mix }, { "echo_feedback", fb }, { "echo_tone", tone }, { "echo_width", pingPong } }); }
    Builder& reverb (Rev mode, float mix, float decay, float size = 0.5f, float bright = 0.7f, float shimmer = 0.0f)
    { return g ({ { "rev_on", 1 }, { "rev_mode", (float) mode }, { "rev_mix", mix }, { "rev_decay", decay }, { "rev_size", size }, { "rev_bright", bright }, { "rev_shimmer", shimmer } }); }
    Builder& pulse (Div rate, float depth, float shape = 0.5f)
    { return g ({ { "pulse_on", 1 }, { "pulse_rate", (float) rate }, { "pulse_depth", depth }, { "pulse_shape", shape } }); }
    operator FactoryPreset() const { return p; }
};

std::vector<FactoryPreset> build()
{
    std::vector<FactoryPreset> v;

    // =================================================================== LOOPS (hold a chord)
    // The showcase: three heads a dotted-eighth apart turn each held note into a small canon
    // that slowly dulls; a few splices and a long plate around it.
    v.push_back (Builder ("Silver Ribbon", "Loops").g ({ { "out_gain", 3.5f } }).src (Tri, 2600, 0.15f, 0.45f).oscB (Sine, 12, 0.25f).print (0.002f, 0.22f, 0.0f).fenv (0.002f, 0.18f, 0.0f)
        .tape (d1_2, 0.3f, 8000, 0.3f, 0.12f).transport (0.3f, 0.6f, 0.12f).heads (3, 0.375f, 5, 0.8f, 0.5f, 2.0f).amp (0.003f, 0.8f)
        .lane (".... ...6 .... R...", 0.5f).echo (d1_8D, 0.22f, 0.45f, 0.45f).reverb (Plate, 0.25f, 3.0f).pulse (d1_4, 0.25f)
        .g ({ { "scale", Minor }, { "key", 9 }, { "tilt_tone", 0.6f }, { "drift_depth", 0.3f }, { "drift_rate", 0.12f } }));
    v.push_back (Builder ("Quarter Turn", "Loops").g ({ { "out_gain", 7.0f } }).src (Saw, 1800, 0.2f, 0.55f).print (0.001f, 0.12f, 0.0f).fenv (0.001f, 0.1f, 0.0f)
        .tape (d1_4, 0.45f, 7000, 0.25f, 0.05f).transport (0.15f, 0.7f, 0.1f).heads (2, 0.25f, 4, 0.7f).amp (0.002f, 0.3f)
        .echo (d1_8D, 0.2f, 0.4f).reverb (Plate, 0.15f, 1.6f).pulse (d1_4, 0.35f));
    v.push_back (Builder ("Bead Chain", "Loops").g ({ { "out_gain", 4.0f } }).src (Sine, 5000, 0.0f, 0.0f).oscB (Sine, 19, 0.2f).g ({ { "metal", 0.35f } }).print (0.001f, 0.09f, 0.0f)
        .tape (d1_8, 0.2f, 11000, 0.35f, 0.08f).transport (0.2f, 0.9f, 0.15f, 0.8f).heads (2, 0.5f, 3, 0.9f, 0.6f, 4.0f).amp (0.002f, 0.5f)
        .echo (d1_4, 0.25f, 0.5f, 0.6f).reverb (Space, 0.3f, 4.0f, 0.7f, 0.8f).g ({ { "scale", MajPent } }));
    v.push_back (Builder ("Slow Canon", "Loops").g ({ { "out_gain", 2.5f } }).src (Tri, 2200, 0.1f, 0.3f).print (0.004f, 0.5f, 0.0f).fenv (0.004f, 0.4f, 0.0f)
        .tape (d1_2, 0.3f, 7000, 0.4f, 0.15f).transport (0.4f, 0.4f, 0.1f).heads (4, 0.25f, 6, 0.9f, 1.0f, 6.0f).amp (0.005f, 1.5f)
        .reverb (Space, 0.35f, 6.0f, 0.8f, 0.6f).g ({ { "scale", Dorian }, { "key", 2 } }));
    v.push_back (Builder ("Tick Tape", "Loops").g ({ { "out_gain", 2.5f } }).src (Square, 1200, 0.35f, 0.7f).g ({ { "noise_level", 0.15f } }).print (0.001f, 0.04f, 0.0f).fenv (0.001f, 0.05f, 0.0f)
        .tape (d1_16, 0.55f, 6000, 0.3f, 0.03f).transport (0.1f, 0.7f, 0.2f).heads (2, 0.5f, 2, 0.5f).amp (0.001f, 0.12f)
        .echo (d1_8D, 0.18f, 0.35f).pulse (d1_4, 0.4f));
    v.push_back (Builder ("Triplet Drip", "Loops").g ({ { "out_gain", 2.0f } }).src (Sine, 4000, 0.0f, 0.2f).oscB (Tri, 12, 0.3f).print (0.001f, 0.14f, 0.0f)
        .tape (d1_4T, 0.25f, 9000, 0.3f, 0.1f).transport (0.3f, 0.5f, 0.1f, 0.9f).heads (3, 0.3333f, 4, 0.8f, 0.4f, 3.0f).amp (0.002f, 0.7f)
        .g ({ { "wob_pitch", 0.4f }, { "wob_rate", 7 }, { "wob_damp", 0.5f }, { "scale", Lydian } }).echo (d1_4T, 0.2f, 0.45f).reverb (Plate, 0.25f, 2.5f));
    v.push_back (Builder ("Worn Circuit", "Loops").g ({ { "out_gain", -3.5f } }).src (Pulse, 1500, 0.3f, 0.6f).g ({ { "sub_level", 0.3f } }).print (0.001f, 0.1f, 0.15f).fenv (0.001f, 0.12f, 0.0f)
        .tape (d1_8, 0.6f, 5000, 0.55f, 0.06f).transport (0.2f, 0.8f, 0.3f).heads (2, 0.25f, 0, 0.6f).amp (0.002f, 0.25f)
        .g ({ { "dropouts", 0.35f }, { "hiss", 0.3f } }).echo (d1_8D, 0.2f, 0.4f, 0.35f).pulse (d1_4, 0.3f));

    // =================================================================== KEYS (play them)
    v.push_back (Builder ("Felt Reel", "Keys").g ({ { "out_gain", 1.5f } }).src (Tri, 2000, 0.05f, 0.4f).print (0.002f, 0.6f, 0.0f).fenv (0.002f, 0.35f, 0.0f)
        .tape (d1_1, 0.25f, 6000, 0.3f, 0.5f).transport (0.3f, 0.6f, 0.15f).heads (2, 0.0f, 5, 0.5f).amp (0.003f, 0.6f)
        .reverb (Plate, 0.18f, 2.0f).g ({ { "hiss", 0.15f } }));
    v.push_back (Builder ("Glass Dictaphone", "Keys").g ({ { "out_gain", 1.0f } }).src (Sine, 6000, 0.0f, 0.0f).oscB (Sine, 24, 0.2f).g ({ { "metal", 0.45f } }).print (0.001f, 0.5f, 0.0f)
        .tape (d1_2, 0.2f, 12000, 0.25f, 0.4f).transport (0.25f, 0.8f, 0.2f, 0.8f).heads (2, 0.0f, 3, 0.7f).amp (0.002f, 1.0f)
        .echo (d1_4D, 0.2f, 0.4f, 0.6f).reverb (Space, 0.25f, 3.5f, 0.6f, 0.85f));
    v.push_back (Builder ("Mellow Head", "Keys").g ({ { "out_gain", -2.0f } }).src (Saw, 1100, 0.1f, 0.5f).g ({ { "sub_level", 0.2f } }).print (0.004f, 0.8f, 0.3f).fenv (0.004f, 0.5f, 0.1f)
        .tape (d1_2, 0.4f, 5000, 0.35f, 0.3f).transport (0.4f, 0.5f, 0.1f).heads (2, 0.0f, 7, 0.6f).amp (0.004f, 0.5f)
        .reverb (Plate, 0.15f, 1.8f));
    v.push_back (Builder ("Toy Reel", "Keys").g ({ { "out_gain", 3.5f } }).src (Square, 2500, 0.1f, 0.3f).print (0.001f, 0.25f, 0.0f).fenv (0.001f, 0.2f, 0.0f)
        .tape (d1_4, 0.3f, 7000, 0.3f, 0.55f).transport (0.6f, 1.6f, 0.4f, 1.0f).heads (1, 0.0f, 0).amp (0.002f, 0.3f)
        .g ({ { "wob_pitch", 0.5f }, { "wob_rate", 9 }, { "wob_damp", 0.6f }, { "hiss", 0.2f } }).reverb (Plate, 0.12f, 1.2f));
    v.push_back (Builder ("Mercury Rhodes", "Keys").g ({ { "out_gain", -4.0f } }).src (Sine, 3500, 0.0f, 0.3f).oscB (Sine, 12, 0.15f).g ({ { "metal", 0.25f }, { "vel_sens", 0.8f } }).print (0.002f, 0.9f, 0.2f)
        .tape (d1_1, 0.5f, 8000, 0.2f, 0.35f).transport (0.2f, 0.6f, 0.1f).heads (2, 0.0f, 4, 0.8f).amp (0.002f, 0.7f)
        .g ({ { "lfo_rate", 4.5f }, { "lfo_level", 0.25f } }).reverb (Plate, 0.2f, 2.2f));
    v.push_back (Builder ("Second Pass", "Keys").g ({ { "out_gain", 8.0f } }).src (Tri, 3000, 0.1f, 0.4f).print (0.001f, 0.3f, 0.0f).fenv (0.001f, 0.25f, 0.0f)
        .tape (d1_4D, 0.3f, 8000, 0.45f, 0.45f).transport (0.2f, 0.7f, 0.1f).heads (2, 0.5f, 3, 0.9f).amp (0.002f, 0.9f)
        .reverb (Space, 0.2f, 3.0f));

    // =================================================================== PADS
    v.push_back (Builder ("Still Pool", "Pads").g ({ { "out_gain", -8.5f } }).src (Saw, 1400, 0.1f, 0.2f).oscB (Saw, 12, 0.3f, 6).print (0.6f, 1.0f, 1.0f).fenv (0.8f, 1.0f, 0.8f)
        .tape (d1_1, 0.3f, 7000, 0.3f, 0.0f).transport (0.4f, 0.3f, 0.1f, 1.0f).heads (4, 0.13f, 9, 1.0f).amp (0.5f, 2.5f)
        .reverb (Space, 0.35f, 6.0f, 0.8f, 0.6f));
    v.push_back (Builder ("Oxide Choir", "Pads").g ({ { "out_gain", -9.0f } }).src (Pulse, 1800, 0.25f, 0.1f).oscB (Tri, 7, 0.25f).print (0.4f, 1.0f, 1.0f)
        .tape (d1_2, 0.45f, 6000, 0.45f, 0.0f).transport (0.5f, 0.4f, 0.2f, 1.0f).heads (3, 0.2f, 12, 0.9f).amp (0.4f, 2.0f)
        .g ({ { "lfo_rate", 0.15f }, { "lfo_cutoff", 0.3f }, { "hiss", 0.2f } }).reverb (Plate, 0.3f, 4.5f, 0.6f, 0.5f));
    v.push_back (Builder ("Quiet Fan-Out", "Pads").g ({ { "out_gain", -9.0f } }).src (Tri, 2400, 0.1f, 0.2f).print (0.3f, 1.0f, 1.0f)
        .tape (d1_1, 0.25f, 9000, 0.25f, 0.0f).transport (0.3f, 0.35f, 0.1f, 0.9f).heads (4, 0.1f, 6, 1.0f, 1.0f, 5.0f).amp (0.3f, 3.0f)
        .reverb (Space, 0.4f, 7.0f, 0.85f, 0.7f, 0.2f).g ({ { "scale", MajPent } }));
    v.push_back (Builder ("Last Reel", "Pads").g ({ { "out_gain", -10.0f } }).src (Saw, 2800, 0.15f, 0.3f).g ({ { "noise_level", 0.05f } }).print (0.2f, 1.5f, 0.8f).fenv (0.3f, 1.5f, 0.4f)
        .tape (d1_1, 0.5f, 6500, 0.7f, 0.18f).transport (0.6f, 0.3f, 0.25f, 1.0f).heads (3, 0.17f, 10, 0.9f).amp (0.2f, 2.5f)
        .g ({ { "dropouts", 0.4f }, { "hiss", 0.35f } }).reverb (Plate, 0.3f, 5.0f, 0.7f, 0.45f));
    v.push_back (Builder ("Warm Leader", "Pads").g ({ { "out_gain", -11.0f } }).src (Saw, 900, 0.2f, 0.4f).g ({ { "sub_level", 0.25f } }).print (0.5f, 1.0f, 1.0f).fenv (1.2f, 1.0f, 1.0f)
        .tape (d1_2, 0.55f, 5000, 0.2f, 0.0f).transport (0.3f, 0.5f, 0.1f, 0.8f).heads (3, 0.25f, 8, 0.8f).amp (0.6f, 1.8f)
        .pulse (d1_4, 0.3f, 0.6f).reverb (Plate, 0.25f, 3.5f));
    v.push_back (Builder ("Tide Table", "Pads").g ({ { "out_gain", -10.0f } }).src (Tri, 2000, 0.1f, 0.2f).oscB (Sine, 12, 0.3f).print (0.4f, 1.0f, 1.0f)
        .tape (d1_1, 0.3f, 8000, 0.35f, 0.0f).transport (0.5f, 0.25f, 0.1f, 1.0f).heads (4, 0.125f, 7, 1.0f, 0.5f, 6.0f).amp (0.8f, 3.5f)
        .g ({ { "drift_depth", 0.7f }, { "drift_rate", 0.08f }, { "tilt_tone", 0.8f }, { "tilt_pan", 0.5f }, { "lfo_rate", 0.1f }, { "lfo_speed", 0.08f } })
        .reverb (Space, 0.4f, 8.0f, 0.9f, 0.6f));

    // =================================================================== BASS
    v.push_back (Builder ("Capstan Sub", "Bass").g ({ { "out_gain", -3.5f } }).src (Sine, 800, 0.0f, 0.3f).g ({ { "sub_level", 0.5f }, { "voice_mode", 1 }, { "glide", 0.06f } }).print (0.002f, 0.4f, 0.8f)
        .tape (d1_4, 0.6f, 3000, 0.1f, 0.0f).transport (0.05f, 0.7f, 0.05f, 0.0f).heads (1, 0.0f, 0, 0.0f).amp (0.003f, 0.12f));
    v.push_back (Builder ("Rubber Belt", "Bass").g ({ { "out_gain", -2.0f } }).src (Saw, 500, 0.35f, 0.7f).g ({ { "sub_level", 0.4f }, { "voice_mode", 1 }, { "glide", 0.12f } }).print (0.001f, 0.25f, 0.5f).fenv (0.001f, 0.18f, 0.0f)
        .tape (d1_4, 0.7f, 4000, 0.2f, 0.0f).transport (0.1f, 0.7f, 0.1f, 0.0f).heads (1, 0.0f, 0, 0.0f).amp (0.002f, 0.1f)
        .g ({ { "wob_pitch", 0.3f }, { "wob_rate", 5 }, { "wob_damp", 0.6f } }));
    v.push_back (Builder ("Slack Spool", "Bass").g ({ { "out_gain", -7.5f } }).src (Square, 400, 0.2f, 0.5f).g ({ { "voice_mode", 1 }, { "glide", 0.25f } }).print (0.003f, 0.5f, 0.7f).fenv (0.003f, 0.3f, 0.2f)
        .tape (d1_2, 0.5f, 3500, 0.3f, 0.0f).transport (0.3f, 0.5f, 0.1f, 0.0f).heads (2, 0.0f, 6, 0.15f).amp (0.004f, 0.2f));
    v.push_back (Builder ("Eighth Engine", "Bass").g ({ { "out_gain", 9.0f } }).src (Saw, 350, 0.3f, 0.8f).g ({ { "sub_level", 0.3f } }).print (0.001f, 0.08f, 0.0f).fenv (0.001f, 0.07f, 0.0f)
        .tape (d1_8, 0.7f, 4500, 0.2f, 0.04f).transport (0.05f, 0.7f, 0.05f, 0.0f).heads (1, 0.0f, 0, 0.0f).amp (0.001f, 0.1f)
        .pulse (d1_4, 0.3f));
    v.push_back (Builder ("Heavy Water", "Bass").g ({ { "out_gain", -4.0f } }).src (Tri, 600, 0.1f, 0.4f).oscB (Sine, -12, 0.5f).g ({ { "voice_mode", 1 }, { "glide", 0.08f }, { "metal", 0.3f } }).print (0.002f, 0.6f, 0.6f)
        .tape (d1_4, 0.85f, 2500, 0.15f, 0.0f).transport (0.1f, 0.7f, 0.05f, 0.0f).heads (1, 0.0f, 0, 0.0f).amp (0.003f, 0.15f));

    // =================================================================== LEAD
    v.push_back (Builder ("Varispeed Solo", "Lead").g ({ { "out_gain", -5.0f } }).src (Saw, 2500, 0.25f, 0.4f).g ({ { "voice_mode", 1 }, { "glide", 0.18f }, { "bend_range", 12 } }).print (0.003f, 0.5f, 0.8f).fenv (0.003f, 0.4f, 0.4f)
        .tape (d1_4, 0.5f, 7000, 0.2f, 0.0f).transport (0.25f, 0.7f, 0.2f).heads (2, 0.0f, 8, 0.4f).amp (0.004f, 0.25f)
        .echo (d1_8D, 0.22f, 0.4f).reverb (Plate, 0.15f, 1.8f));
    v.push_back (Builder ("Quick Silver Line", "Lead").g ({ { "out_gain", -4.0f } }).src (Pulse, 3200, 0.2f, 0.3f).g ({ { "voice_mode", 1 }, { "glide", 0.05f } }).print (0.001f, 0.3f, 0.6f).fenv (0.001f, 0.2f, 0.3f)
        .tape (d1_8, 0.4f, 9000, 0.15f, 0.0f).transport (0.15f, 0.9f, 0.15f).heads (2, 0.0f, 5, 0.5f).amp (0.002f, 0.2f)
        .g ({ { "wob_pitch", 0.3f }, { "wob_rate", 8 }, { "wob_damp", 0.7f } }).echo (d1_8, 0.2f, 0.35f, 0.6f));
    v.push_back (Builder ("Whistle Reel", "Lead").g ({ { "out_gain", -4.5f } }).src (Sine, 5000, 0.0f, 0.0f).oscB (Sine, 12, 0.1f).g ({ { "voice_mode", 1 }, { "glide", 0.3f }, { "noise_level", 0.04f } }).print (0.03f, 0.5f, 0.9f)
        .tape (d1_2, 0.2f, 9000, 0.2f, 0.0f).transport (0.5f, 1.2f, 0.3f).heads (1, 0.0f, 0, 0.0f).amp (0.03f, 0.3f)
        .g ({ { "lfo_rate", 5.2f }, { "lfo_speed", 0.12f } }).echo (d1_4, 0.2f, 0.4f).reverb (Space, 0.25f, 3.0f));
    v.push_back (Builder ("Fifth Head", "Lead").g ({ { "out_gain", -5.5f } }).src (Saw, 2000, 0.3f, 0.5f).print (0.002f, 0.4f, 0.7f).fenv (0.002f, 0.3f, 0.3f)
        .tape (d1_4, 0.5f, 7500, 0.2f, 0.0f).transport (0.2f, 0.7f, 0.15f).heads (2, 0.0f, 3, 0.6f, 1.0f, 0.15f).amp (0.003f, 0.3f)
        .echo (d1_8D, 0.18f, 0.4f).g ({ { "scale", Minor } }));

    // =================================================================== TEXTURES
    v.push_back (Builder ("Shedding Oxide", "Textures").g ({ { "out_gain", -9.0f } }).src (Saw, 3000, 0.2f, 0.2f).g ({ { "noise_level", 0.2f } }).print (0.05f, 1.0f, 1.0f)
        .tape (d1_2, 0.6f, 6000, 0.9f, 0.1f).transport (0.7f, 0.4f, 0.5f, 1.0f).heads (3, 0.21f, 15, 1.0f).amp (0.1f, 3.0f)
        .g ({ { "dropouts", 0.8f }, { "hiss", 0.5f } }).reverb (Space, 0.4f, 7.0f, 0.8f, 0.5f));
    v.push_back (Builder ("Half-Speed Rain", "Textures").g ({ { "out_gain", 8.0f } }).src (Sine, 6000, 0.0f, 0.0f).oscB (Sine, 31, 0.2f).g ({ { "metal", 0.5f }, { "noise_level", 0.05f } }).print (0.001f, 0.06f, 0.0f)
        .tape (d1_8T, 0.2f, 10000, 0.4f, 0.1f).transport (0.5f, 0.6f, 0.3f, 1.0f).heads (4, 0.19f, 6, 1.0f, 1.0f, 8.0f).amp (0.002f, 2.0f)
        .g ({ { "tilt_speed", -12 }, { "drift_depth", 0.6f }, { "drift_rate", 0.1f }, { "scale", WholeTone } }).echo (d1_4D, 0.3f, 0.6f, 0.4f).reverb (Space, 0.45f, 9.0f, 0.9f, 0.7f, 0.15f));
    v.push_back (Builder ("Room Tone", "Textures").g ({ { "out_gain", -10.0f } }).src (Tri, 700, 0.3f, 0.1f).g ({ { "noise_level", 0.6f }, { "flt_key", 1.0f } }).print (0.3f, 1.0f, 1.0f)
        .tape (d1_1, 0.4f, 4000, 0.5f, 0.0f).transport (0.6f, 0.2f, 0.2f, 1.0f).heads (4, 0.23f, 10, 1.0f).amp (0.8f, 3.0f)
        .g ({ { "hiss", 0.4f }, { "lfo_rate", 0.07f }, { "lfo_cutoff", 0.4f } }).reverb (Space, 0.4f, 8.0f, 0.9f, 0.4f));
    v.push_back (Builder ("Mercury Vapour", "Textures").g ({ { "out_gain", -9.0f } }).src (Sine, 8000, 0.0f, 0.0f).oscB (Sine, 19, 0.3f).g ({ { "metal", 0.6f } }).print (0.5f, 1.0f, 1.0f)
        .tape (d1_2T, 0.3f, 12000, 0.3f, 0.0f).transport (0.8f, 0.3f, 0.3f, 1.0f).heads (4, 0.15f, 12, 1.0f, 0.7f, 7.0f).amp (1.0f, 4.0f)
        .g ({ { "lfo_rate", 0.2f }, { "lfo_speed", 0.15f }, { "scale", Lydian } }).reverb (Space, 0.5f, 10.0f, 0.9f, 0.8f, 0.3f));
    v.push_back (Builder ("Dust Loop", "Textures").g ({ { "out_gain", -7.0f } }).src (Square, 1600, 0.4f, 0.3f).print (0.01f, 0.3f, 0.3f).fenv (0.01f, 0.4f, 0.2f)
        .tape (d1_4D, 0.5f, 5000, 0.8f, 0.12f).transport (0.9f, 0.5f, 0.6f, 1.0f).heads (3, 0.3f, 14, 0.9f).amp (0.01f, 2.0f)
        .g ({ { "dropouts", 0.6f }, { "hiss", 0.6f } }).echo (d1_4, 0.25f, 0.55f, 0.3f).reverb (Plate, 0.3f, 4.0f, 0.6f, 0.4f));

    // =================================================================== SPLICE (hold a chord)
    v.push_back (Builder ("Razor Blade", "Splice").g ({ { "out_gain", -2.0f } }).src (Saw, 2200, 0.2f, 0.5f).print (0.001f, 0.15f, 0.2f).fenv (0.001f, 0.12f, 0.0f)
        .tape (d1_8, 0.5f, 8000, 0.2f, 0.03f).transport (0.1f, 0.7f, 0.1f).heads (2, 0.5f, 4, 0.7f).amp (0.002f, 0.2f)
        .lane ("..6. R..3 ..G. 6.D.", 0.85f).pulse (d1_4, 0.3f).reverb (Plate, 0.15f, 1.5f));
    v.push_back (Builder ("Edit Block", "Splice").g ({ { "out_gain", 4.0f } }).src (Tri, 3000, 0.1f, 0.4f).oscB (Sine, 12, 0.2f).print (0.001f, 0.2f, 0.0f)
        .tape (d1_4, 0.3f, 9000, 0.3f, 0.08f).transport (0.2f, 0.6f, 0.1f).heads (3, 0.25f, 4, 0.8f, 0.5f, 2.0f).amp (0.002f, 0.6f)
        .lane ("...6 ..R. .3.. ..8.", 0.7f).echo (d1_8D, 0.2f, 0.45f).reverb (Space, 0.25f, 3.0f).g ({ { "scale", Minor } }));
    v.push_back (Builder ("Tape Stop Garden", "Splice").g ({ { "out_gain", -8.5f } }).src (Pulse, 1800, 0.2f, 0.3f).print (0.01f, 0.5f, 0.7f)
        .tape (d1_2, 0.4f, 7000, 0.35f, 0.0f).transport (0.3f, 0.5f, 0.15f, 0.9f).heads (3, 0.17f, 8, 0.9f).amp (0.02f, 1.0f)
        .lane ("...D .... ..R. ...D", 0.9f, d1_8).reverb (Plate, 0.3f, 3.5f));
    v.push_back (Builder ("Gate Leader", "Splice").g ({ { "out_gain", -9.0f } }).src (Saw, 1500, 0.25f, 0.2f).oscB (Saw, 12, 0.3f, 7).print (0.05f, 1.0f, 1.0f)
        .tape (d1_1, 0.5f, 7000, 0.3f, 0.0f).transport (0.3f, 0.4f, 0.1f, 1.0f).heads (3, 0.2f, 9, 0.9f).amp (0.05f, 0.8f)
        .lane ("G.G. GG.3 G.G. G6.R", 1.0f).pulse (d1_4, 0.35f).echo (d1_8D, 0.2f, 0.4f).reverb (Plate, 0.2f, 2.5f));
    v.push_back (Builder ("Cut & Paste", "Splice").g ({ { "out_gain", 3.5f } }).src (Sine, 4500, 0.0f, 0.2f).oscB (Sine, 19, 0.2f).g ({ { "metal", 0.3f } }).print (0.001f, 0.12f, 0.0f)
        .tape (d1_8D, 0.25f, 10000, 0.3f, 0.06f).transport (0.25f, 0.7f, 0.15f, 0.8f).heads (2, 0.3333f, 3, 0.9f, 0.5f, 3.0f).amp (0.002f, 0.6f)
        .lane (".6.. ..3R .... 8..3", 0.6f).echo (d1_4, 0.25f, 0.5f, 0.6f).reverb (Space, 0.3f, 4.0f).g ({ { "scale", MajPent } }));

    // =================================================================== UTILITY
    v.push_back ({ "Init", "Utility", {} });
    return v;
}
}

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = build();
    return presets;
}
} // namespace sp
