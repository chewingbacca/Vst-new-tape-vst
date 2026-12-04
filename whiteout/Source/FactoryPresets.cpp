// The factory bank. Lanes are written as 16-character strings:
//   arp   . rest   x note   u octave up   d octave down   r ratchet (two hits)
//   gate  . shut   x open   h open for the first half of the step
#include "Presets.h"
#include "Params.h"

namespace wo
{
namespace
{
enum Div { D4 = 4, D8d = 6, D8 = 7, D8t = 8, D16 = 10, D16t = 11, D32 = 12 };
enum { Saw = 0, Pulse = 1, Chip = 2, Low = 0, High = 1, Band = 2, Warm = 0, Hard = 1, Fold = 2, Poly = 0, Mono = 1,
       Up = 0, Down = 1, UpDown = 2, Random = 3, Played = 4, Chord = 5 };

struct B
{
    FactoryPreset p;
    B (const char* name, const char* category, float gain) { p.name = name; p.category = category; p.values.push_back ({ "out_gain", gain }); }
    B& s (const char* id, float v) { p.values.push_back ({ id, v }); return *this; }
    B& g (std::initializer_list<std::pair<const char*, float>> vs) { for (auto& v : vs) s (v.first, v.second); return *this; }
    B& lane (int l, const char* str, const char* symbols)
    {
        const juce::String t (str), sym (symbols);
        for (int i = 0; i < kSteps; ++i) p.values.push_back ({ laneParamId (l, i), (float) (i < t.length() ? juce::jmax (0, sym.indexOfChar (t[i])) : 0) });
        return *this;
    }
    B& osc (int wave, int octave, float detune, float width, float layer, float sub, int mode = Poly)
    { return g ({ { "osc_wave", (float) wave }, { "osc_octave", (float) (octave + 2) }, { "osc_detune", detune }, { "osc_width", width }, { "osc_layer", layer }, { "osc_sub", sub }, { "voice_mode", (float) mode } }); }
    B& flt (int type, float cutoff, float reso, float env, float decay) { return g ({ { "flt_type", (float) type }, { "flt_cutoff", cutoff }, { "flt_reso", reso }, { "flt_env", env }, { "flt_decay", decay } }); }
    B& amp (float a, float d, float su, float r) { return g ({ { "amp_attack", a }, { "amp_decay", d }, { "amp_sustain", su }, { "amp_release", r } }); }
    B& arp (int mode, int div, int oct, float gate, float glitch, const char* pattern = "xxxxxxxxxxxxxxxx")
    { return lane (LaneArp, pattern, ".xudr").g ({ { "arp_on", 1 }, { "arp_mode", (float) mode }, { "arp_div", (float) div }, { "arp_oct", (float) oct }, { "arp_gate", gate }, { "arp_glitch", glitch } }); }
    B& echo (float mix, int div, float fb) { return g ({ { "echo_on", mix > 0 ? 1.0f : 0.0f }, { "echo_mix", mix }, { "echo_div", (float) div }, { "echo_fb", fb } }); }
    B& verb (float mix, float decay, float size = 0.7f, float shimmer = 0.0f) { return g ({ { "rev_on", mix > 0 ? 1.0f : 0.0f }, { "rev_mix", mix }, { "rev_decay", decay }, { "rev_size", size }, { "rev_shimmer", shimmer } }); }
    B& pump (float amt, int div = D4, float release = 0.5f) { return g ({ { "pump_amt", amt }, { "pump_div", (float) div }, { "pump_shape", release } }); }
    B& gate (const char* pattern, int div = D16, float depth = 1.0f, float smooth = 0.2f)
    { return lane (LaneGate, pattern, ".xh").g ({ { "gate_on", 1 }, { "gate_div", (float) div }, { "gate_depth", depth }, { "gate_smooth", smooth } }); }
    B& blow (int type, float drive, float tone, float squash, float bits = 0.0f, float rate = 0.0f)
    { return g ({ { "blow_type", (float) type }, { "blow_drive", drive }, { "blow_tone", tone }, { "squash", squash }, { "crush_bits", bits }, { "crush_rate", rate } }); }
};

std::vector<FactoryPreset> build()
{
    std::vector<B> v;

    // ================================================================= LEADS: wide saws, drowned, pumped, blown out
    v.push_back (B ("Whiteout", "Leads", -7.4f).osc (Saw, 0, 0.6f, 0.9f, 0.3f, 0.2f).flt (Low, 7000, 0.15f, 0.2f, 0.3f).amp (0.003f, 0.5f, 0.75f, 0.35f)
        .echo (0.28f, D8d, 0.5f).verb (0.4f, 4.0f).pump (0.7f).blow (Warm, 0.55f, 0.75f, 0.5f).s ("chorus", 0.35f));
    v.push_back (B ("Snowblind", "Leads", -6).osc (Saw, 0, 0.75f, 1.0f, 0.4f, 0.1f).flt (Low, 9000, 0.1f, 0.1f, 0.3f).amp (0.005f, 0.6f, 0.8f, 0.5f)
        .echo (0.3f, D8, 0.55f).verb (0.5f, 5.5f, 0.8f).pump (0.85f, D4, 0.6f).blow (Hard, 0.6f, 0.7f, 0.6f).s ("chorus", 0.4f));
    v.push_back (B ("Frost Bite", "Leads", -5.4f).osc (Saw, 0, 0.45f, 0.8f, 0.5f, 0.0f, Mono).flt (Low, 6000, 0.25f, 0.4f, 0.2f).amp (0.002f, 0.3f, 0.7f, 0.2f)
        .echo (0.3f, D8d, 0.5f).verb (0.3f, 3.0f).pump (0.6f).blow (Warm, 0.7f, 0.8f, 0.45f).g ({ { "glide", 0.06f }, { "chorus", 0.25f } }));
    v.push_back (B ("Pink Static", "Leads", -6.9f).osc (Saw, 0, 0.55f, 0.9f, 0.3f, 0.2f).flt (Low, 8000, 0.15f, 0.2f, 0.3f).amp (0.003f, 0.5f, 0.7f, 0.35f)
        .echo (0.25f, D8d, 0.5f).verb (0.35f, 3.5f).pump (0.7f).blow (Hard, 0.5f, 0.7f, 0.5f, 0.45f, 0.3f).s ("osc_noise", 0.1f));
    v.push_back (B ("Glass Teeth", "Leads", -3.3f).osc (Pulse, 0, 0.35f, 0.8f, 0.3f, 0.0f, Mono).flt (Low, 5000, 0.35f, 0.5f, 0.15f).amp (0.002f, 0.25f, 0.6f, 0.2f)
        .echo (0.3f, D16, 0.55f).verb (0.3f, 2.5f).pump (0.5f).blow (Fold, 0.4f, 0.8f, 0.5f).g ({ { "osc_pw", 0.3f }, { "glide", 0.04f } }));
    v.push_back (B ("Siren Milk", "Leads", -5.4f).osc (Saw, 1, 0.5f, 0.9f, 0.0f, 0.3f, Mono).flt (Low, 7000, 0.2f, 0.0f, 0.3f).amp (0.02f, 0.5f, 0.85f, 0.5f)
        .echo (0.35f, D4, 0.5f).verb (0.5f, 6.0f, 0.9f, 0.2f).pump (0.6f).blow (Warm, 0.45f, 0.7f, 0.55f).g ({ { "glide", 0.18f }, { "drift", 0.4f } }));
    v.push_back (B ("Bloghouse", "Leads", -5.6f).osc (Pulse, 0, 0.5f, 0.9f, 0.2f, 0.3f).flt (Low, 4000, 0.3f, 0.5f, 0.2f).amp (0.002f, 0.3f, 0.6f, 0.25f)
        .echo (0.2f, D8, 0.4f).verb (0.25f, 2.0f, 0.5f).pump (0.8f, D4, 0.4f).blow (Hard, 0.7f, 0.65f, 0.6f, 0.2f, 0.15f));
    v.push_back (B ("Angel Number", "Leads", -5.8f).osc (Saw, 0, 0.65f, 1.0f, 0.5f, 0.0f).flt (High, 400, 0.1f, 0.0f, 0.3f).amp (0.01f, 0.6f, 0.8f, 0.6f)
        .echo (0.3f, D8d, 0.55f).verb (0.55f, 7.0f, 0.9f, 0.35f).pump (0.75f, D4, 0.7f).blow (Warm, 0.5f, 0.8f, 0.65f).s ("chorus", 0.5f));

    // ================================================================= ARPS: the line glitches so you don't have to
    v.push_back (B ("Flurry", "Arps", -2.8f).osc (Saw, 0, 0.45f, 0.8f, 0.3f, 0.0f).flt (Low, 6000, 0.2f, 0.4f, 0.12f).amp (0.002f, 0.18f, 0.2f, 0.15f)
        .arp (Up, D16, 2, 0.6f, 0.25f).echo (0.3f, D8d, 0.5f).verb (0.35f, 3.0f).pump (0.6f).blow (Warm, 0.5f, 0.75f, 0.5f));
    v.push_back (B ("Broken Sequencer", "Arps", -2.7f).osc (Pulse, 0, 0.3f, 0.7f, 0.2f, 0.0f).flt (Low, 5000, 0.3f, 0.5f, 0.1f).amp (0.001f, 0.12f, 0.1f, 0.1f)
        .arp (Random, D16, 3, 0.5f, 0.7f, "xxrxx.xuxxr.xdxx").echo (0.3f, D16, 0.55f).verb (0.3f, 2.5f).pump (0.5f).blow (Hard, 0.5f, 0.75f, 0.5f, 0.3f, 0.2f).s ("osc_pw", 0.25f));
    v.push_back (B ("Icicles", "Arps", 0.4f).osc (Saw, 1, 0.4f, 0.9f, 0.0f, 0.0f).flt (Low, 9000, 0.2f, 0.3f, 0.1f).amp (0.001f, 0.15f, 0.0f, 0.15f)
        .arp (UpDown, D16, 2, 0.5f, 0.15f, "xxuxxxuxxxuxxrux").echo (0.35f, D8d, 0.6f).verb (0.5f, 5.0f, 0.8f, 0.3f).pump (0.5f).blow (Warm, 0.35f, 0.85f, 0.6f));
    v.push_back (B ("Dial Up", "Arps", -2.8f).osc (Chip, 0, 0.2f, 0.6f, 0.0f, 0.0f).flt (Low, 12000, 0.1f, 0.0f, 0.2f).amp (0.001f, 0.1f, 0.3f, 0.08f)
        .arp (Random, D32, 3, 0.7f, 0.5f).echo (0.25f, D8, 0.5f).verb (0.3f, 2.5f).pump (0.6f).blow (Hard, 0.4f, 0.8f, 0.5f, 0.5f, 0.35f));
    v.push_back (B ("Jerk Chain", "Arps", -1.6f).osc (Saw, 0, 0.5f, 0.8f, 0.3f, 0.2f).flt (Low, 5000, 0.25f, 0.5f, 0.1f).amp (0.002f, 0.15f, 0.3f, 0.12f)
        .arp (Up, D16, 2, 0.5f, 0.3f, "x.xx.x.rx.xx.xu.").echo (0.25f, D8d, 0.45f).verb (0.3f, 2.5f).pump (0.7f, D4, 0.4f).blow (Warm, 0.6f, 0.7f, 0.5f).s ("arp_swing", 0.12f));
    v.push_back (B ("Sugar Rush", "Arps", -4.4f).osc (Saw, 0, 0.6f, 1.0f, 0.4f, 0.0f).flt (Low, 8000, 0.15f, 0.3f, 0.15f).amp (0.002f, 0.2f, 0.4f, 0.2f)
        .arp (Chord, D16, 2, 0.45f, 0.2f, "x.x.xx.x.x.xx.xr").echo (0.3f, D8d, 0.5f).verb (0.4f, 3.5f).pump (0.75f).blow (Hard, 0.55f, 0.75f, 0.55f));
    v.push_back (B ("Slide Rule", "Arps", -5.8f).osc (Saw, 0, 0.3f, 0.6f, 0.2f, 0.2f, Mono).flt (Low, 2500, 0.55f, 0.5f, 0.2f).amp (0.003f, 0.3f, 0.8f, 0.15f)
        .arp (Played, D16, 2, 1.0f, 0.2f, "xxuxxdxxxxuxxxrx").echo (0.25f, D8d, 0.5f).verb (0.3f, 2.5f).pump (0.6f).blow (Warm, 0.6f, 0.7f, 0.5f).s ("glide", 0.05f));
    v.push_back (B ("Triplet Snow", "Arps", -5.5f).osc (Pulse, 0, 0.4f, 0.9f, 0.3f, 0.0f).flt (Low, 6000, 0.2f, 0.4f, 0.12f).amp (0.002f, 0.16f, 0.2f, 0.15f)
        .arp (Down, D16t, 2, 0.6f, 0.2f).echo (0.3f, D8t, 0.5f).verb (0.4f, 3.5f).pump (0.6f).blow (Warm, 0.45f, 0.8f, 0.5f).s ("osc_pw", 0.35f));

    // ================================================================= PLUCKS
    v.push_back (B ("Sleet", "Plucks", -1.5f).osc (Saw, 0, 0.5f, 0.9f, 0.3f, 0.0f).flt (Low, 2500, 0.2f, 0.7f, 0.12f).amp (0.001f, 0.25f, 0.0f, 0.25f)
        .echo (0.35f, D8d, 0.55f).verb (0.4f, 3.5f).pump (0.5f).blow (Warm, 0.45f, 0.8f, 0.6f));
    v.push_back (B ("Tinsel", "Plucks", -0.5f).osc (Pulse, 1, 0.3f, 0.9f, 0.0f, 0.0f).flt (Low, 4000, 0.3f, 0.6f, 0.08f).amp (0.001f, 0.15f, 0.0f, 0.2f)
        .echo (0.4f, D16, 0.6f).verb (0.45f, 4.0f, 0.8f, 0.25f).pump (0.4f).blow (Warm, 0.3f, 0.9f, 0.6f).s ("osc_pw", 0.2f));
    v.push_back (B ("Stab Wound", "Plucks", -0.5f).osc (Saw, 0, 0.7f, 1.0f, 0.4f, 0.3f).flt (Low, 5000, 0.2f, 0.5f, 0.15f).amp (0.001f, 0.2f, 0.0f, 0.2f)
        .echo (0.2f, D8, 0.4f).verb (0.35f, 2.5f).pump (0.7f).blow (Hard, 0.7f, 0.7f, 0.55f));
    v.push_back (B ("Music Box Zero", "Plucks", 0).osc (Chip, 1, 0.15f, 0.7f, 0.0f, 0.0f).flt (Low, 7000, 0.1f, 0.3f, 0.1f).amp (0.001f, 0.3f, 0.0f, 0.4f)
        .echo (0.35f, D8d, 0.55f).verb (0.5f, 5.0f, 0.8f, 0.2f).pump (0.3f).blow (Warm, 0.25f, 0.85f, 0.5f, 0.3f, 0.15f));
    v.push_back (B ("Cold Keys", "Plucks", -3.9f).osc (Pulse, 0, 0.25f, 0.6f, 0.2f, 0.2f).flt (Low, 1800, 0.15f, 0.6f, 0.3f).amp (0.002f, 0.6f, 0.2f, 0.4f)
        .echo (0.2f, D8d, 0.4f).verb (0.35f, 3.0f).pump (0.5f).blow (Warm, 0.35f, 0.7f, 0.5f).s ("drift", 0.35f));

    // ================================================================= PADS: washed out, breathing with the beat
    v.push_back (B ("Powder", "Pads", -7).osc (Saw, 0, 0.7f, 1.0f, 0.3f, 0.2f).flt (Low, 2500, 0.1f, 0.1f, 1.0f).amp (0.4f, 1.5f, 0.85f, 1.5f)
        .echo (0.2f, D4, 0.4f).verb (0.55f, 7.0f, 0.9f, 0.2f).pump (0.8f, D4, 0.75f).blow (Warm, 0.35f, 0.7f, 0.6f).s ("chorus", 0.5f));
    v.push_back (B ("Lace Curtain", "Pads", -7.9f).osc (Pulse, 0, 0.5f, 1.0f, 0.4f, 0.0f).flt (Low, 3500, 0.15f, 0.1f, 1.0f).amp (0.6f, 1.5f, 0.9f, 2.0f)
        .echo (0.25f, D8d, 0.5f).verb (0.6f, 9.0f, 1.0f, 0.4f).pump (0.6f, D4, 0.8f).blow (Warm, 0.25f, 0.75f, 0.6f).g ({ { "osc_pw", 0.3f }, { "chorus", 0.6f } }));
    v.push_back (B ("Trance Gate", "Pads", -6.5f).osc (Saw, 0, 0.65f, 1.0f, 0.4f, 0.2f).flt (Low, 6000, 0.15f, 0.0f, 0.5f).amp (0.05f, 1.0f, 0.9f, 0.8f)
        .gate ("x.xxx.x.xx.xx.xx").echo (0.3f, D8d, 0.5f).verb (0.45f, 4.5f).pump (0.4f).blow (Warm, 0.5f, 0.75f, 0.55f));
    v.push_back (B ("Stutter Bloom", "Pads", -5.2f).osc (Saw, 0, 0.6f, 1.0f, 0.5f, 0.0f).flt (Low, 8000, 0.1f, 0.0f, 0.5f).amp (0.05f, 1.0f, 0.9f, 0.8f)
        .gate ("hhxhhhx.hhxhhx.h", D16, 1.0f, 0.1f).echo (0.3f, D8d, 0.55f).verb (0.5f, 5.0f, 0.8f, 0.3f).pump (0.5f).blow (Hard, 0.45f, 0.8f, 0.6f));
    v.push_back (B ("Blizzard", "Pads", -4.5f).osc (Saw, 0, 0.9f, 1.0f, 0.5f, 0.3f).flt (Low, 5000, 0.2f, 0.0f, 1.0f).amp (0.8f, 2.0f, 0.9f, 2.5f)
        .echo (0.3f, D8, 0.6f).verb (0.65f, 10.0f, 1.0f, 0.5f).pump (0.9f, D4, 0.8f).blow (Fold, 0.35f, 0.7f, 0.8f).g ({ { "osc_noise", 0.25f }, { "chorus", 0.6f } }));
    v.push_back (B ("Tape In The Snow", "Pads", -7.8f).osc (Saw, 0, 0.5f, 0.9f, 0.2f, 0.2f).flt (Low, 1800, 0.15f, 0.1f, 1.0f).amp (0.3f, 1.5f, 0.85f, 1.5f)
        .echo (0.25f, D4, 0.45f).verb (0.5f, 6.0f).pump (0.5f, D4, 0.7f).blow (Warm, 0.4f, 0.55f, 0.5f, 0.25f, 0.25f).g ({ { "drift", 0.8f }, { "chorus", 0.5f } }));

    // ================================================================= CHIP: circuit-bent toys through a wall of reverb
    v.push_back (B ("Bent Cartridge", "Chip", -4.8f).osc (Chip, 0, 0.25f, 0.7f, 0.0f, 0.0f, Mono).flt (Low, 14000, 0.1f, 0.0f, 0.2f).amp (0.001f, 0.2f, 0.7f, 0.1f)
        .echo (0.3f, D8d, 0.5f).verb (0.35f, 3.0f).pump (0.6f).blow (Hard, 0.55f, 0.85f, 0.5f, 0.5f, 0.3f).s ("glide", 0.03f));
    v.push_back (B ("Save Point", "Chip", 0.5f).osc (Chip, 1, 0.15f, 0.8f, 0.0f, 0.0f).flt (Low, 12000, 0.1f, 0.0f, 0.2f).amp (0.001f, 0.12f, 0.2f, 0.12f)
        .arp (Up, D16, 3, 0.6f, 0.2f, "xxxxuxxxxxxxuxrx").echo (0.3f, D8d, 0.55f).verb (0.45f, 4.0f, 0.8f, 0.2f).pump (0.5f).blow (Warm, 0.3f, 0.9f, 0.5f, 0.35f, 0.2f));
    v.push_back (B ("Low Battery", "Chip", -3).osc (Chip, -1, 0.3f, 0.5f, 0.0f, 0.3f, Mono).flt (Low, 6000, 0.2f, 0.3f, 0.2f).amp (0.001f, 0.2f, 0.8f, 0.1f)
        .echo (0.2f, D8, 0.4f).verb (0.25f, 2.0f).pump (0.7f).blow (Fold, 0.5f, 0.7f, 0.5f, 0.6f, 0.45f).g ({ { "drift", 0.7f }, { "glide", 0.08f } }));
    v.push_back (B ("Pixel Choir", "Chip", -7.4f).osc (Chip, 0, 0.5f, 1.0f, 0.3f, 0.0f).flt (Low, 5000, 0.15f, 0.1f, 0.5f).amp (0.2f, 1.0f, 0.85f, 1.2f)
        .echo (0.25f, D8d, 0.5f).verb (0.6f, 7.0f, 0.9f, 0.4f).pump (0.6f, D4, 0.7f).blow (Warm, 0.3f, 0.8f, 0.6f, 0.3f, 0.1f).s ("chorus", 0.5f));
    v.push_back (B ("Glitch Fairy", "Chip", 0.7f).osc (Chip, 1, 0.2f, 0.9f, 0.0f, 0.0f).flt (High, 600, 0.2f, 0.0f, 0.2f).amp (0.001f, 0.08f, 0.0f, 0.1f)
        .arp (Random, D32, 4, 0.8f, 0.8f).echo (0.4f, D16, 0.6f).verb (0.5f, 5.0f, 0.8f, 0.4f).pump (0.4f).blow (Warm, 0.3f, 0.9f, 0.6f, 0.4f, 0.3f));

    // ================================================================= BASS
    v.push_back (B ("Black Ice", "Bass", -6.5f).osc (Saw, -2, 0.3f, 0.3f, 0.0f, 0.6f, Mono).flt (Low, 500, 0.3f, 0.5f, 0.25f).amp (0.003f, 0.4f, 0.8f, 0.12f)
        .echo (0.0f, D8, 0.3f).verb (0.1f, 1.5f, 0.4f).pump (0.8f, D4, 0.4f).blow (Warm, 0.7f, 0.5f, 0.4f).g ({ { "glide", 0.06f }, { "chorus", 0.0f } }));
    v.push_back (B ("Blown Sub", "Bass", -5.1f).osc (Pulse, -2, 0.1f, 0.2f, 0.0f, 0.8f, Mono).flt (Low, 300, 0.1f, 0.3f, 0.3f).amp (0.003f, 0.6f, 0.9f, 0.15f)
        .echo (0.0f, D8, 0.3f).verb (0.0f, 1.5f).pump (0.7f, D4, 0.4f).blow (Hard, 0.85f, 0.4f, 0.3f).g ({ { "glide", 0.08f }, { "chorus", 0.0f } }));
    v.push_back (B ("Electro Clash", "Bass", -3.1f).osc (Pulse, -1, 0.3f, 0.4f, 0.0f, 0.4f, Mono).flt (Low, 900, 0.5f, 0.6f, 0.12f).amp (0.002f, 0.2f, 0.5f, 0.08f)
        .arp (Up, D16, 1, 0.5f, 0.1f, "x.xxx.xux.xxx.xd").echo (0.1f, D16, 0.3f).verb (0.12f, 1.5f, 0.4f).pump (0.6f, D4, 0.4f).blow (Hard, 0.7f, 0.65f, 0.45f, 0.2f, 0.1f).g ({ { "osc_pw", 0.3f }, { "chorus", 0.1f } }));
    v.push_back (B ("Slush", "Bass", -2.5f).osc (Saw, -1, 0.6f, 0.6f, 0.0f, 0.5f, Mono).flt (Low, 700, 0.35f, 0.3f, 0.4f).amp (0.004f, 0.5f, 0.85f, 0.15f)
        .echo (0.1f, D8, 0.3f).verb (0.15f, 2.0f, 0.5f).pump (0.8f, D8, 0.6f).blow (Fold, 0.45f, 0.55f, 0.45f).g ({ { "glide", 0.1f }, { "chorus", 0.3f } }));

    // ================================================================= DRY: the same synth with the weather turned off
    v.push_back (B ("Clean Saw Stack", "Dry", -1.8f).osc (Saw, 0, 0.5f, 0.9f, 0.3f, 0.2f).flt (Low, 8000, 0.1f, 0.1f, 0.3f).amp (0.003f, 0.5f, 0.8f, 0.3f)
        .echo (0.0f, D8, 0.3f).verb (0.15f, 1.5f).pump (0.0f).blow (Warm, 0.0f, 1.0f, 0.0f));
    v.push_back (B ("Clean Chip", "Dry", -2.2f).osc (Chip, 0, 0.1f, 0.5f, 0.0f, 0.0f).flt (Low, 16000, 0.0f, 0.0f, 0.3f).amp (0.001f, 0.3f, 0.7f, 0.1f)
        .echo (0.0f, D8, 0.3f).verb (0.0f, 1.5f).pump (0.0f).blow (Warm, 0.0f, 1.0f, 0.0f).s ("chorus", 0.0f));
    v.push_back (B ("First Snow", "Init", -7.9f));

    std::vector<FactoryPreset> out;
    for (auto& b : v) out.push_back (std::move (b.p));
    return out;
}
} // namespace

const std::vector<FactoryPreset>& factoryPresets() { static const std::vector<FactoryPreset> v = build(); return v; }

} // namespace wo
