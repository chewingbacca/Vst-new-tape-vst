// Factory presets. Values are plain parameter values; anything not listed is at its default.
#include "Presets.h"
#include "Params.h"

namespace qs
{
namespace
{
using KV = std::pair<const char*, float>;

// Choice indices, named for readability.
enum Div { d1_1, d1_2, d1_2T, d1_4D, d1_4, d1_4T, d1_8D, d1_8, d1_8T, d1_16D, d1_16, d1_16T, d1_32, d1_32T, d1_64 };
enum Per { pHalfBeat, pBeat, p2Beats, pBar, p2Bars, p4Bars, p8Bars };
enum Scl { Chromatic, Major, Minor, Dorian, Lydian, Mixolydian, Phrygian, HarmMinor, MajPent, MinPent, WholeTone, Fifths, Octaves };
enum Chd { Triad, Seventh, Ninth, Sus2, Sus4, Sixth, Power, OctaveChord };
enum Mode { Free, ScaleQ, ChordQ, ArpUp, ArpDown, ArpUpDown, ArpRandom };
enum Key { C, Cs, D, Ds, E, F, Fs, G, Gs, A, As, B };

struct Builder
{
    FactoryPreset p;
    Builder (const char* name, const char* category) { p.name = name; p.category = category; }
    Builder& g (std::initializer_list<KV> kv)
    {
        for (auto& e : kv) p.values.emplace_back (e.first, e.second);
        return *this;
    }
    /// Stream settings (1-based); switches the stream on.
    Builder& s (int stream, std::initializer_list<KV> kv)
    {
        const juce::String prefix = "s" + juce::String (stream) + "_";
        bool hasOn = false;
        for (auto& e : kv)
        {
            hasOn |= juce::String (e.first) == "on";
            p.values.emplace_back (prefix + e.first, e.second);
        }
        if (! hasOn) p.values.emplace_back (prefix + "on", 1.0f);
        return *this;
    }
    operator FactoryPreset() const { return p; }
};

std::vector<FactoryPreset> build()
{
    std::vector<FactoryPreset> v;

    // ======================================================================== FLOW
    v.push_back (Builder ("Quicksilver", "Flow")
        .g ({ { "mix", 0.72f }, { "key", C }, { "scale", MajPent }, { "chord", Triad } })
        .s (1, { { "sync", 1 }, { "division", d1_16 }, { "size", 110 }, { "shape", 0.72f }, { "pitch_mode", ArpUpDown }, { "scatter", 12 },
                 { "bubble", 0.22f }, { "glide", 35 }, { "split_amount", 0.55f }, { "split_rate", pBar }, { "split_voices", 3 },
                 { "bounce_prob", 0.18f }, { "bounce_count", 6 }, { "spread", 0.35f }, { "position", 0.12f }, { "spray", 0.05f }, { "prob", 0.9f } })
        .s (2, { { "sync", 1 }, { "division", d1_8 }, { "size", 240 }, { "shape", 0.15f }, { "pitch", 12 }, { "pitch_mode", ChordQ }, { "scatter", 7 },
                 { "spread", 0.7f }, { "level", -7 }, { "position", 0.25f }, { "glide", 90 }, { "reverse", 0.2f } })
        .s (3, { { "density", 9 }, { "size", 320 }, { "shape", 0.0f }, { "pitch", -12 }, { "level", -9 }, { "spread", 0.5f }, { "jitter", 0.8f },
                 { "position", 0.4f }, { "spray", 0.2f } })
        .g ({ { "wob_pitch", 0.22f }, { "wob_amp", 0.25f }, { "wob_rate", 5.5f }, { "tilt_pan", 0.5f }, { "tilt_pos", 0.1f },
              { "drift_depth", 0.45f }, { "drift_rate", 0.13f }, { "tilt_slosh", 0.6f } })
        .g ({ { "res_on", 1 }, { "res_mix", 0.22f }, { "res_structure", 0.55f }, { "res_ping", 0.45f }, { "res_decay", 1.2f },
              { "cho_on", 1 }, { "cho_mix", 0.3f }, { "dly_on", 1 }, { "dly_mix", 0.2f }, { "dly_time", d1_8D }, { "dly_feedback", 0.38f },
              { "rev_on", 1 }, { "rev_mix", 0.22f }, { "rev_decay", 2.2f }, { "rev_shimmer", 0.2f },
              { "pulse_on", 1 }, { "pulse_depth", 0.45f }, { "pulse_rate", d1_4 }, { "pulse_shape", 0.55f }, { "eq_tilt", 0.25f } }));

    v.push_back (Builder ("Amalgam", "Flow")
        .g ({ { "mix", 0.65f }, { "key", A }, { "scale", Dorian }, { "chord", Seventh } })
        .s (1, { { "density", 22 }, { "size", 180 }, { "shape", 0.1f }, { "jitter", 0.9f }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "glide", 220 },
                 { "glide_curve", 0.6f }, { "spread", 0.6f }, { "position", 0.3f }, { "spray", 0.25f }, { "split_amount", 0.4f }, { "split_rate", p2Bars }, { "split_voices", 4 } })
        .s (2, { { "density", 6 }, { "size", 520 }, { "shape", 0.0f }, { "pitch", -12 }, { "level", -6 }, { "jitter", 1.0f }, { "position", 0.8f }, { "spray", 0.4f }, { "reverse", 0.4f } })
        .g ({ { "wob_pitch", 0.3f }, { "wob_amp", 0.2f }, { "wob_rate", 4.0f }, { "wob_damp", 0.25f }, { "tilt_pan", 0.7f }, { "tilt_pitch", 5 }, { "tilt_pos", 0.3f },
              { "drift_depth", 0.7f }, { "drift_rate", 0.08f }, { "tilt_inertia", 0.7f }, { "tilt_slosh", 0.7f } })
        .g ({ { "cho_on", 1 }, { "cho_mix", 0.45f }, { "cho_rate", 0.25f }, { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.3f }, { "rev_decay", 4.5f },
              { "res_on", 1 }, { "res_mix", 0.18f }, { "res_structure", 0.2f }, { "res_decay", 2.5f }, { "feedback", 0.3f } }));

    v.push_back (Builder ("Viscous Flow", "Flow")
        .g ({ { "mix", 0.6f }, { "key", D }, { "scale", Lydian }, { "macro_viscosity", 0.68f } })
        .s (1, { { "density", 14 }, { "size", 260 }, { "shape", 0.05f }, { "jitter", 1.0f }, { "pitch_mode", ScaleQ }, { "scatter", 7 }, { "glide", 400 },
                 { "glide_curve", 0.8f }, { "spread", 0.8f }, { "position", 0.5f }, { "spray", 0.35f } })
        .s (2, { { "density", 10 }, { "size", 300 }, { "shape", 0.05f }, { "pitch", 7 }, { "level", -8 }, { "pitch_mode", ScaleQ }, { "scatter", 5 }, { "glide", 600 },
                 { "spread", 0.9f }, { "position", 1.2f }, { "spray", 0.4f }, { "reverse", 0.5f } })
        .g ({ { "tilt_pan", 0.8f }, { "tilt_pos", 0.5f }, { "drift_depth", 0.8f }, { "drift_rate", 0.05f }, { "tilt_inertia", 0.85f }, { "tilt_slosh", 0.5f },
              { "wob_pitch", 0.15f }, { "wob_rate", 3.0f }, { "wob_damp", 0.2f } })
        .g ({ { "cho_on", 1 }, { "cho_mix", 0.4f }, { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.35f }, { "rev_decay", 6.0f }, { "rev_shimmer", 0.25f },
              { "feedback", 0.35f }, { "eq_tilt", 0.15f } }));

    v.push_back (Builder ("Surface Tension", "Flow")
        .g ({ { "mix", 0.55f }, { "key", E }, { "scale", MinPent } })
        .s (1, { { "density", 30 }, { "size", 70 }, { "shape", 0.3f }, { "jitter", 0.6f }, { "pitch_mode", ScaleQ }, { "scatter", 3 }, { "spread", 0.4f },
                 { "position", 0.06f }, { "spray", 0.08f }, { "glide", 60 } })
        .g ({ { "wob_pitch", 0.7f }, { "wob_amp", 0.6f }, { "wob_rate", 7.5f }, { "wob_damp", 0.22f }, { "wob_sens", 0.75f }, { "tilt_pan", 0.4f },
              { "drift_depth", 0.3f }, { "drift_rate", 0.3f }, { "tilt_slosh", 0.85f }, { "tilt_inertia", 0.35f } })
        .g ({ { "cho_on", 1 }, { "cho_mix", 0.35f }, { "cho_rate", 0.8f }, { "rev_on", 1 }, { "rev_mix", 0.18f }, { "rev_decay", 1.4f }, { "eq_tilt", 0.2f } }));

    v.push_back (Builder ("Capillary", "Flow")
        .g ({ { "mix", 0.7f }, { "key", G }, { "scale", Major }, { "chord", Sus2 } })
        .s (1, { { "sync", 1 }, { "division", d1_8T }, { "size", 200 }, { "shape", 0.2f }, { "pitch_mode", ArpUp }, { "scatter", 19 }, { "glide", 160 }, { "glide_curve", -0.4f },
                 { "spread", 0.3f }, { "position", 0.2f }, { "spray", 0.1f }, { "bubble", -0.15f } })
        .s (2, { { "sync", 1 }, { "division", d1_4T }, { "size", 330 }, { "shape", 0.1f }, { "pitch", 12 }, { "pitch_mode", ArpDown }, { "scatter", 12 }, { "glide", 300 },
                 { "level", -8 }, { "spread", 0.8f }, { "position", 0.45f } })
        .g ({ { "tilt_pitch", 7 }, { "tilt_pan", 0.6f }, { "drift_depth", 0.6f }, { "drift_rate", 0.1f }, { "tilt_inertia", 0.6f }, { "tilt_slosh", 0.75f } })
        .g ({ { "dly_on", 1 }, { "dly_mix", 0.25f }, { "dly_time", d1_4T }, { "dly_feedback", 0.45f }, { "rev_on", 1 }, { "rev_mix", 0.25f }, { "rev_decay", 3.0f },
              { "cho_on", 1 }, { "cho_mix", 0.25f } }));

    v.push_back (Builder ("Tilt Table", "Flow")
        .g ({ { "mix", 0.8f }, { "key", C }, { "scale", Major }, { "tilt_x", 0.0f }, { "tilt_y", 0.0f } })
        .s (1, { { "density", 26 }, { "size", 90 }, { "shape", 0.35f }, { "jitter", 0.7f }, { "pitch_mode", ScaleQ }, { "spread", 0.15f }, { "position", 1.0f }, { "spray", 0.12f }, { "glide", 80 } })
        .g ({ { "tilt_pan", 1.0f }, { "tilt_pitch", 12 }, { "tilt_pos", 0.45f }, { "tilt_inertia", 0.55f }, { "tilt_slosh", 0.8f }, { "wob_pitch", 0.2f }, { "wob_amp", 0.2f } })
        .g ({ { "rev_on", 1 }, { "rev_mix", 0.2f }, { "cho_on", 1 }, { "cho_mix", 0.25f }, { "res_on", 1 }, { "res_mix", 0.15f }, { "res_structure", 0.6f } }));

    // ======================================================================== DROPLETS
    v.push_back (Builder ("Pipette", "Droplets")
        .g ({ { "mix", 0.6f }, { "key", C }, { "scale", MajPent } })
        .s (1, { { "sync", 1 }, { "division", d1_8 }, { "size", 45 }, { "shape", 0.85f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "scatter", 12 }, { "bubble", 0.5f },
                 { "spread", 0.7f }, { "position", 0.05f }, { "spray", 0.03f }, { "prob", 0.75f }, { "bounce_prob", 0.25f }, { "bounce_count", 5 }, { "bounce_accel", 0.7f } })
        .g ({ { "res_on", 1 }, { "res_mix", 0.3f }, { "res_structure", 0.9f }, { "res_ping", 0.7f }, { "res_decay", 0.9f }, { "res_octave", 2 },
              { "dly_on", 1 }, { "dly_mix", 0.22f }, { "dly_time", d1_8D }, { "dly_feedback", 0.4f }, { "rev_on", 1 }, { "rev_mix", 0.2f }, { "rev_decay", 1.8f } }));

    v.push_back (Builder ("Bead Chain", "Droplets")
        .g ({ { "mix", 0.65f }, { "key", F }, { "scale", Major }, { "chord", Sixth } })
        .s (1, { { "sync", 1 }, { "division", d1_16 }, { "size", 60 }, { "shape", 0.8f }, { "pitch_mode", ArpUp }, { "scatter", 24 }, { "bubble", 0.3f }, { "spread", 0.5f },
                 { "position", 0.08f }, { "prob", 0.85f }, { "glide", 20 } })
        .s (2, { { "sync", 1 }, { "division", d1_16 }, { "swing", 0.0f }, { "size", 50 }, { "shape", 0.9f }, { "pitch", 12 }, { "pitch_mode", ArpDown }, { "scatter", 12 },
                 { "level", -6 }, { "spread", 0.9f }, { "position", 0.2f }, { "prob", 0.5f }, { "bubble", -0.3f } })
        .g ({ { "dly_on", 1 }, { "dly_mix", 0.25f }, { "dly_time", d1_16D }, { "dly_feedback", 0.5f }, { "dly_tone", 0.8f }, { "rev_on", 1 }, { "rev_mix", 0.18f },
              { "cho_on", 1 }, { "cho_mix", 0.2f }, { "eq_tilt", 0.3f } }));

    v.push_back (Builder ("Titration", "Droplets")
        .g ({ { "mix", 0.5f }, { "key", D }, { "scale", Dorian } })
        .s (1, { { "sync", 1 }, { "division", d1_4 }, { "size", 80 }, { "shape", 0.8f }, { "pitch", 7 }, { "pitch_mode", ScaleQ }, { "scatter", 9 }, { "bubble", 0.6f },
                 { "spread", 0.6f }, { "position", 0.1f }, { "bounce_prob", 1.0f }, { "bounce_count", 9 }, { "bounce_accel", 0.85f }, { "bounce_decay", 0.8f } })
        .g ({ { "res_on", 1 }, { "res_mix", 0.25f }, { "res_structure", 1.0f }, { "res_ping", 0.8f }, { "res_decay", 1.5f }, { "res_octave", 2 },
              { "rev_on", 1 }, { "rev_mix", 0.28f }, { "rev_decay", 2.5f }, { "rev_bright", 0.85f } }));

    v.push_back (Builder ("Condensate", "Droplets")
        .g ({ { "mix", 0.55f }, { "key", A }, { "scale", MinPent } })
        .s (1, { { "density", 7 }, { "size", 35 }, { "shape", 0.9f }, { "jitter", 1.0f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "scatter", 17 }, { "bubble", 0.45f },
                 { "spread", 1.0f }, { "position", 0.3f }, { "spray", 0.5f } })
        .s (2, { { "density", 4 }, { "size", 60 }, { "shape", 0.85f }, { "jitter", 1.0f }, { "pitch", 24 }, { "pitch_mode", ScaleQ }, { "scatter", 7 }, { "bubble", 0.7f },
                 { "level", -8 }, { "spread", 1.0f }, { "position", 0.8f }, { "spray", 0.6f }, { "bounce_prob", 0.35f }, { "bounce_count", 7 } })
        .g ({ { "dly_on", 1 }, { "dly_mix", 0.3f }, { "dly_time", d1_8T }, { "dly_feedback", 0.55f }, { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.3f }, { "rev_decay", 5.0f },
              { "res_on", 1 }, { "res_mix", 0.2f }, { "res_structure", 0.8f }, { "res_ping", 0.5f }, { "res_octave", 2 } }));

    v.push_back (Builder ("Mercury Rain", "Droplets")
        .g ({ { "mix", 0.7f }, { "key", E }, { "scale", Minor }, { "chord", Ninth } })
        .s (1, { { "density", 16 }, { "size", 55 }, { "shape", 0.75f }, { "jitter", 1.0f }, { "pitch", 12 }, { "pitch_mode", ChordQ }, { "scatter", 19 }, { "bubble", -0.35f },
                 { "spread", 1.0f }, { "position", 0.4f }, { "spray", 0.45f }, { "split_amount", 0.5f }, { "split_rate", p2Beats }, { "split_voices", 3 } })
        .s (2, { { "density", 9 }, { "size", 90 }, { "shape", 0.7f }, { "jitter", 1.0f }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "bubble", -0.5f }, { "level", -5 },
                 { "spread", 0.8f }, { "position", 0.9f }, { "spray", 0.5f }, { "bounce_prob", 0.3f }, { "bounce_accel", 0.5f } })
        .g ({ { "wob_pitch", 0.2f }, { "wob_amp", 0.3f }, { "dly_on", 1 }, { "dly_mix", 0.2f }, { "dly_time", d1_8D }, { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.3f },
              { "rev_decay", 4.0f }, { "cho_on", 1 }, { "cho_mix", 0.3f } }));

    v.push_back (Builder ("Micro Dose", "Droplets")
        .g ({ { "mix", 0.45f }, { "key", C }, { "scale", Major } })
        .s (1, { { "sync", 1 }, { "division", d1_32 }, { "size", 14 }, { "shape", 0.6f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "scatter", 5 }, { "spread", 0.9f },
                 { "position", 0.03f }, { "prob", 0.45f }, { "bubble", 0.2f } })
        .g ({ { "res_on", 1 }, { "res_mix", 0.35f }, { "res_structure", 0.75f }, { "res_ping", 0.6f }, { "res_decay", 0.6f }, { "res_octave", 2 },
              { "rev_on", 1 }, { "rev_mix", 0.15f }, { "rev_decay", 1.2f }, { "eq_tilt", 0.3f } }));

    // ======================================================================== RHYTHM
    v.push_back (Builder ("Centrifuge", "Rhythm")
        .g ({ { "mix", 0.8f }, { "key", A }, { "scale", MinPent }, { "chord", Seventh } })
        .s (1, { { "sync", 1 }, { "division", d1_16 }, { "size", 95 }, { "shape", 0.65f }, { "pitch_mode", ArpUp }, { "scatter", 12 }, { "spread", 0.3f }, { "position", 0.25f },
                 { "glide", 25 }, { "split_amount", 0.7f }, { "split_rate", pBar }, { "split_voices", 4 } })
        .s (2, { { "sync", 1 }, { "division", d1_8D }, { "size", 140 }, { "shape", 0.55f }, { "pitch", 12 }, { "pitch_mode", ArpRandom }, { "scatter", 12 }, { "level", -6 },
                 { "spread", 0.8f }, { "position", 0.5f }, { "reverse", 0.3f } })
        .s (3, { { "sync", 1 }, { "division", d1_4 }, { "size", 220 }, { "shape", 0.3f }, { "pitch", -12 }, { "pitch_mode", ChordQ }, { "level", -7 }, { "spread", 0.2f },
                 { "position", 0.5f }, { "bounce_prob", 0.4f }, { "bounce_count", 4 }, { "bounce_accel", 0.0f } })
        .g ({ { "pulse_on", 1 }, { "pulse_depth", 0.7f }, { "pulse_rate", d1_4 }, { "pulse_shape", 0.45f }, { "dly_on", 1 }, { "dly_mix", 0.18f }, { "dly_time", d1_8D },
              { "rev_on", 1 }, { "rev_mix", 0.16f }, { "rev_decay", 1.6f }, { "cho_on", 1 }, { "cho_mix", 0.25f }, { "eq_tilt", 0.2f } }));

    v.push_back (Builder ("Catalyst", "Rhythm")
        .g ({ { "mix", 0.75f }, { "key", D }, { "scale", Minor } })
        .s (1, { { "sync", 1 }, { "division", d1_16 }, { "swing", 0.33f }, { "size", 70 }, { "shape", 0.8f }, { "pitch_mode", ScaleQ }, { "scatter", 0 }, { "spread", 0.2f },
                 { "position", 0.5f }, { "prob", 0.8f }, { "bounce_prob", 0.3f }, { "bounce_count", 4 }, { "bounce_accel", 0.0f }, { "bounce_decay", 0.85f } })
        .s (2, { { "sync", 1 }, { "division", d1_8 }, { "swing", 0.33f }, { "size", 120 }, { "shape", 0.7f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "scatter", 7 }, { "level", -7 },
                 { "spread", 0.9f }, { "position", 0.25f }, { "prob", 0.6f }, { "reverse", 0.5f } })
        .g ({ { "pulse_on", 1 }, { "pulse_depth", 0.55f }, { "pulse_rate", d1_4 }, { "pulse_shape", 0.6f }, { "dly_on", 1 }, { "dly_mix", 0.22f }, { "dly_time", d1_8 }, { "dly_feedback", 0.35f },
              { "rev_on", 1 }, { "rev_mix", 0.14f }, { "rev_decay", 1.2f } }));

    v.push_back (Builder ("Half-Life", "Rhythm")
        .g ({ { "mix", 0.7f }, { "key", C }, { "scale", Dorian } })
        .s (1, { { "sync", 1 }, { "division", d1_2 }, { "size", 130 }, { "shape", 0.75f }, { "pitch_mode", ScaleQ }, { "scatter", 5 }, { "spread", 0.5f }, { "position", 0.15f },
                 { "bounce_prob", 1.0f }, { "bounce_count", 12 }, { "bounce_accel", 0.75f }, { "bounce_decay", 0.82f } })
        .s (2, { { "sync", 1 }, { "division", d1_2 }, { "swing", 1.0f }, { "size", 130 }, { "shape", 0.75f }, { "pitch", 7 }, { "pitch_mode", ScaleQ }, { "scatter", 5 }, { "level", -4 },
                 { "spread", 0.9f }, { "position", 0.4f }, { "bounce_prob", 1.0f }, { "bounce_count", 8 }, { "bounce_accel", -0.6f }, { "bounce_decay", 0.8f } })
        .g ({ { "rev_on", 1 }, { "rev_mix", 0.22f }, { "rev_decay", 2.0f }, { "dly_on", 1 }, { "dly_mix", 0.15f }, { "dly_time", d1_4 }, { "res_on", 1 }, { "res_mix", 0.18f },
              { "res_structure", 0.8f }, { "res_ping", 0.5f } }));

    v.push_back (Builder ("Reagent Sixteen", "Rhythm")
        .g ({ { "mix", 1.0f }, { "key", G }, { "scale", MajPent }, { "chord", Sus2 } })
        .s (1, { { "sync", 1 }, { "division", d1_16 }, { "size", 105 }, { "shape", 0.6f }, { "pitch_mode", ArpUpDown }, { "scatter", 24 }, { "spread", 0.4f }, { "position", 0.125f },
                 { "glide", 18 }, { "bubble", 0.15f } })
        .s (2, { { "sync", 1 }, { "division", d1_16 }, { "size", 105 }, { "shape", 0.6f }, { "pitch", 7 }, { "pitch_mode", ArpDown }, { "scatter", 12 }, { "level", -8 },
                 { "spread", 0.9f }, { "position", 0.375f }, { "prob", 0.6f } })
        .g ({ { "pulse_on", 1 }, { "pulse_depth", 0.6f }, { "pulse_rate", d1_4 }, { "dly_on", 1 }, { "dly_mix", 0.2f }, { "dly_time", d1_8D }, { "dly_feedback", 0.45f },
              { "rev_on", 1 }, { "rev_mix", 0.18f }, { "rev_decay", 1.8f }, { "cho_on", 1 }, { "cho_mix", 0.3f }, { "eq_tilt", 0.25f }, { "width", 1.2f } }));

    v.push_back (Builder ("Bunsen Bounce", "Rhythm")
        .g ({ { "mix", 0.7f }, { "key", E }, { "scale", MinPent } })
        .s (1, { { "sync", 1 }, { "division", d1_4 }, { "size", 100 }, { "shape", 0.85f }, { "pitch_mode", ScaleQ }, { "scatter", 12 }, { "spread", 0.6f }, { "position", 0.02f },
                 { "bounce_prob", 0.9f }, { "bounce_count", 10 }, { "bounce_accel", 0.8f }, { "bounce_decay", 0.78f }, { "bubble", 0.25f } })
        .s (2, { { "sync", 1 }, { "division", d1_8 }, { "swing", 0.0f }, { "size", 60 }, { "shape", 0.9f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "scatter", 7 }, { "level", -9 },
                 { "spread", 1.0f }, { "position", 0.3f }, { "prob", 0.4f }, { "bounce_prob", 0.5f }, { "bounce_count", 5 }, { "bounce_accel", -0.5f } })
        .g ({ { "wob_pitch", 0.35f }, { "wob_amp", 0.35f }, { "wob_rate", 8.0f }, { "pulse_on", 1 }, { "pulse_depth", 0.35f }, { "rev_on", 1 }, { "rev_mix", 0.2f },
              { "dly_on", 1 }, { "dly_mix", 0.16f }, { "dly_time", d1_8 } }));

    v.push_back (Builder ("Isotope Hop", "Rhythm")
        .g ({ { "mix", 0.85f }, { "key", F }, { "scale", Lydian }, { "chord", Seventh } })
        .s (1, { { "sync", 1 }, { "division", d1_8 }, { "size", 190 }, { "shape", 0.45f }, { "pitch_mode", ArpRandom }, { "scatter", 12 }, { "spread", 0.5f }, { "position", 0.5f },
                 { "glide", 70 }, { "glide_curve", 0.7f }, { "split_amount", 0.85f }, { "split_rate", p2Beats }, { "split_voices", 3 } })
        .s (2, { { "sync", 1 }, { "division", d1_16T }, { "size", 50 }, { "shape", 0.85f }, { "pitch", 12 }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "level", -8 },
                 { "spread", 1.0f }, { "position", 0.1f }, { "prob", 0.35f } })
        .g ({ { "pulse_on", 1 }, { "pulse_depth", 0.5f }, { "pulse_rate", d1_8 }, { "pulse_shape", 0.7f }, { "rev_on", 1 }, { "rev_mix", 0.2f }, { "cho_on", 1 }, { "cho_mix", 0.35f },
              { "dly_on", 1 }, { "dly_mix", 0.15f }, { "dly_time", d1_4 } }));

    v.push_back (Builder ("Stir Plate", "Rhythm")
        .g ({ { "mix", 0.6f }, { "key", C }, { "scale", Minor } })
        .s (1, { { "sync", 1 }, { "division", d1_16 }, { "size", 125 }, { "shape", 0.5f }, { "pitch_mode", Free }, { "spread", 0.25f }, { "position", 0.5f }, { "spray", 0.0f },
                 { "reverse", 0.35f }, { "prob", 0.9f } })
        .g ({ { "tilt_pos", 0.4f }, { "tilt_pan", 0.6f }, { "drift_depth", 0.8f }, { "drift_rate", 0.25f }, { "pulse_on", 1 }, { "pulse_depth", 0.5f }, { "pulse_rate", d1_8 },
              { "dly_on", 1 }, { "dly_mix", 0.2f }, { "dly_time", d1_16D }, { "dly_feedback", 0.5f }, { "rev_on", 1 }, { "rev_mix", 0.12f } }));

    v.push_back (Builder ("Peristaltic Pump", "Rhythm")
        .g ({ { "mix", 1.0f }, { "key", C }, { "scale", Major } })
        .s (1, { { "density", 60 }, { "size", 120 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "spread", 0.3f }, { "position", 0.03f }, { "spray", 0.02f } })
        .g ({ { "pulse_on", 1 }, { "pulse_depth", 0.85f }, { "pulse_rate", d1_4 }, { "pulse_shape", 0.4f }, { "cho_on", 1 }, { "cho_mix", 0.3f }, { "rev_on", 1 }, { "rev_mix", 0.15f } }));

    // ======================================================================== CHROME
    v.push_back (Builder ("Chrome Bath", "Chrome")
        .g ({ { "mix", 0.6f }, { "key", C }, { "scale", Major }, { "chord", Ninth }, { "macro_chrome", 0.62f } })
        .s (1, { { "density", 28 }, { "size", 120 }, { "shape", 0.2f }, { "jitter", 0.9f }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "spread", 0.7f }, { "position", 0.15f }, { "spray", 0.15f } })
        .s (2, { { "density", 14 }, { "size", 160 }, { "shape", 0.2f }, { "jitter", 0.9f }, { "pitch", 12 }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "level", -6 }, { "spread", 1.0f },
                 { "position", 0.35f }, { "spray", 0.25f } })
        .g ({ { "res_on", 1 }, { "res_mix", 0.4f }, { "res_decay", 3.0f }, { "res_bright", 0.85f }, { "res_structure", 0.35f }, { "cho_on", 1 }, { "cho_mix", 0.4f },
              { "rev_on", 1 }, { "rev_mix", 0.25f }, { "rev_decay", 3.0f }, { "rev_bright", 0.9f }, { "rev_shimmer", 0.35f } }));

    v.push_back (Builder ("Test Tube Choir", "Chrome")
        .g ({ { "mix", 0.65f }, { "key", D }, { "scale", MajPent }, { "chord", Sixth } })
        .s (1, { { "sync", 1 }, { "division", d1_8 }, { "size", 40 }, { "shape", 0.95f }, { "pitch_mode", ArpRandom }, { "scatter", 12 }, { "spread", 0.8f }, { "position", 0.06f }, { "prob", 0.7f } })
        .g ({ { "res_on", 1 }, { "res_mix", 0.7f }, { "res_decay", 2.2f }, { "res_bright", 0.8f }, { "res_structure", 1.0f }, { "res_ping", 1.0f }, { "res_octave", 1 },
              { "rev_on", 1 }, { "rev_mix", 0.3f }, { "rev_decay", 3.0f }, { "dly_on", 1 }, { "dly_mix", 0.18f }, { "dly_time", d1_4T }, { "eq_tilt", 0.15f } }));

    v.push_back (Builder ("Glassware", "Chrome")
        .g ({ { "mix", 0.5f }, { "key", A }, { "scale", Lydian }, { "chord", Sus2 } })
        .s (1, { { "density", 10 }, { "size", 25 }, { "shape", 1.0f }, { "jitter", 1.0f }, { "pitch", 12 }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "spread", 1.0f },
                 { "position", 0.2f }, { "spray", 0.3f }, { "bounce_prob", 0.2f }, { "bounce_count", 4 } })
        .g ({ { "res_on", 1 }, { "res_mix", 0.6f }, { "res_decay", 1.0f }, { "res_bright", 1.0f }, { "res_structure", 0.9f }, { "res_ping", 0.9f }, { "res_octave", 2 },
              { "rev_on", 1 }, { "rev_mix", 0.25f }, { "rev_decay", 1.5f }, { "rev_bright", 1.0f }, { "cho_on", 1 }, { "cho_mix", 0.2f } }));

    v.push_back (Builder ("Electroplate", "Chrome")
        .g ({ { "mix", 0.7f }, { "key", E }, { "scale", Minor }, { "chord", Power } })
        .s (1, { { "density", 45 }, { "size", 60 }, { "shape", 0.4f }, { "jitter", 0.2f }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "spread", 0.5f }, { "position", 0.04f }, { "spray", 0.02f } })
        .g ({ { "res_on", 1 }, { "res_mix", 0.55f }, { "res_decay", 0.5f }, { "res_bright", 0.9f }, { "res_structure", 0.0f }, { "res_octave", 0 },
              { "cho_on", 1 }, { "cho_mix", 0.5f }, { "cho_rate", 1.2f }, { "cho_depth", 0.6f }, { "pulse_on", 1 }, { "pulse_depth", 0.4f }, { "pulse_rate", d1_8 },
              { "eq_tilt", 0.35f }, { "width", 1.3f } }));

    v.push_back (Builder ("Alloy", "Chrome")
        .g ({ { "mix", 0.6f }, { "key", G }, { "scale", Mixolydian }, { "chord", Seventh } })
        .s (1, { { "sync", 1 }, { "division", d1_8 }, { "size", 170 }, { "shape", 0.3f }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "spread", 0.6f }, { "position", 0.25f },
                 { "split_amount", 0.6f }, { "split_rate", pBar }, { "split_voices", 5 } })
        .g ({ { "res_on", 1 }, { "res_mix", 0.45f }, { "res_decay", 4.0f }, { "res_bright", 0.75f }, { "res_structure", 0.5f }, { "res_ping", 0.4f },
              { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.25f }, { "rev_decay", 4.0f }, { "cho_on", 1 }, { "cho_mix", 0.3f } }));

    // ======================================================================== SHIMMER
    v.push_back (Builder ("Meniscus", "Shimmer")
        .g ({ { "mix", 0.3f }, { "key", C }, { "scale", Octaves } })
        .s (1, { { "density", 24 }, { "size", 140 }, { "shape", 0.05f }, { "jitter", 1.0f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "spread", 0.9f }, { "position", 0.08f }, { "spray", 0.1f } })
        .g ({ { "cho_on", 1 }, { "cho_mix", 0.3f }, { "rev_on", 1 }, { "rev_mix", 0.3f }, { "rev_decay", 2.4f }, { "rev_bright", 0.9f }, { "eq_tilt", 0.3f } }));

    v.push_back (Builder ("Silver Nitrate", "Shimmer")
        .g ({ { "mix", 0.35f }, { "key", C }, { "scale", Fifths } })
        .s (1, { { "density", 18 }, { "size", 200 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "scatter", 7 }, { "spread", 1.0f }, { "position", 0.1f }, { "spray", 0.2f } })
        .s (2, { { "density", 10 }, { "size", 260 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "pitch", 24 }, { "pitch_mode", ScaleQ }, { "level", -10 }, { "spread", 1.0f }, { "position", 0.2f }, { "spray", 0.3f } })
        .g ({ { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.4f }, { "rev_decay", 5.0f }, { "rev_shimmer", 0.5f }, { "rev_bright", 0.85f }, { "cho_on", 1 }, { "cho_mix", 0.25f } }));

    v.push_back (Builder ("Thin Film", "Shimmer")
        .g ({ { "mix", 0.4f }, { "key", C }, { "scale", Chromatic } })
        .s (1, { { "density", 50 }, { "size", 45 }, { "shape", 0.1f }, { "jitter", 0.8f }, { "pitch_mode", Free }, { "scatter", 0.12f }, { "spread", 1.0f }, { "position", 0.02f }, { "spray", 0.05f } })
        .g ({ { "cho_on", 1 }, { "cho_mix", 0.5f }, { "cho_rate", 0.3f }, { "cho_depth", 0.5f }, { "width", 1.4f }, { "eq_tilt", 0.2f }, { "rev_on", 1 }, { "rev_mix", 0.1f }, { "rev_decay", 1.0f } }));

    v.push_back (Builder ("Distilled", "Shimmer")
        .g ({ { "mix", 0.25f }, { "key", C }, { "scale", Octaves } })
        .s (1, { { "sync", 1 }, { "division", d1_8 }, { "size", 220 }, { "shape", 0.1f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "spread", 0.8f }, { "position", 0.25f }, { "reverse", 1.0f } })
        .g ({ { "rev_on", 1 }, { "rev_mix", 0.35f }, { "rev_decay", 2.0f }, { "dly_on", 1 }, { "dly_mix", 0.15f }, { "dly_time", d1_4 }, { "pulse_on", 1 }, { "pulse_depth", 0.3f } }));

    v.push_back (Builder ("Vapor Trace", "Shimmer")
        .g ({ { "mix", 0.4f }, { "key", D }, { "scale", MajPent } })
        .s (1, { { "density", 12 }, { "size", 300 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "scatter", 12 }, { "spread", 1.0f }, { "position", 0.6f },
                 { "spray", 0.5f }, { "reverse", 0.6f }, { "glide", 250 } })
        .g ({ { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.45f }, { "rev_decay", 7.0f }, { "rev_shimmer", 0.3f }, { "dly_on", 1 }, { "dly_mix", 0.2f }, { "dly_time", d1_4D },
              { "dly_feedback", 0.5f }, { "feedback", 0.25f }, { "eq_tilt", 0.2f } }));

    // ======================================================================== SPACE
    v.push_back (Builder ("Cryo Chamber", "Space")
        .g ({ { "mix", 0.75f }, { "key", A }, { "scale", Minor }, { "chord", Ninth } })
        .s (1, { { "density", 8 }, { "size", 700 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "spread", 1.0f }, { "position", 1.5f }, { "spray", 0.7f },
                 { "reverse", 0.5f }, { "glide", 800 } })
        .s (2, { { "density", 5 }, { "size", 900 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "pitch", 12 }, { "pitch_mode", ChordQ }, { "scatter", 7 }, { "level", -6 }, { "spread", 1.0f },
                 { "position", 3.0f }, { "spray", 0.8f }, { "reverse", 0.5f } })
        .s (3, { { "density", 4 }, { "size", 900 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "pitch", -12 }, { "level", -5 }, { "spread", 0.6f }, { "position", 2.0f }, { "spray", 0.8f } })
        .g ({ { "feedback", 0.5f }, { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.55f }, { "rev_decay", 12.0f }, { "rev_size", 0.9f }, { "rev_shimmer", 0.4f }, { "rev_bright", 0.6f },
              { "cho_on", 1 }, { "cho_mix", 0.35f }, { "cho_rate", 0.15f }, { "drift_depth", 0.5f }, { "drift_rate", 0.04f }, { "tilt_pan", 0.5f }, { "tilt_pos", 0.4f } }));

    v.push_back (Builder ("Clean Room", "Space")
        .g ({ { "mix", 0.35f }, { "key", C }, { "scale", Major } })
        .s (1, { { "density", 20 }, { "size", 100 }, { "shape", 0.1f }, { "jitter", 1.0f }, { "spread", 0.8f }, { "position", 0.05f }, { "spray", 0.1f } })
        .g ({ { "rev_on", 1 }, { "rev_mode", 0 }, { "rev_mix", 0.6f }, { "rev_decay", 1.6f }, { "rev_size", 0.4f }, { "rev_bright", 1.0f }, { "eq_tilt", 0.25f }, { "width", 1.2f } }));

    v.push_back (Builder ("Noble Gas", "Space")
        .g ({ { "mix", 0.6f }, { "key", F }, { "scale", Lydian }, { "chord", Sus2 } })
        .s (1, { { "density", 14 }, { "size", 420 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "pitch", 12 }, { "pitch_mode", ChordQ }, { "scatter", 12 }, { "spread", 1.0f }, { "position", 0.8f },
                 { "spray", 0.6f }, { "glide", 500 }, { "split_amount", 0.5f }, { "split_rate", p4Bars }, { "split_voices", 5 } })
        .s (2, { { "density", 7 }, { "size", 600 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "pitch_mode", ChordQ }, { "scatter", 5 }, { "level", -4 }, { "spread", 0.8f }, { "position", 1.6f }, { "spray", 0.6f } })
        .g ({ { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.5f }, { "rev_decay", 9.0f }, { "rev_shimmer", 0.6f }, { "rev_size", 0.8f }, { "dly_on", 1 }, { "dly_mix", 0.2f },
              { "dly_time", d1_2T }, { "dly_feedback", 0.55f }, { "feedback", 0.3f }, { "res_on", 1 }, { "res_mix", 0.2f }, { "res_decay", 6.0f }, { "res_structure", 0.15f } }));

    v.push_back (Builder ("Supercooled", "Space")
        .g ({ { "mix", 0.8f }, { "key", E }, { "scale", MinPent }, { "macro_viscosity", 0.75f } })
        .s (1, { { "density", 10 }, { "size", 250 }, { "shape", 0.0f }, { "jitter", 1.0f }, { "pitch_mode", ScaleQ }, { "scatter", 12 }, { "spread", 1.0f }, { "position", 2.0f }, { "spray", 1.0f },
                 { "reverse", 0.5f }, { "glide", 300 } })
        .s (2, { { "sync", 1 }, { "division", d1_4 }, { "size", 60 }, { "shape", 0.9f }, { "pitch", 24 }, { "pitch_mode", ScaleQ }, { "scatter", 12 }, { "level", -10 }, { "spread", 1.0f },
                 { "position", 1.0f }, { "spray", 0.8f }, { "prob", 0.5f }, { "bubble", 0.4f } })
        .g ({ { "feedback", 0.6f }, { "rev_on", 1 }, { "rev_mode", 1 }, { "rev_mix", 0.45f }, { "rev_decay", 8.0f }, { "rev_shimmer", 0.3f }, { "dly_on", 1 }, { "dly_mix", 0.25f },
              { "dly_time", d1_4D }, { "dly_feedback", 0.6f }, { "wob_pitch", 0.15f }, { "wob_rate", 2.5f }, { "wob_damp", 0.1f } }));

    // ======================================================================== UTILITY
    v.push_back (Builder ("Litmus", "Utility")       // obvious, simple: one tempo-synced pitched stream
        .g ({ { "mix", 0.5f }, { "key", C }, { "scale", Major } })
        .s (1, { { "sync", 1 }, { "division", d1_8 }, { "size", 120 }, { "shape", 0.5f }, { "pitch", 12 }, { "pitch_mode", ScaleQ }, { "spread", 0.5f }, { "position", 0.25f } }));

    v.push_back (Builder ("Frozen Sample", "Utility")  // hit Freeze and play the buffer with Tilt
        .g ({ { "mix", 1.0f }, { "key", C }, { "scale", Major }, { "freeze", 0 } })
        .s (1, { { "density", 30 }, { "size", 140 }, { "shape", 0.1f }, { "jitter", 0.9f }, { "pitch_mode", ScaleQ }, { "spread", 0.6f }, { "position", 1.0f }, { "spray", 0.06f } })
        .g ({ { "tilt_pos", 0.5f }, { "tilt_pitch", 12 }, { "tilt_pan", 0.5f }, { "tilt_inertia", 0.45f }, { "tilt_slosh", 0.6f }, { "rev_on", 1 }, { "rev_mix", 0.2f } }));

    v.push_back (Builder ("Init", "Utility"));
    return v;
}
} // namespace

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = build();
    return presets;
}
} // namespace qs
