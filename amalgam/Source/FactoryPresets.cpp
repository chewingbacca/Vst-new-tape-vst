// Factory presets. Values are plain parameter values; anything not listed is at its default.
// The set leans toward the chilled, cut-up side of the sound brief (soft bells, warm pads,
// small glitches) and covers the electro side with the basses, leads and stabs.
#include "Presets.h"
#include "Params.h"

namespace am
{
namespace
{
using KV = std::pair<const char*, float>;

// Choice indices, named for readability.
enum Div { d1_1, d1_2, d1_2T, d1_4D, d1_4, d1_4T, d1_8D, d1_8, d1_8T, d1_16D, d1_16, d1_16T, d1_32, d1_32T, d1_64 };
enum Scl { Chromatic, Major, Minor, Dorian, Lydian, Mixolydian, Phrygian, HarmMinor, MajPent, MinPent, WholeTone, Fifths, Octaves };
enum Key { C, Cs, D, Ds, E, F, Fs, G, Gs, A, As, B };
enum Shape { Sine, Tri, Saw, Square, Pulse };
enum VMode { Poly, Mono, Legato };
enum Pat { PatOff, ArpUp, ArpDown, ArpUpDown, ArpRandom, PatChord, PatSeq };
enum Cycle { AtNote, cHalfBeat, cBeat, c2Beats, cBar, c2Bars, c4Bars, c8Bars };
enum LfoShape { LSine, LTri, LSaw, LSquare, LRandom };
enum Src { SOff, SFltEnv, SModEnv, SLfo1, SLfo2, SVel, SKey, SWheel, STouch, STiltX, STiltY, SWobble, SRandom, SPulse };
enum Dst { DOff, DPitch, DShapeA, DShapeB, DMetal, DSheen, DCutoff, DReso, DMorph, DLevel, DPan, DSplit, DPitchB, DNoise };
enum Rev { Plate, Space };

struct Builder
{
    FactoryPreset p;
    int modSlot = 0;
    Builder (const char* name, const char* category) { p.name = name; p.category = category; }
    Builder& g (std::initializer_list<KV> kv)
    {
        for (auto& e : kv) p.values.emplace_back (e.first, e.second);
        return *this;
    }
    Builder& set (const juce::String& id, float v) { p.values.emplace_back (id, v); return *this; }
    /// Amp envelope / filter envelope / mod envelope.
    Builder& env (int which, float a, float d, float s, float r)
    {
        const juce::String e = "env" + juce::String (which) + "_";
        return set (e + "a", a).set (e + "d", d).set (e + "s", s).set (e + "r", r);
    }
    Builder& mod (Src src, Dst dst, float amt)
    {
        const juce::String m = "mod" + juce::String (++modSlot) + "_";
        return set (m + "src", (float) src).set (m + "dst", (float) dst).set (m + "amt", amt);
    }
    /// Step types: 'x' note, 'X' accent, '_' tie, '.' rest. Sets the pattern length too.
    Builder& steps (const char* s, std::initializer_list<int> pitches = {})
    {
        int n = 0;
        for (const char* c = s; *c != 0 && n < kSteps; ++c)
        {
            if (*c == ' ') continue;
            const int type = *c == 'x' ? 1 : (*c == 'X' ? 2 : (*c == '_' ? 3 : 0));
            set ("step" + juce::String (++n) + "_type", (float) type);
        }
        set ("pat_length", (float) n);
        int i = 0;
        for (int d : pitches) if (i < kSteps) set ("step" + juce::String (++i) + "_pitch", (float) d);
        return *this;
    }
    /// Glitch lane: '.' off, '8' '6' '3' repeats (1/8, 1/16, 1/32), 'R' reverse, 'D' tape drop, 'G' gate.
    Builder& lane (const char* s, float prob, Div div = d1_16, float mix = 1.0f)
    {
        int n = 0;
        for (const char* c = s; *c != 0 && n < kSteps; ++c)
        {
            if (*c == ' ') continue;
            int t = 0;
            switch (*c) { case '8': t = 1; break; case '6': t = 2; break; case '3': t = 3; break; case 'R': t = 4; break; case 'D': t = 5; break; case 'G': t = 6; break; default: break; }
            set ("glitch" + juce::String (++n) + "_type", (float) t);
        }
        return set ("glitch_on", 1).set ("glitch_prob", prob).set ("glitch_div", (float) div).set ("glitch_mix", mix);
    }
    Builder& chorus (float mix, float rate = 0.4f, float depth = 0.4f) { return g ({ { "cho_on", 1 }, { "cho_mix", mix }, { "cho_rate", rate }, { "cho_depth", depth } }); }
    Builder& delay (Div time, float mix, float fb, float tone = 0.6f, float pingPong = 1.0f)
    { return g ({ { "dly_on", 1 }, { "dly_time", (float) time }, { "dly_mix", mix }, { "dly_feedback", fb }, { "dly_tone", tone }, { "dly_width", pingPong } }); }
    Builder& reverb (Rev mode, float mix, float decay, float size = 0.5f, float bright = 0.7f, float shimmer = 0.0f)
    { return g ({ { "rev_on", 1 }, { "rev_mode", (float) mode }, { "rev_mix", mix }, { "rev_decay", decay }, { "rev_size", size }, { "rev_bright", bright }, { "rev_shimmer", shimmer } }); }
    Builder& pulse (Div rate, float depth, float shape = 0.5f, float toFilter = 0.0f)
    { return g ({ { "pulse_on", 1 }, { "pulse_rate", (float) rate }, { "pulse_depth", depth }, { "pulse_shape", shape }, { "pulse_filter", toFilter } }); }
    operator FactoryPreset() const { return p; }
};

std::vector<FactoryPreset> build()
{
    std::vector<FactoryPreset> v;

    // =================================================================== SEQUENCES
    // The showcase: hold a chord. A soft bell arpeggio that splits and merges each bar,
    // with a few small cut-ups, a dotted echo and a gentle pulse.
    v.push_back (Builder ("Meniscus", "Sequences")
        .g ({ { "key", C }, { "scale", MajPent }, { "osca_shape", Sine }, { "oscb_shape", Sine }, { "oscb_semi", 12 }, { "oscb_level", 0.35f },
              { "metal", 0.22f }, { "sheen", 0.08f }, { "flt_cutoff", 2600 }, { "flt_reso", 0.15f }, { "flt_env", 0.35f }, { "flt_key", 0.6f },
              { "droplets", 3 }, { "detune", 9 }, { "spread", 0.7f }, { "split_amount", 0.7f }, { "split_cycle", c2Bars }, { "vel_sens", 0.5f },
              { "wob_pitch", 0.12f }, { "wob_amp", 0.2f }, { "wob_rate", 5 }, { "drift_depth", 0.35f }, { "drift_rate", 0.11f },
              { "pat_mode", ArpUpDown }, { "pat_div", d1_16 }, { "pat_octaves", 2 }, { "pat_gate", 0.55f }, { "pat_swing", 0.12f }, { "pat_prob", 0.92f },
              { "out_gain", 6.0f } })
        .env (1, 0.003f, 0.45f, 0.0f, 0.5f).env (2, 0.002f, 0.22f, 0.0f, 0.3f)
        .mod (SVel, DMetal, 0.25f).mod (SLfo2, DPan, 0.25f)
        .steps ("X.xx x.xx X.x. xx.x")
        .lane ("...... 6. ...G ..3R", 0.55f)
        .chorus (0.25f, 0.3f, 0.35f).delay (d1_8D, 0.3f, 0.45f, 0.55f).reverb (Plate, 0.28f, 3.2f, 0.6f, 0.65f).pulse (d1_4, 0.22f, 0.45f));

    v.push_back (Builder ("Drip Feed", "Sequences")
        .g ({ { "key", A }, { "scale", MinPent }, { "osca_shape", Tri }, { "sub_level", 0.25f }, { "metal", 0.12f }, { "flt_cutoff", 1400 }, { "flt_reso", 0.35f },
              { "flt_env", 0.5f }, { "droplets", 2 }, { "detune", 6 }, { "bounce_on", 1 }, { "bounce_count", 3 }, { "bounce_div", d1_8 }, { "bounce_accel", 0.7f },
              { "bounce_decay", 0.6f }, { "pat_mode", ArpRandom }, { "pat_div", d1_8 }, { "pat_octaves", 2 }, { "pat_gate", 0.4f }, { "pat_prob", 0.8f },
              { "wob_filter", 0.3f }, { "out_gain", 12.0f } })
        .env (1, 0.002f, 0.25f, 0.0f, 0.25f).env (2, 0.001f, 0.12f, 0.0f, 0.2f)
        .steps ("X.x. x.xx X..x x.x.")
        .delay (d1_8D, 0.28f, 0.5f, 0.45f).reverb (Space, 0.3f, 4.5f, 0.7f, 0.55f));

    v.push_back (Builder ("Centrifuge", "Sequences")
        .g ({ { "key", D }, { "scale", Dorian }, { "osca_shape", Saw }, { "oscb_shape", Square }, { "oscb_semi", -12 }, { "oscb_level", 0.4f }, { "flt_cutoff", 700 },
              { "flt_reso", 0.5f }, { "flt_env", 0.55f }, { "droplets", 2 }, { "detune", 14 }, { "drive", 0.25f }, { "pat_mode", ArpUp }, { "pat_div", d1_16 },
              { "pat_octaves", 3 }, { "pat_gate", 0.45f }, { "lfo1_sync", 1 }, { "lfo1_div", d1_1 }, { "lfo1_shape", LTri }, { "out_gain", 1.0f } })
        .env (1, 0.002f, 0.2f, 0.25f, 0.12f).env (2, 0.001f, 0.14f, 0.05f, 0.15f)
        .mod (SLfo1, DCutoff, 0.3f).mod (SLfo1, DSheen, 0.2f)
        .steps ("Xxxx Xxxx Xxxx Xx.x")
        .lane ("........ .... ..66", 0.7f)
        .delay (d1_16D, 0.2f, 0.4f).reverb (Plate, 0.15f, 1.6f).pulse (d1_4, 0.45f, 0.4f, 0.3f));

    v.push_back (Builder ("Conveyor", "Sequences")
        .g ({ { "key", E }, { "scale", Minor }, { "osca_shape", Pulse }, { "sub_level", 0.5f }, { "flt_cutoff", 500 }, { "flt_reso", 0.4f }, { "flt_env", 0.6f },
              { "flt_key", 0.3f }, { "voice_mode", Mono }, { "glide", 0.05f }, { "drive", 0.3f }, { "pat_mode", PatSeq }, { "pat_div", d1_16 }, { "pat_gate", 0.5f },
              { "out_gain", 0.0f } })
        .env (1, 0.002f, 0.18f, 0.3f, 0.08f).env (2, 0.001f, 0.12f, 0.0f, 0.1f)
        .steps ("X.xx _.x. X.x_ .xx.", { 0, 0, 0, 7, 4, 0, 0, 0, 0, 0, 2, 4, 0, 7, 4, 0 })
        .delay (d1_8D, 0.14f, 0.35f, 0.5f).pulse (d1_4, 0.35f, 0.35f));

    v.push_back (Builder ("Half Life", "Sequences")
        .g ({ { "key", F }, { "scale", Lydian }, { "osca_shape", Sine }, { "oscb_shape", Tri }, { "oscb_semi", 7 }, { "oscb_level", 0.3f }, { "metal", 0.3f },
              { "flt_cutoff", 3200 }, { "flt_env", 0.2f }, { "droplets", 4 }, { "detune", 10 }, { "spread", 0.9f }, { "split_amount", 0.5f }, { "split_time", 1.2f },
              { "pat_mode", PatChord }, { "pat_div", d1_4 }, { "pat_gate", 0.9f }, { "pat_prob", 0.85f }, { "drift_depth", 0.5f }, { "out_gain", 3.0f } })
        .env (1, 0.01f, 1.2f, 0.0f, 1.4f).env (2, 0.005f, 0.6f, 0.0f, 0.8f)
        .mod (SRandom, DPan, 0.5f).mod (SRandom, DCutoff, 0.2f)
        .steps ("X..x ..x. X... x...")
        .lane ("........ ...R ....", 0.5f, d1_8)
        .chorus (0.3f).delay (d1_4D, 0.3f, 0.55f, 0.5f).reverb (Space, 0.4f, 7.0f, 0.8f, 0.6f, 0.15f));

    // ======================================================================= GLITCH
    v.push_back (Builder ("Paste Up", "Glitch")
        .g ({ { "key", G }, { "scale", Major }, { "osca_shape", Tri }, { "oscb_shape", Sine }, { "oscb_semi", 12 }, { "oscb_level", 0.5f }, { "noise_level", 0.04f },
              { "flt_cutoff", 1800 }, { "flt_reso", 0.25f }, { "flt_env", 0.4f }, { "droplets", 2 }, { "detune", 5 }, { "pat_mode", ArpRandom }, { "pat_div", d1_16 },
              { "pat_octaves", 2 }, { "pat_gate", 0.7f }, { "pat_prob", 0.7f }, { "pat_swing", 0.2f }, { "wob_pitch", 0.2f }, { "out_gain", 7.5f } })
        .env (1, 0.004f, 0.3f, 0.1f, 0.3f).env (2, 0.002f, 0.2f, 0.0f, 0.2f)
        .steps ("Xx.x xX.x .xXx x.x.")
        .lane ("..6. R..3 .G.6 D.R3", 0.75f)
        .chorus (0.2f).delay (d1_8, 0.22f, 0.4f, 0.5f).reverb (Plate, 0.25f, 2.4f));

    v.push_back (Builder ("Spilled", "Glitch")
        .g ({ { "key", C }, { "scale", MinPent }, { "osca_shape", Saw }, { "oscb_shape", Saw }, { "oscb_fine", 9 }, { "oscb_level", 0.6f }, { "flt_cutoff", 900 },
              { "flt_reso", 0.3f }, { "flt_env", 0.3f }, { "droplets", 3 }, { "detune", 18 }, { "split_amount", 0.8f }, { "split_cycle", cBar }, { "glide", 0.12f },
              { "pat_mode", PatChord }, { "pat_div", d1_8 }, { "pat_gate", 0.95f }, { "out_gain", -0.5f } })
        .env (1, 0.02f, 0.5f, 0.6f, 0.4f).env (2, 0.01f, 0.4f, 0.2f, 0.4f)
        .steps ("X_x_ X_.x X_x_ x.X_")
        .lane ("D..8 ..R. 6.G. .D83", 0.85f)
        .chorus (0.35f).reverb (Space, 0.3f, 4.0f, 0.7f, 0.5f).pulse (d1_4, 0.3f));

    // ========================================================================= BASS
    v.push_back (Builder ("Heavy Element", "Bass")
        .g ({ { "osca_shape", Saw }, { "osca_octave", -1 }, { "sub_level", 0.7f }, { "flt_cutoff", 260 }, { "flt_reso", 0.3f }, { "flt_env", 0.55f }, { "flt_key", 0.3f },
              { "voice_mode", Mono }, { "glide", 0.03f }, { "drive", 0.35f }, { "width", 0.6f }, { "spread", 0.0f }, { "out_gain", -8.0f } })
        .env (1, 0.002f, 0.3f, 0.6f, 0.08f).env (2, 0.001f, 0.16f, 0.0f, 0.1f));

    v.push_back (Builder ("Ballast", "Bass")
        .g ({ { "osca_shape", Sine }, { "osca_octave", -1 }, { "sub_level", 0.5f }, { "metal", 0.35f }, { "oscb_semi", 12 }, { "flt_cutoff", 900 }, { "flt_env", 0.2f },
              { "voice_mode", Legato }, { "glide", 0.08f }, { "glide_curve", 0.7f }, { "spread", 0.0f }, { "width", 0.5f }, { "out_gain", 1.0f } })
        .env (1, 0.003f, 0.4f, 0.75f, 0.12f).env (2, 0.001f, 0.2f, 0.0f, 0.15f)
        .mod (SFltEnv, DMetal, 0.5f));

    v.push_back (Builder ("Cinnabar", "Bass")
        .g ({ { "osca_shape", Square }, { "osca_octave", -1 }, { "oscb_shape", Saw }, { "oscb_semi", -12 }, { "oscb_level", 0.6f }, { "flt_cutoff", 180 }, { "flt_reso", 0.55f },
              { "flt_env", 0.75f }, { "voice_mode", Mono }, { "drive", 0.55f }, { "spread", 0.0f }, { "width", 0.7f }, { "wob_filter", 0.35f }, { "wob_rate", 9 },
              { "out_gain", -10.0f } })
        .env (1, 0.001f, 0.25f, 0.5f, 0.06f).env (2, 0.001f, 0.11f, 0.05f, 0.1f));

    v.push_back (Builder ("Sub Pool", "Bass")
        .g ({ { "osca_shape", Tri }, { "osca_octave", -1 }, { "sub_level", 0.9f }, { "sub_octave", 0 }, { "flt_cutoff", 320 }, { "flt_env", 0.15f }, { "flt_reso", 0.1f },
              { "voice_mode", Legato }, { "glide", 0.12f }, { "spread", 0.0f }, { "width", 0.4f }, { "out_gain", -1.0f } })
        .env (1, 0.008f, 0.5f, 0.85f, 0.2f)
        .pulse (d1_4, 0.5f, 0.4f));

    v.push_back (Builder ("Conductor", "Bass")
        .g ({ { "osca_shape", Saw }, { "osca_octave", -1 }, { "oscb_shape", Saw }, { "oscb_fine", 12 }, { "oscb_level", 0.8f }, { "sub_level", 0.4f }, { "flt_cutoff", 420 },
              { "flt_reso", 0.2f }, { "flt_env", 0.45f }, { "droplets", 2 }, { "detune", 10 }, { "spread", 0.25f }, { "voice_mode", Mono }, { "drive", 0.2f },
              { "width", 0.8f }, { "out_gain", -6.0f } })
        .env (1, 0.002f, 0.35f, 0.7f, 0.1f).env (2, 0.002f, 0.3f, 0.15f, 0.15f)
        .pulse (d1_8, 0.25f, 0.3f, 0.4f));

    v.push_back (Builder ("Rubber Seal", "Bass")
        .g ({ { "osca_shape", Sine }, { "osca_octave", -1 }, { "sheen", 0.3f }, { "flt_cutoff", 600 }, { "flt_env", 0.35f }, { "flt_reso", 0.3f }, { "voice_mode", Mono },
              { "bounce_on", 1 }, { "bounce_count", 2 }, { "bounce_div", d1_8 }, { "bounce_accel", 0.5f }, { "bounce_decay", 0.55f }, { "wob_pitch", 0.35f },
              { "wob_rate", 7 }, { "wob_damp", 0.5f }, { "spread", 0.0f }, { "width", 0.5f }, { "out_gain", 9.5f } })
        .env (1, 0.001f, 0.22f, 0.0f, 0.12f).env (2, 0.001f, 0.1f, 0.0f, 0.1f)
        .mod (SFltEnv, DSheen, 0.3f));

    // ========================================================================= LEAD
    v.push_back (Builder ("Silver Thread", "Lead")
        .g ({ { "osca_shape", Saw }, { "oscb_shape", Saw }, { "oscb_fine", 7 }, { "oscb_level", 0.7f }, { "flt_cutoff", 2400 }, { "flt_reso", 0.25f }, { "flt_env", 0.3f },
              { "voice_mode", Legato }, { "glide", 0.07f }, { "droplets", 2 }, { "detune", 8 }, { "lfo1_rate", 5.5f }, { "out_gain", 2.0f } })
        .env (1, 0.004f, 0.3f, 0.8f, 0.2f).env (2, 0.004f, 0.4f, 0.3f, 0.3f)
        .mod (SWheel, DPitch, 0.1f).mod (SLfo1, DPitch, 0.035f).mod (STouch, DCutoff, 0.3f)
        .chorus (0.2f).delay (d1_8D, 0.22f, 0.4f, 0.55f).reverb (Plate, 0.18f, 2.0f));

    v.push_back (Builder ("Bright Wire", "Lead")
        .g ({ { "osca_shape", Pulse }, { "oscb_shape", Square }, { "oscb_semi", 12 }, { "oscb_level", 0.3f }, { "sheen", 0.2f }, { "flt_cutoff", 3200 }, { "flt_reso", 0.3f },
              { "flt_env", 0.35f }, { "voice_mode", Mono }, { "glide", 0.02f }, { "drive", 0.2f }, { "lfo1_rate", 0.7f }, { "out_gain", -3.0f } })
        .env (1, 0.002f, 0.2f, 0.7f, 0.12f).env (2, 0.001f, 0.18f, 0.2f, 0.2f)
        .mod (SLfo1, DShapeA, -0.15f).mod (SWheel, DSheen, 0.5f)
        .delay (d1_8, 0.2f, 0.35f).reverb (Plate, 0.12f, 1.4f));

    v.push_back (Builder ("Capillary", "Lead")
        .g ({ { "osca_shape", Sine }, { "metal", 0.45f }, { "oscb_semi", 12 }, { "flt_cutoff", 5000 }, { "flt_env", 0.1f }, { "voice_mode", Legato }, { "glide", 0.15f },
              { "glide_curve", 0.8f }, { "wob_pitch", 0.25f }, { "wob_rate", 5.5f }, { "wob_damp", 0.25f }, { "lfo1_rate", 5 }, { "out_gain", 2.0f } })
        .env (1, 0.01f, 0.3f, 0.85f, 0.3f)
        .mod (SLfo1, DPitch, 0.04f).mod (SVel, DMetal, 0.3f).mod (SWheel, DMetal, 0.4f)
        .delay (d1_4, 0.25f, 0.4f, 0.5f).reverb (Space, 0.25f, 3.0f));

    v.push_back (Builder ("Arc Light", "Lead")
        .g ({ { "osca_shape", Saw }, { "oscb_shape", Saw }, { "oscb_semi", 7 }, { "oscb_level", 0.5f }, { "flt_cutoff", 1500 }, { "flt_reso", 0.45f }, { "flt_env", 0.5f },
              { "droplets", 3 }, { "detune", 16 }, { "spread", 0.8f }, { "voice_mode", Mono }, { "glide", 0.04f }, { "drive", 0.3f }, { "out_gain", -6.0f } })
        .env (1, 0.002f, 0.3f, 0.75f, 0.15f).env (2, 0.002f, 0.35f, 0.25f, 0.25f)
        .mod (SWheel, DCutoff, 0.4f)
        .chorus (0.25f).delay (d1_8D, 0.2f, 0.4f).reverb (Plate, 0.15f, 1.8f).pulse (d1_4, 0.2f));

    v.push_back (Builder ("Quick Slide", "Lead")
        .g ({ { "osca_shape", Square }, { "sub_level", 0.3f }, { "flt_cutoff", 1100 }, { "flt_reso", 0.5f }, { "flt_env", 0.45f }, { "flt_morph", 0.2f }, { "voice_mode", Legato },
              { "glide", 0.22f }, { "glide_curve", 0.9f }, { "split_amount", 0.4f }, { "split_time", 0.25f }, { "droplets", 2 }, { "detune", 6 }, { "out_gain", 4.0f } })
        .env (1, 0.003f, 0.25f, 0.7f, 0.15f).env (2, 0.002f, 0.25f, 0.2f, 0.2f)
        .delay (d1_16D, 0.2f, 0.45f).reverb (Plate, 0.14f, 1.5f));

    // ======================================================================== PLUCK
    v.push_back (Builder ("Droplet", "Pluck")
        .g ({ { "osca_shape", Sine }, { "metal", 0.3f }, { "oscb_semi", 19 }, { "flt_cutoff", 2200 }, { "flt_env", 0.4f }, { "flt_key", 0.7f }, { "wob_pitch", 0.3f },
              { "wob_rate", 8 }, { "wob_damp", 0.6f }, { "out_gain", 11.5f } })
        .env (1, 0.001f, 0.28f, 0.0f, 0.3f).env (2, 0.001f, 0.1f, 0.0f, 0.15f)
        .mod (SFltEnv, DMetal, 0.4f).mod (SRandom, DPan, 0.4f)
        .delay (d1_8D, 0.3f, 0.5f, 0.5f).reverb (Plate, 0.25f, 2.5f));

    v.push_back (Builder ("Pipette", "Pluck")
        .g ({ { "osca_shape", Tri }, { "oscb_shape", Sine }, { "oscb_semi", 24 }, { "oscb_level", 0.25f }, { "flt_cutoff", 900 }, { "flt_reso", 0.45f }, { "flt_env", 0.6f },
              { "flt_key", 0.8f }, { "bounce_on", 1 }, { "bounce_count", 4 }, { "bounce_div", d1_4 }, { "bounce_accel", 0.85f }, { "bounce_decay", 0.62f },
              { "out_gain", 12.0f } })
        .env (1, 0.001f, 0.16f, 0.0f, 0.16f).env (2, 0.001f, 0.07f, 0.0f, 0.1f)
        .reverb (Space, 0.3f, 3.0f, 0.6f).delay (d1_8, 0.15f, 0.3f));

    v.push_back (Builder ("Glass Bead", "Pluck")
        .g ({ { "osca_shape", Sine }, { "oscb_shape", Sine }, { "oscb_semi", 31 }, { "oscb_level", 0.2f }, { "metal", 0.15f }, { "flt_cutoff", 6000 }, { "flt_env", 0.1f },
              { "flt_tube", 0.35f }, { "droplets", 2 }, { "detune", 4 }, { "spread", 1.0f }, { "out_gain", 0.5f } })
        .env (1, 0.001f, 0.5f, 0.0f, 0.6f).env (3, 0.001f, 0.08f, 0.0f, 0.1f)
        .mod (SModEnv, DPitchB, 0.12f).mod (SVel, DLevel, 0.2f)
        .chorus (0.2f).delay (d1_4T, 0.25f, 0.45f, 0.7f).reverb (Plate, 0.3f, 3.5f, 0.6f, 0.8f));

    v.push_back (Builder ("Tin Rain", "Pluck")
        .g ({ { "osca_shape", Square }, { "metal", 0.5f }, { "oscb_semi", 14 }, { "noise_level", 0.06f }, { "flt_cutoff", 2800 }, { "flt_morph", 0.35f }, { "flt_reso", 0.35f },
              { "flt_env", 0.3f }, { "flt_key", 0.6f }, { "split_amount", 0.6f }, { "split_time", 0.35f }, { "droplets", 3 }, { "detune", 5 }, { "spread", 0.9f },
              { "out_gain", 12.0f } })
        .env (1, 0.001f, 0.14f, 0.0f, 0.2f).env (2, 0.001f, 0.06f, 0.0f, 0.1f)
        .mod (SRandom, DCutoff, 0.25f)
        .delay (d1_16D, 0.3f, 0.55f, 0.6f).reverb (Space, 0.25f, 3.0f));

    v.push_back (Builder ("Pin Tray", "Pluck")
        .g ({ { "osca_shape", Saw }, { "oscb_shape", Square }, { "oscb_semi", 12 }, { "oscb_level", 0.4f }, { "flt_cutoff", 700 }, { "flt_reso", 0.4f }, { "flt_env", 0.65f },
              { "flt_key", 0.5f }, { "droplets", 2 }, { "detune", 9 }, { "drive", 0.15f }, { "out_gain", 5.0f } })
        .env (1, 0.001f, 0.22f, 0.0f, 0.18f).env (2, 0.001f, 0.12f, 0.0f, 0.12f)
        .delay (d1_8D, 0.22f, 0.4f).reverb (Plate, 0.12f, 1.4f).pulse (d1_4, 0.2f));

    v.push_back (Builder ("Surface Tension", "Pluck")
        .g ({ { "osca_shape", Tri }, { "sheen", 0.35f }, { "flt_cutoff", 1600 }, { "flt_env", 0.45f }, { "flt_key", 0.6f }, { "flt_tube", 0.5f }, { "droplets", 4 },
              { "detune", 7 }, { "split_amount", 0.9f }, { "split_time", 0.6f }, { "spread", 0.8f }, { "wob_amp", 0.3f }, { "out_gain", 4.5f } })
        .env (1, 0.002f, 0.6f, 0.0f, 0.7f).env (2, 0.001f, 0.25f, 0.0f, 0.3f)
        .mod (SFltEnv, DSheen, 0.25f)
        .chorus (0.25f).reverb (Space, 0.32f, 4.0f, 0.7f));

    // ================================================================= BELLS & KEYS
    v.push_back (Builder ("Test Tube Bells", "Bells & Keys")
        .g ({ { "osca_shape", Sine }, { "metal", 0.55f }, { "oscb_semi", 19 }, { "oscb_fine", 6 }, { "flt_cutoff", 7000 }, { "flt_env", 0.0f }, { "flt_tube", 0.3f },
              { "droplets", 2 }, { "detune", 5 }, { "spread", 0.9f }, { "vel_sens", 0.7f }, { "out_gain", 3.0f } })
        .env (1, 0.001f, 1.6f, 0.0f, 1.8f).env (2, 0.001f, 0.5f, 0.0f, 0.6f)
        .mod (SFltEnv, DMetal, 0.35f).mod (SVel, DMetal, 0.25f)
        .chorus (0.15f).delay (d1_4D, 0.2f, 0.4f, 0.65f).reverb (Plate, 0.3f, 4.0f, 0.6f, 0.8f, 0.1f));

    v.push_back (Builder ("Moth Light", "Bells & Keys")
        .g ({ { "osca_shape", Sine }, { "oscb_shape", Tri }, { "oscb_semi", 12 }, { "oscb_level", 0.3f }, { "metal", 0.18f }, { "noise_level", 0.03f }, { "flt_cutoff", 2400 },
              { "flt_env", 0.25f }, { "flt_key", 0.5f }, { "droplets", 2 }, { "detune", 11 }, { "spread", 0.7f }, { "wob_pitch", 0.15f }, { "wob_rate", 4.5f },
              { "drift_depth", 0.4f }, { "drift_rate", 0.09f }, { "vel_sens", 0.6f }, { "out_gain", 4.0f } })
        .env (1, 0.004f, 0.9f, 0.15f, 0.9f).env (2, 0.002f, 0.3f, 0.0f, 0.4f)
        .mod (SLfo2, DPitch, 0.02f).mod (SRandom, DPan, 0.3f)
        .lane ("........ ..6. ...R", 0.35f, d1_8)
        .chorus (0.3f, 0.25f, 0.5f).delay (d1_8D, 0.26f, 0.5f, 0.45f).reverb (Plate, 0.3f, 3.5f, 0.6f, 0.6f));

    v.push_back (Builder ("Tuning Fork", "Bells & Keys")
        .g ({ { "osca_shape", Sine }, { "oscb_shape", Sine }, { "oscb_semi", 24 }, { "oscb_level", 0.15f }, { "flt_cutoff", 9000 }, { "flt_env", 0.0f }, { "vel_sens", 0.8f },
              { "wob_amp", 0.25f }, { "wob_rate", 6 }, { "wob_damp", 0.15f }, { "out_gain", 2.5f } })
        .env (1, 0.001f, 2.5f, 0.0f, 2.0f).env (3, 0.001f, 0.04f, 0.0f, 0.05f)
        .mod (SModEnv, DMetal, 0.5f)
        .reverb (Plate, 0.28f, 3.0f, 0.5f, 0.75f));

    v.push_back (Builder ("Petri Keys", "Bells & Keys")
        .g ({ { "osca_shape", Tri }, { "oscb_shape", Sine }, { "oscb_semi", 12 }, { "oscb_level", 0.4f }, { "metal", 0.2f }, { "flt_cutoff", 1500 }, { "flt_env", 0.4f },
              { "flt_key", 0.6f }, { "vel_sens", 0.75f }, { "out_gain", 6.5f } })
        .env (1, 0.002f, 1.2f, 0.25f, 0.4f).env (2, 0.001f, 0.35f, 0.1f, 0.4f)
        .mod (SVel, DCutoff, 0.25f).mod (SVel, DMetal, 0.3f)
        .chorus (0.3f, 0.6f, 0.3f).reverb (Plate, 0.16f, 1.8f));

    v.push_back (Builder ("Warm Alloy", "Bells & Keys")
        .g ({ { "osca_shape", Saw }, { "oscb_shape", Tri }, { "oscb_semi", -12 }, { "oscb_level", 0.6f }, { "flt_cutoff", 650 }, { "flt_reso", 0.15f }, { "flt_env", 0.45f },
              { "flt_key", 0.5f }, { "droplets", 2 }, { "detune", 8 }, { "vel_sens", 0.7f }, { "eq_tilt", -0.15f }, { "out_gain", 4.0f } })
        .env (1, 0.003f, 1.5f, 0.35f, 0.5f).env (2, 0.002f, 0.5f, 0.1f, 0.5f)
        .mod (SVel, DCutoff, 0.3f)
        .chorus (0.35f, 0.5f, 0.35f).delay (d1_4, 0.12f, 0.3f, 0.4f).reverb (Plate, 0.2f, 2.2f, 0.5f, 0.5f));

    v.push_back (Builder ("Thermometer", "Bells & Keys")
        .g ({ { "osca_shape", Sine }, { "metal", 0.4f }, { "oscb_semi", 28 }, { "sheen", 0.1f }, { "flt_cutoff", 5000 }, { "flt_env", 0.1f }, { "split_amount", 0.5f },
              { "split_time", 0.8f }, { "droplets", 3 }, { "detune", 3 }, { "spread", 1.0f }, { "bounce_on", 1 }, { "bounce_count", 3 }, { "bounce_div", d1_4 },
              { "bounce_accel", 0.4f }, { "bounce_decay", 0.5f }, { "out_gain", 8.0f } })
        .env (1, 0.001f, 0.7f, 0.0f, 0.9f).env (2, 0.001f, 0.2f, 0.0f, 0.3f)
        .mod (SFltEnv, DMetal, 0.3f)
        .delay (d1_8D, 0.25f, 0.5f, 0.7f).reverb (Space, 0.35f, 5.0f, 0.7f, 0.75f, 0.2f));

    // ========================================================================= PADS
    v.push_back (Builder ("Still Pool", "Pads")
        .g ({ { "osca_shape", Saw }, { "oscb_shape", Tri }, { "oscb_semi", 12 }, { "oscb_level", 0.3f }, { "flt_cutoff", 900 }, { "flt_reso", 0.15f }, { "flt_env", 0.2f },
              { "droplets", 4 }, { "detune", 16 }, { "spread", 0.9f }, { "drift_depth", 0.6f }, { "drift_rate", 0.08f }, { "lfo2_rate", 0.12f }, { "out_gain", -4.0f } })
        .env (1, 0.9f, 2.0f, 0.8f, 2.2f).env (2, 1.5f, 3.0f, 0.5f, 2.0f)
        .mod (SLfo2, DCutoff, 0.15f)
        .chorus (0.4f, 0.25f, 0.5f).reverb (Space, 0.4f, 7.0f, 0.8f, 0.55f));

    v.push_back (Builder ("Vapour", "Pads")
        .g ({ { "osca_shape", Sine }, { "oscb_shape", Sine }, { "oscb_semi", 19 }, { "oscb_level", 0.25f }, { "noise_level", 0.08f }, { "metal", 0.15f }, { "flt_cutoff", 3500 },
              { "flt_morph", 0.3f }, { "flt_env", 0.1f }, { "droplets", 3 }, { "detune", 12 }, { "spread", 1.0f }, { "lfo1_rate", 0.2f }, { "lfo2_rate", 0.07f },
              { "out_gain", 6.0f } })
        .env (1, 1.4f, 2.0f, 0.85f, 3.0f)
        .mod (SLfo1, DMetal, 0.2f).mod (SLfo2, DMorph, 0.2f).mod (SLfo1, DPan, 0.2f)
        .chorus (0.3f).delay (d1_4D, 0.2f, 0.5f, 0.5f).reverb (Space, 0.5f, 10.0f, 0.9f, 0.7f, 0.3f));

    v.push_back (Builder ("Warm Bath", "Pads")
        .g ({ { "osca_shape", Saw }, { "oscb_shape", Saw }, { "oscb_fine", 10 }, { "oscb_level", 0.8f }, { "sub_level", 0.25f }, { "flt_cutoff", 500 }, { "flt_reso", 0.2f },
              { "flt_env", 0.3f }, { "flt_key", 0.4f }, { "droplets", 3 }, { "detune", 20 }, { "spread", 0.8f }, { "eq_tilt", -0.1f }, { "out_gain", -3.0f } })
        .env (1, 0.5f, 1.5f, 0.8f, 1.4f).env (2, 0.8f, 2.5f, 0.4f, 1.5f)
        .mod (SWheel, DCutoff, 0.4f)
        .chorus (0.45f, 0.35f, 0.5f).reverb (Plate, 0.3f, 4.0f, 0.6f, 0.5f).pulse (d1_4, 0.18f, 0.6f));

    v.push_back (Builder ("Slow Tide", "Pads")
        .g ({ { "osca_shape", Tri }, { "sheen", 0.25f }, { "oscb_shape", Saw }, { "oscb_semi", -12 }, { "oscb_level", 0.35f }, { "flt_cutoff", 700 }, { "flt_reso", 0.3f },
              { "flt_env", 0.0f }, { "droplets", 4 }, { "detune", 14 }, { "spread", 0.9f }, { "split_amount", 0.6f }, { "split_cycle", c4Bars }, { "lfo1_sync", 1 },
              { "lfo1_div", d1_1 }, { "tilt_slosh", 0.8f }, { "drift_depth", 0.7f }, { "drift_rate", 0.06f }, { "out_gain", -3.0f } })
        .env (1, 1.2f, 2.0f, 0.9f, 2.5f)
        .mod (SLfo1, DCutoff, 0.25f).mod (SLfo1, DSheen, 0.2f)
        .chorus (0.35f).delay (d1_2, 0.15f, 0.4f, 0.4f).reverb (Space, 0.42f, 8.0f, 0.8f, 0.6f));

    v.push_back (Builder ("Noble Gas", "Pads")
        .g ({ { "osca_shape", Pulse }, { "oscb_shape", Square }, { "oscb_semi", 12 }, { "oscb_level", 0.25f }, { "flt_cutoff", 1800 }, { "flt_morph", 0.5f }, { "flt_reso", 0.4f },
              { "flt_env", 0.0f }, { "flt_key", 0.7f }, { "droplets", 5 }, { "detune", 22 }, { "spread", 1.0f }, { "lfo1_rate", 0.15f }, { "lfo2_rate", 0.4f },
              { "out_gain", -2.5f } })
        .env (1, 0.7f, 1.5f, 0.8f, 2.0f)
        .mod (SLfo1, DShapeA, 0.2f).mod (SLfo2, DCutoff, 0.12f)
        .chorus (0.3f).reverb (Space, 0.45f, 9.0f, 0.85f, 0.75f, 0.25f));

    v.push_back (Builder ("Mirror Lake", "Pads")
        .g ({ { "osca_shape", Sine }, { "metal", 0.3f }, { "oscb_semi", 12 }, { "oscb_shape", Sine }, { "oscb_level", 0.3f }, { "flt_cutoff", 4000 }, { "flt_env", 0.0f },
              { "flt_tube", 0.25f }, { "droplets", 4 }, { "detune", 9 }, { "spread", 1.0f }, { "lfo2_rate", 0.1f }, { "wob_amp", 0.2f }, { "wob_rate", 3 }, { "wob_damp", 0.1f },
              { "out_gain", -9.5f } })
        .env (1, 0.4f, 3.0f, 0.6f, 3.5f)
        .mod (SLfo2, DMetal, 0.2f).mod (SKey, DMetal, -0.2f)
        .chorus (0.3f, 0.2f, 0.4f).delay (d1_4D, 0.22f, 0.55f, 0.6f).reverb (Plate, 0.4f, 8.0f, 0.8f, 0.8f, 0.35f));

    // ======================================================================== STABS
    v.push_back (Builder ("Electrode", "Stabs")
        .g ({ { "osca_shape", Saw }, { "oscb_shape", Saw }, { "oscb_fine", 14 }, { "oscb_level", 0.9f }, { "flt_cutoff", 1200 }, { "flt_reso", 0.3f }, { "flt_env", 0.6f },
              { "droplets", 3 }, { "detune", 22 }, { "spread", 0.9f }, { "drive", 0.25f }, { "out_gain", -4.0f } })
        .env (1, 0.001f, 0.3f, 0.0f, 0.2f).env (2, 0.001f, 0.18f, 0.0f, 0.2f)
        .chorus (0.2f).delay (d1_8D, 0.22f, 0.4f).reverb (Plate, 0.18f, 1.6f).pulse (d1_4, 0.3f));

    v.push_back (Builder ("Flash Point", "Stabs")
        .g ({ { "osca_shape", Square }, { "oscb_shape", Saw }, { "oscb_semi", 7 }, { "oscb_level", 0.5f }, { "sheen", 0.3f }, { "flt_cutoff", 2000 }, { "flt_morph", 0.25f },
              { "flt_reso", 0.4f }, { "flt_env", 0.5f }, { "droplets", 2 }, { "detune", 12 }, { "drive", 0.4f }, { "out_gain", 2.5f } })
        .env (1, 0.001f, 0.16f, 0.0f, 0.12f).env (2, 0.001f, 0.1f, 0.0f, 0.1f)
        .delay (d1_16D, 0.25f, 0.5f, 0.6f).reverb (Plate, 0.14f, 1.2f));

    v.push_back (Builder ("Chrome Stab", "Stabs")
        .g ({ { "osca_shape", Sine }, { "metal", 0.7f }, { "oscb_semi", 12 }, { "oscb_fine", 5 }, { "flt_cutoff", 6000 }, { "flt_env", 0.2f }, { "droplets", 3 }, { "detune", 10 },
              { "spread", 0.9f }, { "split_amount", 0.5f }, { "split_time", 0.2f }, { "out_gain", 7.5f } })
        .env (1, 0.001f, 0.35f, 0.0f, 0.3f).env (2, 0.001f, 0.15f, 0.0f, 0.2f)
        .mod (SFltEnv, DMetal, 0.3f)
        .chorus (0.2f).reverb (Space, 0.25f, 2.5f, 0.6f, 0.8f));

    v.push_back (Builder ("Spark Gap", "Stabs")
        .g ({ { "osca_shape", Pulse }, { "oscb_shape", Square }, { "oscb_semi", -12 }, { "oscb_level", 0.6f }, { "noise_level", 0.1f }, { "flt_cutoff", 800 }, { "flt_reso", 0.55f },
              { "flt_env", 0.7f }, { "drive", 0.5f }, { "droplets", 2 }, { "detune", 8 }, { "out_gain", -7.5f } })
        .env (1, 0.001f, 0.2f, 0.1f, 0.1f).env (2, 0.001f, 0.09f, 0.0f, 0.1f)
        .lane ("...... 3. .... ..6.", 0.5f)
        .delay (d1_8, 0.18f, 0.35f).reverb (Plate, 0.12f, 1.0f).pulse (d1_8, 0.2f, 0.3f, 0.3f));

    // ====================================================================== UTILITY
    v.push_back ({ "Init", "Utility", {} });
    return v;
}
}

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = build();
    return presets;
}
} // namespace am
