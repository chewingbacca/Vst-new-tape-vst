// The factory bank. Lanes are written as 16-character strings:
//   kick    . none  x kick   X hard kick
//   snare   . none  x snare  g ghost  r rim
//   hat     . none  c closed o open   R ride
//   chop    . none  2 3 4 rolls       b buzz (8, rising)   d drop (pitched down)
//   glitch  . off   A repeat 1/8  B repeat 1/16  C repeat 1/32  R reverse  D tape drop  G gate
#include "Presets.h"
#include "Params.h"

namespace rs
{
namespace
{
enum Div { D4 = 4, D8d = 6, D8 = 7, D8t = 8, D16 = 10, D16t = 11, D32 = 12 };
enum { Saw = 0, Square = 1, Sine = 2, Low = 0, Band = 1, Vowel = 2, Tube = 0, Fuzz = 1, Fold = 2, Rect = 3, Poly = 0, Mono = 1 };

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
    B& brk (const char* k, const char* sn, const char* h, const char* chop = "................")
    { return lane (LaneKick, k, ".xX").lane (LaneSnare, sn, ".xgr").lane (LaneHat, h, ".coR").lane (LaneChop, chop, ".234bd"); }
    B& noBreak() { return s ("brk_run", 2); }
    B& glitch (const char* str, float prob = 1.0f) { return lane (LaneGlitch, str, ".ABCRDG").g ({ { "gl_on", 1 }, { "gl_prob", prob } }); }
    B& osc (int wave, int octave, float detune, float scream, float sub, int mode = Poly) { return g ({ { "osc_wave", (float) wave }, { "osc_octave", (float) (octave + 2) }, { "osc_detune", detune }, { "osc_sync", scream }, { "osc_sub", sub }, { "voice_mode", (float) mode } }); }
    B& flt (int type, float cutoff, float reso, float env, float decay) { return g ({ { "flt_type", (float) type }, { "flt_cutoff", cutoff }, { "flt_reso", reso }, { "flt_env", env }, { "flt_decay", decay } }); }
    B& amp (float a, float d, float su, float r) { return g ({ { "amp_attack", a }, { "amp_decay", d }, { "amp_sustain", su }, { "amp_release", r } }); }
    B& gore (int type, float drive, float tone, float cab) { return g ({ { "gore_type", (float) type }, { "gore_drive", drive }, { "gore_tone", tone }, { "gore_cab", cab } }); }
    B& hall (float mix, float decay, float size = 0.6f) { return g ({ { "rev_on", mix > 0 ? 1.0f : 0.0f }, { "rev_mix", mix }, { "rev_decay", decay }, { "rev_size", size } }); }
    B& echo (float mix, int div, float fb = 0.4f) { return g ({ { "echo_on", 1 }, { "echo_mix", mix }, { "echo_div", (float) div }, { "echo_fb", fb } }); }
    B& wub (float amt, int div, int shape = 0) { return g ({ { "wub_amt", amt }, { "wub_div", (float) div }, { "wub_shape", (float) shape } }); }
};

// break patterns used by several presets
const char *kA = "x.x.......xx....", *sA = "....x..g.g..x..g", *hA = "c.c.c.c.c.c.c.c.";
const char *kB = "x.x.......x.....", *sB = "....x..g.g....x.", *hB = "c.c.c.c.c.o.c.c.";
const char *k2 = "x.........x.....", *s2 = "....x.......x...", *h2 = "c.cccc.cc.cccc.c";
const char *kG = "X...X...X...X...", *sG = "....x.......x...", *hG = "..o...o...o...o.";
const char *kM = "x..x..x.x..x.x..", *sM = "..x..g.x..g.x..x", *hM = "c.c.c.c.c.c.c.c.";
const char *kH = "x.......x.x.....", *sH = "........x.......", *hH = "c.c.c.c.c.c.cRc.";

std::vector<FactoryPreset> build()
{
    std::vector<B> v;

    // ================================================================= BREAKS: drums first, a reese underneath
    v.push_back (B ("Meat Grinder", "Breaks", -6.6f).brk (kA, sA, hA, ".......2.......b").osc (Saw, -1, 0.6f, 0, 0.5f, Mono).flt (Low, 700, 0.3f, 0.4f, 0.25f).amp (0.003f, 0.4f, 0.8f, 0.12f)
        .gore (Tube, 0.5f, 0.5f, 0.3f).g ({ { "brk_drive", 0.5f }, { "brk_crush", 0.25f }, { "pump", 0.5f }, { "glide", 0.06f } }).hall (0.12f, 1.6f));
    v.push_back (B ("Red Mist", "Breaks", -5.8f).brk (kB, sB, hB, "...........3...b").osc (Saw, -1, 0.7f, 0, 0.6f, Mono).flt (Low, 500, 0.4f, 0.5f, 0.3f).amp (0.003f, 0.5f, 0.85f, 0.15f)
        .gore (Fuzz, 0.45f, 0.45f, 0.4f).wub (0.5f, D8).g ({ { "brk_chaos", 0.35f }, { "brk_drive", 0.6f }, { "brk_crush", 0.3f }, { "pump", 0.6f } }).hall (0.15f, 2.0f));
    v.push_back (B ("Kill Floor", "Breaks", -10).brk (kG, sG, hG, "...............4").osc (Square, -1, 0.5f, 0, 0.6f, Mono).flt (Low, 900, 0.3f, 0.5f, 0.15f).amp (0.002f, 0.2f, 0.5f, 0.08f)
        .gore (Fuzz, 0.6f, 0.5f, 0.3f).g ({ { "kick_drive", 0.9f }, { "kick_decay", 0.7f }, { "kick_tune", 0.5f }, { "brk_drive", 0.7f }, { "pump", 0.9f }, { "loud", 0.5f } }).hall (0.1f, 1.2f));
    v.push_back (B ("Sewer Run", "Breaks", -4.8f).brk (k2, s2, h2, "...........2....").osc (Saw, -1, 0.5f, 0, 0.7f, Mono).flt (Low, 400, 0.5f, 0.3f, 0.4f).amp (0.004f, 0.5f, 0.9f, 0.15f)
        .gore (Tube, 0.4f, 0.4f, 0.2f).wub (0.6f, D4, 0).g ({ { "brk_drive", 0.35f }, { "brk_crush", 0.15f }, { "hat_decay", 0.3f }, { "pump", 0.4f } }).hall (0.2f, 2.5f));
    v.push_back (B ("Bone Saw", "Breaks", -7.6f).brk (kM, sM, hM, "...4...b..2....b").osc (Saw, -1, 0.8f, 0.3f, 0.4f, Mono).flt (Band, 1200, 0.4f, 0.5f, 0.2f).amp (0.002f, 0.3f, 0.7f, 0.1f)
        .gore (Rect, 0.5f, 0.6f, 0.4f).g ({ { "brk_chaos", 0.5f }, { "brk_drive", 0.7f }, { "brk_crush", 0.4f }, { "snare_tune", 0.7f }, { "pump", 0.5f } }).hall (0.1f, 1.4f));
    v.push_back (B ("Static Halo", "Breaks", -6.1f).brk (kA, sA, hA, ".......3.......b").glitch ("......BB......CC", 0.8f).osc (Saw, 0, 0.6f, 0, 0.3f).flt (Vowel, 900, 0.5f, 0.3f, 0.6f).amp (0.05f, 0.6f, 0.8f, 0.6f)
        .gore (Tube, 0.3f, 0.6f, 0.2f).g ({ { "brk_drive", 0.5f }, { "brk_crush", 0.35f }, { "crush_bits", 0.25f }, { "pump", 0.5f } }).hall (0.3f, 4.5f, 0.8f));
    v.push_back (B ("Overclock", "Breaks", -9.5f).brk ("x.x.x.xxx.x.x.xx", "..x...x...x..xxx", "cccccccccccccccc", "......b......4.b").s ("brk_div", D32).osc (Square, -1, 0.4f, 0.2f, 0.5f, Mono)
        .flt (Low, 1500, 0.3f, 0.5f, 0.1f).amp (0.002f, 0.15f, 0.4f, 0.06f).gore (Fuzz, 0.5f, 0.55f, 0.3f).g ({ { "brk_drive", 0.6f }, { "brk_crush", 0.45f }, { "hat_decay", 0.1f }, { "pump", 0.4f }, { "crush_rate", 0.2f } }).hall (0.08f, 1.0f));
    v.push_back (B ("Double Time", "Breaks", -7.1f).brk (kA, sA, "cccccccccccccccc", "....2......4...b").glitch ("............A...", 0.6f).osc (Saw, -1, 0.6f, 0, 0.6f, Mono).flt (Low, 800, 0.35f, 0.5f, 0.2f).amp (0.003f, 0.3f, 0.75f, 0.1f)
        .gore (Tube, 0.55f, 0.5f, 0.35f).g ({ { "brk_chaos", 0.25f }, { "brk_swing", 0.15f }, { "brk_drive", 0.55f }, { "brk_crush", 0.2f }, { "snare_snap", 0.75f }, { "pump", 0.5f } }).hall (0.12f, 1.5f));
    v.push_back (B ("Slow Violence", "Breaks", -5.9f).brk (kH, sH, hH, "...............b").osc (Saw, -1, 0.7f, 0, 0.7f, Mono).flt (Low, 350, 0.45f, 0.4f, 0.6f).amp (0.005f, 0.8f, 0.9f, 0.3f)
        .gore (Fuzz, 0.6f, 0.4f, 0.5f).g ({ { "kick_decay", 0.8f }, { "snare_decay", 0.8f }, { "snare_tune", 0.3f }, { "brk_drive", 0.6f }, { "pump", 0.7f }, { "glide", 0.12f } }).hall (0.25f, 3.5f, 0.8f));

    // ================================================================= BASS: mono, low, moving
    v.push_back (B ("Tar Pit", "Bass", -4.7f).brk (k2, s2, hA).osc (Saw, -1, 0.75f, 0, 0.6f, Mono).flt (Low, 450, 0.3f, 0.3f, 0.4f).amp (0.004f, 0.5f, 0.9f, 0.15f)
        .gore (Tube, 0.45f, 0.4f, 0.2f).g ({ { "glide", 0.08f }, { "pump", 0.5f }, { "brk_level", 0.6f } }).hall (0.08f, 1.2f));
    v.push_back (B ("Chain Drag", "Bass", -4.7f).brk (kA, sA, hA).osc (Saw, -1, 0.9f, 0, 0.4f, Mono).flt (Band, 500, 0.5f, 0.2f, 0.5f).amp (0.004f, 0.5f, 0.9f, 0.15f)
        .gore (Fuzz, 0.5f, 0.5f, 0.4f).wub (0.7f, D8t, 1).g ({ { "glide", 0.1f }, { "pump", 0.4f }, { "brk_level", 0.6f } }).hall (0.1f, 1.4f));
    v.push_back (B ("Rust Engine", "Bass", -2.9f).brk (kB, sB, hB).osc (Square, -1, 0.5f, 0.35f, 0.5f, Mono).flt (Low, 700, 0.4f, 0.6f, 0.2f).amp (0.002f, 0.3f, 0.7f, 0.1f)
        .gore (Rect, 0.5f, 0.5f, 0.3f).g ({ { "glide", 0.04f }, { "pump", 0.5f }, { "brk_level", 0.6f } }).hall (0.08f, 1.0f));
    v.push_back (B ("Low Blow", "Bass", -5.6f).brk (kG, sG, hG).osc (Sine, -1, 0.1f, 0, 0.3f, Mono).flt (Low, 1200, 0.1f, 0.2f, 0.2f).amp (0.003f, 0.4f, 0.9f, 0.1f)
        .gore (Tube, 0.55f, 0.35f, 0.0f).g ({ { "pitch_env", 12 }, { "pitch_time", 0.04f }, { "glide", 0.05f }, { "pump", 0.8f }, { "brk_level", 0.6f }, { "kick_drive", 0.8f } }).hall (0.05f, 1.0f));
    v.push_back (B ("Wub Wound", "Bass", -4.1f).brk (kH, sH, hH).osc (Saw, -1, 0.6f, 0, 0.6f, Mono).flt (Low, 2500, 0.55f, 0.0f, 0.3f).amp (0.004f, 0.5f, 1.0f, 0.12f)
        .gore (Fuzz, 0.45f, 0.5f, 0.3f).wub (0.9f, D8, 0).g ({ { "glide", 0.06f }, { "pump", 0.5f }, { "brk_level", 0.6f } }).hall (0.1f, 1.5f));
    v.push_back (B ("Sub Machine", "Bass", -2.5f).brk (k2, s2, h2).osc (Sine, -1, 0.0f, 0, 0.6f, Mono).flt (Low, 500, 0.1f, 0.3f, 0.15f).amp (0.002f, 0.25f, 0.6f, 0.08f)
        .gore (Fold, 0.35f, 0.5f, 0.0f).g ({ { "glide", 0.03f }, { "pump", 0.4f }, { "brk_level", 0.6f } }).hall (0.05f, 1.0f));
    v.push_back (B ("Grave Roller", "Bass", -5.7f).brk (kM, sM, hM).osc (Saw, -2, 0.8f, 0, 0.3f, Mono).flt (Low, 600, 0.35f, 0.4f, 0.5f).amp (0.005f, 0.6f, 0.9f, 0.2f)
        .gore (Tube, 0.6f, 0.45f, 0.4f).wub (0.5f, D16, 2).g ({ { "glide", 0.15f }, { "pump", 0.5f }, { "brk_level", 0.6f } }).hall (0.12f, 1.8f));

    // ================================================================= SHRED: chords through one amp. Play fifths and octaves.
    v.push_back (B ("Iron Maw", "Shred", -5.7f).brk (kA, sA, hA).osc (Saw, -1, 0.25f, 0, 0.2f).flt (Low, 3500, 0.15f, 0.2f, 0.3f).amp (0.002f, 0.6f, 0.75f, 0.12f)
        .gore (Fuzz, 0.8f, 0.55f, 0.9f).g ({ { "pump", 0.3f }, { "brk_level", 0.65f } }).hall (0.12f, 1.6f));
    v.push_back (B ("Barbed Wire", "Shred", -4.9f).brk (kB, sB, hB).osc (Square, -1, 0.3f, 0.25f, 0.1f).flt (Low, 4500, 0.2f, 0.3f, 0.2f).amp (0.002f, 0.5f, 0.7f, 0.1f)
        .gore (Tube, 0.85f, 0.65f, 0.8f).g ({ { "pump", 0.3f }, { "brk_level", 0.65f } }).hall (0.12f, 1.4f));
    v.push_back (B ("Chug", "Shred", -3.4f).brk (kG, sG, hG).osc (Saw, -1, 0.2f, 0, 0.35f).flt (Low, 1800, 0.2f, 0.5f, 0.08f).amp (0.001f, 0.12f, 0.0f, 0.06f)
        .gore (Fuzz, 0.85f, 0.45f, 1.0f).g ({ { "pump", 0.2f }, { "brk_level", 0.65f }, { "kick_drive", 0.7f } }).hall (0.08f, 1.0f));
    v.push_back (B ("Tremor Pick", "Shred", -7).brk (kM, sM, hM, "...2...........4").osc (Saw, 0, 0.3f, 0.15f, 0.0f).flt (Low, 5000, 0.2f, 0.2f, 0.15f).amp (0.001f, 0.2f, 0.5f, 0.08f)
        .gore (Tube, 0.75f, 0.7f, 0.8f).wub (0.6f, D16, 2).g ({ { "pump", 0.2f }, { "brk_level", 0.65f } }).hall (0.15f, 1.8f).echo (0.12f, D8d));
    v.push_back (B ("Feedback Loop", "Shred", -2.5f).brk (kH, sH, hH).osc (Saw, 0, 0.2f, 0.5f, 0.0f, Mono).flt (Band, 2200, 0.6f, 0.3f, 1.2f).amp (0.02f, 0.8f, 0.9f, 0.5f)
        .gore (Rect, 0.8f, 0.7f, 0.7f).g ({ { "glide", 0.12f }, { "pump", 0.2f }, { "brk_level", 0.6f } }).hall (0.25f, 3.0f).echo (0.2f, D8d, 0.5f));
    v.push_back (B ("Drop Tuned", "Shred", -4.7f).brk (kH, sH, hH, "...............b").osc (Saw, -2, 0.3f, 0, 0.3f).flt (Low, 2500, 0.2f, 0.3f, 0.4f).amp (0.003f, 0.8f, 0.8f, 0.2f)
        .gore (Fuzz, 0.9f, 0.4f, 1.0f).g ({ { "pump", 0.4f }, { "brk_level", 0.65f }, { "kick_decay", 0.7f } }).hall (0.2f, 2.5f, 0.8f));

    // ================================================================= SCREAM: leads that cut through everything
    v.push_back (B ("Sync Shriek", "Scream", -6).brk (kA, sA, hA).osc (Saw, 0, 0.2f, 0.8f, 0.0f, Mono).flt (Low, 6000, 0.2f, 0.3f, 0.6f).amp (0.003f, 0.5f, 0.8f, 0.15f)
        .gore (Tube, 0.5f, 0.75f, 0.3f).g ({ { "glide", 0.06f }, { "brk_level", 0.55f }, { "pump", 0.2f } }).hall (0.2f, 2.2f).echo (0.2f, D8d, 0.45f));
    v.push_back (B ("Laser Wound", "Scream", -2.4f).brk (k2, s2, h2).osc (Square, 0, 0.1f, 0.5f, 0.0f, Mono).flt (Low, 8000, 0.2f, 0.2f, 0.2f).amp (0.001f, 0.25f, 0.3f, 0.1f)
        .gore (Fold, 0.4f, 0.8f, 0.0f).g ({ { "pitch_env", 24 }, { "pitch_time", 0.09f }, { "brk_level", 0.55f }, { "pump", 0.2f } }).hall (0.15f, 1.8f).echo (0.25f, D16, 0.5f));
    v.push_back (B ("Siren Song", "Scream", -5.5f).brk (kB, sB, hB).osc (Sine, 0, 0.3f, 0.6f, 0.0f, Mono).flt (Low, 9000, 0.1f, 0.0f, 0.3f).amp (0.02f, 0.5f, 0.9f, 0.3f)
        .gore (Tube, 0.45f, 0.7f, 0.2f).g ({ { "glide", 0.25f }, { "brk_level", 0.55f }, { "pump", 0.2f } }).hall (0.3f, 3.5f).echo (0.2f, D4, 0.4f));
    v.push_back (B ("Needle", "Scream", -3.7f).brk (kM, sM, hM).osc (Square, 1, 0.05f, 0.0f, 0.0f, Mono).flt (Low, 7000, 0.3f, 0.3f, 0.1f).amp (0.001f, 0.12f, 0.2f, 0.06f)
        .gore (Tube, 0.3f, 0.8f, 0.0f).g ({ { "glide", 0.02f }, { "brk_level", 0.55f }, { "crush_bits", 0.35f }, { "crush_rate", 0.25f }, { "pump", 0.1f } }).hall (0.12f, 1.2f).echo (0.25f, D16, 0.5f));
    v.push_back (B ("Banshee Pipe", "Scream", -2.3f).brk (kH, sH, hH).osc (Saw, 0, 0.5f, 0.45f, 0.0f).flt (Vowel, 2500, 0.6f, 0.4f, 0.8f).amp (0.01f, 0.6f, 0.8f, 0.4f)
        .gore (Rect, 0.45f, 0.75f, 0.3f).g ({ { "brk_level", 0.55f }, { "pump", 0.3f } }).hall (0.3f, 4.0f, 0.8f));
    v.push_back (B ("Alarm State", "Scream", -4.8f).brk (kG, sG, hG).osc (Square, 0, 0.3f, 0.3f, 0.2f, Mono).flt (Band, 1800, 0.5f, 0.0f, 0.3f).amp (0.002f, 0.3f, 0.9f, 0.1f)
        .gore (Fuzz, 0.5f, 0.7f, 0.3f).wub (0.8f, D8, 2).g ({ { "glide", 0.03f }, { "brk_level", 0.55f }, { "pump", 0.4f } }).hall (0.15f, 1.6f));

    // ================================================================= CATHEDRAL: the quiet before. Choirs, organs, long halls.
    v.push_back (B ("Stained Glass", "Cathedral", 9).noBreak().osc (Saw, 0, 0.5f, 0, 0.0f).flt (Vowel, 700, 0.55f, 0.1f, 2.0f).amp (0.6f, 2.0f, 0.85f, 2.5f)
        .gore (Tube, 0.05f, 0.7f, 0.0f).g ({ { "rage", 0.3f }, { "synth_level", 1.0f }, { "loud", 0.1f } }).hall (0.5f, 8.0f, 0.9f));
    v.push_back (B ("Empty Nave", "Cathedral", 9).noBreak().osc (Saw, 0, 0.7f, 0, 0.2f).flt (Low, 1400, 0.15f, 0.1f, 2.0f).amp (1.2f, 2.5f, 0.9f, 4.0f)
        .gore (Tube, 0.0f, 0.6f, 0.0f).g ({ { "rage", 0.3f }, { "synth_level", 1.0f }, { "loud", 0.1f } }).hall (0.55f, 11.0f, 1.0f));
    v.push_back (B ("Pipe Organ Zero", "Cathedral", 2.5f).noBreak().osc (Square, 0, 0.12f, 0, 0.6f).flt (Low, 3200, 0.1f, 0.0f, 0.5f).amp (0.02f, 0.3f, 1.0f, 0.25f)
        .gore (Tube, 0.1f, 0.6f, 0.0f).g ({ { "rage", 0.35f }, { "loud", 0.15f } }).hall (0.45f, 6.0f, 0.9f));
    v.push_back (B ("Requiem Pad", "Cathedral", 1.5f).brk ("x...............", "................", "........R.......").s ("brk_div", D8).osc (Saw, 0, 0.6f, 0, 0.3f).flt (Vowel, 1500, 0.4f, 0.2f, 3.0f).amp (0.8f, 2.0f, 0.9f, 3.0f)
        .gore (Tube, 0.15f, 0.6f, 0.1f).g ({ { "rage", 0.35f }, { "kick_decay", 0.9f }, { "kick_tune", 0.2f }, { "brk_level", 0.5f }, { "pump", 0.5f } }).hall (0.5f, 9.0f, 1.0f));
    v.push_back (B ("Angel Static", "Cathedral", 1.3f).noBreak().glitch ("......B.......CC", 0.5f).osc (Sine, 1, 0.4f, 0.2f, 0.0f).flt (Low, 6000, 0.2f, 0.2f, 1.0f).amp (0.3f, 1.5f, 0.8f, 2.5f)
        .gore (Fold, 0.2f, 0.7f, 0.0f).g ({ { "rage", 0.35f }, { "crush_bits", 0.3f }, { "crush_rate", 0.3f }, { "osc_noise", 0.1f } }).hall (0.5f, 7.0f, 0.9f).echo (0.25f, D8d, 0.6f));
    v.push_back (B ("Last Rites", "Cathedral", -2.5f).noBreak().osc (Saw, -1, 0.6f, 0, 0.5f).flt (Low, 500, 0.3f, 0.4f, 3.0f).amp (1.5f, 3.0f, 0.9f, 4.0f)
        .gore (Tube, 0.3f, 0.45f, 0.2f).g ({ { "rage", 0.4f } }).hall (0.45f, 10.0f, 1.0f));

    // ================================================================= ACID: one resonant voice that will not shut up
    v.push_back (B ("Battery Acid", "Acid", -5.5f).brk (kG, sG, hG).osc (Saw, -1, 0.0f, 0, 0.0f, Mono).flt (Low, 300, 0.85f, 0.7f, 0.18f).amp (0.002f, 0.25f, 0.5f, 0.08f)
        .gore (Tube, 0.5f, 0.6f, 0.0f).g ({ { "glide", 0.07f }, { "pump", 0.4f }, { "brk_level", 0.6f } }).hall (0.1f, 1.2f).echo (0.15f, D8d));
    v.push_back (B ("Corrosive", "Acid", -4.8f).brk (kA, sA, hA).osc (Square, -1, 0.0f, 0, 0.0f, Mono).flt (Low, 250, 0.9f, 0.8f, 0.12f).amp (0.002f, 0.2f, 0.4f, 0.06f)
        .gore (Fuzz, 0.6f, 0.6f, 0.2f).g ({ { "glide", 0.05f }, { "pump", 0.3f }, { "brk_level", 0.6f } }).hall (0.1f, 1.2f));
    v.push_back (B ("Drip Feed", "Acid", -3.7f).brk (k2, s2, h2).osc (Saw, -1, 0.1f, 0, 0.2f, Mono).flt (Low, 400, 0.8f, 0.5f, 0.3f).amp (0.003f, 0.3f, 0.7f, 0.1f)
        .gore (Tube, 0.35f, 0.55f, 0.0f).wub (0.6f, D8d, 1).g ({ { "glide", 0.1f }, { "pump", 0.3f }, { "brk_level", 0.6f } }).hall (0.15f, 1.6f).echo (0.2f, D16, 0.5f));
    v.push_back (B ("Etch", "Acid", -4.3f).brk (kM, sM, hM).osc (Saw, 0, 0.0f, 0.3f, 0.0f, Mono).flt (Band, 500, 0.85f, 0.7f, 0.15f).amp (0.002f, 0.2f, 0.4f, 0.06f)
        .gore (Rect, 0.5f, 0.7f, 0.2f).g ({ { "glide", 0.04f }, { "pump", 0.3f }, { "brk_level", 0.6f } }).hall (0.1f, 1.2f));
    v.push_back (B ("Bile", "Acid", -4.1f).brk (kH, sH, hH).osc (Square, -1, 0.15f, 0, 0.3f, Mono).flt (Low, 200, 0.9f, 0.6f, 0.5f).amp (0.004f, 0.5f, 0.8f, 0.15f)
        .gore (Fuzz, 0.7f, 0.45f, 0.4f).g ({ { "glide", 0.15f }, { "pump", 0.5f }, { "brk_level", 0.6f } }).hall (0.15f, 2.0f));

    // ================================================================= UTILITY
    v.push_back (B ("Blank Slate", "Init", -5.6f));

    std::vector<FactoryPreset> out;
    for (auto& b : v) out.push_back (std::move (b.p));
    return out;
}
} // namespace

const std::vector<FactoryPreset>& factoryPresets() { static const std::vector<FactoryPreset> v = build(); return v; }

} // namespace rs
