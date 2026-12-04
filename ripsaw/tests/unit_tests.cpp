// RIPSAW engine tests. Plain C++, no framework: every CHECK counts, any failure returns 1.
#include "dsp/Engine.h"
#include <cstdio>
#include <functional>
#include <memory>

using namespace rs;
static long checks = 0, fails = 0;
#define CHECK(c, ...) do { ++checks; if (! (c)) { ++fails; std::printf ("FAIL %s:%d  %s  ", __FILE__, __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Note { double tOn, tOff; int note; int vel = 100; };
struct Run { std::vector<float> l, r; std::vector<LogEvent> log; int maxVoices = 0; };
using Tweak = std::function<void (Params&, double)>;

static Run run (Params p, const std::vector<Note>& notes, double seconds, double sr = 48000, int block = 256, bool playing = true,
                double bpm = 170, const Tweak& tweak = {}, bool randBlocks = false)
{
    auto e = std::make_unique<Engine>();
    e->prepare (sr, 4096); e->enableLog (200000);
    struct Ev { int64_t s; MidiEvent m; };
    std::vector<Ev> evs;
    for (auto& n : notes)
    {
        evs.push_back ({ (int64_t) (n.tOn * sr), { 0, 0x90, (uint8_t) n.note, (uint8_t) n.vel } });
        evs.push_back ({ (int64_t) (n.tOff * sr), { 0, 0x80, (uint8_t) n.note, 0 } });
    }
    std::stable_sort (evs.begin(), evs.end(), [] (auto& a, auto& b) { return a.s < b.s; });
    const int64_t total = (int64_t) (seconds * sr);
    Run out; out.l.resize ((size_t) total); out.r.resize ((size_t) total);
    Rng rr; rr.seed (99);
    size_t ei = 0;
    for (int64_t pos = 0; pos < total;)
    {
        const int n = (int) std::min<int64_t> (total - pos, randBlocks ? 1 + (int) (rr.uni() * 700) : block);
        std::vector<MidiEvent> m;
        while (ei < evs.size() && evs[ei].s < pos + n) { auto x = evs[ei].m; x.offset = (int) std::max<int64_t> (0, evs[ei].s - pos); m.push_back (x); ++ei; }
        TransportInfo t; t.playing = playing; t.hasPpq = playing; t.bpm = bpm; t.ppq = (double) pos / sr * bpm / 60.0;
        if (tweak) tweak (p, (double) pos / sr);
        e->process (out.l.data() + pos, out.r.data() + pos, n, m.data(), (int) m.size(), t, p);
        out.maxVoices = std::max (out.maxVoices, e->viz.voices.load());
        pos += n;
    }
    out.log = e->getLog();
    return out;
}
static float rms (const std::vector<float>& x, double t0, double t1, double sr = 48000)
{
    double s = 0; const size_t a = (size_t) (t0 * sr), b = std::min (x.size(), (size_t) (t1 * sr));
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return b > a ? (float) std::sqrt (s / (double) (b - a)) : 0.0f;
}
static float peak (const std::vector<float>& x) { float p = 0; for (float v : x) p = std::max (p, std::abs (v)); return p; }
static float maxStep (const std::vector<float>& x) { float p = 0; for (size_t i = 1; i < x.size(); ++i) p = std::max (p, std::abs (x[i] - x[i - 1])); return p; }
static bool finite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }
static double maxDiff (const std::vector<float>& a, const std::vector<float>& b) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return d; }
static float highRms (const std::vector<float>& x, float hz, double t0, double t1)
{
    OnePoleLP a; a.setCutoff (hz, 48000.0f);
    std::vector<float> y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = x[i] - a.process (x[i]);
    return rms (y, t0, t1);
}
/// Fundamental from zero crossings of a low-passed copy.
static float pitchHz (const std::vector<float>& x, double t0, double t1)
{
    OnePoleLP a, b; a.setCutoff (300.0f, 48000.0f); b.setCutoff (300.0f, 48000.0f);
    int n = 0; float prev = 0; int64_t first = -1, last = -1;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const float y = b.process (a.process (x[i]));
        if ((double) i >= t0 * 48000 && (double) i < t1 * 48000 && prev <= 0 && y > 0) { if (first < 0) first = (int64_t) i; last = (int64_t) i; ++n; }
        prev = y;
    }
    return n > 1 ? (float) (n - 1) * 48000.0f / (float) (last - first) : 0.0f;
}
static Params clean()
{
    Params p; p.rev_on = false; p.echo_on = false; p.gore_drive = 0; p.gore_cab = 0; p.rage = 0.5f; p.loud = 0; p.brk_crush = 0; p.brk_chaos = 0; p.pump = 0;
    return p;
}
static void setLane (Params& p, int lane, std::initializer_list<int> v) { int i = 0; for (int x : v) p.lane[lane][i++] = x; }
static void clearLanes (Params& p) { for (auto& l : p.lane) for (int& v : l) v = 0; }
static const std::vector<Note> chord = { { 0.0, 3.0, 45 }, { 0.0, 3.0, 52 }, { 0.0, 3.0, 57 } };

int main()
{
    // ---- idle is silent; default patch plays, stays under the ceiling, and dies
    {
        auto r = run (Params(), {}, 1.0);
        CHECK (peak (r.l) == 0.0f, "idle peak %g", peak (r.l));
        auto q = run (Params(), { { 0.1, 1.0, 45 }, { 0.1, 1.0, 57 } }, 22.0);
        CHECK (finite (q.l) && finite (q.r), "non-finite");
        CHECK (rms (q.l, 0.2, 1.0) > 0.02f, "playing rms %g", rms (q.l, 0.2, 1.0));
        CHECK (rms (q.l, 21.0, 22.0) < 1.0e-5f, "tail rms %g", rms (q.l, 21.0, 22.0));
        CHECK (peak (q.l) <= 0.996f && peak (q.r) <= 0.996f, "peak %g", peak (q.l));
    }

    // ---- the break is on the grid to the sample, swung or not, at any block size
    for (double swing : { 0.0, 0.4 })
        for (int block : { 64, 256, 1000 })
        {
            Params p = clean(); p.brk_swing = (float) swing;
            const double bpm = 174.0, sr = 48000;
            auto r = run (p, { { 0.01, 3.9, 48 } }, 4.0, sr, block, true, bpm);
            int n = 0; double worst = 0;
            for (auto& e : r.log)
            {
                if (e.kind != 0) continue;
                const double ppq = (double) e.sample / sr * bpm / 60.0, D = 0.25;
                const double k = std::floor (ppq / D + 0.5 - (swing > 0 ? 0.2 : 0.0));
                worst = std::max (worst, std::abs (ppq - GridStepper::stepTime ((int64_t) k, D, swing)) * 60.0 / bpm * sr);
                ++n;
            }
            CHECK (worst <= 1.01 && n > 30, "swing %.1f block %d: %d hits, worst %.2f samples", swing, block, n, worst);
        }

    // ---- chop lane: a roll plays its hits inside one step, evenly; a buzz plays eight
    for (int chop : { XRoll2, XRoll3, XRoll4, XBuzz, XDrop })
    {
        Params p = clean(); clearLanes (p);
        p.lane[LaneSnare][4] = SSnare; p.lane[LaneChop][4] = chop;
        const double bpm = 120.0;   // a 1/16 step is 6000 samples
        auto r = run (p, { { 0.0, 1.9, 48 } }, 2.0, 48000, 256, true, bpm);
        std::vector<int64_t> t; for (auto& e : r.log) if (e.kind == 0 && e.value == 2) t.push_back (e.sample);
        static const int want[kXValues] = { 1, 2, 3, 4, 8, 1 };
        bool even = true; for (size_t i = 1; i < t.size(); ++i) if (std::llabs ((t[i] - t[i - 1]) - 6000 / want[chop]) > 1) even = false;
        CHECK ((int) t.size() == want[chop] && even && t.front() == 24000 && t.back() < 30000, "chop %d: %d hits, first %lld", chop, (int) t.size(), t.empty() ? -1LL : (long long) t.front());
    }

    // ---- chaos adds hits, the same ones whatever the block size; zero chaos adds none
    {
        Params p = clean(); p.brk_chaos = 0.8f;
        auto a = run (p, chord, 3.0, 48000, 64), b = run (p, chord, 3.0, 48000, 512);
        size_t na = 0, nb = 0, n0 = 0; for (auto& e : a.log) na += e.kind == 0; for (auto& e : b.log) nb += e.kind == 0;
        p.brk_chaos = 0; auto c = run (p, chord, 3.0); for (auto& e : c.log) n0 += e.kind == 0;
        CHECK (na == nb && na > n0 + 10, "chaos hits %zu / %zu, plain %zu", na, nb, n0);
    }

    // ---- when the break runs: with keys, with the host, or never
    {
        auto hits = [] (int mode, bool keys, bool playing)
        {
            Params p = clean(); p.brk_run = mode;
            auto r = run (p, keys ? chord : std::vector<Note> {}, 3.0, 48000, 256, playing);
            int n = 0; for (auto& e : r.log) n += e.kind == 0; return n;
        };
        CHECK (hits (0, true, true) > 20 && hits (0, false, true) == 0, "with keys: %d / %d", hits (0, true, true), hits (0, false, true));
        CHECK (hits (1, false, true) > 20 && hits (1, true, false) == 0, "with host: %d / %d", hits (1, false, true), hits (1, true, false));
        CHECK (hits (2, true, true) == 0, "off: %d", hits (2, true, true));
        Params p = clean();
        auto r = run (p, { { 0.2501, 2.0, 50 } }, 2.5, 48000, 256, false);
        int64_t first = -1; for (auto& e : r.log) if (e.kind == 0) { first = e.sample; break; }
        CHECK (first == (int64_t) (0.2501 * 48000), "stopped host: first hit %lld, note %lld", (long long) first, (long long) (0.2501 * 48000));
    }

    // ---- blade: pitch is right; mono mode glides with one voice; poly uses several
    {
        Params p = clean(); p.brk_run = 2; p.osc_wave = 2; p.osc_detune = 0; p.osc_sub = 0; p.flt_cutoff = 16000; p.flt_env = 0; p.osc_sync = 0; p.osc_octave = 2;
        auto r = run (p, { { 0.0, 1.5, 45 } }, 1.5);
        CHECK (std::abs (pitchHz (r.l, 0.5, 1.4) - 110.0f) < 0.6f, "A2 measured %.2f Hz", pitchHz (r.l, 0.5, 1.4));
        p.osc_octave = 1;
        auto o = run (p, { { 0.0, 1.5, 57 } }, 1.5);
        CHECK (std::abs (pitchHz (o.l, 0.5, 1.4) - 110.0f) < 0.6f, "octave -1 measured %.2f Hz", pitchHz (o.l, 0.5, 1.4));
        p.osc_octave = 2; p.voice_mode = 1; p.glide = 0.3f;
        auto m = run (p, { { 0.0, 2.0, 45 }, { 1.0, 2.0, 57 } }, 2.0);
        const float mid = pitchHz (m.l, 1.02, 1.08), end = pitchHz (m.l, 1.7, 1.95);
        CHECK (m.maxVoices == 1 && mid > 115.0f && mid < 200.0f && std::abs (end - 220.0f) < 3.0f, "mono: voices %d, mid-glide %.1f Hz, end %.1f Hz", m.maxVoices, mid, end);
        p.voice_mode = 0;
        auto q = run (p, chord, 1.0);
        CHECK (q.maxVoices == 3, "poly voices %d", q.maxVoices);
        std::vector<Note> many; for (int i = 0; i < 14; ++i) many.push_back ({ 0.02 * i, 1.0, 40 + i * 3 });
        CHECK (run (p, many, 1.0).maxVoices == kVoices, "voice limit %d", run (p, many, 1.0).maxVoices);
    }

    // ---- scream (hard sync) and each gore type add harmonics; the cabinet removes the fizz on top
    {
        auto share = [] (float splitHz, std::function<void (Params&)> f)
        {
            Params p = clean(); p.brk_run = 2; p.flt_cutoff = 16000; p.flt_env = 0; p.osc_wave = 2; p.osc_sync = 0; p.osc_detune = 0; p.osc_sub = 0; p.gore_tone = 1;
            f (p);
            auto r = run (p, { { 0.0, 1.0, 45 } }, 1.0);
            return highRms (r.l, splitHz, 0.3, 0.9) / (rms (r.l, 0.3, 0.9) + 1.0e-9f);
        };
        auto fizzOf = [] (std::function<void (Params&)> f)
        {   // absolute level above about 9 kHz (four cascaded high-passes)
            Params p = clean(); p.brk_run = 2; p.flt_cutoff = 16000; p.flt_env = 0; p.osc_wave = 0; p.osc_sync = 0; p.osc_detune = 0; p.osc_sub = 0; p.gore_tone = 1;
            f (p);
            auto r = run (p, { { 0.0, 1.0, 69 } }, 1.0);
            OnePoleLP lp[4]; for (auto& x : lp) x.setCutoff (9000.0f, 48000.0f);
            for (auto& v : r.l) for (auto& x : lp) v -= x.process (v);
            return rms (r.l, 0.3, 0.9);
        };
        const float plain = share (600.0f, [] (Params&) {});
        const float scream = share (600.0f, [] (Params& p) { p.osc_sync = 0.8f; });
        CHECK (scream > 2.0f * plain, "scream: %.3f vs %.3f", scream, plain);
        for (int t = 0; t < 4; ++t)
        {
            const float b = share (600.0f, [t] (Params& p) { p.gore_type = t; p.gore_drive = 0.8f; });
            CHECK (b > 1.5f * plain, "gore type %d: %.3f vs %.3f", t, b, plain);
            const float fizz = fizzOf ([t] (Params& p) { p.gore_type = t; p.gore_drive = 0.8f; });
            const float cab = fizzOf ([t] (Params& p) { p.gore_type = t; p.gore_drive = 0.8f; p.gore_cab = 1.0f; });
            CHECK (cab < 0.6f * fizz, "cabinet on type %d: fizz %g -> %g", t, fizz, cab);
        }
    }

    // ---- pump: the kick ducks the synth
    {
        auto dip = [] (float pump)
        {
            Params p = clean(); clearLanes (p); p.pump = pump; p.brk_level = 0.0f; p.amp_sustain = 1.0f; p.flt_env = 0;
            setLane (p, LaneKick, { 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0 });
            auto r = run (p, chord, 3.0, 48000, 256, true, 120);
            return rms (r.l, 2.005, 2.03) / rms (r.l, 2.6, 2.95);
        };
        CHECK (dip (1.0f) < 0.35f && dip (0.0f) > 0.8f, "pump dip %.2f, without %.2f", dip (1.0f), dip (0.0f));
    }

    // ---- crush and glitch change the sound; glitch off is bit-identical to no glitch lane
    {
        Params p = clean();
        auto a = run (p, chord, 2.0);
        Params c = p; c.crush_bits = 0.8f; c.crush_rate = 0.6f;
        CHECK (maxDiff (a.l, run (c, chord, 2.0).l) > 0.05, "crush made no difference");
        Params g = p; g.gl_on = true; setLane (g, LaneGlitch, { 0, 0, 2, 2, 0, 0, 4, 0, 3, 3, 0, 0, 6, 0, 5, 0 });
        auto b = run (g, chord, 2.0);
        CHECK (maxDiff (a.l, b.l) > 0.05 && finite (b.l) && peak (b.l) <= 0.996f, "glitch: diff %g", maxDiff (a.l, b.l));
        g.gl_on = false;
        CHECK (maxDiff (a.l, run (g, chord, 2.0).l) == 0.0, "glitch off changed the sound");
    }

    // ---- the same audio whatever the block size (everything on)
    {
        Params p; p.echo_on = true; p.brk_swing = 0.3f; p.brk_chaos = 0.6f; p.gl_on = true; p.wub_amt = 0.6f; p.crush_bits = 0.3f; p.crush_rate = 0.3f;
        setLane (p, LaneChop, { 0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 2, 0, 0, 0, 0, 5 });
        setLane (p, LaneGlitch, { 0, 0, 0, 0, 0, 0, 2, 2, 0, 0, 0, 0, 4, 0, 3, 3 });
        auto a = run (p, chord, 3.5, 48000, 32), b = run (p, chord, 3.5, 48000, 512), c = run (p, chord, 3.5, 48000, 0, true, 170, {}, true);
        CHECK (maxDiff (a.l, b.l) < 1.0e-4, "block 32 vs 512: %g", maxDiff (a.l, b.l));
        // the hall's mix fades in per chunk during the first milliseconds, so irregular blocks differ slightly there
        CHECK (maxDiff (a.l, c.l) < 5.0e-2, "block 32 vs random: %g", maxDiff (a.l, c.l));
        p.rev_on = false;
        auto d = run (p, chord, 3.5, 48000, 32), f = run (p, chord, 3.5, 48000, 0, true, 170, {}, true);
        CHECK (maxDiff (d.l, f.l) < 2.0e-2, "block 32 vs random, hall off: %g", maxDiff (d.l, f.l));
    }

    // ---- no clicks from the synth: stealing, retriggers, parameter jumps (break off, soft patch)
    {
        Params p = clean(); p.brk_run = 2; p.osc_wave = 2; p.osc_sub = 0; p.flt_cutoff = 1500; p.flt_env = 0.1f; p.amp_attack = 0.01f; p.amp_release = 0.05f;
        std::vector<Note> many; for (int i = 0; i < 40; ++i) many.push_back ({ 0.05 * i, 0.05 * i + 0.4, 48 + (i * 7) % 24 });
        auto r = run (p, many, 3.0);
        CHECK (maxStep (r.l) < 0.12f, "steal / retrigger max step %g", maxStep (r.l));
        Rng rr; rr.seed (5);
        auto tw = [&rr] (Params& q, double t)
        {
            if (std::fmod (t, 0.25) < 0.006)
            {
                q.synth_level = rr.uni(); q.gore_cab = rr.uni(); q.gore_tone = rr.uni(); q.flt_cutoff = 300 + 3000 * rr.uni(); q.pump = rr.uni();
                q.out_gain = -6 + 6 * rr.uni(); q.rev_mix = 0.5f * rr.uni(); q.rev_on = rr.uni() > 0.3f; q.wub_amt = rr.uni(); q.osc_detune = rr.uni(); q.loud = 0.3f * rr.uni();
            }
        };
        auto q = run (p, { { 0.0, 5.8, 45 }, { 0.0, 5.8, 52 }, { 0.0, 5.8, 57 } }, 6.0, 48000, 256, true, 170, tw);
        CHECK (maxStep (q.l) < 0.15f && finite (q.l), "parameter jumps max step %g", maxStep (q.l));
    }

    // ---- every extreme at several sample rates stays finite and bounded
    for (double sr : { 22050.0, 44100.0, 96000.0, 192000.0 })
        for (int type = 0; type < 4; ++type)
        {
            Params p; p.gore_type = type; p.gore_drive = 1; p.rage = 1; p.loud = 1; p.flt_reso = 1; p.flt_type = type % 3; p.osc_sync = 1; p.osc_noise = 1; p.osc_sub = 1;
            p.kick_drive = 1; p.brk_drive = 1; p.brk_crush = 1; p.brk_chaos = 1; p.crush_bits = 1; p.crush_rate = 1; p.echo_on = true; p.echo_fb = 0.9f; p.rev_decay = 14;
            p.gl_on = true; p.pitch_env = 24; p.wub_amt = 1; p.out_gain = 12; p.flt_cutoff = 16000;
            for (int i = 0; i < kSteps; ++i) { p.lane[LaneKick][i] = 2; p.lane[LaneSnare][i] = 1 + i % 3; p.lane[LaneHat][i] = 1 + i % 3; p.lane[LaneChop][i] = i % kXValues; p.lane[LaneGlitch][i] = i % kGValues; }
            std::vector<Note> n; for (int i = 0; i < 12; ++i) n.push_back ({ 0.1 * i, 2.5, 24 + i * 9 });
            auto r = run (p, n, 3.0, sr, 333);
            CHECK (finite (r.l) && finite (r.r) && peak (r.l) <= 0.996f && peak (r.r) <= 0.996f && rms (r.l, 0.5, 2.5, sr) > 0.01f, "sr %.0f type %d: peak %g rms %g", sr, type, peak (r.l), rms (r.l, 0.5, 2.5, sr));
        }

    std::printf ("%ld checks, %ld failed\n", checks, fails);
    return fails ? 1 : 0;
}
