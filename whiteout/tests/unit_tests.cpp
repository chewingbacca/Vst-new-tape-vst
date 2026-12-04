// WHITEOUT engine tests. Plain C++, no framework: every CHECK counts, any failure returns 1.
#include "dsp/Engine.h"
#include <cstdio>
#include <functional>
#include <memory>

using namespace wo;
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
/// Level above a frequency, through a steep (four-pole) high-pass.
static float airRms (const std::vector<float>& x, float hz, double t0, double t1)
{
    Svf a, b; a.set (hz, 1.4142f, 48000.0f); b.set (hz, 1.4142f, 48000.0f);
    std::vector<float> y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = b.tick (a.tick (x[i]).hp).hp;
    return rms (y, t0, t1);
}
static Params clean()
{
    Params p; p.rev_on = false; p.echo_on = false; p.chorus = 0; p.pump_amt = 0; p.blow_drive = 0; p.blow_tone = 1; p.squash = 0; p.drift = 0;
    p.osc_layer = 0; p.osc_sub = 0; p.flt_cutoff = 18000; p.flt_env = 0; p.amp_sustain = 1; p.vel_sens = 0;
    return p;
}
static void setLane (Params& p, int lane, std::initializer_list<int> v) { int i = 0; for (int x : v) p.lane[lane][i++] = x; }
static std::vector<LogEvent> notesOf (const Run& r) { std::vector<LogEvent> o; for (auto& e : r.log) if (e.kind == 2) o.push_back (e); return o; }
static const std::vector<Note> chord = { { 0.0, 3.0, 45 }, { 0.0, 3.0, 52 }, { 0.0, 3.0, 57 } };

int main()
{
    {   // nothing in, nothing out
        auto r = run (Params(), {}, 1.0);
        CHECK (peak (r.l) == 0.0f && peak (r.r) == 0.0f, "peak %g", peak (r.l));
    }
    {   // pitch and octave
        Params p = clean(); p.osc_wave = 1; p.osc_detune = 0;
        auto a = run (p, { { 0.1, 1.9, 45 } }, 2.0);
        CHECK (std::abs (pitchHz (a.l, 0.5, 1.8) - 110.0f) < 1.0f, "%.2f Hz", pitchHz (a.l, 0.5, 1.8));
        p.osc_octave = 3;
        auto b = run (p, { { 0.1, 1.9, 45 } }, 2.0);
        CHECK (std::abs (pitchHz (b.l, 0.5, 1.8) - 220.0f) < 2.0f, "%.2f Hz", pitchHz (b.l, 0.5, 1.8));
        p.osc_octave = 2; p.master_tune = 100;
        auto c = run (p, { { 0.1, 1.9, 45 } }, 2.0);
        CHECK (std::abs (pitchHz (c.l, 0.5, 1.8) - 116.54f) < 1.0f, "%.2f Hz", pitchHz (c.l, 0.5, 1.8));
    }
    {   // every wave makes sound; width 0 is mono, width 1 is not
        for (int w = 0; w < 3; ++w)
        {
            Params p = clean(); p.osc_wave = w; p.osc_width = 0;
            auto a = run (p, chord, 1.0);
            CHECK (rms (a.l, 0.2, 0.9) > 0.02f && finite (a.l), "wave %d rms %g", w, rms (a.l, 0.2, 0.9));
            CHECK (maxDiff (a.l, a.r) < 1.0e-5, "wave %d width 0 diff %g", w, maxDiff (a.l, a.r));
            p.osc_width = 1;
            auto b = run (p, chord, 1.0);
            CHECK (maxDiff (b.l, b.r) > 0.02, "wave %d width 1 diff %g", w, maxDiff (b.l, b.r));
        }
    }
    {   // the super saw is brighter and wider in pitch than one saw: detune beats
        Params p = clean(); p.osc_detune = 0;
        auto a = run (p, { { 0.0, 3.0, 57 } }, 3.0);
        p.osc_detune = 1;
        auto b = run (p, { { 0.0, 3.0, 57 } }, 3.0);
        float lo = 1.0e9f, hi = 0; for (double t = 0.5; t < 2.9; t += 0.05) { const float v = rms (b.l, t, t + 0.05); lo = std::min (lo, v); hi = std::max (hi, v); }
        float lo0 = 1.0e9f, hi0 = 0; for (double t = 0.5; t < 2.9; t += 0.05) { const float v = rms (a.l, t, t + 0.05); lo0 = std::min (lo0, v); hi0 = std::max (hi0, v); }
        CHECK (hi / lo > 1.15f * hi0 / lo0, "detuned swing %g, plain %g", hi / lo, hi0 / lo0);
    }
    {   // arp: on the grid, in order
        Params p = clean(); p.arp_on = true; p.arp_div = 10; p.arp_mode = 0; p.arp_oct = 2;
        auto r = run (p, chord, 3.0, 48000, 256, true, 120);
        auto n = notesOf (r);
        CHECK (n.size() >= 22 && n.size() <= 24, "%zu notes", n.size());
        int64_t worst = 0; for (auto& e : n) { const int64_t k = (e.sample + 3000) / 6000; worst = std::max<int64_t> (worst, std::llabs (e.sample - k * 6000)); }
        CHECK (worst <= 1, "worst %lld samples off the grid", (long long) worst);
        const int want[7] = { 45, 52, 57, 57, 64, 69, 45 };
        bool ok = n.size() >= 7; for (int i = 0; ok && i < 7; ++i) ok = n[(size_t) i].value == want[i];
        CHECK (ok, "up order wrong: %d %d %d %d", n[0].value, n[1].value, n[2].value, n[3].value);
        p.arp_mode = 1;
        auto d = notesOf (run (p, chord, 1.0, 48000, 256, true, 120));
        CHECK (d.size() > 2 && d[0].value == 69 && d[1].value == 64, "down starts %d %d", d[0].value, d[1].value);
        p.arp_mode = 2; p.arp_oct = 1;
        auto u = notesOf (run (p, chord, 1.0, 48000, 256, true, 120));
        CHECK (u.size() > 5 && u[0].value == 45 && u[2].value == 57 && u[3].value == 52 && u[4].value == 45 && u[5].value == 52, "up-down %d %d %d %d %d", u[0].value, u[1].value, u[2].value, u[3].value, u[4].value);
        p.arp_mode = 4;
        auto pl = notesOf (run (p, { { 0.0, 2.0, 57 }, { 0.001, 2.0, 45 }, { 0.002, 2.0, 52 } }, 1.0, 48000, 256, true, 120));
        CHECK (pl.size() > 3 && pl[0].value == 57 && pl[1].value == 45 && pl[2].value == 52 && pl[3].value == 57, "as played %d %d %d", pl[0].value, pl[1].value, pl[2].value);
        p.arp_mode = 5;
        auto ch = notesOf (run (p, chord, 1.0, 48000, 256, true, 120));
        CHECK (ch.size() >= 6 && ch[0].sample == ch[1].sample && ch[1].sample == ch[2].sample, "chord mode strikes together");
    }
    {   // arp lane: rests, octaves, ratchets; swing; length
        Params p = clean(); p.arp_on = true; p.arp_oct = 1;
        setLane (p, LaneArp, { 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0 });
        auto a = notesOf (run (p, chord, 2.0, 48000, 256, true, 120));
        CHECK (a.size() == 8, "%zu notes with every other step resting", a.size());
        setLane (p, LaneArp, { 2, 3, 4, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 });
        auto b = notesOf (run (p, chord, 1.0, 48000, 256, true, 120));
        CHECK (b.size() > 4 && b[0].value == 57 && b[1].value == 40, "octave up / down gave %d %d", b[0].value, b[1].value);
        CHECK (b.size() > 4 && b[2].value == 57 && b[3].value == 57 && b[3].sample - b[2].sample == 3000, "ratchet: %d then %d, %lld apart", b[2].value, b[3].value, (long long) (b[3].sample - b[2].sample));
        Params s = clean(); s.arp_on = true; s.arp_swing = 0.5f;
        auto sw = notesOf (run (s, chord, 1.0, 48000, 256, true, 120));
        CHECK (sw.size() > 3 && sw[1].sample - sw[0].sample == 7500 && sw[2].sample - sw[0].sample == 12000, "swing: %lld %lld", (long long) (sw[1].sample - sw[0].sample), (long long) (sw[2].sample - sw[0].sample));
    }
    {   // arp glitch: changes the line, and is the same every time
        Params p = clean(); p.arp_on = true;
        auto a = notesOf (run (p, chord, 3.0)); p.arp_glitch = 1;
        auto b = notesOf (run (p, chord, 3.0)); auto c = notesOf (run (p, chord, 3.0, 48000, 64));
        bool same = b.size() == c.size(); for (size_t i = 0; same && i < b.size(); ++i) same = b[i].sample == c[i].sample && b[i].value == c[i].value;
        CHECK (same, "glitch differs between runs");
        bool diff = a.size() != b.size(); for (size_t i = 0; ! diff && i < a.size(); ++i) diff = a[i].value != b[i].value;
        CHECK (diff, "glitch changed nothing");
        CHECK (b.size() > a.size(), "glitch ratchets: %zu vs %zu", b.size(), a.size());
    }
    {   // stopped host: the arp starts on the key; nothing hangs after release
        Params p = clean(); p.arp_on = true; p.amp_release = 0.1f;
        auto r = run (p, { { 0.37, 2.0, 57 }, { 0.37, 2.0, 60 } }, 4.0, 48000, 256, false, 120);
        auto n = notesOf (r);
        CHECK (! n.empty() && std::llabs (n[0].sample - 17760) <= 1, "first note at %lld", n.empty() ? -1LL : (long long) n[0].sample);
        CHECK (n.size() >= 12 && n.back().sample < 96000 + 6000, "%zu notes, last at %lld", n.size(), (long long) n.back().sample);
        CHECK (rms (r.l, 3.0, 4.0) < 1.0e-5f, "still sounding: %g", rms (r.l, 3.0, 4.0));
        // gate length
        p.arp_gate = 0.2f; auto s = run (p, chord, 2.0, 48000, 256, true, 120);
        p.arp_gate = 0.9f; auto l = run (p, chord, 2.0, 48000, 256, true, 120);
        CHECK (rms (l.l, 0.5, 1.9) > 1.5f * rms (s.l, 0.5, 1.9), "gate 0.9 %g vs 0.2 %g", rms (l.l, 0.5, 1.9), rms (s.l, 0.5, 1.9));
        // switching the arp off while it runs leaves nothing stuck
        Params q = clean(); q.arp_on = true; q.amp_release = 0.1f;
        auto t = run (q, chord, 4.0, 48000, 256, true, 120, [] (Params& pp, double tt) { pp.arp_on = tt < 1.0; });
        CHECK (rms (t.l, 2.0, 2.9) < 1.0e-5f, "stuck after arp off: %g", rms (t.l, 2.0, 2.9));
    }
    {   // mono arp with a full gate slides between notes instead of re-striking
        Params p = clean(); p.arp_on = true; p.voice_mode = 1; p.arp_gate = 1.0f; p.glide = 0.05f; p.amp_attack = 0.05f;
        auto r = run (p, chord, 2.0, 48000, 256, true, 120);
        float lo = 1.0e9f; for (double t = 0.5; t < 1.9; t += 0.01) lo = std::min (lo, rms (r.l, t, t + 0.01));
        CHECK (lo > 0.3f * rms (r.l, 0.5, 1.9), "legato dips to %g of %g", lo, rms (r.l, 0.5, 1.9));
    }
    {   // pump: ducks on the beat, and ducks the reverb tail too (it sits after the reverb)
        Params p = clean(); p.pump_amt = 1; p.pump_div = 4;
        auto r = run (p, chord, 3.0, 48000, 256, true, 120);
        CHECK (rms (r.l, 1.004, 1.02) < 0.25f * rms (r.l, 0.95, 0.995), "on beat %g, before %g", rms (r.l, 1.004, 1.02), rms (r.l, 0.95, 0.995));
        p.pump_amt = 0; auto dry = run (p, chord, 3.0, 48000, 256, true, 120);
        CHECK (maxStep (r.l) < 1.1f * maxStep (dry.l) + 0.01f, "pump click %g vs %g", maxStep (r.l), maxStep (dry.l));
        Params q = clean(); q.rev_on = true; q.rev_mix = 0.6f; q.rev_decay = 8; q.pump_amt = 1;
        auto t = run (q, { { 0.0, 0.3, 57 } }, 3.0, 48000, 256, true, 120);
        CHECK (rms (t.l, 2.004, 2.02) < 0.3f * rms (t.l, 1.95, 1.995) && rms (t.l, 1.95, 1.995) > 1.0e-4f, "tail on beat %g, before %g", rms (t.l, 2.004, 2.02), rms (t.l, 1.95, 1.995));
    }
    {   // gate lane
        Params p = clean(); p.gate_on = true; p.gate_div = 10; p.gate_smooth = 0;
        setLane (p, LaneGate, { 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0 });
        auto r = run (p, chord, 2.0, 48000, 256, true, 120);
        CHECK (rms (r.l, 1.135, 1.24) < 0.01f * rms (r.l, 1.01, 1.115), "shut %g, open %g", rms (r.l, 1.135, 1.24), rms (r.l, 1.01, 1.115));
        p.gate_depth = 0.5f;
        auto h = run (p, chord, 2.0, 48000, 256, true, 120);
        const float ratio = rms (h.l, 1.135, 1.24) / rms (h.l, 1.01, 1.115);
        CHECK (ratio > 0.3f && ratio < 0.7f, "half depth ratio %g", ratio);
        setLane (p, LaneGate, { 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2 }); p.gate_depth = 1;
        auto g = run (p, chord, 2.0, 48000, 256, true, 120);
        CHECK (rms (g.l, 1.075, 1.12) < 0.02f * rms (g.l, 1.01, 1.055), "half step: late %g, early %g", rms (g.l, 1.075, 1.12), rms (g.l, 1.01, 1.055));
    }
    {   // blowout: drive adds highs and flattens; the three shapes differ; changing shape does not click
        Params p = clean(); p.osc_wave = 1; p.osc_detune = 0; p.flt_cutoff = 600;
        auto a = run (p, chord, 1.5); p.blow_drive = 0.8f;
        auto b = run (p, chord, 1.5);
        CHECK (highRms (b.l, 3000, 0.3, 1.4) / rms (b.l, 0.3, 1.4) > 1.5f * highRms (a.l, 3000, 0.3, 1.4) / rms (a.l, 0.3, 1.4), "drive adds no highs");
        CHECK (peak (b.l) / rms (b.l, 0.3, 1.4) < peak (a.l) / rms (a.l, 0.3, 1.4), "drive does not flatten");
        p.blow_type = 1; auto c = run (p, chord, 1.5); p.blow_type = 2; auto d = run (p, chord, 1.5);
        CHECK (maxDiff (b.l, c.l) > 0.02 && maxDiff (c.l, d.l) > 0.02, "shapes alike");
        CHECK (finite (c.l) && finite (d.l) && peak (d.l) < 1.0f, "fold peak %g", peak (d.l));
        Params q = clean(); q.blow_drive = 0.3f; q.flt_cutoff = 800;
        auto s = run (q, chord, 2.0, 48000, 256, true, 120, [] (Params& pp, double tt) { pp.blow_type = (int) (tt * 4) % 3; });
        q.blow_type = 0; auto ref = run (q, chord, 2.0);
        CHECK (maxStep (s.l) < 2.0f * maxStep (ref.l) + 0.02f, "shape change step %g vs %g", maxStep (s.l), maxStep (ref.l));
    }
    {   // squash: quiet playing comes up towards loud playing
        Params p = clean(); p.vel_sens = 1; p.lim_on = false;
        auto la = run (p, { { 0.0, 2.0, 57, 127 } }, 2.0), qa = run (p, { { 0.0, 2.0, 57, 12 } }, 2.0);
        p.squash = 1;
        auto lb = run (p, { { 0.0, 2.0, 57, 127 } }, 2.0), qb = run (p, { { 0.0, 2.0, 57, 12 } }, 2.0);
        const float r0 = rms (la.l, 0.5, 1.9) / rms (qa.l, 0.5, 1.9), r1 = rms (lb.l, 0.5, 1.9) / rms (qb.l, 0.5, 1.9);
        CHECK (r0 > 8.0f && r1 < 0.45f * r0, "range %g -> %g", r0, r1);
        // and it lifts the highs of a dull sound
        Params d = clean(); d.flt_cutoff = 900; d.lim_on = false;
        auto x = run (d, chord, 2.0); d.squash = 1; auto y = run (d, chord, 2.0);
        CHECK (airRms (y.l, 4000, 0.5, 1.9) / rms (y.l, 0.5, 1.9) > 2.0f * airRms (x.l, 4000, 0.5, 1.9) / rms (x.l, 0.5, 1.9), "squash adds no air");
        // silence stays silent
        auto z = run (p, { { 0.0, 0.5, 57 } }, 4.0);
        CHECK (rms (z.l, 3.0, 4.0) < 1.0e-5f, "squash holds noise up: %g", rms (z.l, 3.0, 4.0));
    }
    {   // crush
        Params p = clean();
        auto a = run (p, chord, 1.0); p.crush_bits = 0.8f; auto b = run (p, chord, 1.0); p.crush_bits = 0; p.crush_rate = 0.8f; auto c = run (p, chord, 1.0);
        CHECK (maxDiff (a.l, b.l) > 0.01 && maxDiff (a.l, c.l) > 0.01 && finite (b.l) && finite (c.l), "crush does nothing");
    }
    {   // same audio whatever the block size
        Params p; p.arp_on = true; p.arp_glitch = 0.5f; p.gate_on = true; p.rev_shimmer = 0.3f; p.crush_rate = 0.2f;
        auto a = run (p, chord, 3.0, 48000, 64), b = run (p, chord, 3.0, 48000, 1024), c = run (p, chord, 3.0, 48000, 256, true, 170, {}, true);
        CHECK (maxDiff (a.l, b.l) < 1.0e-4 && maxDiff (a.r, b.r) < 1.0e-4, "64 vs 1024: %g", maxDiff (a.l, b.l));
        CHECK (maxDiff (a.l, c.l) < 5.0e-2, "random blocks: %g", maxDiff (a.l, c.l));   // the reverb's wet fade-in runs per block
        CHECK (rms (c.l, 2.0, 3.0) > 0.0f && std::abs (rms (a.l, 1.0, 3.0) / rms (c.l, 1.0, 3.0) - 1.0f) < 0.02f, "random blocks level");
    }
    {   // sample rates: same pitch and level
        Params p = clean(); p.osc_wave = 1; p.osc_detune = 0;
        const float ref = rms (run (p, { { 0.1, 1.9, 45 } }, 2.0).l, 0.5, 1.8);
        for (double sr : { 44100.0, 96000.0 })
        {
            auto r = run (p, { { 0.1, 1.9, 45 } }, 2.0, sr);
            CHECK (std::abs (rms (r.l, 0.5, 1.8, sr) / ref - 1.0f) < 0.05f, "level at %g: %g vs %g", sr, rms (r.l, 0.5, 1.8, sr), ref);
        }
    }
    {   // twelve notes on eight voices; everything at full; the limiter holds
        Params p; p.blow_drive = 1; p.squash = 1; p.rev_mix = 1; p.echo_fb = 0.9f; p.echo_mix = 1; p.rev_shimmer = 1; p.osc_noise = 1; p.osc_layer = 1; p.osc_sub = 1; p.flt_reso = 1; p.out_gain = 12;
        std::vector<Note> many; for (int i = 0; i < 12; ++i) many.push_back ({ 0.02 * i, 3.0, 36 + i * 4, 127 });
        auto r = run (p, many, 4.0);
        CHECK (r.maxVoices <= kVoices && finite (r.l) && finite (r.r), "voices %d", r.maxVoices);
        CHECK (peak (r.l) <= 0.996f && peak (r.r) <= 0.996f, "peak %g", peak (r.l));
    }
    {   // mono: last note wins, releasing returns to the held one
        Params p = clean(); p.voice_mode = 1; p.osc_wave = 1; p.osc_detune = 0; p.glide = 0;
        auto r = run (p, { { 0.0, 3.0, 45 }, { 1.0, 2.0, 57 } }, 3.0);
        CHECK (std::abs (pitchHz (r.l, 0.3, 0.9) - 110.0f) < 1.5f && std::abs (pitchHz (r.l, 1.3, 1.9) - 220.0f) < 3.0f && std::abs (pitchHz (r.l, 2.3, 2.9) - 110.0f) < 1.5f,
               "%g %g %g", pitchHz (r.l, 0.3, 0.9), pitchHz (r.l, 1.3, 1.9), pitchHz (r.l, 2.3, 2.9));
    }
    {   // the tail ends
        auto r = run (Params(), { { 0.0, 1.0, 57 }, { 0.0, 1.0, 64 } }, 40.0);
        CHECK (rms (r.l, 39.0, 40.0) < 1.0e-5f, "tail %g", rms (r.l, 39.0, 40.0));
    }
    {   // random settings: always finite and under the ceiling
        Rng g; g.seed (4242);
        for (int k = 0; k < 40; ++k)
        {
            Params p;
            p.osc_wave = (int) (g.uni() * 3); p.osc_octave = (int) (g.uni() * 4); p.osc_detune = g.uni(); p.osc_width = g.uni(); p.osc_pw = 0.05f + 0.45f * g.uni(); p.osc_layer = g.uni();
            p.osc_sub = g.uni(); p.osc_noise = g.uni(); p.drift = g.uni(); p.voice_mode = (int) (g.uni() * 2); p.glide = 0.5f * g.uni();
            p.flt_type = (int) (g.uni() * 3); p.flt_cutoff = 40.0f * std::exp2 (8.8f * g.uni()); p.flt_reso = g.uni(); p.flt_env = 2 * g.uni() - 1; p.flt_decay = 0.01f + 2 * g.uni();
            p.amp_attack = 0.001f + 0.3f * g.uni(); p.amp_decay = 0.01f + g.uni(); p.amp_sustain = g.uni(); p.amp_release = 0.01f + g.uni();
            p.arp_on = g.uni() < 0.6f; p.arp_mode = (int) (g.uni() * 6); p.arp_div = (int) (g.uni() * kNumDivisions); p.arp_oct = 1 + (int) (g.uni() * 4); p.arp_gate = 0.05f + 0.95f * g.uni();
            p.arp_swing = 0.75f * g.uni(); p.arp_len = 2 + (int) (g.uni() * 15); p.arp_glitch = g.uni();
            p.chorus = g.uni(); p.echo_on = g.uni() < 0.7f; p.echo_mix = g.uni(); p.echo_div = (int) (g.uni() * kNumDivisions); p.echo_fb = 0.9f * g.uni();
            p.rev_on = g.uni() < 0.7f; p.rev_mix = g.uni(); p.rev_decay = 0.3f + 11 * g.uni(); p.rev_size = g.uni(); p.rev_shimmer = g.uni();
            p.gate_on = g.uni() < 0.5f; p.gate_div = (int) (g.uni() * kNumDivisions); p.gate_depth = g.uni(); p.gate_smooth = g.uni();
            p.pump_amt = g.uni(); p.pump_div = (int) (g.uni() * kNumDivisions); p.pump_shape = g.uni();
            p.blow_type = (int) (g.uni() * 3); p.blow_drive = g.uni(); p.blow_tone = g.uni(); p.crush_bits = g.uni(); p.crush_rate = g.uni(); p.squash = g.uni(); p.out_gain = -24 + 36 * g.uni();
            for (auto& l : p.lane[LaneArp]) l = (int) (g.uni() * (float) kAValues);
            for (auto& l : p.lane[LaneGate]) l = (int) (g.uni() * (float) kGValues);
            std::vector<Note> ns; for (int i = 0; i < 10; ++i) { const double t = 1.5 * g.uni(); ns.push_back ({ t, t + 0.05 + g.uni(), 30 + (int) (g.uni() * 60), 1 + (int) (g.uni() * 126) }); }
            auto r = run (p, ns, 2.5, k % 3 == 0 ? 44100 : 48000, 256, k % 2 == 0, 60 + 140 * g.uni(), {}, k % 4 == 0);
            CHECK (finite (r.l) && finite (r.r) && peak (r.l) <= 0.996f && peak (r.r) <= 0.996f, "case %d: peak %g", k, peak (r.l));
        }
    }

    std::printf ("%ld checks, %ld failed\n", checks, fails);
    return fails ? 1 : 0;
}
