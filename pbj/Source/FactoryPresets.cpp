// The factory bank. Lanes are written as 16-character strings:
//   peanut butter  . rest   x note   A accent   o octave up   - tie
//   jelly          . closed x open   B open with a filter bump
//   crumbs         . none   s seed   c crunch   t thump
#include "Presets.h"
#include "Params.h"

namespace pbj
{
namespace
{
enum Div { D4 = 4, D8d = 6, D8 = 7, D8t = 8, D16 = 10, D16t = 11, D32 = 12 };

struct B
{
    FactoryPreset p;
    B (const char* name, const char* category) { p.name = name; p.category = category; }
    B& s (const char* id, float v) { p.values.push_back ({ id, v }); return *this; }
    B& g (std::initializer_list<std::pair<const char*, float>> vs) { for (auto& v : vs) s (v.first, v.second); return *this; }
    B& lane (int l, const char* str, const char* symbols)
    {
        const juce::String t (str), sym (symbols);
        for (int i = 0; i < kSteps; ++i)
        {
            const int v = i < t.length() ? juce::jmax (0, sym.indexOfChar (t[i])) : 0;
            p.values.push_back ({ laneParamId (l, i), (float) v });
        }
        if (t.length() < kSteps) s ("jam_len", (float) t.length());
        return *this;
    }
    B& pb (const char* str) { return lane (LanePB, str, ".xAo-"); }
    B& j (const char* str)  { return lane (LaneJelly, str, ".xB"); }
    B& c (const char* str)  { return lane (LaneCrumbs, str, ".sct"); }
    B& jam (int div, float swing = 0.0f, float mess = 0.0f) { return g ({ { "jam_on", 1 }, { "jam_div", (float) div }, { "jam_swing", swing }, { "jam_mess", mess } }); }
    B& noJam() { return s ("jam_on", 0); }
    B& bread (float squish, float carve, float spread, float stick) { return g ({ { "squish", squish }, { "carve", carve }, { "spread", spread }, { "stick", stick } }); }
    B& echo (float mix, int div, float fb = 0.4f) { return g ({ { "echo_on", 1 }, { "echo_mix", mix }, { "echo_div", (float) div }, { "echo_fb", fb } }); }
    B& room (float mix, float decay, float size = 0.6f) { return g ({ { "rev_on", mix > 0 ? 1.0f : 0.0f }, { "rev_mix", mix }, { "rev_decay", decay }, { "rev_size", size } }); }
};

std::vector<FactoryPreset> build()
{
    std::vector<B> v;

    // ================================================================= SANDWICHES: all three layers, balanced
    v.push_back (B ("Classic Grape", "Sandwiches").jam (D16).pb ("x..x..x.x..x..x.").j ("xxxxxxxxxxxxxxxx").c ("t...s...t...s.s.")
        .g ({ { "out_gain", -2.6f }, { "c_level", 0.5f } }).bread (0.55f, 0.4f, 0.3f, 0.3f));
    v.push_back (B ("Strawberry Seeds", "Sandwiches").jam (D16).pb ("x...x...x...x.o.").j ("xxxxxxxxxxxxxxxx").c ("s.s.s.s.s.s.s.ss")
        .g ({ { "out_gain", -3.8f }, { "j_sweet", 0.55f }, { "j_cutoff", 3800 }, { "j_shape", 0.15f }, { "c_tone", 0.8f }, { "c_decay", 0.25f }, { "pb_cutoff", 420 }, { "pb_decay", 0.22f } })
        .bread (0.45f, 0.5f, 0.45f, 0.2f).echo (0.18f, D8d));
    v.push_back (B ("Crunchy Lunchbox", "Sandwiches").jam (D16).pb ("x.xx..x.x.xx..xA").j ("xxxxxxxxxxxxxxxx").c ("t..ct..ct..ct.cc")
        .g ({ { "out_gain", -5.7f }, { "pb_crunch", 0.85f }, { "pb_shape", 0.6f }, { "pb_cutoff", 700 }, { "pb_reso", 0.35f }, { "toast", 0.45f }, { "c_level", 0.55f }, { "j_cutoff", 1800 } })
        .bread (0.6f, 0.5f, 0.4f, 0.4f));
    v.push_back (B ("Extra Smooth", "Sandwiches").noJam()
        .g ({ { "out_gain", -6.7f }, { "pb_crunch", 0 }, { "pb_shape", 0 }, { "pb_cutoff", 220 }, { "pb_sub", 0.85f }, { "pb_env", 0.2f }, { "pb_sustain", 0.9f }, { "pb_release", 0.3f }, { "pb_glide", 0.08f },
              { "j_shape", 0.8f }, { "j_cutoff", 1600 }, { "j_attack", 0.5f }, { "j_release", 1.6f }, { "j_chorus", 0.6f } })
        .bread (0.2f, 0.5f, 0.15f, 0.3f).room (0.3f, 3.5f));
    v.push_back (B ("Crusts Off", "Sandwiches").jam (D16).pb ("x---x---x---x-x-").j ("xxxxxxxxxxxxxxxx").c ("....s.......s...")
        .g ({ { "out_gain", -5.3f }, { "crust", -0.7f }, { "j_attack", 0.8f }, { "j_shape", 0.7f }, { "j_cutoff", 1300 }, { "pb_cutoff", 300 }, { "pb_crunch", 0.05f }, { "pb_sustain", 0.85f }, { "jam_chop", 0.2f }, { "c_level", 0.35f } })
        .bread (0.35f, 0.4f, 0.2f, 0.3f).room (0.3f, 3.0f));
    v.push_back (B ("Double Decker", "Sandwiches").jam (D16).pb ("x.o.x.o.x.o.x.oo").j ("xxxxxxxxxxxxxxxx").c ("t...t...t...t...")
        .g ({ { "out_gain", -1.8f }, { "j_octave", 2 }, { "j_sweet", 0.4f }, { "j_cutoff", 3000 }, { "pb_cutoff", 600 }, { "pb_decay", 0.18f }, { "pb_sustain", 0.4f }, { "c_decay", 0.55f }, { "c_level", 0.7f } })
        .bread (0.9f, 0.5f, 0.4f, 0.3f));
    v.push_back (B ("Toasted Both Sides", "Sandwiches").jam (D16).pb ("x..x.x..x..x.xA.").j ("xxxxxxxxxxxxxxxx").c ("t.s.c.s.t.s.c.s.")
        .g ({ { "out_gain", -3.4f }, { "toast", 0.85f }, { "crust", 0.5f }, { "pb_crunch", 0.5f }, { "pb_cutoff", 550 }, { "j_cutoff", 2600 }, { "j_reso", 0.3f }, { "c_level", 0.5f } })
        .bread (0.6f, 0.45f, 0.5f, 0.5f));
    v.push_back (B ("After School", "Sandwiches").jam (D16, 0.5f).pb ("x..x..x...x.x...").j ("x.x.B.x.x.x.B.x.").c ("t.s.c.s.t.s.c.ss")
        .g ({ { "out_gain", -1.4f }, { "jam_chop", 0.7f }, { "jam_gate", 0.7f }, { "j_shape", 0.5f }, { "j_cutoff", 2000 }, { "pb_cutoff", 380 }, { "pb_glide", 0.06f }, { "c_level", 0.5f }, { "c_decay", 0.4f } })
        .bread (0.5f, 0.4f, 0.35f, 0.3f).room (0.25f, 2.0f));
    v.push_back (B ("Cut Diagonal", "Sandwiches").jam (D8t).pb ("x.xx.xx.xx.x").j ("xxBxxBxxBxxB").c ("t.sc.st.sc.s")
        .g ({ { "out_gain", -3.5f }, { "jam_chop", 0.5f }, { "pb_cutoff", 500 }, { "pb_decay", 0.25f }, { "j_cutoff", 1900 }, { "j_reso", 0.3f }, { "c_level", 0.5f } })
        .bread (0.5f, 0.4f, 0.4f, 0.3f));
    v.push_back (B ("Picnic Blanket", "Sandwiches").jam (D8).pb ("x.......x.....x.").j ("xxxxxxxxxxxxxxxx").c ("........s.......")
        .g ({ { "out_gain", -1.2f }, { "jam_chop", 0.9f }, { "jam_gate", 0.35f }, { "j_chorus", 0.8f }, { "j_width", 1.0f }, { "j_cutoff", 2800 }, { "j_attack", 0.01f }, { "pb_sustain", 0.9f }, { "pb_decay", 0.6f }, { "pb_cutoff", 320 }, { "c_level", 0.3f } })
        .bread (0.3f, 0.4f, 0.3f, 0.3f).echo (0.3f, D8d, 0.5f).room (0.3f, 3.0f));

    // ================================================================= JAMS: the groove comes first
    v.push_back (B ("Raspberry Pump", "Jams").jam (D16).pb ("..x...x...x...x.").j ("xxxxxxxxxxxxxxxx").c ("t...t...t...t...")
        .g ({ { "out_gain", -2.9f }, { "c_level", 0.8f }, { "c_decay", 0.5f }, { "jam_chop", 0 }, { "pb_decay", 0.15f }, { "pb_sustain", 0.3f }, { "pb_cutoff", 650 }, { "j_cutoff", 3200 }, { "j_detune", 0.6f }, { "j_attack", 0.05f } })
        .bread (1.0f, 0.5f, 0.3f, 0.3f));
    v.push_back (B ("Jar Rattle", "Jams").jam (D16, 0.2f, 0.4f).pb ("x.....x...x.....").j ("xxxxxxxxxxxxxxxx").c ("scsscsscscsscssc")
        .g ({ { "out_gain", -2.8f }, { "c_level", 0.6f }, { "c_tone", 0.65f }, { "c_decay", 0.2f }, { "jam_chop", 0.3f }, { "pb_cutoff", 400 }, { "j_cutoff", 1700 } })
        .bread (0.5f, 0.4f, 0.3f, 0.3f).room (0.18f, 1.2f, 0.3f));
    v.push_back (B ("Sticky Knife", "Jams").jam (D16).pb ("x.xx.x.xx.x.x.xA").j ("B..B..B.B..B..B.").c ("t.....c.t.....c.")
        .g ({ { "out_gain", -3.6f }, { "jam_chop", 0.25f }, { "pb_cutoff", 260 }, { "pb_env", 0.6f }, { "pb_decay", 0.2f }, { "j_cutoff", 900 }, { "j_reso", 0.4f }, { "c_level", 0.5f } })
        .bread (0.5f, 0.5f, 0.85f, 0.9f));
    v.push_back (B ("Seed Shaker", "Jams").jam (D32).pb ("x.......x...x...").j ("x.x.x.x.x.x.x.x.").c ("ssssssssssssssss")
        .g ({ { "out_gain", -0.1f }, { "jam_chop", 0.8f }, { "jam_gate", 0.5f }, { "jam_mess", 0.35f }, { "c_tone", 0.9f }, { "c_decay", 0.1f }, { "c_level", 0.45f }, { "pb_decay", 0.3f }, { "j_cutoff", 2600 }, { "j_attack", 0.005f } })
        .bread (0.4f, 0.4f, 0.3f, 0.3f));
    v.push_back (B ("Brown Bag Shuffle", "Jams").jam (D16, 0.6f).pb ("x..x.x..x..x.x..").j ("x.xx.x.xx.xx.x.x").c ("t..s.sc..s.t.sc.")
        .g ({ { "out_gain", -1.6f }, { "jam_chop", 0.6f }, { "pb_shape", 0.5f }, { "pb_cutoff", 450 }, { "pb_reso", 0.3f }, { "c_level", 0.55f }, { "j_shape", 0.4f } })
        .bread (0.55f, 0.4f, 0.4f, 0.3f));
    v.push_back (B ("Half Eaten", "Jams").jam (D16).pb ("x..x.xA").j ("x.xx.xB").c ("t..s.c.")
        .g ({ { "out_gain", -3.2f }, { "jam_chop", 0.6f }, { "pb_cutoff", 500 }, { "j_cutoff", 2200 }, { "c_level", 0.5f } })
        .bread (0.5f, 0.4f, 0.4f, 0.3f).echo (0.15f, D8d));
    v.push_back (B ("Lunch Bell", "Jams").jam (D16).pb ("x..o..x.x..o..x.").j ("B..B..B.B..B..B.").c ("s..s..s.s..s..s.")
        .g ({ { "out_gain", -0.3f }, { "jam_chop", 0.85f }, { "jam_gate", 0.45f }, { "j_reso", 0.6f }, { "j_cutoff", 1500 }, { "j_sweet", 0.5f }, { "j_attack", 0.005f }, { "c_tone", 0.7f }, { "c_level", 0.4f }, { "pb_decay", 0.2f } })
        .bread (0.4f, 0.4f, 0.5f, 0.3f).echo (0.22f, D8d, 0.45f));
    v.push_back (B ("Crumb Trail", "Jams").jam (D16, 0.15f, 0.6f).pb ("x---------------").j ("xxxxxxxxxxxxxxxx").c ("sscsstscsscsstsc")
        .g ({ { "out_gain", -4.1f }, { "jam_chop", 0 }, { "c_level", 0.7f }, { "c_decay", 0.35f }, { "pb_sustain", 0.9f }, { "pb_cutoff", 250 }, { "pb_crunch", 0.1f }, { "j_attack", 0.6f } })
        .bread (0.6f, 0.4f, 0.2f, 0.3f).room (0.25f, 2.0f));
    v.push_back (B ("Jam Session", "Jams").jam (D16, 0.25f).pb ("x.xAx.o.x.xAxoxA").j ("xBx.xBxxxBx.xBx.").c ("t.sct.sst.sctscs")
        .g ({ { "out_gain", -3.8f }, { "jam_chop", 0.75f }, { "pb_crunch", 0.45f }, { "pb_cutoff", 600 }, { "pb_reso", 0.4f }, { "pb_decay", 0.16f }, { "pb_sustain", 0.4f }, { "c_level", 0.55f }, { "j_cutoff", 2400 }, { "toast", 0.35f } })
        .bread (0.6f, 0.5f, 0.5f, 0.5f));
    v.push_back (B ("Slow Spread", "Jams").jam (D8).pb ("x...-...x..x-...").j ("xxxxxxxxxxxxxxxx").c ("t.....c.t.....c.")
        .g ({ { "out_gain", -3.2f }, { "jam_chop", 0.15f }, { "pb_decay", 0.7f }, { "pb_sustain", 0.6f }, { "pb_cutoff", 300 }, { "pb_glide", 0.12f }, { "c_decay", 0.8f }, { "c_level", 0.5f }, { "j_attack", 0.7f }, { "j_cutoff", 1500 } })
        .bread (0.7f, 0.45f, 0.5f, 0.4f).room (0.3f, 3.5f));

    // ================================================================= JELLY: pad forward
    v.push_back (B ("Grape Cloud", "Jelly").noJam()
        .g ({ { "out_gain", -4 }, { "mix_pb", 0.5f }, { "j_attack", 1.2f }, { "j_release", 3.0f }, { "j_detune", 0.6f }, { "j_cutoff", 2400 }, { "j_chorus", 0.7f }, { "j_wobble", 0.4f }, { "j_wobble_rate", 0.25f },
              { "pb_cutoff", 200 }, { "pb_crunch", 0 }, { "pb_sustain", 0.9f }, { "pb_release", 0.8f }, { "pb_env", 0.1f } })
        .bread (0.2f, 0.5f, 0.2f, 0.2f).room (0.45f, 6.0f, 0.8f));
    v.push_back (B ("Wobble Mold", "Jelly").noJam()
        .g ({ { "out_gain", -5 }, { "mix_pb", 0.6f }, { "j_wobble", 0.9f }, { "j_wobble_rate", 2.6f }, { "j_cutoff", 1400 }, { "j_reso", 0.45f }, { "j_shape", 0.2f }, { "j_attack", 0.15f }, { "pb_cutoff", 260 }, { "pb_sustain", 0.85f } })
        .bread (0.3f, 0.4f, 0.3f, 0.3f).room (0.25f, 2.5f));
    v.push_back (B ("Marmalade Morning", "Jelly").noJam()
        .g ({ { "out_gain", -5.7f }, { "mix_pb", 0.55f }, { "j_shape", 0.0f }, { "j_cutoff", 4200 }, { "j_sweet", 0.35f }, { "j_detune", 0.5f }, { "j_attack", 0.4f }, { "j_release", 2.0f }, { "crust", 0.3f }, { "pb_cutoff", 280 }, { "pb_sustain", 0.9f } })
        .bread (0.25f, 0.5f, 0.3f, 0.2f).room (0.35f, 4.0f, 0.7f).echo (0.15f, D4, 0.35f));
    v.push_back (B ("Jelly Glass", "Jelly").noJam()
        .g ({ { "out_gain", -5.2f }, { "mix_pb", 0.45f }, { "j_octave", 2 }, { "j_sweet", 0.85f }, { "j_shape", 0.9f }, { "j_cutoff", 5000 }, { "j_reso", 0.35f }, { "j_attack", 0.08f }, { "j_chorus", 0.7f }, { "pb_cutoff", 240 }, { "pb_sustain", 0.9f } })
        .bread (0.2f, 0.3f, 0.3f, 0.2f).room (0.4f, 5.0f, 0.8f));
    v.push_back (B ("Preserves", "Jelly").noJam()
        .g ({ { "out_gain", -5.5f }, { "mix_pb", 0.6f }, { "j_octave", 0 }, { "j_cutoff", 650 }, { "j_shape", 0.3f }, { "j_detune", 0.55f }, { "j_attack", 0.9f }, { "j_release", 2.5f }, { "crust", -0.4f }, { "pb_cutoff", 180 }, { "pb_sub", 0.8f }, { "pb_sustain", 0.9f } })
        .bread (0.3f, 0.6f, 0.4f, 0.3f).room (0.35f, 5.0f, 0.7f));
    v.push_back (B ("Apricot Haze", "Jelly").jam (D8).pb ("x---------------").j ("xxxxxxxxxxxxxxxx").c ("................")
        .g ({ { "out_gain", -3.2f }, { "mix_pb", 0.5f }, { "jam_chop", 0.55f }, { "jam_gate", 0.6f }, { "j_cutoff", 2600 }, { "j_shape", 0.6f }, { "j_attack", 0.3f }, { "j_chorus", 0.6f }, { "pb_sustain", 0.9f }, { "pb_cutoff", 230 } })
        .bread (0.25f, 0.4f, 0.3f, 0.2f).echo (0.3f, D8d, 0.55f).room (0.35f, 4.0f));
    v.push_back (B ("Set Overnight", "Jelly").noJam()
        .g ({ { "out_gain", -6.2f }, { "mix_pb", 0.5f }, { "j_attack", 2.8f }, { "j_release", 6.0f }, { "j_sustain", 1.0f }, { "j_cutoff", 1800 }, { "j_wobble", 0.5f }, { "j_wobble_rate", 0.12f }, { "j_detune", 0.7f },
              { "pb_cutoff", 190 }, { "pb_sustain", 1.0f }, { "pb_release", 1.5f }, { "pb_crunch", 0 } })
        .bread (0.15f, 0.5f, 0.3f, 0.3f).room (0.5f, 9.0f, 0.9f));
    v.push_back (B ("Spoonful", "Jelly").noJam()
        .g ({ { "out_gain", 2.9f }, { "mix_pb", 0.6f }, { "j_attack", 0.005f }, { "j_decay", 0.7f }, { "j_sustain", 0.25f }, { "j_release", 0.5f }, { "j_cutoff", 2000 }, { "j_shape", 0.6f }, { "j_sweet", 0.4f },
              { "pb_decay", 0.5f }, { "pb_sustain", 0.4f }, { "pb_cutoff", 350 } })
        .bread (0.3f, 0.4f, 0.5f, 0.3f).room (0.25f, 2.0f));

    // ================================================================= PEANUT BUTTER: bass forward
    v.push_back (B ("Chunky", "Peanut Butter").jam (D16).pb ("x.x.x.xAx.x.x.xA").j ("xxxxxxxxxxxxxxxx").c ("................")
        .g ({ { "out_gain", -3.4f }, { "mix_jelly", 0.5f }, { "pb_crunch", 1.0f }, { "pb_shape", 0.1f }, { "pb_cutoff", 900 }, { "pb_reso", 0.4f }, { "pb_env", 0.6f }, { "pb_decay", 0.16f }, { "pb_sustain", 0.5f }, { "jam_chop", 0 } })
        .bread (0.5f, 0.5f, 0.4f, 0.3f));
    v.push_back (B ("Creamy", "Peanut Butter").noJam()
        .g ({ { "out_gain", -5.7f }, { "mix_jelly", 0.45f }, { "pb_crunch", 0 }, { "pb_shape", 0 }, { "pb_cutoff", 160 }, { "pb_sub", 0.9f }, { "pb_env", 0.15f }, { "pb_sustain", 0.95f }, { "pb_release", 0.25f }, { "pb_glide", 0.1f }, { "j_cutoff", 1500 } })
        .bread (0.3f, 0.6f, 0.2f, 0.2f));
    v.push_back (B ("Roof Of Mouth", "Peanut Butter").jam (D16).pb ("x.Ax.xA.x.Ax.oA.").j ("xxxxxxxxxxxxxxxx").c ("................")
        .g ({ { "out_gain", -1.3f }, { "mix_jelly", 0.45f }, { "pb_reso", 0.85f }, { "pb_env", 0.85f }, { "pb_decay", 0.14f }, { "pb_cutoff", 180 }, { "pb_shape", 0.3f }, { "pb_sustain", 0.3f }, { "pb_glide", 0.05f }, { "jam_chop", 0 }, { "toast", 0.3f } })
        .bread (0.4f, 0.5f, 0.5f, 0.2f).echo (0.12f, D8d));
    v.push_back (B ("Stuck Spoon", "Peanut Butter").jam (D16).pb ("x-x-o-x-x--xo-x-").j ("xxxxxxxxxxxxxxxx").c ("................")
        .g ({ { "out_gain", -4.3f }, { "mix_jelly", 0.5f }, { "pb_glide", 0.22f }, { "pb_sustain", 0.9f }, { "pb_cutoff", 420 }, { "pb_reso", 0.3f }, { "pb_shape", 0.5f }, { "jam_chop", 0 } })
        .bread (0.4f, 0.5f, 0.3f, 0.3f));
    v.push_back (B ("Nutty Split", "Peanut Butter").noJam()
        .g ({ { "out_gain", -3.3f }, { "pb_follow", 2 }, { "pb_split", 60 }, { "pb_cutoff", 500 }, { "pb_crunch", 0.4f }, { "pb_env", 0.5f }, { "pb_decay", 0.3f }, { "pb_sustain", 0.6f }, { "pb_glide", 0.04f }, { "j_attack", 0.05f }, { "j_cutoff", 2400 } })
        .bread (0.5f, 0.5f, 0.4f, 0.3f));
    v.push_back (B ("Jar Bottom", "Peanut Butter").jam (D8).pb ("x-----x-x-----o-").j ("xxxxxxxxxxxxxxxx").c ("................")
        .g ({ { "out_gain", -3.8f }, { "mix_jelly", 0.5f }, { "pb_octave", 0 }, { "pb_sub", 0.6f }, { "pb_cutoff", 300 }, { "pb_crunch", 0.3f }, { "pb_sustain", 0.85f }, { "pb_decay", 0.5f }, { "jam_chop", 0 }, { "j_attack", 0.5f } })
        .bread (0.5f, 0.6f, 0.3f, 0.3f));
    v.push_back (B ("Peanut Gallop", "Peanut Butter").jam (D16).pb ("x.xxx.xxx.xxx.xA").j ("xxxxxxxxxxxxxxxx").c ("t...t...t...t...")
        .g ({ { "out_gain", -1.4f }, { "mix_jelly", 0.55f }, { "pb_decay", 0.1f }, { "pb_sustain", 0.2f }, { "pb_cutoff", 500 }, { "pb_env", 0.6f }, { "pb_crunch", 0.5f }, { "c_level", 0.6f }, { "jam_chop", 0 } })
        .bread (0.7f, 0.5f, 0.3f, 0.3f));

    // ================================================================= LEFTOVERS: odd ones
    v.push_back (B ("Midnight Snack", "Leftovers").jam (D16, 0.3f, 0.7f).pb ("x-------..x-----").j ("xxxxxxxxxxxxxxxx").c ("s..s.s..s..s.s.s")
        .g ({ { "out_gain", -4.3f }, { "j_cutoff", 700 }, { "j_attack", 0.8f }, { "crust", -0.5f }, { "c_level", 0.35f }, { "c_tone", 0.3f }, { "pb_cutoff", 200 }, { "pb_crunch", 0 }, { "jam_chop", 0 } })
        .bread (0.3f, 0.5f, 0.3f, 0.3f).echo (0.3f, D8d, 0.6f).room (0.4f, 5.0f, 0.8f));
    v.push_back (B ("Sandwich Press", "Leftovers").jam (D16).pb ("x...x...x...x...").j ("xxxxxxxxxxxxxxxx").c ("t...t...t...t.t.")
        .g ({ { "out_gain", -3.4f }, { "toast", 1.0f }, { "pb_crunch", 0.7f }, { "pb_cutoff", 600 }, { "pb_decay", 0.2f }, { "pb_sustain", 0.3f }, { "c_level", 0.8f }, { "j_cutoff", 3000 }, { "j_detune", 0.7f }, { "jam_chop", 0 } })
        .bread (1.0f, 0.6f, 0.6f, 0.5f).s ("bread", 1.0f));
    v.push_back (B ("Stale Loaf", "Leftovers").jam (D16, 0.4f).pb ("x..x....x.x.....").j ("x..x..x.x..x..x.").c ("c.......c.....c.")
        .g ({ { "out_gain", -0.1f }, { "crust", -1.0f }, { "jam_chop", 1.0f }, { "jam_gate", 0.3f }, { "j_cutoff", 900 }, { "j_attack", 0.003f }, { "j_shape", 0.9f }, { "pb_cutoff", 240 }, { "c_tone", 0.1f }, { "c_decay", 0.2f }, { "c_level", 0.5f } })
        .bread (0.3f, 0.3f, 0.2f, 0.2f).room (0.0f, 1.0f));
    v.push_back (B ("Food Fight", "Leftovers").jam (D16, 0.2f, 1.0f).pb ("xAoxxAoxxAoxxAox").j ("BxBxBxBxBxBxBxBx").c ("tscstscstscstscs")
        .g ({ { "out_gain", -2.9f }, { "jam_chop", 0.8f }, { "jam_gate", 0.5f }, { "pb_crunch", 0.8f }, { "pb_reso", 0.6f }, { "pb_cutoff", 500 }, { "pb_decay", 0.12f }, { "pb_sustain", 0.3f }, { "j_reso", 0.5f }, { "toast", 0.6f }, { "c_level", 0.6f } })
        .bread (0.7f, 0.5f, 0.8f, 0.7f).echo (0.2f, D16, 0.5f));

    // ================================================================= UTILITY
    v.push_back (B ("Plain Bread", "Init").s ("out_gain", -2.7f));

    std::vector<FactoryPreset> out;
    for (auto& b : v) out.push_back (std::move (b.p));
    return out;
}
} // namespace

const std::vector<FactoryPreset>& factoryPresets() { static const std::vector<FactoryPreset> v = build(); return v; }

} // namespace pbj
