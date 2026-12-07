// WEFT engine tests. Plain C++, no framework: every CHECK counts, any failure returns 1.
#include "dsp/Engine.h"
#include "dsp/Source.h"
#include <cstdio>
#include <functional>
#include <memory>

using namespace wf;
static long checks = 0, fails = 0;
#define CHECK(c, ...) do { ++checks; if (! (c)) { ++fails; std::printf ("FAIL %s:%d  %s  ", __FILE__, __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Note { double tOn, tOff; int note; };
struct Run { std::vector<float> l, r; std::vector<LogEvent> log; int maxGrains = 0; };
using Tweak = std::function<void (Params&, double)>;

/// Eight one-second steps, each a sine an octave-fraction above the last: where a grain reads decides what you hear.
static SourceAudio staircase (double rate = 48000.0)
{
    SourceAudio s; s.rate = rate; const int n = (int) (8 * rate);
    s.l.resize ((size_t) n); s.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i) { const int k = (int) (i / rate); s.l[(size_t) i] = s.r[(size_t) i] = 0.5f * (float) std::sin (6.283185307179586 * 200.0 * (k + 1) * i / rate); }
    return s;
}
static const SourceAudio& stairs() { static const SourceAudio s = staircase(); return s; }

static Run run (Params p, const SourceAudio* src, const std::vector<Note>& notes, double seconds, double sr = 48000, int block = 256, double bpm = 120,
                const Tweak& tweak = {}, bool randBlocks = false)
{
    auto e = std::make_unique<Engine>();
    e->prepare (sr, 4096); e->enableLog (400000);
    if (src != nullptr) e->setSource (src->l.data(), src->r.data(), (int) src->l.size(), src->rate);
    struct Ev { int64_t s; MidiEvent m; };
    std::vector<Ev> evs;
    for (auto& n : notes) { evs.push_back ({ (int64_t) (n.tOn * sr), { 0, 0x90, (uint8_t) n.note, 100 } }); evs.push_back ({ (int64_t) (n.tOff * sr), { 0, 0x80, (uint8_t) n.note, 0 } }); }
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
        TransportInfo t; t.playing = true; t.hasPpq = true; t.bpm = bpm; t.ppq = (double) pos / sr * bpm / 60.0;
        if (tweak) tweak (p, (double) pos / sr);
        e->process (out.l.data() + pos, out.r.data() + pos, n, m.data(), (int) m.size(), t, p);
        out.maxGrains = std::max (out.maxGrains, e->viz.grains.load());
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
static bool finite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }
static double maxDiff (const std::vector<float>& a, const std::vector<float>& b) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return d; }
static float crossHz (const std::vector<float>& x, double t0, double t1, double sr = 48000)
{
    int n = 0; for (size_t i = (size_t) (t0 * sr) + 1; i < (size_t) (t1 * sr); ++i) if (x[i - 1] <= 0 && x[i] > 0) ++n;
    return (float) (n / (t1 - t0));
}
/// Everything that moves or randomises switched off: one stream sits where Position says.
static Params still()
{
    Params p; p.hold = true; p.glide = 0; p.streams = 1; p.spread = 0; p.jitter = 0; p.detune = 0; p.motion_amt = 0; p.drift = 0; p.couple = 0; p.react = 0;
    p.rev_on = false; p.attack = 0.005f; p.release = 0.02f; p.width = 0; p.tone = 0; p.tone_spread = 0;
    return p;
}
static std::vector<LogEvent> ofStream (const Run& r, int s) { std::vector<LogEvent> o; for (auto& e : r.log) if (e.value == s) o.push_back (e); return o; }
static float wrapDist (float a, float b) { float d = std::abs (a - b); return std::min (d, 1.0f - d); }

int main()
{
    {   // the gate: nothing without Hold or a key; Hold plays; a key plays and then stops
        Params p = still(); p.hold = false;
        auto a = run (p, &stairs(), {}, 1.0);
        CHECK (peak (a.l) == 0.0f && a.log.empty(), "silent: peak %g, %zu grains", peak (a.l), a.log.size());
        p.hold = true;
        auto b = run (p, &stairs(), {}, 1.0);
        CHECK (rms (b.l, 0.3, 1.0) > 0.02f, "hold rms %g", rms (b.l, 0.3, 1.0));
        p.hold = false;
        auto c = run (p, &stairs(), { { 0.2, 1.0, 60 } }, 2.5);
        CHECK (rms (c.l, 0.0, 0.19) == 0.0f && rms (c.l, 0.5, 1.0) > 0.02f && rms (c.l, 2.0, 2.5) < 1.0e-5f, "key: %g %g %g", rms (c.l, 0.0, 0.19), rms (c.l, 0.5, 1.0), rms (c.l, 2.0, 2.5));
        auto d = run (still(), nullptr, {}, 0.5);
        CHECK (peak (d.l) == 0.0f, "no source: %g", peak (d.l));
    }
    {   // position: the stream reads where it is told, and you hear that place
        for (float pos : { 0.06f, 0.31f, 0.69f, 0.94f })
        {
            Params p = still(); p.position = pos; p.size = 100; p.density = 20;
            auto r = run (p, &stairs(), {}, 1.5);
            float worst = 0; for (auto& e : r.log) worst = std::max (worst, wrapDist (e.pos, pos));
            CHECK (! r.log.empty() && worst < 1.0e-4f, "pos %g: worst %g", pos, worst);
            const float want = 200.0f * (float) ((int) (pos * 8) + 1);
            CHECK (std::abs (crossHz (r.l, 0.5, 1.5) - want) < 0.03f * want, "pos %g: %g Hz, want %g", pos, crossHz (r.l, 0.5, 1.5), want);
        }
    }
    {   // spread: streams sit at different places, evenly across the spread
        Params p = still(); p.streams = 5; p.position = 0.5f; p.spread = 0.6f;
        auto r = run (p, &stairs(), {}, 1.0);
        bool ok = true; for (int s = 0; s < 5; ++s) { auto g = ofStream (r, s); ok = ok && ! g.empty(); for (auto& e : g) ok = ok && std::abs (e.pos - (0.5f + 0.3f * ((float) s / 2.0f - 1.0f))) < 1.0e-3f; }
        CHECK (ok, "streams are not where spread puts them");
        CHECK (ofStream (r, 5).empty(), "a sixth stream is playing");
        p.streams = 9; auto n = run (p, &stairs(), {}, 1.0);
        CHECK (! ofStream (n, 8).empty(), "ninth stream silent");
    }
    {   // pitch, keys, octaves, reverse
        Params p = still(); p.position = 0.31f; p.pitch = 12;
        auto a = run (p, &stairs(), {}, 1.0);
        CHECK (std::abs (a.log[5].ratio - 2.0f) < 1.0e-3f && std::abs (crossHz (a.l, 0.4, 1.0) - 1200.0f) < 40.0f, "ratio %g, %g Hz", a.log[5].ratio, crossHz (a.l, 0.4, 1.0));
        p.pitch = 0; p.hold = false;
        auto b = run (p, &stairs(), { { 0.0, 1.0, 72 } }, 1.0);
        CHECK (std::abs (b.log[5].ratio - 2.0f) < 1.0e-3f, "key ratio %g", b.log[5].ratio);
        auto c = run (p, &stairs(), { { 0.0, 1.0, 60 }, { 0.0, 1.0, 67 } }, 2.0);
        int lo = 0, hi = 0; for (auto& e : c.log) { if (std::abs (e.ratio - 1.0f) < 1.0e-3f) ++lo; else if (std::abs (e.ratio - 1.4983f) < 1.0e-3f) ++hi; }
        CHECK (std::abs (lo - hi) <= 1 && lo > 2 && lo + hi == (int) c.log.size(), "two keys: %d and %d of %zu", lo, hi, c.log.size());
        p.hold = true; p.octaves = 1;
        auto d = run (p, &stairs(), {}, 2.0);
        int up = 0, dn = 0; for (auto& e : d.log) { if (std::abs (e.ratio - 2.0f) < 1.0e-3f) ++up; else if (std::abs (e.ratio - 0.5f) < 1.0e-3f) ++dn; }
        CHECK (up > dn && dn > 0 && up + dn == (int) d.log.size(), "octaves: %d up %d down of %zu", up, dn, d.log.size());
        p.octaves = 0; p.reverse = 1;
        auto e = run (p, &stairs(), {}, 1.0);
        bool allRev = true; for (auto& g : e.log) allRev = allRev && g.ratio < 0;
        CHECK (allRev && std::abs (crossHz (e.l, 0.4, 1.0) - 600.0f) < 30.0f, "reverse: %g Hz", crossHz (e.l, 0.4, 1.0));
        p.reverse = 0; p.detune = 1;
        auto f = run (p, &stairs(), {}, 2.0);
        float mn = 9, mx = 0; for (auto& g : f.log) { mn = std::min (mn, g.ratio); mx = std::max (mx, g.ratio); }
        CHECK (mn < 0.99f && mx > 1.01f && mn > 0.96f && mx < 1.04f, "detune range %g..%g", mn, mx);
    }
    {   // density and size
        Params p = still(); p.streams = 3; p.density = 10;
        auto a = run (p, &stairs(), {}, 4.0);
        CHECK (std::abs ((int) a.log.size() - 120) <= 6, "%zu grains, want 120", a.log.size());
        p.density = 40; auto b = run (p, &stairs(), {}, 4.0);
        CHECK (std::abs ((int) b.log.size() - 480) <= 12, "%zu grains, want 480", b.log.size());
        Params q = still(); q.density = 2; q.size = 50;
        auto c = run (q, &stairs(), {}, 2.0);
        CHECK (rms (c.l, 1.1, 1.4) < 1.0e-4f && rms (c.l, 1.0, 1.05) > 0.01f, "short grain: gap %g, grain %g", rms (c.l, 1.1, 1.4), rms (c.l, 1.0, 1.05));
        q.jitter = 1; auto d = run (q, &stairs(), {}, 20.0);
        float far = 0; for (auto& e : d.log) far = std::max (far, wrapDist (e.pos, q.position));
        CHECK (far > 0.05f && far < 0.26f, "scatter reaches %g", far);
    }
    {   // motion: wave swings each stream around its home, in time with the host, streams out of step
        Params p = still(); p.streams = 4; p.position = 0.5f; p.motion_amt = 1; p.motion_mode = 0; p.motion_sync = true; p.motion_rate = 4; p.density = 40;   // 1 bar = 2 s at 120
        auto r = run (p, &stairs(), {}, 6.0);
        for (int s = 0; s < 4; s += 3)
        {
            auto g = ofStream (r, s); float mn = 9, mx = -9, per = 0; int n = 0;
            for (auto& e : g) { if (e.sample < 9600) continue; mn = std::min (mn, e.pos); mx = std::max (mx, e.pos); }
            for (auto& e : g) for (auto& h : g) if (h.sample > e.sample + 95900 && h.sample < e.sample + 96100 && e.sample > 9600) { per = std::max (per, std::abs (e.pos - h.pos)); ++n; }
            CHECK (std::abs (mx - mn - 0.5f) < 0.03f, "stream %d swings %g", s, mx - mn);
            CHECK (n > 10 && per < 0.01f, "stream %d not periodic in one bar: %g (%d pairs)", s, per, n);
        }
        auto a = ofStream (r, 0), b = ofStream (r, 2);
        float apart = 0; for (size_t i = 20; i < std::min (a.size(), b.size()); ++i) apart = std::max (apart, std::abs (a[i].pos - b[i].pos));
        CHECK (apart > 0.4f, "streams move together: %g", apart);
        // crossing over: stream 0 is sometimes ahead of stream 1 and sometimes behind
        auto c = ofStream (r, 1); int ahead = 0, behind = 0;
        for (size_t i = 20; i < std::min (a.size(), c.size()); ++i) (a[i].pos > c[i].pos ? ahead : behind)++;
        CHECK (ahead > 20 && behind > 20, "no weaving: %d ahead, %d behind", ahead, behind);
        p.motion_amt = 0.5f; auto h = run (p, &stairs(), {}, 6.0);
        float mn = 9, mx = -9; for (auto& e : ofStream (h, 0)) { if (e.sample < 9600) continue; mn = std::min (mn, e.pos); mx = std::max (mx, e.pos); }
        CHECK (std::abs (mx - mn - 0.25f) < 0.02f, "half amount swings %g", mx - mn);
    }
    {   // swell fans the streams out and brings them back together; free wanders, bounded and repeatable
        Params p = still(); p.streams = 5; p.position = 0.5f; p.motion_amt = 1; p.motion_mode = 1; p.motion_rate = 4; p.density = 40;
        auto r = run (p, &stairs(), {}, 4.2);
        auto width = [&] (int64_t at) { float mn = 9, mx = -9; for (auto& e : r.log) if (std::llabs (e.sample - at) < 2400) { mn = std::min (mn, e.pos); mx = std::max (mx, e.pos); } return mx - mn; };
        CHECK (width (96000 + 2400) < 0.06f && width (48000) > 0.4f && width (144000) > 0.4f, "swell: closed %g, open %g %g", width (96000 + 2400), width (48000), width (144000));
        p.motion_mode = 2; p.motion_sync = false; p.motion_hz = 1.0f;
        auto a = run (p, &stairs(), {}, 8.0), b = run (p, &stairs(), {}, 8.0, 48000, 64);
        float mn = 9, mx = -9; for (auto& e : ofStream (a, 0)) { mn = std::min (mn, e.pos); mx = std::max (mx, e.pos); }
        CHECK (mx - mn > 0.15f && mx - mn <= 0.51f, "free range %g", mx - mn);
        bool same = a.log.size() == b.log.size(); for (size_t i = 0; same && i < a.log.size(); ++i) same = a.log[i].sample == b.log[i].sample && a.log[i].pos == b.log[i].pos;
        CHECK (same, "free motion is not repeatable");
        auto s0 = ofStream (a, 0), s3 = ofStream (a, 3); float d = 0; for (size_t i = 0; i < std::min (s0.size(), s3.size()); ++i) d = std::max (d, std::abs (s0[i].pos - s3[i].pos));
        CHECK (d > 0.1f, "free: streams move alike");
    }
    {   // drift carries the whole thing through the file
        Params p = still(); p.drift = 1; p.density = 20;
        auto r = run (p, &stairs(), {}, 12.0);
        const float moved = r.log.back().pos - r.log.front().pos;
        CHECK (std::abs (moved - 0.2f) < 0.02f, "drifted %g in 12 s", moved);
    }
    {   // follow: streams are pulled towards the one before; react: a stream ducks under its neighbour
        Params p = still(); p.streams = 4; p.position = 0.5f; p.spread = 0.6f; p.density = 20;
        auto a = run (p, &stairs(), {}, 4.0); p.couple = 1;
        auto b = run (p, &stairs(), {}, 4.0);
        auto span = [] (const Run& r) { float mn = 9, mx = -9; for (auto& e : r.log) if (e.sample > 144000) { mn = std::min (mn, e.pos); mx = std::max (mx, e.pos); } return mx - mn; };
        CHECK (span (a) > 0.59f && span (b) < 0.6f * span (a), "follow: span %g -> %g", span (a), span (b));
        // late: after a jump the first stream is there at once, the last arrives after
        Params q = still(); q.streams = 3; q.position = 0.2f; q.couple = 1; q.density = 30;
        auto c = run (q, &stairs(), {}, 6.0, 48000, 256, 120, [] (Params& pp, double t) { pp.position = t < 1.0 ? 0.2f : 0.6f; });
        auto at = [&] (int s, double t) { float v = 0; for (auto& e : ofStream (c, s)) if (e.sample < (int64_t) (t * 48000)) v = e.pos; return v; };
        CHECK (std::abs (at (0, 1.3) - 0.6f) < 0.01f && at (2, 1.3) < 0.5f && std::abs (at (2, 5.9) - 0.6f) < 0.02f, "lag: lead %g, last %g then %g", at (0, 1.3), at (2, 1.3), at (2, 5.9));
        Params w = still(); w.streams = 2; w.width = 1; w.density = 30;
        auto d = run (w, &stairs(), {}, 3.0); w.react = 1;
        auto e = run (w, &stairs(), {}, 3.0);
        CHECK (rms (e.r, 1.0, 3.0) < 0.6f * rms (d.r, 1.0, 3.0), "react: right %g -> %g", rms (d.r, 1.0, 3.0), rms (e.r, 1.0, 3.0));
    }
    {   // bursts: on the beat, only inside the window, streams taking turns, chance thins them
        Params p = still(); p.streams = 2; p.burst_on = true; p.burst_sync = true; p.burst_div = 4; p.burst_len = 0.25f; p.burst_stagger = 0; p.density = 20; p.burst_boost = 2;
        auto r = run (p, &stairs(), {}, 4.0);
        int64_t worstStart = 0, late = 0; int bursts = 0;
        for (int b = 0; b < 8; ++b)
        {
            int64_t first = -1;
            for (auto& e : ofStream (r, 0)) if (e.sample >= b * 24000 && e.sample < (b + 1) * 24000) { if (first < 0) first = e.sample - b * 24000; late = std::max<int64_t> (late, e.sample - b * 24000); }
            if (first >= 0) { ++bursts; worstStart = std::max (worstStart, first); }
        }
        CHECK (bursts == 8 && worstStart <= 32, "%d bursts, first grain up to %lld samples after the beat", bursts, (long long) worstStart);
        CHECK (late < 6000 + 64, "a grain started %lld samples into the beat", (long long) late);
        CHECK (rms (r.l, 1.42, 1.49) < 1.0e-4f && rms (r.l, 1.02, 1.1) > 0.01f, "burst gap %g, burst %g", rms (r.l, 1.42, 1.49), rms (r.l, 1.02, 1.1));
        p.burst_stagger = 1;
        auto s = run (p, &stairs(), {}, 4.0);
        int64_t o = -1; for (auto& e : ofStream (s, 1)) if (e.sample >= 48000) { o = e.sample % 24000; break; }
        CHECK (std::llabs (o - 12000) <= 64, "staggered stream starts %lld into the beat", (long long) o);
        p.burst_prob = 0; auto z = run (p, &stairs(), {}, 2.0);
        CHECK (z.log.empty(), "chance 0 still plays %zu", z.log.size());
        p.burst_prob = 0.5f; auto h = run (p, &stairs(), {}, 30.0);
        int n0 = 0; for (int b = 0; b < 60; ++b) { bool any = false; for (auto& e : ofStream (h, 0)) if (e.sample >= b * 24000 && e.sample < b * 24000 + 6100) any = true; n0 += any; }
        CHECK (n0 > 18 && n0 < 42, "chance 0.5: %d of 60 bursts", n0);
        p.burst_prob = 1; p.burst_sync = false; p.burst_hz = 4; p.burst_stagger = 0;
        auto f = run (p, &stairs(), {}, 4.0);
        int starts = 0; int64_t last = -100000; for (auto& e : ofStream (f, 0)) { if (e.sample - last > 6000) ++starts; last = e.sample; }
        CHECK (starts >= 15 && starts <= 17, "free bursts at 4 Hz: %d in 4 s", starts);
    }
    {   // space and tone
        Params p = still(); p.streams = 5; p.spread = 0.2f;
        auto a = run (p, &stairs(), {}, 1.5); p.width = 1;
        auto b = run (p, &stairs(), {}, 1.5);
        CHECK (maxDiff (a.l, a.r) < 1.0e-6 && maxDiff (b.l, b.r) > 0.01, "width: %g and %g", maxDiff (a.l, a.r), maxDiff (b.l, b.r));
        Params lo = still(); lo.position = 0.06f; Params hi = still(); hi.position = 0.94f;   // 200 Hz and 1600 Hz
        const float l0 = rms (run (lo, &stairs(), {}, 1.5).l, 0.5, 1.5), h0 = rms (run (hi, &stairs(), {}, 1.5).l, 0.5, 1.5);
        lo.tone = 1; hi.tone = -1;
        const float l1 = rms (run (lo, &stairs(), {}, 1.5).l, 0.5, 1.5), h1 = rms (run (hi, &stairs(), {}, 1.5).l, 0.5, 1.5);
        CHECK (l1 < 0.25f * l0 && h1 < 0.5f * h0, "tone: bright cuts lows %g -> %g, dark cuts highs %g -> %g", l0, l1, h0, h1);
    }
    {   // glide: a jump in Position is travelled, not teleported
        Params p = still(); p.glide = 2; p.density = 30;
        auto r = run (p, &stairs(), {}, 5.0, 48000, 256, 120, [] (Params& pp, double t) { pp.position = t < 1.0 ? 0.2f : 0.7f; });
        auto at = [&] (double t) { float v = 0; for (auto& e : r.log) if (e.sample < (int64_t) (t * 48000)) v = e.pos; return v; };
        CHECK (at (1.2) > 0.21f && at (1.2) < 0.5f && at (2.0) > at (1.2) && std::abs (at (4.9) - 0.7f) < 0.01f, "glide: %g %g %g", at (1.2), at (2.0), at (4.9));
    }
    {   // same audio whatever the block size; same pitch whatever the sample rates
        Params p; p.hold = true; p.streams = 7; p.burst_on = true; p.react = 0.5f; p.octaves = 0.3f; p.reverse = 0.3f; p.motion_mode = 2;
        static const SourceAudio built = makeBuiltInSource();
        auto a = run (p, &built, {}, 4.0, 48000, 64), b = run (p, &built, {}, 4.0, 48000, 1024), c = run (p, &built, {}, 4.0, 48000, 256, 120, {}, true);
        CHECK (maxDiff (a.l, b.l) < 1.0e-5 && maxDiff (a.r, b.r) < 1.0e-5, "64 vs 1024: %g", maxDiff (a.l, b.l));
        CHECK (a.log.size() == c.log.size() && maxDiff (a.l, c.l) < 5.0e-2, "random blocks: %zu vs %zu grains, diff %g", a.log.size(), c.log.size(), maxDiff (a.l, c.l));
        CHECK (rms (a.l, 1.0, 4.0) > 0.01f && peak (a.l) <= 0.996f, "built-in: rms %g peak %g", rms (a.l, 1.0, 4.0), peak (a.l));
        Params q = still(); q.position = 0.31f;
        auto d = run (q, &stairs(), {}, 1.5, 96000);
        CHECK (std::abs (d.log[3].ratio - 0.5f) < 1.0e-4f && std::abs (crossHz (d.l, 0.5, 1.5, 96000) - 600.0f) < 20.0f, "96k: ratio %g, %g Hz", d.log[3].ratio, crossHz (d.l, 0.5, 1.5, 96000));
        static const SourceAudio s44 = staircase (44100.0);
        auto e = run (q, &s44, {}, 1.5, 48000);
        CHECK (std::abs (crossHz (e.l, 0.5, 1.5) - 600.0f) < 20.0f, "44.1k source: %g Hz", crossHz (e.l, 0.5, 1.5));
    }
    {   // the built-in source: there, not clipping, different all the way through
        const SourceAudio s = makeBuiltInSource();
        CHECK (s.l.size() == 24u * 48000u && finite (s.l) && finite (s.r) && peak (s.l) < 0.99f && peak (s.r) < 0.99f, "built-in peak %g", peak (s.l));
        bool alive = true; for (int k = 0; k < 8; ++k) alive = alive && rms (s.l, k * 3.0 + 0.5, k * 3.0 + 2.5) > 0.01f;
        CHECK (alive, "built-in has a dead section");
        CHECK (std::abs (crossHz (s.l, 1.0, 2.0) - crossHz (s.l, 16.0, 17.0)) > 20.0f, "built-in sounds the same at 1 s and 16 s");
    }
    {   // more grains asked for than exist; tiny source; everything at full: no crash, finite, under the ceiling
        Params p; p.hold = true; p.streams = 9; p.density = 60; p.size = 2000; p.burst_on = true; p.burst_boost = 8; p.out_gain = 12; p.rev_mix = 1; p.octaves = 1;
        auto a = run (p, &stairs(), {}, 3.0);
        CHECK (a.maxGrains <= kMaxGrains && a.maxGrains > 100 && finite (a.l) && peak (a.l) <= 0.996f && peak (a.r) <= 0.996f, "grains %d peak %g", a.maxGrains, peak (a.l));
        SourceAudio tiny; tiny.l.assign (40, 0.5f); tiny.r.assign (40, -0.5f);
        auto b = run (p, &tiny, {}, 1.0);
        CHECK (finite (b.l) && finite (b.r), "tiny source");
        SourceAudio nothing; nothing.l.assign (8, 1.0f); nothing.r.assign (8, 1.0f);
        auto c = run (p, &nothing, {}, 0.5);
        CHECK (peak (c.l) == 0.0f, "an 8-sample source plays");
        Rng g; g.seed (777);
        for (int k = 0; k < 40; ++k)
        {
            Params q; q.hold = g.uni() < 0.7f; q.glide = 3 * g.uni() * g.uni(); q.streams = 1 + (int) (g.uni() * 9); q.position = g.uni(); q.spread = g.uni();
            q.size = 10 + 1990 * g.uni() * g.uni(); q.density = 0.5f + 59.5f * g.uni(); q.jitter = g.uni(); q.shape = g.uni(); q.pitch = 48 * g.uni() - 24; q.detune = g.uni(); q.octaves = g.uni(); q.reverse = g.uni();
            q.motion_mode = (int) (g.uni() * 3); q.motion_sync = g.uni() < 0.5f; q.motion_rate = (int) (g.uni() * 11); q.motion_hz = 0.01f + 10 * g.uni(); q.motion_amt = g.uni(); q.drift = g.uni();
            q.couple = g.uni(); q.react = g.uni(); q.burst_on = g.uni() < 0.5f; q.burst_sync = g.uni() < 0.5f; q.burst_div = (int) (g.uni() * kNumDivisions); q.burst_hz = 0.1f + 19.9f * g.uni();
            q.burst_len = 0.05f + 0.95f * g.uni(); q.burst_boost = 1 + 7 * g.uni(); q.burst_prob = g.uni(); q.burst_stagger = g.uni(); q.width = g.uni(); q.tone = 2 * g.uni() - 1; q.tone_spread = g.uni();
            q.attack = 0.005f + g.uni(); q.release = 0.01f + g.uni(); q.rev_on = g.uni() < 0.7f; q.rev_mix = g.uni(); q.rev_decay = 0.3f + 11 * g.uni(); q.rev_size = g.uni(); q.out_gain = -24 + 36 * g.uni();
            std::vector<Note> ns; for (int i = 0; i < 6; ++i) { const double t = 1.5 * g.uni(); ns.push_back ({ t, t + 0.05 + g.uni(), 24 + (int) (g.uni() * 72) }); }
            static const SourceAudio built = makeBuiltInSource();
            auto r = run (q, k % 2 ? &built : &stairs(), ns, 2.5, k % 3 == 0 ? 44100 : 48000, 256, 60 + 140 * g.uni(), {}, k % 4 == 0);
            CHECK (finite (r.l) && finite (r.r) && peak (r.l) <= 0.996f && peak (r.r) <= 0.996f, "case %d: peak %g", k, peak (r.l));
        }
    }
    {   // changing the source while playing: grains stop, new ones read the new sample, nothing dangles
        auto e = std::make_unique<Engine>(); e->prepare (48000, 512); e->enableLog (1000);
        Params p = still(); std::vector<float> l (512), r (512); TransportInfo t;
        e->setSource (stairs().l.data(), stairs().r.data(), (int) stairs().l.size(), 48000);
        for (int b = 0; b < 40; ++b) e->process (l.data(), r.data(), 512, nullptr, 0, t, p);
        SourceAudio other; other.l.assign (48000, 0.0f); other.r.assign (48000, 0.0f);
        e->setSource (other.l.data(), other.r.data(), 48000, 48000);
        float pk = 0; for (int b = 0; b < 40; ++b) { e->process (l.data(), r.data(), 512, nullptr, 0, t, p); if (b > 20) for (float v : l) pk = std::max (pk, std::abs (v)); }
        CHECK (pk < 1.0e-6f, "old source still sounding: %g", pk);
    }

    std::printf ("%ld checks, %ld failed\n", checks, fails);
    return fails ? 1 : 0;
}
