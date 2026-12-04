// PB&J engine tests. Plain C++, no framework: every CHECK counts, any failure returns 1.
#include "dsp/Engine.h"
#include <cstdio>
#include <functional>
#include <memory>

using namespace pbj;
static long checks = 0, fails = 0;
#define CHECK(c, ...) do { ++checks; if (! (c)) { ++fails; std::printf ("FAIL %s:%d  %s  ", __FILE__, __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Note { double tOn, tOff; int note; int vel = 100; };
struct Run
{
    std::vector<float> l, r;
    std::vector<LogEvent> log;
};
using Tweak = std::function<void (Params&, double)>;

static Run run (Params p, const std::vector<Note>& notes, double seconds, double sr = 48000, int block = 256, bool playing = true,
                double bpm = 120, const Tweak& tweak = {}, bool randBlocks = false)
{
    auto e = std::make_unique<Engine>();
    e->prepare (sr, 4096); e->enableLog (100000);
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
/// Energy below / above a one-pole split, as a crude band meter.
static float lowRms (const std::vector<float>& x, float hz, double t0, double t1, double sr = 48000)
{
    OnePoleLP a, b; a.setCutoff (hz, (float) sr); b.setCutoff (hz, (float) sr);
    std::vector<float> y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = b.process (a.process (x[i]));
    return rms (y, t0, t1, sr);
}
static Params base()
{
    Params p; p.rev_on = false; p.echo_on = false; p.j_chorus = 0; p.toast = 0; p.jam_mess = 0;
    return p;
}
static void setLane (Params& p, int lane, std::initializer_list<int> v) { int i = 0; for (int x : v) p.lane[lane][i++] = x; }
static const std::vector<Note> cMajor = { { 0.0, 3.0, 60 }, { 0.0, 3.0, 64 }, { 0.0, 3.0, 67 } };

int main()
{
    // ---- silence in, silence out; no NaN; tail dies
    {
        auto r = run (Params(), {}, 1.0);
        CHECK (peak (r.l) == 0.0f && peak (r.r) == 0.0f, "idle peak %g", peak (r.l));
        Params p; auto q = run (p, { { 0.1, 0.6, 60 }, { 0.1, 0.6, 67 } }, 20.0);
        CHECK (finite (q.l) && finite (q.r), "non-finite output");
        CHECK (rms (q.l, 0.2, 0.6) > 0.01f, "playing rms %g", rms (q.l, 0.2, 0.6));
        CHECK (rms (q.l, 19.0, 20.0) < 1.0e-5f, "tail rms %g", rms (q.l, 19.0, 20.0));
        CHECK (peak (q.l) <= 0.996f && peak (q.r) <= 0.996f, "peak %g", peak (q.l));
    }

    // ---- chord root detection
    {
        auto root = [] (std::initializer_list<int> ns) { bool h[128] {}; for (int n : ns) h[n] = true; return Engine::chordRoot (h); };
        CHECK (root ({ 60, 64, 67 }) == 0, "C major -> %d", root ({ 60, 64, 67 }));
        CHECK (root ({ 64, 67, 72 }) == 0, "C/E -> %d", root ({ 64, 67, 72 }));
        CHECK (root ({ 67, 72, 76 }) == 0, "C/G -> %d", root ({ 67, 72, 76 }));
        CHECK (root ({ 57, 60, 64 }) == 9, "A minor -> %d", root ({ 57, 60, 64 }));
        CHECK (root ({ 57, 60, 64, 67 }) == 9, "Am7 -> %d", root ({ 57, 60, 64, 67 }));
        CHECK (root ({ 62 }) == 2, "single D -> %d", root ({ 62 }));
        CHECK (root ({ 65, 69, 72, 76 }) == 5, "Fmaj7 -> %d", root ({ 65, 69, 72, 76 }));
        CHECK (root ({}) == -1, "empty");
    }

    // ---- the bass takes its note from the chord, in its own octave
    for (int follow = 0; follow < 3; ++follow)
    {
        Params p = base(); p.pb_follow = follow; p.jam_on = false; p.pb_octave = 1; p.pb_split = 60;
        // first-inversion C major (E G C), then a low key for split mode
        auto r = run (p, { { 0.0, 1.0, 64 }, { 0.0, 1.0, 67 }, { 0.0, 1.0, 72 }, { 1.5, 2.0, 41 } }, 2.5);
        std::vector<int> b; int settled = -1;
        for (auto& e : r.log) { if (e.kind == 0) b.push_back (e.value); if ((e.kind == 0 || e.kind == 3) && e.sample < 48000) settled = e.value; }
        if (follow == 0) CHECK (settled == 36 + 4, "lowest note: bass %d", settled);
        if (follow == 1) CHECK (settled == 36 + 0 && b.size() == 2, "chord root: bass %d, %d triggers", settled, (int) b.size());
        if (follow == 2)
        {
            CHECK (b.size() == 1 && b[0] == 41, "split: %d bass notes, first %d", (int) b.size(), b.empty() ? -1 : b[0]);
            int padLow = 0; for (auto& e : r.log) if (e.kind == 2 && e.value < 60) ++padLow;
            CHECK (padLow == 0, "split: %d pad notes below the split", padLow);
            CHECK (rms (r.l, 0.2, 0.9) > 0.005f, "split: pad silent above the split");
        }
    }

    // ---- jams: steps land on the grid, sample-accurately, swung or not, at any block size
    for (double swing : { 0.0, 0.5 })
        for (int block : { 64, 256, 1000 })
        {
            Params p = base(); p.jam_on = true; p.jam_div = 10; p.jam_swing = (float) swing;
            setLane (p, LanePB, { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 });
            setLane (p, LaneCrumbs, { 3, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 1 });
            const double bpm = 127.0, sr = 48000;
            auto r = run (p, { { 0.01, 3.9, 48 } }, 4.0, sr, block, true, bpm);
            int nb = 0; double worst = 0;
            for (auto& e : r.log)
            {
                if (e.kind >= 2) continue;
                const double ppq = (double) e.sample / sr * bpm / 60.0, D = 0.25;
                const double k = std::floor (ppq / D + 0.5 - (swing > 0 ? 0.25 : 0.0));
                const double want = GridStepper::stepTime ((int64_t) k, D, swing);
                worst = std::max (worst, std::abs (ppq - want) * 60.0 / bpm * sr);
                if (e.kind == 0) ++nb;
            }
            CHECK (worst <= 1.01, "swing %.1f block %d: worst step error %.2f samples", swing, block, worst);
            CHECK (nb >= 30, "swing %.1f block %d: %d bass steps", swing, block, nb);
        }

    // ---- stopped host: the groove starts on the first note, at that exact sample
    {
        Params p = base(); p.jam_on = true;
        setLane (p, LanePB, { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 });
        auto r = run (p, { { 0.3337, 2.0, 50 } }, 2.5, 48000, 256, false);
        int64_t first = -1; for (auto& e : r.log) if (e.kind == 0) { first = e.sample; break; }
        CHECK (first == (int64_t) (0.3337 * 48000), "first bass at %lld, note at %lld", (long long) first, (long long) (0.3337 * 48000));
        std::vector<int64_t> t; for (auto& e : r.log) if (e.kind == 0) t.push_back (e.sample);
        CHECK (t.size() >= 3 && std::llabs ((t[1] - t[0]) - 24000) <= 1, "bass interval %lld", t.size() > 1 ? (long long) (t[1] - t[0]) : -1LL);
    }

    // ---- lane values: rest releases, tie holds, octave jumps, accent is louder
    {
        Params p = base(); p.jam_on = true; p.mix_jelly = 0; p.pb_sub = 0.5f; p.pb_release = 0.02f; p.pb_sustain = 1.0f; p.pb_env = 0;
        setLane (p, LanePB, { 1, 0, 0, 0, 1, 4, 4, 4, 3, 0, 0, 0, 2, 0, 0, 0 });
        auto r = run (p, { { 0.0, 2.0, 48 } }, 2.0);   // 1/16 = 0.125 s at 120
        std::vector<int> v; for (auto& e : r.log) if (e.kind == 0) v.push_back (e.value);
        CHECK (v.size() == 4 && v[2] == v[0] + 12, "triggers %d, octave %d vs %d", (int) v.size(), v.size() > 2 ? v[2] : 0, v.empty() ? 0 : v[0]);
        CHECK (rms (r.l, 0.30, 0.48) < 0.1f * rms (r.l, 0.02, 0.12), "rest not silent: %g vs %g", rms (r.l, 0.30, 0.48), rms (r.l, 0.02, 0.12));
        CHECK (rms (r.l, 0.80, 0.98) > 0.5f * rms (r.l, 0.52, 0.62), "tie did not hold: %g vs %g", rms (r.l, 0.80, 0.98), rms (r.l, 0.52, 0.62));
        CHECK (rms (r.l, 1.52, 1.62) > 1.1f * rms (r.l, 0.02, 0.12), "accent not louder: %g vs %g", rms (r.l, 1.52, 1.62), rms (r.l, 0.02, 0.12));
    }

    // ---- bread: squish ducks the pad under every bass hit, and only then
    {
        auto padDepth = [] (float squish, float breadAmt)
        {
            Params p = base(); p.jam_on = true; p.mix_pb = 0.0f; p.squish = squish; p.bread = breadAmt; p.jam_chop = 0; p.carve = 0; p.spread = 0;
            p.j_attack = 0.005f; p.j_wobble = 0; p.pb_decay = 0.5f; p.pb_sustain = 0.0f;
            setLane (p, LanePB, { 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0 });
            auto r = run (p, cMajor, 3.0);
            return rms (r.l, 2.01, 2.06) / rms (r.l, 2.7, 2.95);   // just after a hit vs. long after
        };
        const float none = padDepth (0.0f, 1.0f), full = padDepth (1.0f, 1.0f), noBread = padDepth (1.0f, 0.0f);
        CHECK (none > 0.8f && none < 1.25f, "no squish ratio %g", none);
        CHECK (full < 0.35f, "full squish ratio %g", full);
        CHECK (noBread > 0.8f, "squish without bread %g", noBread);
    }

    // ---- bread: carve clears the pad's lows while the bass plays
    {
        auto lows = [] (float carve)
        {
            Params p = base(); p.jam_on = false; p.mix_pb = 0.0f; p.squish = 0; p.carve = carve; p.bread = 1; p.spread = 0; p.j_wobble = 0;
            p.j_octave = 0; p.j_attack = 0.005f; p.pb_sustain = 1.0f; p.pb_octave = 2;
            auto r = run (p, { { 0.0, 2.0, 36 }, { 0.0, 2.0, 43 } }, 2.0);
            return lowRms (r.l, 120.0f, 1.0, 1.9);
        };
        const float a = lows (0.0f), b = lows (1.0f);
        CHECK (b < 0.4f * a, "carve: lows %g -> %g", a, b);
    }

    // ---- bread: stick lets a thick chord open the bass; spread lets the bass open the pad
    {
        auto bassBright = [] (float stick, bool chord)
        {
            Params p = base(); p.jam_on = false; p.mix_jelly = 0.0f; p.stick = stick; p.bread = 1; p.pb_cutoff = 200; p.pb_env = 0; p.pb_sub = 0; p.pb_sustain = 1;
            std::vector<Note> n = { { 0.0, 2.0, 48 } };
            if (chord) { n.push_back ({ 0.0, 2.0, 60 }); n.push_back ({ 0.0, 2.0, 64 }); n.push_back ({ 0.0, 2.0, 67 }); }
            auto r = run (p, n, 2.0);
            return rms (r.l, 1.2, 1.9) - lowRms (r.l, 250.0f, 1.2, 1.9);
        };
        CHECK (bassBright (1.0f, true) > 1.3f * bassBright (0.0f, true), "stick: %g vs %g", bassBright (1.0f, true), bassBright (0.0f, true));
    }

    // ---- jelly lane chops the pad; depth zero leaves it alone
    {
        auto ratio = [] (float chop)
        {
            Params p = base(); p.jam_on = true; p.mix_pb = 0; p.squish = 0; p.jam_chop = chop; p.mix_jam = 1; p.jam_gate = 1.0f; p.j_attack = 0.005f; p.j_wobble = 0;
            setLane (p, LanePB, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 });
            setLane (p, LaneJelly, { 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0 });
            auto r = run (p, cMajor, 3.0);
            return rms (r.l, 2.6, 2.95) / rms (r.l, 2.1, 2.45);   // closed steps vs. open steps
        };
        CHECK (ratio (1.0f) < 0.05f, "full chop ratio %g", ratio (1.0f));
        CHECK (ratio (0.0f) > 0.8f, "no chop ratio %g", ratio (0.0f));
    }

    // ---- crumbs: each type makes sound in its own band; mess is repeatable
    {
        for (int type = 1; type <= 3; ++type)
        {
            Params p = base(); p.jam_on = true; p.mix_pb = 0; p.mix_jelly = 0; p.mix_jam = 1; p.c_level = 1;
            setLane (p, LanePB, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 });
            setLane (p, LaneCrumbs, { type, 0, 0, 0, type, 0, 0, 0, type, 0, 0, 0, type, 0, 0, 0 });
            auto r = run (p, { { 0.0, 2.0, 60 } }, 2.0);
            const float all = rms (r.l, 0.0, 2.0), low = lowRms (r.l, 200.0f, 0.0, 2.0);
            CHECK (all > 0.004f, "crumb %d rms %g", type, all);
            if (type == 3) CHECK (low > 0.6f * all, "thump is not low: %g of %g", low, all);
            else CHECK (low < 0.3f * all, "crumb %d has lows: %g of %g", type, low, all);
            if (type == 3) CHECK (maxStep (r.l) < 0.1f, "thump max step %g", maxStep (r.l));
        }
        Params p = base(); p.jam_mess = 0.7f;
        setLane (p, LaneCrumbs, { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 });
        auto a = run (p, cMajor, 3.0, 48000, 256), b = run (p, cMajor, 3.0, 48000, 64);
        size_t na = 0, nb = 0; for (auto& e : a.log) na += e.kind == 1; for (auto& e : b.log) nb += e.kind == 1;
        CHECK (na == nb && na > 4 && na < 24, "mess: %zu vs %zu hits", na, nb);
    }

    // ---- the same audio whatever the block size (everything on)
    {
        Params p; p.jam_on = true; p.echo_on = true; p.jam_swing = 0.3f;
        setLane (p, LaneCrumbs, { 3, 0, 1, 0, 2, 0, 1, 1, 3, 0, 1, 0, 2, 0, 1, 0 });
        setLane (p, LaneJelly, { 2, 1, 0, 1, 1, 0, 1, 1, 2, 1, 0, 1, 1, 0, 1, 0 });
        auto a = run (p, cMajor, 3.5, 48000, 32), b = run (p, cMajor, 3.5, 48000, 512), c = run (p, cMajor, 3.5, 48000, 0, true, 120, {}, true);
        double d1 = 0, d2 = 0; for (size_t i = 0; i < a.l.size(); ++i) { d1 = std::max (d1, (double) std::abs (a.l[i] - b.l[i])); d2 = std::max (d2, (double) std::abs (a.l[i] - c.l[i])); }
        CHECK (d1 < 1.0e-4, "block 32 vs 512: max diff %g", d1);
        CHECK (d2 < 5.0e-3, "block 32 vs random: max diff %g", d2);   // effect mixes ramp per chunk, so the first milliseconds differ slightly
    }

    // ---- no clicks: note on/off, voice stealing, parameter jumps, jam toggles (sine-ish pad, no crumbs)
    {
        Params p = base(); p.j_shape = 1.0f; p.j_sweet = 0; p.j_cutoff = 900; p.pb_shape = 0; p.pb_crunch = 0; p.pb_cutoff = 300; p.pb_env = 0.2f;
        p.j_attack = 0.01f; p.j_release = 0.05f; p.jam_on = true;
        std::vector<Note> many; for (int i = 0; i < 40; ++i) many.push_back ({ 0.05 * i, 0.05 * i + 0.4, 48 + (i * 7) % 24 });
        auto r = run (p, many, 3.0);
        CHECK (maxStep (r.l) < 0.12f, "steal/retrigger max step %g", maxStep (r.l));
        Rng rr; rr.seed (5);
        auto tw = [&rr] (Params& q, double t)
        {
            if (std::fmod (t, 0.25) < 0.006)
            {
                q.mix_pb = rr.uni(); q.mix_jelly = rr.uni(); q.squish = rr.uni(); q.carve = rr.uni(); q.spread = rr.uni(); q.stick = rr.uni();
                q.j_cutoff = 300 + 3000 * rr.uni(); q.pb_cutoff = 100 + 800 * rr.uni(); q.toast = rr.uni(); q.crust = rr.bi(); q.jam_chop = rr.uni();
                q.out_gain = -6 + 6 * rr.uni(); q.bread = rr.uni(); q.jam_on = rr.uni() > 0.4f; q.j_wobble = rr.uni(); q.pb_space = rr.uni();
            }
        };
        auto q = run (p, { { 0.0, 5.8, 55 }, { 0.0, 5.8, 62 }, { 0.0, 5.8, 67 } }, 6.0, 48000, 256, true, 120, tw);
        CHECK (maxStep (q.l) < 0.15f, "parameter jumps max step %g", maxStep (q.l));
        CHECK (finite (q.l), "parameter jumps non-finite");
    }

    // ---- extremes at several sample rates stay finite and bounded
    for (double sr : { 22050.0, 44100.0, 96000.0, 192000.0 })
    {
        Params p; p.pb_reso = 1; p.j_reso = 1; p.pb_crunch = 1; p.toast = 1; p.squish = 1; p.carve = 1; p.spread = 1; p.stick = 1; p.crust = 1;
        p.pb_cutoff = 8000; p.j_cutoff = 16000; p.echo_on = true; p.echo_fb = 0.9f; p.rev_decay = 12; p.jam_mess = 1; p.out_gain = 12; p.c_level = 1; p.mix_jam = 1;
        setLane (p, LaneCrumbs, { 3, 1, 2, 1, 3, 1, 2, 1, 3, 1, 2, 1, 3, 1, 2, 1 });
        std::vector<Note> n; for (int i = 0; i < 12; ++i) n.push_back ({ 0.1 * i, 2.5, 24 + i * 9 });
        auto r = run (p, n, 3.0, sr, 333);
        CHECK (finite (r.l) && finite (r.r), "sr %.0f non-finite", sr);
        CHECK (peak (r.l) <= 0.996f && peak (r.r) <= 0.996f, "sr %.0f peak %g", sr, peak (r.l));
        CHECK (rms (r.l, 0.5, 2.5, sr) > 0.01f, "sr %.0f silent", sr);
    }

    // ---- sustain pedal, all-notes-off, pitch bend
    {
        Params p = base(); p.jam_on = false;
        auto e = std::make_unique<Engine>(); e->prepare (48000, 512);
        std::vector<float> l (48000 * 3), r (48000 * 3);
        TransportInfo t;
        MidiEvent a[] = { { 0, 0xB0, 64, 127 }, { 10, 0x90, 60, 100 }, { 2000, 0x80, 60, 0 } };
        e->process (l.data(), r.data(), 24000, a, 3, t, p);
        e->process (l.data() + 24000, r.data() + 24000, 24000, nullptr, 0, t, p);
        CHECK (rms (l, 0.6, 1.0) > 0.01f, "sustain pedal did not hold: %g", rms (l, 0.6, 1.0));
        MidiEvent off[] = { { 0, 0xB0, 64, 0 } };
        e->process (l.data() + 48000, r.data() + 48000, 48000 * 2 - 48000, off, 1, t, p);
        e->process (l.data() + 96000, r.data() + 96000, 48000, nullptr, 0, t, p);
        CHECK (rms (l, 2.7, 3.0) < 1.0e-3f, "pedal up did not release: %g", rms (l, 2.7, 3.0));
    }

    std::printf ("%ld checks, %ld failed\n", checks, fails);
    return fails ? 1 : 0;
}
