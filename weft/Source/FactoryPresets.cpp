// The factory bank. Every preset is a way of travelling through whatever sample is loaded; none of them touch Hold.
#include "Presets.h"
#include "Params.h"

namespace wf
{
namespace
{
enum Div { D4 = 4, D8d = 6, D8 = 7, D8t = 8, D16 = 10, D16t = 11, D32 = 12 };
enum { Wave = 0, Swell = 1, Free = 2 };
/// Motion rates, in bars.
enum Bars { B16th = 0, B8th = 1, Bqtr = 2, Bhalf = 3, B1 = 4, B2 = 5, B4 = 6, B8 = 7, B16 = 8, B32 = 9, B64 = 10 };

struct B
{
    FactoryPreset p;
    B (const char* name, const char* category, float gain) { p.name = name; p.category = category; p.values.push_back ({ "out_gain", gain }); }
    B& s (const char* id, float v) { p.values.push_back ({ id, v }); return *this; }
    B& g (std::initializer_list<std::pair<const char*, float>> vs) { for (auto& v : vs) s (v.first, v.second); return *this; }
    B& streams (int n, float position, float spread) { return g ({ { "streams", (float) n }, { "position", position }, { "spread", spread } }); }
    B& grain (float sizeMs, float perSec, float scatter, float edge = 0.3f) { return g ({ { "size", sizeMs }, { "density", perSec }, { "jitter", scatter }, { "shape", edge } }); }
    B& pitch (float semis, float detune, float octaves = 0.0f, float reverse = 0.0f) { return g ({ { "pitch", semis }, { "detune", detune }, { "octaves", octaves }, { "reverse", reverse } }); }
    B& motion (int mode, int bars, float amount, float drift) { return g ({ { "motion_mode", (float) mode }, { "motion_sync", 1 }, { "motion_rate", (float) bars }, { "motion_amt", amount }, { "drift", drift } }); }
    B& motionHz (int mode, float hz, float amount, float drift) { return g ({ { "motion_mode", (float) mode }, { "motion_sync", 0 }, { "motion_hz", hz }, { "motion_amt", amount }, { "drift", drift } }); }
    B& couple (float follow, float react) { return g ({ { "couple", follow }, { "react", react } }); }
    B& burst (int div, float length, float boost, float chance = 1.0f, float stagger = 0.5f)
    { return g ({ { "burst_on", 1 }, { "burst_sync", 1 }, { "burst_div", (float) div }, { "burst_len", length }, { "burst_boost", boost }, { "burst_prob", chance }, { "burst_stagger", stagger } }); }
    B& burstHz (float hz, float length, float boost, float chance = 1.0f, float stagger = 0.5f)
    { return g ({ { "burst_on", 1 }, { "burst_sync", 0 }, { "burst_hz", hz }, { "burst_len", length }, { "burst_boost", boost }, { "burst_prob", chance }, { "burst_stagger", stagger } }); }
    B& space (float width, float tone, float toneSpread) { return g ({ { "width", width }, { "tone", tone }, { "tone_spread", toneSpread } }); }
    B& amp (float attack, float release) { return g ({ { "attack", attack }, { "release", release } }); }
    B& verb (float mix, float decay, float size = 0.7f) { return g ({ { "rev_on", mix > 0 ? 1.0f : 0.0f }, { "rev_mix", mix }, { "rev_decay", decay }, { "rev_size", size } }); }
    B& glide (float seconds) { return s ("glide", seconds); }
    operator FactoryPreset() const { return p; }
};

std::vector<FactoryPreset> build()
{
    return {
        // ---- Weave: streams crossing over each other
        B ("First Thread", "Weave", 0.3f),
        B ("Plain Weave", "Weave", 0.4f).streams (4, 0.35f, 0.6f).grain (260, 6, 0.15f).pitch (0, 0.08f).motion (Wave, B4, 0.6f, 0.15f).couple (0.2f, 0.0f).space (0.9f, 0.0f, 0.3f).verb (0.22f, 3.5f),
        B ("Braid", "Weave", 3.1f).streams (3, 0.4f, 0.3f).grain (340, 5, 0.1f, 0.5f).pitch (0, 0.05f).motion (Wave, B2, 0.45f, 0.1f).couple (0.8f, 0.35f).space (1.0f, 0.1f, 0.5f).verb (0.25f, 4.0f),
        B ("Nine Looms", "Weave", 3.6f).streams (9, 0.5f, 0.9f).grain (180, 5, 0.25f).pitch (0, 0.12f).motion (Wave, B8, 0.8f, 0.3f).couple (0.4f, 0.2f).space (1.0f, 0.0f, 0.6f).verb (0.3f, 5.0f),
        B ("Warp And Weft", "Weave", 3.7f).streams (6, 0.3f, 0.7f).grain (420, 4, 0.2f, 0.6f).pitch (0, 0.06f, 0.15f).motion (Wave, B4, 0.7f, 0.25f).couple (0.55f, 0.5f).space (0.9f, -0.1f, 0.7f).verb (0.28f, 4.5f),
        B ("Shuttle", "Weave", 0.8f).streams (2, 0.5f, 0.5f).grain (150, 12, 0.05f, 0.2f).pitch (0, 0.02f).motion (Wave, B1, 1.0f, 0.0f).couple (0.0f, 0.0f).space (1.0f, 0.15f, 0.2f).verb (0.15f, 2.2f),
        B ("Cat's Cradle", "Weave", 3.5f).streams (5, 0.6f, 0.4f).grain (220, 8, 0.1f).pitch (0, 0.1f, 0.25f).motion (Swell, B2, 0.9f, 0.1f).couple (0.6f, 0.3f).space (0.85f, 0.2f, 0.4f).verb (0.3f, 3.8f),
        B ("Selvedge", "Weave", 0.5f).streams (7, 0.08f, 0.14f).grain (300, 6, 0.3f, 0.4f).pitch (0, 0.07f).motion (Wave, B16, 0.3f, 0.6f).couple (0.5f, 0.15f).space (0.9f, 0.0f, 0.5f).verb (0.26f, 4.2f).glide (3.0f),

        // ---- Cloud: dense, slow, wide
        B ("Lake Fog", "Cloud", -1.2f).streams (7, 0.4f, 0.5f).grain (700, 9, 0.5f, 0.8f).pitch (0, 0.15f).motion (Free, B8, 0.5f, 0.2f).couple (0.3f, 0.0f).space (1.0f, -0.25f, 0.4f).amp (1.2f, 4.0f).verb (0.45f, 7.0f, 0.85f),
        B ("High Cirrus", "Cloud", -0.8f).streams (6, 0.6f, 0.7f).grain (500, 10, 0.6f, 0.7f).pitch (12, 0.2f, 0.2f).motion (Free, B16, 0.6f, 0.3f).couple (0.2f, 0.0f).space (1.0f, 0.35f, 0.5f).amp (1.5f, 5.0f).verb (0.5f, 8.0f, 0.9f),
        B ("Pollen", "Cloud", 1.4f).streams (9, 0.5f, 1.0f).grain (60, 40, 1.0f, 0.3f).pitch (0, 0.25f, 0.3f, 0.3f).motionHz (Free, 0.2f, 0.7f, 0.4f).couple (0.0f, 0.0f).space (1.0f, 0.2f, 0.8f).verb (0.35f, 4.0f),
        B ("Held Breath", "Cloud", -2.4f).streams (5, 0.25f, 0.1f).grain (1200, 5, 0.15f, 1.0f).pitch (0, 0.05f).motion (Swell, B8, 0.25f, 0.05f).couple (0.6f, 0.0f).space (0.9f, -0.15f, 0.3f).amp (2.5f, 6.0f).verb (0.4f, 9.0f, 0.9f).glide (4.0f),
        B ("Milk Glass", "Cloud", -4.3f).streams (8, 0.7f, 0.35f).grain (400, 14, 0.4f, 0.9f).pitch (-12, 0.1f, 0.5f).motion (Wave, B32, 0.4f, 0.2f).couple (0.45f, 0.1f).space (1.0f, -0.4f, 0.2f).amp (1.0f, 4.5f).verb (0.5f, 6.5f, 0.8f),
        B ("Backlit", "Cloud", -1.7f).streams (6, 0.45f, 0.6f).grain (600, 8, 0.35f, 0.8f).pitch (0, 0.12f, 0.0f, 1.0f).motion (Free, B4, 0.5f, 0.25f).couple (0.3f, 0.0f).space (1.0f, 0.1f, 0.5f).amp (0.8f, 4.0f).verb (0.42f, 6.0f),

        // ---- Burst: grains fired in groups
        B ("Flock", "Burst", 3.8f).streams (5, 0.4f, 0.6f).grain (90, 14, 0.2f, 0.2f).pitch (0, 0.08f).motion (Wave, B2, 0.5f, 0.2f).couple (0.3f, 0.0f).burst (D8, 0.4f, 3.0f, 1.0f, 0.7f).space (1.0f, 0.1f, 0.5f).verb (0.25f, 3.0f),
        B ("Morse", "Burst", 5.7f).streams (3, 0.3f, 0.4f).grain (45, 22, 0.05f, 0.1f).pitch (0, 0.0f).motion (Wave, B4, 0.3f, 0.3f).couple (0.2f, 0.0f).burst (D16, 0.5f, 2.0f, 0.65f, 0.33f).space (0.9f, 0.3f, 0.3f).verb (0.15f, 1.8f, 0.4f),
        B ("Sparks", "Burst", 10.1f).streams (7, 0.6f, 0.9f).grain (30, 30, 0.6f, 0.1f).pitch (12, 0.15f, 0.4f).motionHz (Free, 0.6f, 0.8f, 0.3f).couple (0.0f, 0.0f).burstHz (3.3f, 0.2f, 6.0f, 0.7f, 1.0f).space (1.0f, 0.4f, 0.7f).verb (0.3f, 3.5f),
        B ("Tide Pulls", "Burst", -0.2f).streams (6, 0.35f, 0.5f).grain (350, 7, 0.25f, 0.7f).pitch (0, 0.1f).motion (Swell, B4, 0.6f, 0.15f).couple (0.5f, 0.2f).burst (D4, 0.75f, 2.5f, 1.0f, 0.85f).space (1.0f, -0.1f, 0.4f).amp (0.5f, 3.0f).verb (0.35f, 5.0f),
        B ("Hand Claps Of Dust", "Burst", 9.0f).streams (4, 0.5f, 0.8f).grain (20, 45, 0.9f, 0.0f).pitch (0, 0.3f, 0.2f, 0.2f).motion (Free, B1, 0.6f, 0.4f).couple (0.0f, 0.0f).burst (D4, 0.12f, 8.0f, 0.9f, 0.0f).space (1.0f, 0.25f, 0.5f).verb (0.3f, 2.5f, 0.5f),
        B ("Call And Answer", "Burst", 2.4f).streams (2, 0.3f, 0.6f).grain (180, 9, 0.1f, 0.3f).pitch (0, 0.04f).motion (Wave, B8, 0.4f, 0.2f).couple (0.0f, 0.0f).burst (D4, 0.5f, 3.0f, 1.0f, 1.0f).space (1.0f, 0.0f, 0.6f).verb (0.28f, 3.2f),
        B ("Sprinkler", "Burst", 3.9f).streams (8, 0.5f, 0.7f).grain (55, 16, 0.3f, 0.15f).pitch (0, 0.1f, 0.3f).motion (Wave, B1, 0.7f, 0.2f).couple (0.2f, 0.0f).burst (D16t, 0.6f, 2.0f, 0.8f, 1.0f).space (1.0f, 0.2f, 0.6f).verb (0.2f, 2.4f),

        // ---- Drone: nearly still
        B ("One Long Room", "Drone", -1.2f).streams (4, 0.2f, 0.03f).grain (1600, 4, 0.05f, 1.0f).pitch (0, 0.03f).motion (Wave, B64, 0.1f, 0.02f).couple (0.7f, 0.0f).space (0.8f, -0.3f, 0.2f).amp (3.0f, 8.0f).verb (0.45f, 10.0f, 0.95f).glide (6.0f),
        B ("Undertow", "Drone", -1.1f).streams (5, 0.55f, 0.08f).grain (1400, 5, 0.1f, 1.0f).pitch (-12, 0.06f, 0.2f).motion (Swell, B16, 0.15f, 0.05f).couple (0.6f, 0.3f).space (0.9f, -0.5f, 0.3f).amp (2.5f, 7.0f).verb (0.4f, 9.0f, 0.9f).glide (5.0f),
        B ("Organ Of Leaves", "Drone", -2.6f).streams (6, 0.4f, 0.05f).grain (900, 8, 0.08f, 0.9f).pitch (0, 0.02f, 0.6f).motion (Wave, B32, 0.08f, 0.03f).couple (0.5f, 0.0f).space (1.0f, 0.0f, 0.5f).amp (2.0f, 6.0f).verb (0.38f, 7.5f),
        B ("Frozen Frame", "Drone", 0.3f).streams (3, 0.5f, 0.0f).grain (120, 28, 0.01f, 0.6f).pitch (0, 0.03f).motion (Wave, B4, 0.0f, 0.0f).couple (0.0f, 0.0f).space (0.9f, 0.0f, 0.2f).amp (0.4f, 3.0f).verb (0.35f, 6.0f),
        B ("Fifth Above", "Drone", -0.3f).streams (4, 0.3f, 0.06f).grain (1000, 6, 0.06f, 1.0f).pitch (7, 0.04f, 0.4f).motion (Free, B32, 0.12f, 0.04f).couple (0.5f, 0.2f).space (1.0f, 0.15f, 0.4f).amp (2.0f, 7.0f).verb (0.42f, 9.0f, 0.9f).glide (5.0f),

        // ---- Rhythm: short grains on a grid
        B ("Loom Machine", "Rhythm", 6.4f).streams (4, 0.25f, 0.5f).grain (70, 8, 0.0f, 0.1f).pitch (0, 0.0f).motion (Wave, B1, 0.25f, 0.0f).couple (0.0f, 0.0f).burst (D16, 0.35f, 1.0f, 1.0f, 0.5f).space (0.9f, 0.1f, 0.4f).amp (0.005f, 0.2f).verb (0.12f, 1.5f, 0.4f),
        B ("Stitch Counter", "Rhythm", 3.3f).streams (3, 0.6f, 0.3f).grain (40, 16, 0.0f, 0.05f).pitch (0, 0.0f, 0.3f).motion (Wave, B2, 0.5f, 0.0f).couple (0.0f, 0.0f).burst (D8, 0.25f, 2.0f, 1.0f, 0.33f).space (1.0f, 0.2f, 0.5f).amp (0.005f, 0.15f).verb (0.14f, 1.4f, 0.35f),
        B ("Triplet Thread", "Rhythm", 3.3f).streams (3, 0.4f, 0.45f).grain (85, 9, 0.02f, 0.15f).pitch (0, 0.02f).motion (Wave, B4, 0.4f, 0.1f).couple (0.2f, 0.0f).burst (D8t, 0.5f, 1.5f, 1.0f, 1.0f).space (1.0f, 0.05f, 0.5f).amp (0.005f, 0.3f).verb (0.18f, 2.0f),
        B ("Skipping Needle", "Rhythm", 6.6f).streams (5, 0.5f, 0.6f).grain (55, 12, 0.1f, 0.1f).pitch (0, 0.03f, 0.2f, 0.25f).motion (Free, B1, 0.5f, 0.2f).couple (0.0f, 0.3f).burst (D16, 0.45f, 2.0f, 0.55f, 0.8f).space (1.0f, 0.15f, 0.6f).amp (0.005f, 0.25f).verb (0.16f, 1.8f),
        B ("Dotted Lines", "Rhythm", 3.2f).streams (2, 0.3f, 0.5f).grain (130, 7, 0.03f, 0.25f).pitch (0, 0.02f).motion (Wave, B2, 0.35f, 0.1f).couple (0.0f, 0.0f).burst (D8d, 0.4f, 2.0f, 1.0f, 1.0f).space (1.0f, 0.0f, 0.5f).amp (0.01f, 0.4f).verb (0.22f, 2.6f),

        // ---- Broken: reversed, shredded, pitched apart
        B ("Unpicked", "Broken", 4.5f).streams (6, 0.5f, 0.8f).grain (110, 14, 0.7f, 0.2f).pitch (0, 0.4f, 0.5f, 0.5f).motionHz (Free, 1.2f, 0.9f, 0.5f).couple (0.0f, 0.4f).space (1.0f, 0.1f, 0.9f).verb (0.25f, 3.0f),
        B ("Tape In The Wash", "Broken", 1.0f).streams (4, 0.35f, 0.3f).grain (500, 5, 0.2f, 0.6f).pitch (-5, 1.0f, 0.0f, 0.6f).motionHz (Free, 0.35f, 0.6f, 0.3f).couple (0.7f, 0.2f).space (0.9f, -0.35f, 0.5f).verb (0.32f, 4.5f),
        B ("Moth Holes", "Broken", 8.4f).streams (7, 0.6f, 0.7f).grain (160, 9, 0.4f, 0.2f).pitch (0, 0.15f, 0.2f, 0.3f).motion (Wave, B2, 0.6f, 0.3f).couple (0.3f, 1.0f).burstHz (5.7f, 0.5f, 2.0f, 0.45f, 1.0f).space (1.0f, 0.0f, 0.7f).verb (0.28f, 3.5f),
        B ("Backstitch", "Broken", 1.3f).streams (3, 0.45f, 0.4f).grain (280, 7, 0.1f, 0.4f).pitch (0, 0.05f, 0.0f, 1.0f).motion (Wave, B1, 0.5f, 0.1f).couple (0.5f, 0.0f).burst (D8, 0.7f, 2.0f, 0.85f, 0.5f).space (1.0f, 0.1f, 0.4f).verb (0.3f, 3.6f),
        B ("Glass Fibre", "Broken", 5.4f).streams (8, 0.7f, 0.5f).grain (14, 55, 0.3f, 0.0f).pitch (19, 0.3f, 0.6f, 0.2f).motionHz (Free, 2.5f, 0.7f, 0.6f).couple (0.0f, 0.5f).space (1.0f, 0.5f, 0.8f).verb (0.35f, 4.0f),
        B ("Slow Unravel", "Broken", 2.3f).streams (5, 0.1f, 0.2f).grain (800, 4, 0.3f, 0.8f).pitch (-12, 0.2f, 0.3f, 0.4f).motion (Swell, B8, 0.7f, 1.0f).couple (0.6f, 0.4f).space (1.0f, -0.2f, 0.6f).amp (1.5f, 5.0f).verb (0.4f, 7.0f, 0.85f).glide (4.0f),
    };
}
} // namespace

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = build();
    return presets;
}
} // namespace wf
